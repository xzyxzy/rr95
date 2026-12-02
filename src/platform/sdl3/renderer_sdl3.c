#include "platform_sdl3.h"
#include "../../renderer/haze_layer.h"
#include "../../renderer/pixel_convert.h"
#include "../../renderer/twin.h"
#include "../../renderer/wide_layout.h"
#include "renderer_sdl3_wide.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct RRPalette {
    RRRenderer *renderer;
    RRColor entries[256];
    RRPalette *next;
};

struct RRSurface {
    RRRenderer *renderer;
    uint32_t width, height;
    RRPixelFormat format;
    int32_t pitch;
    uint8_t *pixels;
    bool mapped;
    bool key_enabled;
    uint32_t key;
    RRPalette *palette;
    RRSurface *next;
};

struct RRRenderer {
    RRWindow *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    RRRenderMode mode;
    bool integer_scaling;
    uint32_t *converted;
    uint32_t *check_row;
    RRSurface *surfaces;
    RRPalette *palettes;
    uint64_t presents;
    char error[512];
    char *capture_directory;
    uint32_t capture_max;
    uint32_t captured;
    uint32_t capture_interval_ms;
    uint64_t last_capture_ms;
    uint64_t last_hash;
    SDL_Texture *overlay;
    uint32_t overlay_width, overlay_height;
    SDL_FRect overlay_dst;
    bool overlay_shown, overlay_smooth, overlay_fill, overlay_menu, overlay_held;
    uint64_t overlay_generation;
    RRWidePresenter *wide;
    SDL_Texture *toast;
    uint32_t *toast_pixels, *toast_faded;
    uint32_t toast_width, toast_height;
    uint64_t toast_generation;
    int toast_uploaded;
    uint8_t toast_opacity;
    bool toast_shown;
    RRRect toast_dst, picture;
    RRRaceHaze haze;
    bool haze_set;
};

static RRStatus fail(RRRenderer *renderer, RRStatus status, const char *what)
{
    if (renderer) {
        snprintf(renderer->error, sizeof renderer->error, "%s", what);
    }
    return status;
}

static RRStatus fail_sdl(RRRenderer *renderer, const char *what)
{
    snprintf(renderer->error, sizeof renderer->error, "%s: %s", what, SDL_GetError());
    return RR_ERROR_BACKEND;
}

static RRStatus apply_presentation(RRRenderer *renderer, const RRRenderMode *mode)
{
    int width, height;
    if (!SDL_GetRenderOutputSize(renderer->renderer, &width, &height))
        return fail_sdl(renderer, "SDL_GetRenderOutputSize");
    SDL_RendererLogicalPresentation presentation = SDL_LOGICAL_PRESENTATION_LETTERBOX;
    if (renderer->integer_scaling && width >= (int)mode->width && height >= (int)mode->height)
        presentation = SDL_LOGICAL_PRESENTATION_INTEGER_SCALE;
    if (!SDL_SetRenderLogicalPresentation(renderer->renderer, (int)mode->width, (int)mode->height, presentation))
        return fail_sdl(renderer, "SDL_SetRenderLogicalPresentation");
    return RR_OK;
}

static RRStatus renderer_set_integer_scaling(RRRenderer *renderer, bool enabled)
{
    if (!renderer) return RR_ERROR_ARGUMENT;
    bool old = renderer->integer_scaling;
    renderer->integer_scaling = enabled;
    RRStatus status = apply_presentation(renderer, &renderer->mode);
    if (status != RR_OK) renderer->integer_scaling = old;
    return status;
}

static RRStatus apply_mode(RRRenderer *renderer, const RRRenderMode *mode)
{
    if (!mode->width || !mode->height || !rr_pixel_bytes(mode->format)) {
        return fail(renderer, RR_ERROR_ARGUMENT, "invalid render mode");
    }
    uint32_t *converted = malloc((size_t)mode->width * mode->height * 4);
    uint32_t *check_row = malloc((size_t)mode->width * 4);
    if (!converted || !check_row) {
        free(converted);
        free(check_row);
        return fail(renderer, RR_ERROR_MEMORY, "out of memory");
    }
    SDL_Texture *texture = SDL_CreateTexture(renderer->renderer, SDL_PIXELFORMAT_XRGB8888,
                                             SDL_TEXTUREACCESS_STREAMING, (int)mode->width,
                                             (int)mode->height);
    if (!texture) {
        free(converted);
        free(check_row);
        return fail_sdl(renderer, "SDL_CreateTexture");
    }
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    if (apply_presentation(renderer, mode) != RR_OK) {
        SDL_DestroyTexture(texture);
        free(converted);
        free(check_row);
        return fail_sdl(renderer, "SDL_SetRenderLogicalPresentation");
    }
    if (renderer->texture) {
        SDL_DestroyTexture(renderer->texture);
    }
    free(renderer->converted);
    free(renderer->check_row);
    renderer->texture = texture;
    renderer->converted = converted;
    renderer->check_row = check_row;
    renderer->mode = *mode;
    return RR_OK;
}

static RRStatus renderer_initialize(RRWindow *window, const RRRenderMode *mode, RRRenderer **out)
{
    if (!window || !mode || !out) {
        return RR_ERROR_ARGUMENT;
    }
    *out = NULL;
    RRRenderer *renderer = calloc(1, sizeof *renderer);
    if (!renderer) {
        return RR_ERROR_MEMORY;
    }
    renderer->window = window;
    renderer->renderer = SDL_CreateRenderer(rr_platform_sdl3_window_handle(window), NULL);
    if (!renderer->renderer) {
        fprintf(stderr, "rr95: SDL_CreateRenderer failed: %s\n", SDL_GetError());
        free(renderer);
        return RR_ERROR_BACKEND;
    }
    RRStatus status = apply_mode(renderer, mode);
    renderer->wide = status == RR_OK ? rr_wide_presenter_create(renderer->renderer) : NULL;
    if (status == RR_OK && !renderer->wide) status = fail(renderer, RR_ERROR_MEMORY, "out of memory");
    if (status != RR_OK) {
        fprintf(stderr, "rr95: renderer mode failed: %s\n", renderer->error);
        SDL_DestroyRenderer(renderer->renderer);
        free(renderer);
        return status;
    }
    *out = renderer;
    return RR_OK;
}

static void renderer_shutdown(RRRenderer *renderer)
{
    if (!renderer) {
        return;
    }
    while (renderer->surfaces) {
        RRSurface *surface = renderer->surfaces;
        renderer->surfaces = surface->next;
        free(surface->pixels);
        free(surface);
    }
    while (renderer->palettes) {
        RRPalette *palette = renderer->palettes;
        renderer->palettes = palette->next;
        free(palette);
    }
    if (renderer->texture) {
        SDL_DestroyTexture(renderer->texture);
    }
    if (renderer->overlay) {
        SDL_DestroyTexture(renderer->overlay);
    }
    if (renderer->toast) SDL_DestroyTexture(renderer->toast);
    free(renderer->toast_pixels);
    free(renderer->toast_faded);
    rr_wide_presenter_destroy(renderer->wide);
    SDL_DestroyRenderer(renderer->renderer);
    free(renderer->converted);
    free(renderer->check_row);
    free(renderer->capture_directory);
    free(renderer);
}

static const char *renderer_last_error(const RRRenderer *renderer)
{
    return renderer ? renderer->error : "no renderer";
}

static RRStatus renderer_set_mode(RRRenderer *renderer, const RRRenderMode *mode)
{
    if (!renderer || !mode) {
        return RR_ERROR_ARGUMENT;
    }
    return apply_mode(renderer, mode);
}

static RRStatus renderer_format_info(RRRenderer *renderer, RRPixelFormat format,
                                     RRPixelFormatInfo *out)
{
    if (!renderer || !out) {
        return RR_ERROR_ARGUMENT;
    }
    return rr_pixel_format_info(format, out) ? RR_OK
         : fail(renderer, RR_ERROR_UNSUPPORTED, "unknown pixel format");
}

static RRStatus surface_create(RRRenderer *renderer, const RRSurfaceDesc *desc, RRSurface **out)
{
    if (!renderer || !desc || !out || !desc->width || !desc->height) {
        return RR_ERROR_ARGUMENT;
    }
    *out = NULL;
    uint32_t bytes = rr_pixel_bytes(desc->format);
    if (!bytes) {
        return fail(renderer, RR_ERROR_UNSUPPORTED, "unknown pixel format");
    }
    RRSurface *surface = calloc(1, sizeof *surface);
    if (!surface) {
        return fail(renderer, RR_ERROR_MEMORY, "out of memory");
    }
    surface->pitch = (int32_t)((desc->width * bytes + 3u) & ~3u);
    surface->pixels = calloc((size_t)surface->pitch, desc->height);
    if (!surface->pixels) {
        free(surface);
        return fail(renderer, RR_ERROR_MEMORY, "out of memory");
    }
    surface->renderer = renderer;
    surface->width = desc->width;
    surface->height = desc->height;
    surface->format = desc->format;
    surface->next = renderer->surfaces;
    renderer->surfaces = surface;
    *out = surface;
    return RR_OK;
}

static RRStatus surface_destroy(RRSurface *surface)
{
    if (!surface) {
        return RR_ERROR_ARGUMENT;
    }
    if (surface->mapped) {
        return fail(surface->renderer, RR_ERROR_STATE, "surface destroyed while mapped");
    }
    RRSurface **link = &surface->renderer->surfaces;
    while (*link && *link != surface) {
        link = &(*link)->next;
    }
    if (*link) {
        *link = surface->next;
    }
    free(surface->pixels);
    free(surface);
    return RR_OK;
}

static RRStatus surface_query(const RRSurface *surface, RRSurfaceDesc *out)
{
    if (!surface || !out) {
        return RR_ERROR_ARGUMENT;
    }
    out->width = surface->width;
    out->height = surface->height;
    out->format = surface->format;
    return RR_OK;
}

static RRStatus surface_map(RRSurface *surface, RRMapAccess access, RRSurfaceMap *out)
{
    if (!surface || !out || !(access & RR_MAP_READ_WRITE)) {
        return RR_ERROR_ARGUMENT;
    }
    if (surface->mapped) {
        return fail(surface->renderer, RR_ERROR_STATE, "surface already mapped");
    }
    surface->mapped = true;
    out->pixels = surface->pixels;
    out->pitch_bytes = surface->pitch;
    out->width = surface->width;
    out->height = surface->height;
    rr_pixel_format_info(surface->format, &out->format);
    out->storage_begin = surface->pixels;
    out->storage_bytes = (size_t)surface->pitch * surface->height;
    return RR_OK;
}

static RRStatus surface_unmap(RRSurface *surface)
{
    if (!surface) {
        return RR_ERROR_ARGUMENT;
    }
    if (!surface->mapped) {
        return fail(surface->renderer, RR_ERROR_STATE, "surface not mapped");
    }
    surface->mapped = false;
    return RR_OK;
}

static bool clip_rect(const RRSurface *surface, const RRRect *rect, int32_t *x0, int32_t *y0,
                      int32_t *x1, int32_t *y1)
{
    int64_t left = rect ? rect->x : 0;
    int64_t top = rect ? rect->y : 0;
    int64_t right = rect ? left + rect->width : surface->width;
    int64_t bottom = rect ? top + rect->height : surface->height;
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > surface->width) right = surface->width;
    if (bottom > surface->height) bottom = surface->height;
    if (left >= right || top >= bottom) {
        return false;
    }
    *x0 = (int32_t)left;
    *y0 = (int32_t)top;
    *x1 = (int32_t)right;
    *y1 = (int32_t)bottom;
    return true;
}

static RRStatus surface_fill(RRSurface *surface, const RRRect *rect, uint32_t packed)
{
    if (!surface) {
        return RR_ERROR_ARGUMENT;
    }
    if (surface->mapped) {
        return fail(surface->renderer, RR_ERROR_STATE, "fill of a mapped surface");
    }
    int32_t x0, y0, x1, y1;
    if (!clip_rect(surface, rect, &x0, &y0, &x1, &y1)) {
        return RR_OK;
    }
    uint32_t bytes = rr_pixel_bytes(surface->format);
    for (int32_t y = y0; y < y1; ++y) {
        uint8_t *row = surface->pixels + (size_t)y * surface->pitch + (size_t)x0 * bytes;
        for (int32_t x = x0; x < x1; ++x, row += bytes) {
            switch (bytes) {
            case 1: row[0] = (uint8_t)packed; break;
            case 2: row[0] = (uint8_t)packed; row[1] = (uint8_t)(packed >> 8); break;
            default: memcpy(row, &packed, 4); break;
            }
        }
    }
    return RR_OK;
}

static uint32_t read_pixel(const uint8_t *p, uint32_t bytes)
{
    switch (bytes) {
    case 1: return p[0];
    case 2: return (uint32_t)p[0] | ((uint32_t)p[1] << 8);
    default: { uint32_t v; memcpy(&v, p, 4); return v; }
    }
}

static RRStatus surface_blit(RRSurface *dst, const RRRect *dst_rect, RRSurface *src,
                             const RRRect *src_rect, uint32_t flags)
{
    if (!dst || !src) {
        return RR_ERROR_ARGUMENT;
    }
    RRRenderer *renderer = dst->renderer;
    if (dst->mapped || src->mapped) {
        return fail(renderer, RR_ERROR_STATE, "blit of a mapped surface");
    }
    if (dst->format != src->format) {
        return fail(renderer, RR_ERROR_UNSUPPORTED, "blit between pixel formats");
    }
    int64_t sx = src_rect ? src_rect->x : 0, sy = src_rect ? src_rect->y : 0;
    int64_t w = src_rect ? src_rect->width : src->width;
    int64_t h = src_rect ? src_rect->height : src->height;
    int64_t dx = dst_rect ? dst_rect->x : 0, dy = dst_rect ? dst_rect->y : 0;
    int64_t dw = dst_rect ? dst_rect->width : dst->width;
    int64_t dh = dst_rect ? dst_rect->height : dst->height;
    if (dw != w || dh != h) {
        return fail(renderer, RR_ERROR_UNSUPPORTED, "stretched blit");
    }
    if (sx < 0) { dx -= sx; w += sx; sx = 0; }
    if (sy < 0) { dy -= sy; h += sy; sy = 0; }
    if (dx < 0) { sx -= dx; w += dx; dx = 0; }
    if (dy < 0) { sy -= dy; h += dy; dy = 0; }
    if (sx + w > src->width) w = src->width - sx;
    if (sy + h > src->height) h = src->height - sy;
    if (dx + w > dst->width) w = dst->width - dx;
    if (dy + h > dst->height) h = dst->height - dy;
    if (w <= 0 || h <= 0) {
        return RR_OK;
    }
    uint32_t bytes = rr_pixel_bytes(src->format);
    bool keyed = (flags & RR_BLIT_SOURCE_COLOR_KEY) && src->key_enabled;
    bool backwards = dst == src && dy > sy;
    for (int64_t i = 0; i < h; ++i) {
        int64_t row = backwards ? h - 1 - i : i;
        const uint8_t *from = src->pixels + (size_t)(sy + row) * src->pitch + (size_t)sx * bytes;
        uint8_t *to = dst->pixels + (size_t)(dy + row) * dst->pitch + (size_t)dx * bytes;
        if (!keyed) {
            memmove(to, from, (size_t)w * bytes);
            continue;
        }
        bool reverse = dst == src && to > from;
        if (!reverse && bytes == 1) {
            uint32_t key = src->key;
            for (uint32_t x = 0; x < (uint32_t)w; ++x)
                if (from[x] != key) to[x] = from[x];
            continue;
        }
        for (int64_t j = 0; j < w; ++j) {
            int64_t col = reverse ? w - 1 - j : j;
            const uint8_t *p = from + col * bytes;
            if (read_pixel(p, bytes) != src->key) {
                memmove(to + col * bytes, p, bytes);
            }
        }
    }
    return RR_OK;
}

static RRStatus surface_set_color_key(RRSurface *surface, bool enabled, uint32_t pixel)
{
    if (!surface) {
        return RR_ERROR_ARGUMENT;
    }
    surface->key_enabled = enabled;
    surface->key = pixel;
    return RR_OK;
}

static RRStatus palette_create(RRRenderer *renderer, const RRColor entries[256], RRPalette **out)
{
    if (!renderer || !out) {
        return RR_ERROR_ARGUMENT;
    }
    RRPalette *palette = calloc(1, sizeof *palette);
    if (!palette) {
        return fail(renderer, RR_ERROR_MEMORY, "out of memory");
    }
    if (entries) {
        memcpy(palette->entries, entries, sizeof palette->entries);
    }
    palette->renderer = renderer;
    palette->next = renderer->palettes;
    renderer->palettes = palette;
    *out = palette;
    return RR_OK;
}

static RRStatus palette_destroy(RRPalette *palette)
{
    if (!palette) {
        return RR_ERROR_ARGUMENT;
    }
    RRRenderer *renderer = palette->renderer;
    for (RRSurface *surface = renderer->surfaces; surface; surface = surface->next) {
        if (surface->palette == palette) {
            surface->palette = NULL;
        }
    }
    RRPalette **link = &renderer->palettes;
    while (*link && *link != palette) {
        link = &(*link)->next;
    }
    if (*link) {
        *link = palette->next;
    }
    free(palette);
    return RR_OK;
}

static RRStatus palette_set_entries(RRPalette *palette, uint32_t first, uint32_t count,
                                    const RRColor *entries)
{
    if (!palette || !entries || first > 256 || count > 256 - first) {
        return RR_ERROR_ARGUMENT;
    }
    memcpy(palette->entries + first, entries, count * sizeof *entries);
    return RR_OK;
}

static RRStatus palette_get_entries(const RRPalette *palette, uint32_t first, uint32_t count,
                                    RRColor *out)
{
    if (!palette || !out || first > 256 || count > 256 - first) {
        return RR_ERROR_ARGUMENT;
    }
    memcpy(out, palette->entries + first, count * sizeof *out);
    return RR_OK;
}

static RRStatus surface_attach_palette(RRSurface *surface, RRPalette *palette)
{
    if (!surface) {
        return RR_ERROR_ARGUMENT;
    }
    surface->palette = palette;
    return RR_OK;
}

static uint64_t hash_frame(const uint32_t *pixels, size_t count)
{
    uint64_t hash = 1469598103934665603ull;
    for (size_t i = 0; i < count; ++i) {
        hash = (hash ^ (pixels[i] & 0xffffffu)) * 1099511628211ull;
    }
    return hash;
}

static void capture_frame(RRRenderer *renderer, uint64_t hash)
{
    if (!renderer->capture_directory || renderer->captured >= renderer->capture_max ||
        hash == renderer->last_hash) {
        return;
    }
    uint64_t now = SDL_GetTicks();
    if (renderer->captured && now - renderer->last_capture_ms < renderer->capture_interval_ms) {
        return;
    }
    renderer->last_capture_ms = now;
    renderer->last_hash = hash;
    int logical_width, logical_height;
    SDL_RendererLogicalPresentation presentation;
    if (!SDL_FlushRenderer(renderer->renderer) ||
        !SDL_GetRenderLogicalPresentation(renderer->renderer, &logical_width, &logical_height, &presentation) ||
        !SDL_SetRenderLogicalPresentation(renderer->renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED)) {
        fprintf(stderr, "rr95: cannot read the full presentation: %s\n", SDL_GetError());
        return;
    }
    SDL_Surface *readback = SDL_RenderReadPixels(renderer->renderer, NULL);
    if (!SDL_SetRenderLogicalPresentation(renderer->renderer, logical_width, logical_height, presentation))
        fprintf(stderr, "rr95: restoring logical presentation failed: %s\n", SDL_GetError());
    if (!readback) {
        fprintf(stderr, "rr95: frame read back failed: %s\n", SDL_GetError());
        return;
    }
    char path[1024];
    snprintf(path, sizeof path, "%s/frame_%04u.png", renderer->capture_directory,
             (unsigned)renderer->captured);
    if (SDL_SavePNG(readback, path)) {
        ++renderer->captured;
        fprintf(stderr, "rr95: captured presented frame %llu to %s (%dx%d read back)\n",
                (unsigned long long)renderer->presents, path, readback->w, readback->h);
    } else {
        fprintf(stderr, "rr95: saving %s failed: %s\n", path, SDL_GetError());
    }
    SDL_DestroySurface(readback);
}

static SDL_FRect frect(RRLayoutRect rect)
{
    return (SDL_FRect){(float)rect.x, (float)rect.y, (float)rect.width, (float)rect.height};
}

/* A filling video is drawn in output pixels, so the whole frame is: the game picture where the
 * logical presentation would put it, then the video over the whole output. */
static RRStatus draw_filled(RRRenderer *renderer)
{
    int width = 0, height = 0;
    if (!SDL_SetRenderLogicalPresentation(renderer->renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED) ||
        !SDL_GetRenderOutputSize(renderer->renderer, &width, &height))
        return fail_sdl(renderer, "video output size");
    SDL_FRect game = frect(rr_wide_fit((uint32_t)width, (uint32_t)height, renderer->mode.width,
                                       renderer->mode.height, renderer->integer_scaling));
    RRLayoutRect fit = rr_wide_fit((uint32_t)width, (uint32_t)height, renderer->overlay_width, renderer->overlay_height,
                             renderer->integer_scaling && !renderer->overlay_smooth);
    /* SDL's software renderer reads past the source on linear stretches to an odd width. */
    if (renderer->overlay_smooth && fit.width > 1 && (fit.width & 1)) --fit.width;
    SDL_FRect video = frect(fit);
    RRRect video_rect = {fit.x, fit.y, (uint32_t)(fit.width > 0 ? fit.width : 0),
                         (uint32_t)(fit.height > 0 ? fit.height : 0)};
    if (!SDL_RenderClear(renderer->renderer)) return fail_sdl(renderer, "SDL_RenderClear (video)");
    bool filled = rr_wide_presenter_video_fill(renderer->wide, &video_rect, width, height);
    SDL_SetTextureScaleMode(renderer->texture, SDL_SCALEMODE_NEAREST);
    if ((!filled && !SDL_RenderTexture(renderer->renderer, renderer->texture, NULL, &game)) ||
        !SDL_RenderTexture(renderer->renderer, renderer->overlay, NULL, &video))
        return fail_sdl(renderer, "SDL_RenderTexture (video)");
    return RR_OK;
}

static void record_picture(RRRenderer *renderer, bool wide)
{
    RRRect picture = {0, 0, 0, 0};
    SDL_FRect rect;
    if (wide) {
        if (!rr_wide_presenter_rect(renderer->wide, renderer->mode.width, renderer->mode.height,
                                    renderer->integer_scaling, &picture))
            picture = (RRRect){0, 0, 0, 0};
    } else if (SDL_GetRenderLogicalPresentationRect(renderer->renderer, &rect) && rect.w > 0 && rect.h > 0) {
        picture = (RRRect){(int32_t)(rect.x + 0.5f), (int32_t)(rect.y + 0.5f), (uint32_t)(rect.w + 0.5f),
                           (uint32_t)(rect.h + 0.5f)};
    }
    renderer->picture = picture;
}

static void draw_toast(RRRenderer *renderer)
{
    if (!renderer->toast_shown || !renderer->toast || !renderer->toast_opacity) return;
    if (renderer->toast_uploaded != renderer->toast_opacity) {
        size_t count = (size_t)renderer->toast_width * renderer->toast_height;
        uint32_t o = renderer->toast_opacity;
        for (size_t i = 0; i < count; ++i) {
            uint32_t c = renderer->toast_pixels[i];
            renderer->toast_faded[i] = ((c >> 24) * o / 255) << 24 | (((c >> 16) & 0xff) * o / 255) << 16 |
                                       (((c >> 8) & 0xff) * o / 255) << 8 | ((c & 0xff) * o / 255);
        }
        if (!SDL_UpdateTexture(renderer->toast, NULL, renderer->toast_faded, (int)(renderer->toast_width * 4))) return;
        renderer->toast_uploaded = renderer->toast_opacity;
    }
    int logical_width, logical_height;
    SDL_RendererLogicalPresentation presentation;
    if (!SDL_GetRenderLogicalPresentation(renderer->renderer, &logical_width, &logical_height, &presentation) ||
        !SDL_SetRenderLogicalPresentation(renderer->renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED))
        return;
    SDL_FRect dst = {(float)renderer->toast_dst.x, (float)renderer->toast_dst.y, (float)renderer->toast_dst.width,
                     (float)renderer->toast_dst.height};
    SDL_RenderTexture(renderer->renderer, renderer->toast, NULL, &dst);
    SDL_SetRenderLogicalPresentation(renderer->renderer, logical_width, logical_height, presentation);
}

static void convert_frame(RRRenderer *renderer, const RRSurface *frame, uint32_t width, uint32_t height,
                          const RRTwinFrame *twin, RRTwinCheck *check)
{
    const RRColor *palette = frame->palette ? frame->palette->entries : NULL;
    if (twin && !check && twin->tone->identity && twin->pitch == (int32_t)width && renderer->mode.width == width) {
        /* A CPU effect needs a writable frame, but XRGB need not strip tags one pixel at a time. */
        memcpy(renderer->converted, twin->pixels, (size_t)width * height * sizeof *renderer->converted);
        return;
    }
    for (uint32_t y = 0; y < height; ++y) {
        uint32_t *out = renderer->converted + (size_t)y * renderer->mode.width;
        const uint8_t *row = frame->pixels + (size_t)y * frame->pitch;
        if (!twin) {
            rr_convert_row_xrgb8888(frame->format, row, width, palette, out);
            continue;
        }
        const uint32_t *source = twin->pixels + (ptrdiff_t)y * twin->pitch;
        rr_twin_convert_row(source, width, twin->tone, out);
        if (check) {
            rr_convert_row_xrgb8888(frame->format, row, width, palette, renderer->check_row);
            if (twin->side && twin->reference)
                rr_twin_expect_shades(row, source, twin->side + (ptrdiff_t)y * twin->pitch, twin->reference,
                                      twin->true_colors, twin->tone,
                                      width, renderer->check_row, check);
            rr_twin_compare_row(out, renderer->check_row, source, width, y, check);
        }
    }
}

static RRStatus present_frame(RRRenderer *renderer, RRSurface *frame, const RRTwinFrame *twin, RRTwinCheck *check)
{
    if (!renderer || !frame) {
        return RR_ERROR_ARGUMENT;
    }
    if (twin && (!twin->pixels || !twin->tone || frame->format != RR_PIXEL_INDEX8 || twin->width != frame->width ||
                 twin->height != frame->height || twin->pitch < (int32_t)twin->width || (twin->check && !check))) {
        return fail(renderer, RR_ERROR_ARGUMENT, "invalid twin frame");
    }
    if (frame->mapped) {
        return fail(renderer, RR_ERROR_STATE, "present of a mapped surface");
    }
    bool wide = rr_wide_presenter_active(renderer->wide) || (renderer->overlay_shown && renderer->overlay_menu);
    RRStatus status = wide ? RR_OK : apply_presentation(renderer, &renderer->mode);
    if (status != RR_OK) return status;
    if (frame->format == RR_PIXEL_INDEX8 && !frame->palette) {
        return fail(renderer, RR_ERROR_STATE, "indexed frame without a palette");
    }
    uint32_t width = frame->width < renderer->mode.width ? frame->width : renderer->mode.width;
    uint32_t height = frame->height < renderer->mode.height ? frame->height : renderer->mode.height;
    /* XRGB ignores the twin's writer tag in the high byte. Upload it directly unless a CPU pass
     * needs writable or color-corrected pixels. All rows passed to the presenter use mode.width. */
    bool full_frame = width == renderer->mode.width && height == renderer->mode.height;
    bool direct = full_frame && twin && twin->pitch == (int32_t)width && twin->tone->identity && !twin->check &&
                  !renderer->haze_set && !(wide && rr_sdl3_software_renderer(renderer->renderer));
    const uint32_t *xrgb = direct ? twin->pixels : renderer->converted;
    if (!direct) {
        if (!full_frame) memset(renderer->converted, 0, (size_t)renderer->mode.width * renderer->mode.height * 4);
        convert_frame(renderer, frame, width, height, twin, twin && twin->check ? check : NULL);
    }
    if (renderer->haze_set && frame->format == RR_PIXEL_INDEX8) {
        uint32_t colors[RR_RACE_HAZE_STEPS][256];
        rr_haze_colors(&renderer->haze, frame->palette->entries, colors);
        if (twin)
            rr_haze_apply_twin(&renderer->haze, (const uint32_t (*)[256])colors, frame->palette->entries, frame->pixels,
                               frame->pitch, twin->pixels, twin->pitch, width, height, renderer->converted,
                               renderer->mode.width, twin->check ? check : NULL);
        else
            rr_haze_apply(&renderer->haze, (const uint32_t (*)[256])colors, frame->pixels, frame->pitch, width, height,
                          renderer->converted, renderer->mode.width);
    }
    RRSurfaceView view = {frame->pixels, frame->pitch, frame->width, frame->height, frame->format,
                          frame->palette ? frame->palette->entries : NULL, twin ? twin->pixels : NULL,
                          twin ? twin->pitch : 0, twin && twin->check ? check : NULL};
    if (wide) rr_wide_presenter_prepare(renderer->wide, &view, direct ? NULL : renderer->converted,
                                        renderer->mode.width, renderer->mode.height);
    if (!SDL_UpdateTexture(renderer->texture, NULL, xrgb, (int)(renderer->mode.width * 4))) {
        return fail_sdl(renderer, "SDL_UpdateTexture");
    }
    if (renderer->overlay_held) {
        for (size_t i = 0; i < (size_t)renderer->mode.width * renderer->mode.height; ++i) {
            if (xrgb[i] & 0xffffff) {
                renderer->overlay_held = renderer->overlay_shown = false;
                break;
            }
        }
    }
    SDL_SetRenderDrawColor(renderer->renderer, 0, 0, 0, 255);
    if (renderer->overlay_shown && renderer->overlay_fill) {
        status = draw_filled(renderer);
        if (status != RR_OK) return status;
    } else if (wide) {
        if (!rr_wide_presenter_draw(renderer->wide, renderer->texture, &view, xrgb, renderer->mode.width,
                                    renderer->mode.height, renderer->integer_scaling,
                                    renderer->overlay_shown ? renderer->overlay : NULL, &renderer->overlay_dst,
                                    renderer->overlay_menu))
            return fail_sdl(renderer, "widescreen presentation");
    } else {
        SDL_SetRenderDrawColor(renderer->renderer, 0, 0, 0, 255);
        if (!SDL_RenderClear(renderer->renderer) ||
            !SDL_SetTextureScaleMode(renderer->texture, SDL_SCALEMODE_NEAREST) ||
            !SDL_RenderTexture(renderer->renderer, renderer->texture, NULL, NULL)) {
            return fail_sdl(renderer, "SDL_RenderTexture");
        }
        if (renderer->overlay_shown &&
            !SDL_RenderTexture(renderer->renderer, renderer->overlay, NULL, &renderer->overlay_dst)) {
            return fail_sdl(renderer, "SDL_RenderTexture (overlay)");
        }
    }
    bool filled = renderer->overlay_shown && renderer->overlay_fill;
    if (!filled) record_picture(renderer, wide);
    if (!filled) draw_toast(renderer);
    ++renderer->presents;
    if (renderer->capture_directory) {
        uint64_t hash = hash_frame(xrgb, (size_t)renderer->mode.width * renderer->mode.height);
        int output_width = 0, output_height = 0;
        SDL_GetRenderOutputSize(renderer->renderer, &output_width, &output_height);
        hash = (hash ^ (uint64_t)(uint32_t)output_width << 32 ^ (uint32_t)output_height ^
                (uint64_t)renderer->integer_scaling) * 1099511628211ull;
        if (renderer->overlay_shown) {
            hash = (hash ^ renderer->overlay_generation) * 1099511628211ull;
        }
        if (wide) hash = (hash ^ rr_wide_presenter_signature(renderer->wide)) * 1099511628211ull;
        if (renderer->toast_shown && !filled)
            hash = (hash ^ renderer->toast_generation ^ (uint64_t)renderer->toast_opacity << 40 ^
                    (uint64_t)(uint32_t)renderer->toast_dst.x << 20) * 1099511628211ull;
        capture_frame(renderer, hash);
    }
    if (!SDL_RenderPresent(renderer->renderer)) {
        return fail_sdl(renderer, "SDL_RenderPresent");
    }
    return RR_OK;
}

static RRStatus renderer_present(RRRenderer *renderer, RRSurface *frame)
{
    return present_frame(renderer, frame, NULL, NULL);
}

static RRStatus renderer_present_twin(RRRenderer *renderer, RRSurface *frame, const RRTwinFrame *twin,
                                      RRTwinCheck *check)
{
    if (!twin) return RR_ERROR_ARGUMENT;
    return present_frame(renderer, frame, twin, check);
}

static RRStatus renderer_window_to_logical(RRRenderer *renderer, float x, float y,
                                           float *logical_x, float *logical_y)
{
    if (!renderer || !logical_x || !logical_y) {
        return RR_ERROR_ARGUMENT;
    }
    if (rr_wide_presenter_active(renderer->wide) &&
        rr_wide_presenter_to_logical(renderer->wide, x, y, logical_x, logical_y))
        return RR_OK;
    RRStatus status = apply_presentation(renderer, &renderer->mode);
    if (status != RR_OK) return status;
    if (!SDL_RenderCoordinatesFromWindow(renderer->renderer, x, y, logical_x, logical_y)) {
        return fail_sdl(renderer, "SDL_RenderCoordinatesFromWindow");
    }
    return RR_OK;
}

static RRStatus renderer_window_to_control(RRRenderer *renderer, const RRRect *control, float x, float y,
                                           float *logical_x, float *logical_y)
{
    if (!renderer || !control || !logical_x || !logical_y) return RR_ERROR_ARGUMENT;
    if (rr_wide_presenter_active(renderer->wide) &&
        rr_wide_presenter_to_control(renderer->wide, control, x, y, logical_x, logical_y)) return RR_OK;
    return renderer_window_to_logical(renderer, x, y, logical_x, logical_y);
}

static RRStatus renderer_window_to_output(RRRenderer *renderer, float x, float y, float *output_x, float *output_y)
{
    if (!renderer || !output_x || !output_y) return RR_ERROR_ARGUMENT;
    if (!SDL_SetRenderLogicalPresentation(renderer->renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED) ||
        !SDL_RenderCoordinatesFromWindow(renderer->renderer, x, y, output_x, output_y))
        return fail_sdl(renderer, "SDL_RenderCoordinatesFromWindow");
    return rr_wide_presenter_active(renderer->wide) ? RR_OK : apply_presentation(renderer, &renderer->mode);
}

static RRStatus renderer_overlay_set(RRRenderer *renderer, const uint32_t *xrgb, uint32_t width,
                                     uint32_t height, const RRRect *dst)
{
    if (!renderer) {
        return RR_ERROR_ARGUMENT;
    }
    if (!xrgb) {
        renderer->overlay_shown = renderer->overlay_held = false;
        return RR_OK;
    }
    if (!width || !height || width > 4096 || height > 4096 || !dst || !dst->width || !dst->height) {
        return fail(renderer, RR_ERROR_ARGUMENT, "invalid overlay");
    }
    if (!renderer->overlay || renderer->overlay_width != width || renderer->overlay_height != height) {
        SDL_Texture *texture = SDL_CreateTexture(renderer->renderer, SDL_PIXELFORMAT_XRGB8888,
                                                 SDL_TEXTUREACCESS_STREAMING, (int)width, (int)height);
        if (!texture) {
            return fail_sdl(renderer, "SDL_CreateTexture (overlay)");
        }
        SDL_SetTextureScaleMode(texture, renderer->overlay_smooth ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
        if (renderer->overlay) {
            SDL_DestroyTexture(renderer->overlay);
        }
        renderer->overlay = texture;
        renderer->overlay_width = width;
        renderer->overlay_height = height;
    }
    if (!SDL_UpdateTexture(renderer->overlay, NULL, xrgb, (int)(width * 4))) {
        return fail_sdl(renderer, "SDL_UpdateTexture (overlay)");
    }
    rr_wide_presenter_video(renderer->wide, xrgb, width, height);
    renderer->overlay_dst.x = (float)dst->x;
    renderer->overlay_dst.y = (float)dst->y;
    renderer->overlay_dst.w = (float)dst->width;
    renderer->overlay_dst.h = (float)dst->height;
    renderer->overlay_shown = true;
    renderer->overlay_held = false;
    ++renderer->overlay_generation;
    return RR_OK;
}

static RRStatus renderer_overlay_set_smooth(RRRenderer *renderer, bool enabled)
{
    if (!renderer) return RR_ERROR_ARGUMENT;
    if (renderer->overlay && !SDL_SetTextureScaleMode(renderer->overlay,
        enabled ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST)) return fail_sdl(renderer, "SDL_SetTextureScaleMode (overlay)");
    renderer->overlay_smooth = enabled;
    return RR_OK;
}

static RRStatus renderer_overlay_set_fill(RRRenderer *renderer, bool enabled)
{
    if (!renderer) return RR_ERROR_ARGUMENT;
    renderer->overlay_fill = enabled;
    return RR_OK;
}

static RRStatus renderer_overlay_set_menu(RRRenderer *renderer, bool enabled)
{
    if (!renderer) return RR_ERROR_ARGUMENT;
    renderer->overlay_menu = enabled;
    return RR_OK;
}

static RRStatus renderer_overlay_hold(RRRenderer *renderer)
{
    if (!renderer) return RR_ERROR_ARGUMENT;
    renderer->overlay_held = renderer->overlay_shown;
    return RR_OK;
}

static RRStatus renderer_set_presentation(RRRenderer *renderer, const RRPresentation *presentation)
{
    if (!renderer) return RR_ERROR_ARGUMENT;
    RRSurfaceView original = {0}, dimmed = {0};
    if (presentation && presentation->art_original && presentation->art_dimmed) {
        const RRSurface *a = presentation->art_original, *b = presentation->art_dimmed;
        original = (RRSurfaceView){a->pixels, a->pitch, a->width, a->height, a->format, NULL, NULL, 0, NULL};
        dimmed = (RRSurfaceView){b->pixels, b->pitch, b->width, b->height, b->format, NULL, NULL, 0, NULL};
    }
    rr_wide_presenter_set(renderer->wide, presentation, &original, &dimmed);
    renderer->haze_set = presentation && !presentation->menu && presentation->race_haze;
    if (renderer->haze_set) renderer->haze = *presentation->race_haze;
    return RR_OK;
}

static RRStatus renderer_menu_rect(RRRenderer *renderer, const RRPresentation *presentation, RRRect *out)
{
    if (!renderer || !out) return RR_ERROR_ARGUMENT;
    RRStatus status = renderer_set_presentation(renderer, presentation);
    if (status != RR_OK) return status;
    return rr_wide_presenter_rect(renderer->wide, renderer->mode.width, renderer->mode.height,
                                  renderer->integer_scaling, out) ? RR_OK : fail_sdl(renderer, "menu rectangle");
}

static RRStatus renderer_toast_set(RRRenderer *renderer, const uint32_t *argb, uint32_t width, uint32_t height,
                                   uint64_t generation, const RRRect *dst, uint8_t opacity)
{
    if (!renderer) return RR_ERROR_ARGUMENT;
    if (!argb) {
        renderer->toast_shown = false;
        return RR_OK;
    }
    if (!width || !height || width > 4096 || height > 4096 || !dst || !dst->width || !dst->height)
        return fail(renderer, RR_ERROR_ARGUMENT, "invalid toast");
    if (!renderer->toast || renderer->toast_width != width || renderer->toast_height != height) {
        SDL_Texture *texture = SDL_CreateTexture(renderer->renderer, SDL_PIXELFORMAT_ARGB8888,
                                                 SDL_TEXTUREACCESS_STREAMING, (int)width, (int)height);
        uint32_t *pixels = malloc((size_t)width * height * 4), *faded = malloc((size_t)width * height * 4);
        if (!texture || !pixels || !faded) {
            if (texture) SDL_DestroyTexture(texture);
            free(pixels);
            free(faded);
            return fail_sdl(renderer, "toast texture");
        }
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
        if (renderer->toast) SDL_DestroyTexture(renderer->toast);
        free(renderer->toast_pixels);
        free(renderer->toast_faded);
        renderer->toast = texture;
        renderer->toast_pixels = pixels;
        renderer->toast_faded = faded;
        renderer->toast_width = width;
        renderer->toast_height = height;
        renderer->toast_generation = generation + 1;
    }
    if (renderer->toast_generation != generation) {
        memcpy(renderer->toast_pixels, argb, (size_t)width * height * 4);
        renderer->toast_generation = generation;
        renderer->toast_uploaded = -1;
    }
    renderer->toast_opacity = opacity;
    renderer->toast_dst = *dst;
    renderer->toast_shown = true;
    return RR_OK;
}

static RRStatus renderer_picture_rect(RRRenderer *renderer, RRRect *out)
{
    if (!renderer || !out) return RR_ERROR_ARGUMENT;
    *out = renderer->picture;
    return RR_OK;
}

static RRStatus renderer_output_size(RRRenderer *renderer, uint32_t *width, uint32_t *height)
{
    if (!renderer || !width || !height) return RR_ERROR_ARGUMENT;
    int w = 0, h = 0;
    if (!SDL_GetRenderOutputSize(renderer->renderer, &w, &h)) return fail_sdl(renderer, "SDL_GetRenderOutputSize");
    *width = w > 0 ? (uint32_t)w : 0;
    *height = h > 0 ? (uint32_t)h : 0;
    return RR_OK;
}

static RRStatus renderer_set_vsync(RRRenderer *renderer, bool enabled)
{
    if (!renderer) return RR_ERROR_ARGUMENT;
    return SDL_SetRenderVSync(renderer->renderer, enabled ? 1 : SDL_RENDERER_VSYNC_DISABLED) ? RR_OK
                                                                                           : fail_sdl(renderer, "SDL_SetRenderVSync");
}

static const RRRendererApi api = {
    renderer_initialize, renderer_shutdown, renderer_last_error, renderer_set_mode,
    renderer_format_info, surface_create, surface_destroy, surface_query, surface_map,
    surface_unmap, surface_fill, surface_blit, surface_set_color_key, palette_create,
    palette_destroy, palette_set_entries, palette_get_entries, surface_attach_palette,
    renderer_present, renderer_window_to_logical, renderer_overlay_set, renderer_set_integer_scaling,
    renderer_overlay_set_smooth, renderer_overlay_set_fill,
    renderer_set_presentation, renderer_output_size, renderer_menu_rect, renderer_window_to_control,
    renderer_overlay_set_menu, renderer_overlay_hold,
    renderer_window_to_output, renderer_toast_set, renderer_picture_rect, renderer_present_twin,
    renderer_set_vsync,
};

const RRRendererApi *rr_renderer_sdl3(void)
{
    return &api;
}

RRStatus rr_renderer_sdl3_set_capture(RRRenderer *renderer, const char *directory,
                                      uint32_t max_frames)
{
    if (!renderer || !directory) {
        return RR_ERROR_ARGUMENT;
    }
    size_t length = strlen(directory) + 1;
    char *copy = malloc(length);
    if (!copy) {
        return RR_ERROR_MEMORY;
    }
    memcpy(copy, directory, length);
    free(renderer->capture_directory);
    renderer->capture_directory = copy;
    renderer->capture_max = max_frames;
    renderer->last_hash = 0;
    return RR_OK;
}

RRStatus rr_renderer_sdl3_set_capture_interval(RRRenderer *renderer, uint32_t interval_ms)
{
    if (!renderer) {
        return RR_ERROR_ARGUMENT;
    }
    renderer->capture_interval_ms = interval_ms;
    return RR_OK;
}

uint32_t rr_renderer_sdl3_captured_frames(const RRRenderer *renderer)
{
    return renderer ? renderer->captured : 0;
}

uint64_t rr_renderer_sdl3_present_count(const RRRenderer *renderer)
{
    return renderer ? renderer->presents : 0;
}
