#include "renderer_sdl3_sky.h"
#include "../../renderer/sky_layer.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { SPAN_LIMIT = 128 };

typedef struct Span {
    int32_t left, right, bottom;
} Span;

struct RRSkyLayer {
    SDL_Renderer *renderer;
    bool native;
    SDL_Texture *opaque, *cutout;
    uint32_t *opaque_pixels, *cutout_pixels;
    uint32_t horizon_width, horizon_height, repeats;
    uint64_t horizon_generation, horizon_palette;
    SDL_Texture *art[RR_SKY_ART_LIMIT][2];
    uint32_t *art_cache[RR_SKY_ART_LIMIT * 2];
    uint32_t *art_pixels;
    size_t art_capacity;
    uint32_t art_count;
    uint64_t art_generation;
    bool art_ready;
    SDL_Texture *front;
    uint32_t *front_pixels;
    uint32_t front_width, front_rows;
    uint32_t *scratch;
    size_t scratch_capacity;
    uint32_t *check_pixels;
    size_t check_capacity;
};

RRSkyLayer *rr_sky_layer_create(SDL_Renderer *renderer)
{
    RRSkyLayer *layer = calloc(1, sizeof *layer);
    if (!layer) return NULL;
    layer->renderer = renderer;
    layer->native = rr_sdl3_software_renderer(renderer);
    return layer;
}

static void free_art(RRSkyLayer *layer)
{
    for (uint32_t i = 0; i < RR_SKY_ART_LIMIT; ++i)
        for (int f = 0; f < 2; ++f) {
            if (layer->art[i][f]) SDL_DestroyTexture(layer->art[i][f]);
            layer->art[i][f] = NULL;
            free(layer->art_cache[i * 2 + f]);
            layer->art_cache[i * 2 + f] = NULL;
        }
    layer->art_count = 0;
    layer->art_ready = false;
}

static void free_horizon(RRSkyLayer *layer)
{
    if (layer->opaque) SDL_DestroyTexture(layer->opaque);
    if (layer->cutout) SDL_DestroyTexture(layer->cutout);
    free(layer->opaque_pixels);
    free(layer->cutout_pixels);
    layer->opaque = layer->cutout = NULL;
    layer->opaque_pixels = layer->cutout_pixels = NULL;
    layer->horizon_width = layer->horizon_height = layer->repeats = 0;
    layer->horizon_generation = 0;
}

void rr_sky_layer_destroy(RRSkyLayer *layer)
{
    if (!layer) return;
    free_art(layer);
    free_horizon(layer);
    free(layer->art_pixels);
    if (layer->front) SDL_DestroyTexture(layer->front);
    free(layer->front_pixels);
    free(layer->scratch);
    free(layer->check_pixels);
    free(layer);
}

static SDL_Texture *texture(RRSkyLayer *layer, uint32_t width, uint32_t height, SDL_ScaleMode scale,
                            SDL_BlendMode blend)
{
    SDL_Texture *t = SDL_CreateTexture(layer->renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                       (int)width, (int)height);
    if (!t) return NULL;
    SDL_SetTextureScaleMode(t, scale);
    SDL_SetTextureBlendMode(t, blend);
    return t;
}

static bool usable(const RRRaceSky *sky, const RRSurfaceView *frame, const uint32_t *xrgb, uint32_t mode_width,
                   uint32_t mode_height)
{
    if (!sky || !frame || !frame->pixels || !frame->palette || !xrgb || frame->format != RR_PIXEL_INDEX8) return false;
    if (sky->by_tag && !frame->twin) return false;
    uint32_t width = frame->width < mode_width ? frame->width : mode_width;
    uint32_t height = frame->height < mode_height ? frame->height : mode_height;
    return rr_sky_valid(sky, width, height);
}

static bool build_horizon(RRSkyLayer *layer, const RRRaceSky *sky, const RRColor *palette)
{
    uint64_t key = rr_sky_palette_key(palette) ^ rr_sky_gradient_key(&sky->gradient);
    uint32_t repeats = rr_sky_horizon_repeats(sky->width, sky->horizon_width);
    if (layer->opaque && layer->horizon_generation == sky->horizon_generation && layer->horizon_palette == key &&
        layer->repeats == repeats && layer->horizon_width == sky->horizon_width &&
        layer->horizon_height == sky->horizon_height)
        return true;
    uint32_t width = sky->horizon_width * repeats, height = sky->horizon_height;
    if (!layer->opaque || layer->repeats != repeats || layer->horizon_width != sky->horizon_width ||
        layer->horizon_height != height) {
        free_horizon(layer);
        layer->opaque_pixels = malloc((size_t)width * height * 4);
        layer->cutout_pixels = malloc((size_t)width * height * 4);
        layer->opaque = texture(layer, width, height, SDL_SCALEMODE_LINEAR, SDL_BLENDMODE_NONE);
        layer->cutout = texture(layer, width, height, SDL_SCALEMODE_LINEAR, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
        if (!layer->opaque_pixels || !layer->cutout_pixels || !layer->opaque || !layer->cutout) {
            free_horizon(layer);
            return false;
        }
        layer->repeats = repeats;
        layer->horizon_width = sky->horizon_width;
        layer->horizon_height = height;
    }
    rr_sky_horizon_pixels(sky, palette, repeats, layer->opaque_pixels, layer->cutout_pixels);
    if (!SDL_UpdateTexture(layer->opaque, NULL, layer->opaque_pixels, (int)width * 4) ||
        !SDL_UpdateTexture(layer->cutout, NULL, layer->cutout_pixels, (int)width * 4)) {
        layer->horizon_generation = 0;
        return false;
    }
    layer->horizon_generation = sky->horizon_generation;
    layer->horizon_palette = key;
    return true;
}

static bool build_art(RRSkyLayer *layer, const RRRaceSky *sky)
{
    if (layer->art_ready && layer->art_generation == sky->art_generation && layer->art_count == sky->art_count)
        return true;
    free_art(layer);
    for (uint32_t i = 0; i < sky->art_count; ++i) {
        const RRRaceSkyArt *art = &sky->art[i];
        if (!art->width || !art->height || !art->argb) continue;
        uint32_t width = art->width + 2 * RR_SKY_ART_PAD, height = art->height + 2 * RR_SKY_ART_PAD;
        size_t need = (size_t)width * height * 4;
        for (int f = 0; f < 2; ++f) {
            uint32_t **cache = &layer->art_cache[i * 2 + f];
            if (layer->native) *cache = malloc(need);
            else if (layer->art_capacity < need) {
                uint32_t *grown = realloc(layer->art_pixels, need);
                if (grown) {
                    layer->art_pixels = grown;
                    layer->art_capacity = need;
                }
            }
            uint32_t *pixels = layer->native ? *cache : layer->art_capacity >= need ? layer->art_pixels : NULL;
            bool ok = pixels && rr_sky_art_pixels(art, f, pixels);
            if (ok && !layer->native) {
                layer->art[i][f] = texture(layer, width, height, SDL_SCALEMODE_LINEAR, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
                ok = layer->art[i][f] && SDL_UpdateTexture(layer->art[i][f], NULL, pixels, (int)width * 4);
            }
            if (!ok) {
                free_art(layer);
                return false;
            }
        }
    }
    layer->art_count = sky->art_count;
    layer->art_generation = sky->art_generation;
    layer->art_ready = true;
    return true;
}

static bool grow_check(RRSkyLayer *layer, size_t need)
{
    uint32_t *grown = realloc(layer->check_pixels, need * 4);
    if (!grown) return false;
    layer->check_pixels = grown;
    layer->check_capacity = need;
    return true;
}

bool rr_sky_layer_compose(RRSkyLayer *layer, const RRRaceSky *sky, const RRSurfaceView *frame, uint32_t *frame_xrgb,
                          uint32_t mode_width, uint32_t mode_height)
{
    if (!layer || !layer->native || !usable(sky, frame, frame_xrgb, mode_width, mode_height)) return false;
    size_t need = (size_t)sky->width * (sky->rows + 1);
    if (layer->scratch_capacity < need) {
        uint32_t *grown = realloc(layer->scratch, need * 4);
        if (!grown) return false;
        layer->scratch = grown;
        layer->scratch_capacity = need;
    }
    bool clouds = sky->cloud_count && build_art(layer, sky);
    RRRaceSky drawn = *sky;
    if (!clouds) drawn.cloud_count = 0;
    uint32_t *band = frame_xrgb + (size_t)sky->y * mode_width + sky->x;
    if (!frame->twin) {
        rr_sky_compose(&drawn, frame->palette, (const uint32_t *const *)layer->art_cache,
                       frame->pixels + (ptrdiff_t)sky->y * frame->pitch + sky->x, frame->pitch, band, mode_width,
                       layer->scratch);
        return true;
    }
    const uint32_t *twin = frame->twin + (ptrdiff_t)sky->y * frame->twin_pitch + sky->x;
    size_t pixels = (size_t)sky->width * sky->rows;
    bool check = frame->check && (layer->check_capacity >= pixels * 2 || grow_check(layer, pixels * 2));
    uint32_t *before = check ? layer->check_pixels : NULL;
    for (uint32_t y = 0; check && y < sky->rows; ++y)
        memcpy(before + (size_t)y * sky->width, band + (size_t)y * mode_width, (size_t)sky->width * 4);
    rr_sky_compose_twin(&drawn, frame->palette, (const uint32_t *const *)layer->art_cache, twin, frame->twin_pitch,
                        band, mode_width, layer->scratch, check ? frame->check : NULL);
    if (check)
        rr_sky_check_tags(sky, frame->pixels + (ptrdiff_t)sky->y * frame->pitch + sky->x, frame->pitch, twin,
                          frame->twin_pitch, before, sky->width, band, mode_width, before + pixels, frame->check);
    return true;
}

static bool build_front(RRSkyLayer *layer, const RRRaceSky *sky, const RRSurfaceView *frame,
                        const uint32_t *frame_xrgb, uint32_t xrgb_pitch)
{
    if (!layer->front || layer->front_width != sky->width || layer->front_rows != sky->rows) {
        if (layer->front) SDL_DestroyTexture(layer->front);
        free(layer->front_pixels);
        layer->front_pixels = malloc((size_t)sky->width * sky->rows * 4);
        layer->front = texture(layer, sky->width, sky->rows, SDL_SCALEMODE_NEAREST, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
        layer->front_width = layer->front && layer->front_pixels ? sky->width : 0;
        layer->front_rows = layer->front && layer->front_pixels ? sky->rows : 0;
        if (!layer->front_width) return false;
    }
    const uint8_t *pixels = frame->pixels + (ptrdiff_t)sky->y * frame->pitch + sky->x;
    const uint32_t *xrgb = frame_xrgb + (size_t)sky->y * xrgb_pitch + sky->x;
    if (frame->twin)
        rr_sky_foreground_twin(frame->twin + (ptrdiff_t)sky->y * frame->twin_pitch + sky->x, frame->twin_pitch, xrgb,
                               xrgb_pitch, sky->width, sky->rows, layer->front_pixels);
    else
        rr_sky_foreground(pixels, frame->pitch, xrgb, xrgb_pitch, sky->written, sky->written_pitch, sky->width,
                          sky->rows, layer->front_pixels);
    return SDL_UpdateTexture(layer->front, NULL, layer->front_pixels, (int)sky->width * 4);
}

static bool draw_quad(SDL_Renderer *renderer, SDL_Texture *t, const RRSkyQuad *q)
{
    SDL_FRect src = {q->source.x, q->source.y, q->source.width, q->source.height};
    SDL_FRect dst = {(float)q->target.x, (float)q->target.y, (float)q->target.width, (float)q->target.height};
    return SDL_RenderTexture(renderer, t, &src, &dst);
}

static int add_span(Span *spans, int count, const RRLayoutRect *r)
{
    Span s = {r->x, r->x + r->width, r->y + r->height};
    int i = count;
    while (i > 0 && spans[i - 1].left > s.left) {
        spans[i] = spans[i - 1];
        --i;
    }
    spans[i] = s;
    return count + 1;
}

static int merge_spans(Span *spans, int count)
{
    int out = 0;
    for (int i = 0; i < count; ++i) {
        if (out && spans[i].left <= spans[out - 1].right) {
            if (spans[i].right > spans[out - 1].right) spans[out - 1].right = spans[i].right;
            if (spans[i].bottom > spans[out - 1].bottom) spans[out - 1].bottom = spans[i].bottom;
        } else {
            spans[out++] = spans[i];
        }
    }
    return out;
}

bool rr_sky_layer_draw(RRSkyLayer *layer, const RRRaceSky *sky, const RRSurfaceView *frame, const uint32_t *frame_xrgb,
                       uint32_t mode_width, uint32_t mode_height, const SDL_FRect *dst, bool smooth)
{
    if (!layer || layer->native || !dst || !(dst->w > 0) || !(dst->h > 0) ||
        !usable(sky, frame, frame_xrgb, mode_width, mode_height) || !build_horizon(layer, sky, frame->palette))
        return false;
    bool clouds = sky->cloud_count && build_art(layer, sky);
    if (!build_front(layer, sky, frame, frame_xrgb, mode_width)) return false;

    int output_width = 0, output_height = 0;
    SDL_GetRenderOutputSize(layer->renderer, &output_width, &output_height);
    float sx = dst->w / (float)mode_width, sy = dst->h / (float)mode_height;
    RRSkyRect band = {dst->x + (float)sky->x * sx, dst->y + (float)sky->y * sy, (float)sky->width * sx,
                      (float)sky->rows * sy};
    int32_t left = (int32_t)floorf(band.x + 0.5f), top = (int32_t)floorf(band.y + 0.5f);
    int32_t right = (int32_t)floorf(band.x + band.width + 0.5f), bottom = (int32_t)floorf(band.y + band.height + 0.5f);
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (output_width > 0 && right > output_width) right = output_width;
    if (output_height > 0 && bottom > output_height) bottom = output_height;
    if (right <= left || bottom <= top) return false;
    RRLayoutRect box = {left, top, right - left, bottom - top};
    RRSkyRect source = {(float)rr_sky_horizon_column(sky->pan, sky->horizon_width, 0), 0, (float)sky->width,
                        (float)sky->rows};
    SDL_ScaleMode filter = sky->crisp ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR;
    if (!SDL_SetTextureScaleMode(layer->opaque, filter) || !SDL_SetTextureScaleMode(layer->cutout, filter))
        return false;
    RRSkyQuad q;
    if (!rr_sky_clip(band, source, box, &q) || !draw_quad(layer->renderer, layer->opaque, &q)) return false;

    Span spans[SPAN_LIMIT];
    int span_count = 0;
    for (uint32_t i = 0; clouds && i < sky->cloud_count; ++i) {
        const RRRaceSkyCloud *cloud = &sky->clouds[i];
        if (cloud->art >= layer->art_count || !layer->art[cloud->art][cloud->flip ? 1 : 0]) continue;
        const RRRaceSkyArt *art = &sky->art[cloud->art];
        if (!(cloud->width > 0) || !(cloud->height > 0)) continue;
        RRSkyRect target = rr_sky_cloud_rect(cloud, art, (RRSkyRect){dst->x, dst->y, 0, 0}, sx, sy);
        RRSkyRect whole = {0, 0, (float)(art->width + 2 * RR_SKY_ART_PAD), (float)(art->height + 2 * RR_SKY_ART_PAD)};
        if (!rr_sky_clip(target, whole, box, &q)) continue;
        SDL_Texture *t = layer->art[cloud->art][cloud->flip ? 1 : 0];
        SDL_SetTextureColorMod(t, sky->art_tint.red, sky->art_tint.green, sky->art_tint.blue);
        if (!SDL_SetTextureScaleMode(t, filter) || !draw_quad(layer->renderer, t, &q)) return false;
        if (span_count < SPAN_LIMIT) span_count = add_span(spans, span_count, &q.target);
    }
    span_count = merge_spans(spans, span_count);
    for (int i = 0; i < span_count; ++i) {
        RRLayoutRect part = {spans[i].left, box.y, spans[i].right - spans[i].left, spans[i].bottom - box.y};
        if (rr_sky_clip(band, source, part, &q) && !draw_quad(layer->renderer, layer->cutout, &q)) return false;
    }
    if (!rr_sky_clip(band, (RRSkyRect){0, 0, (float)sky->width, (float)sky->rows}, box, &q) ||
        !SDL_SetTextureScaleMode(layer->front, smooth ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST) ||
        !draw_quad(layer->renderer, layer->front, &q))
        return false;
    return true;
}

uint64_t rr_sky_layer_signature(const RRRaceSky *sky)
{
    if (!sky) return 0;
    uint64_t h = (14695981039346656037ull ^ (uint32_t)sky->pan ^ sky->horizon_generation << 32 ^
                  (uint64_t)sky->crisp << 31) * 1099511628211ull;
    for (uint32_t i = 0; sky->clouds && i < sky->cloud_count; ++i) {
        const RRRaceSkyCloud *c = &sky->clouds[i];
        const float parts[] = {c->x, c->y, c->width, c->height};
        for (int k = 0; k < 4; ++k) {
            uint32_t bits;
            memcpy(&bits, &parts[k], sizeof bits);
            h = (h ^ bits) * 1099511628211ull;
        }
    }
    return h;
}
