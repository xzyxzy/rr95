#include "renderer_sdl3_wide.h"
#include "art_png_sdl3.h"
#include "renderer_sdl3_sky.h"
#include "../../renderer/full_color_picture.h"
#include "../../renderer/pixel_convert.h"
#include "../../renderer/side_blur.h"
#include "../../renderer/wide_layout.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    MENU_WIDTH = 640, MENU_HEIGHT = 480,
    LAYER_DIM = 0x80000000u, LAYER_OPAQUE = 0xff000000u
};

enum { CLASS_GAME, CLASS_ART, CLASS_DIM, CLASS_UNKNOWN };

typedef struct WideHud {
    SDL_Texture *texture;
    uint32_t width, height;
    int32_t x, y;
    uint64_t generation;
    bool shown, valid;
} WideHud;

struct RRWidePresenter {
    SDL_Renderer *renderer;
    SDL_ScaleMode smooth;
    bool widescreen, menu, menu_centered;
    char art_path[1024];
    RRSurfaceView original, dimmed;
    const uint8_t *backdrop, *owners;
    const RRMenuRegion *regions;
    uint32_t region_count, menu_width;
    bool base_dimmed;
    RRMenuRegion hit_regions[RR_MENU_REGION_LIMIT];
    uint32_t hit_count, hit_width;
    bool have_views;
    SDL_Texture *art;
    uint32_t art_width, art_height;
    char loaded_path[1024];
    char failed_path[1024];
    const uint32_t *art_pixels;
    uint64_t art_generation, loaded_generation, failed_generation;
    bool art_native;
    RRSideBlur *frame_blur, *art_blur, *video_blur;
    bool art_blur_ready, video_blur_ready;
    SDL_Texture *fill;
    uint32_t *fill_pixels, fill_width, fill_height;
    uint64_t fill_key;
    SDL_Texture *layer;
    uint32_t *layer_pixels;
    uint8_t *classes;
    SDL_Texture *menu_layer;
    uint32_t *menu_pixels, menu_texture_width;
    SDL_Texture *text;
    uint32_t text_width, text_height;
    uint64_t text_generation;
    bool text_shown, text_native;
    WideHud hud, under_hud;
    RRLayoutRect logical_rect;
    uint32_t logical_width, logical_height;
    bool drawn, art_shown;
    uint64_t layer_signature, art_signature;
    RRRaceSky race_sky;
    bool race_sky_set, race_sky_composed, race_sky_shown;
    RRSkyLayer *sky;
    bool smooth_race, smooth_warned, race_blended;
    struct {
        SDL_Texture *art;
        uint32_t width, height;
        RRLayoutRect window;
        RRSideBlur *blur;
        bool blur_ready, set, shown;
        RRRect view;
        char path[1024], loaded[1024], failed[1024];
    } frame;
};

bool rr_sdl3_software_renderer(SDL_Renderer *renderer)
{
    const char *name = SDL_GetRendererName(renderer);
    return name && !strcmp(name, SDL_SOFTWARE_RENDERER);
}

RRWidePresenter *rr_wide_presenter_create(SDL_Renderer *renderer)
{
    RRWidePresenter *presenter = calloc(1, sizeof *presenter);
    if (!presenter) return NULL;
    presenter->renderer = renderer;
    /* The 32-bit software renderer's linear stretch uses aligned SSE loads from a stack this ABI
     * leaves 4-byte aligned, and faults; it gets nearest sampling instead. */
    presenter->smooth = rr_sdl3_software_renderer(renderer) ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR;
    return presenter;
}

static void free_frame(RRWidePresenter *presenter)
{
    if (presenter->frame.art) SDL_DestroyTexture(presenter->frame.art);
    presenter->frame.art = NULL;
    presenter->frame.blur_ready = false;
    presenter->frame.loaded[0] = 0;
}

static void free_art(RRWidePresenter *presenter)
{
    if (presenter->art) SDL_DestroyTexture(presenter->art);
    presenter->art = NULL;
    presenter->art_blur_ready = false;
    presenter->art_width = presenter->art_height = 0;
    presenter->loaded_path[0] = 0;
    presenter->loaded_generation = 0;
    presenter->art_native = false;
}

void rr_wide_presenter_destroy(RRWidePresenter *presenter)
{
    if (!presenter) return;
    free_art(presenter);
    free_frame(presenter);
    free(presenter->frame.blur);
    free(presenter->frame_blur);
    free(presenter->art_blur);
    free(presenter->video_blur);
    if (presenter->fill) SDL_DestroyTexture(presenter->fill);
    free(presenter->fill_pixels);
    if (presenter->layer) SDL_DestroyTexture(presenter->layer);
    if (presenter->text) SDL_DestroyTexture(presenter->text);
    if (presenter->hud.texture) SDL_DestroyTexture(presenter->hud.texture);
    if (presenter->under_hud.texture) SDL_DestroyTexture(presenter->under_hud.texture);
    if (presenter->menu_layer) SDL_DestroyTexture(presenter->menu_layer);
    free(presenter->menu_pixels);
    free(presenter->layer_pixels);
    free(presenter->classes);
    rr_sky_layer_destroy(presenter->sky);
    free(presenter);
}

static bool build_blur(RRSideBlur **blur, const uint32_t *xrgb, uint32_t pitch, uint32_t width, uint32_t height)
{
    if (!*blur) *blur = calloc(1, sizeof **blur);
    if (!*blur || !xrgb) return false;
    rr_side_blur_build(*blur, xrgb, pitch, width, height);
    return true;
}

static void load_art(RRWidePresenter *presenter, const char *path)
{
    if (!path || !*path) return;
    if (!strcmp(presenter->loaded_path, path) || !strcmp(presenter->failed_path, path)) return;
    free_art(presenter);
    SDL_Surface *surface = rr_sdl3_load_art_png(path);
    SDL_Texture *texture = surface ? SDL_CreateTextureFromSurface(presenter->renderer, surface) : NULL;
    if (!texture) {
        fprintf(stderr, "rr95: menu art %s could not be loaded: %s\n", path, SDL_GetError());
        snprintf(presenter->failed_path, sizeof presenter->failed_path, "%s", path);
        if (surface) SDL_DestroySurface(surface);
        return;
    }
    presenter->art_width = (uint32_t)surface->w;
    presenter->art_height = (uint32_t)surface->h;
    SDL_Surface *xrgb = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_XRGB8888);
    presenter->art_blur_ready = xrgb && build_blur(&presenter->art_blur, xrgb->pixels, (uint32_t)xrgb->pitch / 4,
                                                   (uint32_t)xrgb->w, (uint32_t)xrgb->h);
    if (xrgb) SDL_DestroySurface(xrgb);
    SDL_DestroySurface(surface);
    SDL_SetTextureScaleMode(texture, presenter->smooth);
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
    presenter->art = texture;
    snprintf(presenter->loaded_path, sizeof presenter->loaded_path, "%s", path);
    presenter->art_signature = 14695981039346656037ull;
    for (const unsigned char *p = (const unsigned char *)path; *p; ++p)
        presenter->art_signature = (presenter->art_signature ^ *p) * 1099511628211ull;
    fprintf(stderr, "rr95: menu art %s loaded, %ux%u\n", path, (unsigned)presenter->art_width,
            (unsigned)presenter->art_height);
}

static void load_frame(RRWidePresenter *presenter, const char *path)
{
    if (!strcmp(presenter->frame.loaded, path) || !strcmp(presenter->frame.failed, path)) return;
    free_frame(presenter);
    SDL_Surface *surface = rr_sdl3_load_art_png(path);
    SDL_Surface *xrgb = surface ? SDL_ConvertSurface(surface, SDL_PIXELFORMAT_XRGB8888) : NULL;
    bool found = xrgb && rr_wide_frame_window(xrgb->pixels, (uint32_t)xrgb->pitch / 4, (uint32_t)xrgb->w,
                                              (uint32_t)xrgb->h, &presenter->frame.window);
    SDL_Texture *texture = found ? SDL_CreateTextureFromSurface(presenter->renderer, surface) : NULL;
    if (texture) {
        presenter->frame.width = (uint32_t)xrgb->w;
        presenter->frame.height = (uint32_t)xrgb->h;
        presenter->frame.blur_ready = build_blur(&presenter->frame.blur, xrgb->pixels, (uint32_t)xrgb->pitch / 4,
                                                 (uint32_t)xrgb->w, (uint32_t)xrgb->h);
        SDL_SetTextureScaleMode(texture, presenter->smooth);
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
        presenter->frame.art = texture;
        snprintf(presenter->frame.loaded, sizeof presenter->frame.loaded, "%s", path);
        const RRLayoutRect *w = &presenter->frame.window;
        fprintf(stderr, "rr95: race frame %s loaded, %ux%u, window %dx%d at (%d,%d)\n", path,
                (unsigned)presenter->frame.width, (unsigned)presenter->frame.height, (int)w->width, (int)w->height,
                (int)w->x, (int)w->y);
    } else {
        fprintf(stderr, "rr95: race frame %s not used: %s\n", path,
                surface && !found ? "no dark window from 4:3 to 8:3 at its center" : SDL_GetError());
        snprintf(presenter->frame.failed, sizeof presenter->frame.failed, "%s", path);
    }
    if (xrgb) SDL_DestroySurface(xrgb);
    if (surface) SDL_DestroySurface(surface);
}

static void load_native(RRWidePresenter *presenter, const RRSurfaceView *original)
{
    uint64_t generation = presenter->art_generation;
    if (!generation || generation == presenter->loaded_generation || generation == presenter->failed_generation ||
        !presenter->have_views || original->width != MENU_WIDTH || original->height != MENU_HEIGHT ||
        (original->format != RR_PIXEL_RGB565 && original->format != RR_PIXEL_RGB555))
        return;
    free_art(presenter);
    uint32_t *pixels = malloc((size_t)MENU_WIDTH * MENU_HEIGHT * 4);
    SDL_Texture *texture = pixels ? SDL_CreateTexture(presenter->renderer, SDL_PIXELFORMAT_XRGB8888,
                                                      SDL_TEXTUREACCESS_STATIC, MENU_WIDTH, MENU_HEIGHT) : NULL;
    uint32_t largest = 0, replaced = 0;
    if (texture) {
        memcpy(pixels, presenter->art_pixels, (size_t)MENU_WIDTH * MENU_HEIGHT * 4);
        replaced = rr_full_color_reconcile(pixels, MENU_WIDTH, MENU_HEIGHT, original->format, original->pixels,
                                           original->pitch, RR_PICTURE_TOLERANCE, &largest);
    }
    if (!texture || !SDL_UpdateTexture(texture, NULL, pixels, MENU_WIDTH * 4)) {
        fprintf(stderr, "rr95: full-color picture could not be shown: %s\n", SDL_GetError());
        if (texture) SDL_DestroyTexture(texture);
        free(pixels);
        presenter->failed_generation = generation;
        return;
    }
    free(pixels);
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
    presenter->art = texture;
    presenter->art_width = MENU_WIDTH;
    presenter->art_height = MENU_HEIGHT;
    presenter->art_native = true;
    presenter->loaded_generation = generation;
    presenter->art_signature = generation * 0x9e3779b97f4a7c15ull;
    fprintf(stderr, "rr95: full-color picture shown, %u of %u pixels kept from the 16-bit picture, "
            "largest difference elsewhere %u\n", (unsigned)replaced, (unsigned)(MENU_WIDTH * MENU_HEIGHT),
            (unsigned)largest);
}

static void set_hud(RRWidePresenter *presenter, WideHud *hud, const RRPresentation *presentation,
                    const RRHudLayer *layer)
{
    hud->shown = false;
    if (!presentation || presentation->menu || !layer->pixels || !layer->width || !layer->height ||
        layer->width > 4096 || layer->height > 4096)
        return;
    if (!hud->texture || hud->width != layer->width || hud->height != layer->height) {
        if (hud->texture) SDL_DestroyTexture(hud->texture);
        hud->texture = SDL_CreateTexture(presenter->renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                         (int)layer->width, (int)layer->height);
        hud->width = hud->texture ? layer->width : 0;
        hud->height = hud->texture ? layer->height : 0;
        hud->valid = false;
        if (!hud->texture) return;
        SDL_SetTextureScaleMode(hud->texture, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(hud->texture, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
    }
    if (!hud->valid || hud->generation != layer->generation) {
        const RRRect *dirty = &layer->dirty;
        const uint32_t *pixels = layer->pixels;
        SDL_Rect rect, *area = NULL;
        if (hud->valid && hud->generation + 1 == layer->generation && dirty->width && dirty->width <= hud->width &&
            dirty->height && dirty->height <= hud->height && (uint32_t)dirty->x <= hud->width - dirty->width &&
            (uint32_t)dirty->y <= hud->height - dirty->height) {
            rect = (SDL_Rect){dirty->x, dirty->y, (int)dirty->width, (int)dirty->height};
            area = &rect;
            pixels += (size_t)dirty->y * hud->width + dirty->x;
        }
        hud->valid = SDL_UpdateTexture(hud->texture, area, pixels, (int)hud->width * 4);
        if (hud->valid) hud->generation = layer->generation;
    }
    hud->x = layer->x;
    hud->y = layer->y;
    hud->shown = hud->valid;
}

void rr_wide_presenter_set(RRWidePresenter *presenter, const RRPresentation *presentation,
                           const RRSurfaceView *original, const RRSurfaceView *dimmed)
{
    if (!presenter) return;
    presenter->widescreen = presentation && presentation->widescreen;
    presenter->menu = presentation && presentation->menu;
    presenter->menu_centered = presentation && presentation->menu_centered;
    snprintf(presenter->art_path, sizeof presenter->art_path, "%s",
             presentation && presentation->art_path ? presentation->art_path : "");
    presenter->art_pixels = presentation && !*presenter->art_path ? presentation->art_pixels : NULL;
    presenter->art_generation = presenter->art_pixels ? presentation->art_generation : 0;
    presenter->have_views = original && dimmed && original->pixels && dimmed->pixels;
    presenter->backdrop = presentation ? presentation->art_backdrop : NULL;
    presenter->owners = presentation ? presentation->menu_owners : NULL;
    presenter->regions = presentation ? presentation->menu_regions : NULL;
    presenter->region_count = presentation && presentation->menu_region_count <= RR_MENU_REGION_LIMIT ?
                              presentation->menu_region_count : 0;
    presenter->menu_width = presentation ? presentation->menu_width : 0;
    presenter->base_dimmed = presentation && presentation->menu_base_dimmed;
    presenter->race_sky_set = presentation && !presentation->menu && presentation->race_sky;
    presenter->smooth_race = presentation && !presentation->menu && presentation->smooth;
    if (presenter->race_sky_set) presenter->race_sky = *presentation->race_sky;
    presenter->frame.set = presentation && !presentation->menu && presentation->frame_path &&
                           *presentation->frame_path && presentation->frame_view.width &&
                           presentation->frame_view.height;
    if (presenter->frame.set) {
        snprintf(presenter->frame.path, sizeof presenter->frame.path, "%s", presentation->frame_path);
        presenter->frame.view = presentation->frame_view;
        load_frame(presenter, presenter->frame.path);
    }
    if (presenter->have_views) {
        presenter->original = *original;
        presenter->dimmed = *dimmed;
    }
    if (presenter->menu && *presenter->art_path) load_art(presenter, presenter->art_path);
    else if (presenter->menu && presenter->art_pixels) load_native(presenter, &presenter->original);
    RRHudLayer top = {0};
    if (presentation)
        top = (RRHudLayer){presentation->hud_pixels, presentation->hud_width, presentation->hud_height,
                           presentation->hud_x, presentation->hud_y, presentation->hud_generation,
                           presentation->hud_dirty};
    set_hud(presenter, &presenter->hud, presentation, &top);
    set_hud(presenter, &presenter->under_hud, presentation, presentation ? &presentation->under_hud : &top);
    presenter->text_shown = false;
    presenter->text_native = presentation && presentation->text_native;
    if (!presentation || !presentation->text_pixels || !presentation->text_width ||
        !presentation->text_height)
        return;
    if (!presenter->text || presenter->text_width != presentation->text_width ||
        presenter->text_height != presentation->text_height) {
        if (presenter->text) SDL_DestroyTexture(presenter->text);
        presenter->text = SDL_CreateTexture(presenter->renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                            (int)presentation->text_width, (int)presentation->text_height);
        presenter->text_width = presenter->text ? presentation->text_width : 0;
        presenter->text_height = presenter->text ? presentation->text_height : 0;
        presenter->text_generation = presentation->text_generation - 1;
        if (!presenter->text) return;
        SDL_SetTextureScaleMode(presenter->text, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(presenter->text, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
    }
    if (presenter->text_generation != presentation->text_generation &&
        SDL_UpdateTexture(presenter->text, NULL, presentation->text_pixels, (int)presentation->text_width * 4))
        presenter->text_generation = presentation->text_generation;
    presenter->text_shown = presenter->text_generation == presentation->text_generation;
}

bool rr_wide_presenter_active(const RRWidePresenter *presenter)
{
    return presenter && (presenter->widescreen || presenter->text_shown || presenter->hud.shown ||
                         presenter->under_hud.shown ||
                         presenter->race_sky_set || presenter->smooth_race || presenter->frame.set ||
                         (presenter->menu && (*presenter->art_path || presenter->art_pixels)));
}

void rr_wide_presenter_prepare(RRWidePresenter *presenter, const RRSurfaceView *frame, uint32_t *frame_xrgb,
                               uint32_t mode_width, uint32_t mode_height)
{
    if (!presenter) return;
    presenter->race_sky_composed = false;
    if (!presenter->race_sky_set) return;
    if (!presenter->sky) presenter->sky = rr_sky_layer_create(presenter->renderer);
    presenter->race_sky_composed = rr_sky_layer_compose(presenter->sky, &presenter->race_sky, frame, frame_xrgb,
                                                        mode_width, mode_height);
}

static bool art_ready(const RRWidePresenter *presenter, uint32_t mode_width, uint32_t mode_height)
{
    bool loaded = *presenter->art_path ?
                  !presenter->art_native && !strcmp(presenter->art_path, presenter->loaded_path) :
                  presenter->art_native && presenter->art_pixels &&
                  presenter->art_generation == presenter->loaded_generation;
    return presenter->menu && presenter->art && loaded && presenter->have_views && mode_width == MENU_WIDTH &&
           mode_height == MENU_HEIGHT;
}

static void layout(const RRWidePresenter *presenter, uint32_t output_width, uint32_t output_height,
                   uint32_t mode_width, uint32_t mode_height, bool integer_scaling, bool use_art,
                   RRLayoutRect *rect, RRLayoutRect *art_rect)
{
    if (use_art && presenter->art_native) use_art = false;
    if (presenter->menu && mode_width == MENU_WIDTH && mode_height == MENU_HEIGHT) {
        rr_wide_menu_layout(output_width, output_height, integer_scaling, use_art ? presenter->art_width : 0,
                            use_art ? presenter->art_height : 0, rect, art_rect);
        if (use_art && (!presenter->widescreen || presenter->menu_centered)) {
            rect->x = ((int32_t)output_width - rect->width) / 2;
        } else if (use_art && presenter->widescreen && presenter->owners &&
                   (uint64_t)output_width * MENU_HEIGHT > (uint64_t)rect->height * MENU_WIDTH) {
            *rect = rr_wide_menu_canvas(output_width, *rect);
        }
    } else {
        *rect = rr_wide_fit(output_width, output_height, mode_width, mode_height, integer_scaling);
        *art_rect = *rect;
    }
}

bool rr_wide_presenter_rect(RRWidePresenter *presenter, uint32_t mode_width, uint32_t mode_height,
                            bool integer_scaling, RRRect *out)
{
    int output_width = 0, output_height = 0;
    if (!presenter || !SDL_GetRenderOutputSize(presenter->renderer, &output_width, &output_height)) return false;
    RRLayoutRect rect, art_rect;
    layout(presenter, (uint32_t)output_width, (uint32_t)output_height, mode_width, mode_height, integer_scaling,
           art_ready(presenter, mode_width, mode_height), &rect, &art_rect);
    *out = (RRRect){rect.x, rect.y, (uint32_t)(rect.width > 0 ? rect.width : 0),
                    (uint32_t)(rect.height > 0 ? rect.height : 0)};
    return true;
}

static bool draw_fill(RRWidePresenter *presenter, const RRSideBlur *blur, const RRLayoutRect *rect,
                      int output_width, int output_height)
{
    if (!blur || !blur->width || output_width <= 0 || output_height <= 0) return false;
    uint32_t divisor = presenter->smooth == SDL_SCALEMODE_LINEAR ?
                       rr_side_blur_fill_divisor((uint32_t)output_width, (uint32_t)output_height) : 1;
    uint32_t width = ((uint32_t)output_width + divisor - 1) / divisor;
    uint32_t height = ((uint32_t)output_height + divisor - 1) / divisor;
    if (!presenter->fill || presenter->fill_width != width || presenter->fill_height != height) {
        if (presenter->fill) SDL_DestroyTexture(presenter->fill);
        free(presenter->fill_pixels);
        presenter->fill_pixels = calloc((size_t)width * height, 4);
        presenter->fill = SDL_CreateTexture(presenter->renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                            (int)width, (int)height);
        presenter->fill_width = presenter->fill && presenter->fill_pixels ? width : 0;
        presenter->fill_height = presenter->fill && presenter->fill_pixels ? height : 0;
        presenter->fill_key = 0;
        if (!presenter->fill_width) return false;
        SDL_SetTextureScaleMode(presenter->fill, presenter->smooth);
        SDL_SetTextureBlendMode(presenter->fill, SDL_BLENDMODE_NONE);
    }
    float sx = (float)width / (float)output_width, sy = (float)height / (float)output_height;
    RRSideBlurRect picture = {(float)rect->x * sx, (float)rect->y * sy, (float)rect->width * sx,
                              (float)rect->height * sy};
    uint64_t key = blur->signature;
    const int32_t parts[] = {rect->x, rect->y, rect->width, rect->height, output_width, output_height};
    for (unsigned i = 0; i < sizeof parts / sizeof *parts; ++i) key = (key ^ (uint32_t)parts[i]) * 1099511628211ull;
    key = (key ^ (uint64_t)(uintptr_t)blur) * 1099511628211ull;
    if (key != presenter->fill_key) {
        rr_side_blur_render(blur, presenter->fill_pixels, width, height, picture);
        if (!SDL_UpdateTexture(presenter->fill, NULL, presenter->fill_pixels, (int)width * 4)) return false;
        presenter->fill_key = key;
    }
    SDL_FRect dst = {0, 0, (float)output_width, (float)output_height};
    return SDL_RenderTexture(presenter->renderer, presenter->fill, NULL, &dst);
}

void rr_wide_presenter_video(RRWidePresenter *presenter, const uint32_t *xrgb, uint32_t width, uint32_t height)
{
    if (!presenter) return;
    presenter->video_blur_ready = xrgb && build_blur(&presenter->video_blur, xrgb, width, width, height);
}

bool rr_wide_presenter_video_fill(RRWidePresenter *presenter, const RRRect *video, int output_width, int output_height)
{
    if (!presenter || !presenter->widescreen || !presenter->video_blur_ready || !video) return false;
    RRLayoutRect rect = {video->x, video->y, (int32_t)video->width, (int32_t)video->height};
    if (rr_wide_covers(&rect, (uint32_t)output_width, (uint32_t)output_height)) return false;
    return draw_fill(presenter, presenter->video_blur, &rect, output_width, output_height);
}

static bool same_shape(const RRSurfaceView *a, const RRSurfaceView *b)
{
    return a->width == b->width && a->height == b->height && a->format == b->format;
}

static uint32_t pixel16(const RRSurfaceView *view, uint32_t x, uint32_t y)
{
    const uint8_t *p = view->pixels + (size_t)y * (size_t)view->pitch + (size_t)x * 2;
    return (uint32_t)p[0] | (uint32_t)p[1] << 8;
}

static uint8_t majority(const uint8_t *classes, uint32_t x0, uint32_t y0, uint32_t size)
{
    uint32_t art = 0, dim = 0;
    for (uint32_t y = y0; y < y0 + size && y < MENU_HEIGHT; ++y) {
        for (uint32_t x = x0; x < x0 + size && x < MENU_WIDTH; ++x) {
            uint8_t c = classes[y * MENU_WIDTH + x];
            if (c == CLASS_ART) ++art;
            else if (c == CLASS_DIM) ++dim;
        }
    }
    if (!art && !dim) return CLASS_UNKNOWN;
    return dim > art ? CLASS_DIM : CLASS_ART;
}

static bool build_layer(RRWidePresenter *presenter, const RRSurfaceView *frame)
{
    const RRSurfaceView *original = &presenter->original, *dimmed = &presenter->dimmed;
    if (!presenter->have_views || frame->width != MENU_WIDTH || frame->height != MENU_HEIGHT ||
        (frame->format != RR_PIXEL_RGB565 && frame->format != RR_PIXEL_RGB555) ||
        !same_shape(frame, original) || !same_shape(frame, dimmed))
        return false;
    if (!presenter->layer) {
        SDL_Texture *layer = SDL_CreateTexture(presenter->renderer, SDL_PIXELFORMAT_ARGB8888,
                                               SDL_TEXTUREACCESS_STREAMING, MENU_WIDTH, MENU_HEIGHT);
        uint32_t *layer_pixels = malloc((size_t)MENU_WIDTH * MENU_HEIGHT * 4);
        uint8_t *classes = malloc((size_t)MENU_WIDTH * MENU_HEIGHT);
        if (!layer || !layer_pixels || !classes) {
            if (layer) SDL_DestroyTexture(layer);
            free(layer_pixels);
            free(classes);
            return false;
        }
        SDL_SetTextureScaleMode(layer, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(layer, SDL_BLENDMODE_BLEND);
        free(presenter->layer_pixels);
        free(presenter->classes);
        presenter->layer = layer;
        presenter->layer_pixels = layer_pixels;
        presenter->classes = classes;
    }
    uint8_t *classes = presenter->classes;
    uint32_t *pixels = presenter->layer_pixels;
    bool all_filled = presenter->backdrop != NULL;
    for (uint32_t y = 0; y < MENU_HEIGHT; ++y) {
        rr_convert_row_xrgb8888(frame->format, frame->pixels + (size_t)y * (size_t)frame->pitch, MENU_WIDTH,
                                NULL, pixels + (size_t)y * MENU_WIDTH);
        for (uint32_t x = 0; x < MENU_WIDTH; ++x) {
            uint32_t f = pixel16(frame, x, y), o = pixel16(original, x, y), d = pixel16(dimmed, x, y);
            uint8_t base = presenter->backdrop ? presenter->backdrop[y * MENU_WIDTH + x] : RR_MENU_BACKDROP_UNKNOWN;
            uint8_t c = CLASS_GAME;
            if (base != RR_MENU_BACKDROP_FILLED) {
                all_filled = false;
                if (f == o && f == d)
                    c = base == RR_MENU_BACKDROP_ORIGINAL ? CLASS_ART :
                        base == RR_MENU_BACKDROP_DIMMED ? CLASS_DIM : CLASS_UNKNOWN;
                else if (f == o) c = CLASS_ART;
                else if (f == d) c = CLASS_DIM;
            }
            classes[y * MENU_WIDTH + x] = c;
        }
    }
    /* A video clear is the whole frame, not a black mask with HQ art around its edges. */
    if (all_filled) return false;
    for (uint32_t by = 0; by < MENU_HEIGHT; by += 16) {
        for (uint32_t bx = 0; bx < MENU_WIDTH; bx += 16) {
            uint8_t near = majority(classes, bx, by, 16), wide = CLASS_UNKNOWN;
            if (near == CLASS_UNKNOWN) {
                wide = majority(classes, bx & ~63u, by & ~63u, 64);
                near = wide == CLASS_UNKNOWN ? CLASS_ART : wide;
            }
            for (uint32_t y = by; y < by + 16 && y < MENU_HEIGHT; ++y)
                for (uint32_t x = bx; x < bx + 16 && x < MENU_WIDTH; ++x)
                    if (classes[y * MENU_WIDTH + x] == CLASS_UNKNOWN) classes[y * MENU_WIDTH + x] = near | 4;
        }
    }
    uint64_t signature = 14695981039346656037ull;
    for (size_t i = 0; i < (size_t)MENU_WIDTH * MENU_HEIGHT; ++i) {
        uint8_t c = classes[i] & 3;
        pixels[i] = c == CLASS_ART ? 0 : c == CLASS_DIM ? LAYER_DIM : (pixels[i] | LAYER_OPAQUE);
        signature = (signature ^ pixels[i]) * 1099511628211ull;
    }
    presenter->layer_signature = signature;
    return SDL_UpdateTexture(presenter->layer, NULL, pixels, MENU_WIDTH * 4);
}

static bool build_menu_layer(RRWidePresenter *presenter, uint32_t width)
{
    if (width < MENU_WIDTH || width > 16384) return false;
    if (!presenter->menu_layer || !presenter->menu_pixels || presenter->menu_texture_width != width) {
        if (presenter->menu_layer) SDL_DestroyTexture(presenter->menu_layer);
        free(presenter->menu_pixels);
        presenter->menu_pixels = malloc((size_t)width * MENU_HEIGHT * 4);
        presenter->menu_layer = SDL_CreateTexture(presenter->renderer, SDL_PIXELFORMAT_ARGB8888,
                                                  SDL_TEXTUREACCESS_STREAMING, (int)width, MENU_HEIGHT);
        presenter->menu_texture_width = width;
        if (!presenter->menu_pixels || !presenter->menu_layer) return false;
        SDL_SetTextureScaleMode(presenter->menu_layer, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(presenter->menu_layer, SDL_BLENDMODE_BLEND);
    }
    /* Remove each owned panel from its old location before copying its exact coverage to the new
     * one. Unowned drawing stays at native scale; only panel coverage gains columns. */
    uint32_t base = presenter->base_dimmed ? LAYER_DIM : 0;
    for (uint32_t y = 0; y < MENU_HEIGHT; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            size_t dst = (size_t)y * width + x, src = (size_t)y * MENU_WIDTH + x;
            presenter->menu_pixels[dst] = x < MENU_WIDTH && !presenter->owners[src] ?
                                          presenter->layer_pixels[src] : base;
        }
    }
    for (uint32_t i = 0; presenter->regions && i < presenter->region_count; ++i) {
        const RRMenuRegion *region = &presenter->regions[i];
        RRRect dst = rr_wide_menu_region(region, width);
        if (!dst.width || !dst.height) continue;
        int left = dst.x < 0 ? 0 : dst.x, top = dst.y < 0 ? 0 : dst.y;
        int right = dst.x + (int)dst.width, bottom = dst.y + (int)dst.height;
        if (right > (int)width) right = (int)width;
        if (bottom > (int)MENU_HEIGHT) bottom = (int)MENU_HEIGHT;
        for (int y = top; y < bottom; ++y) {
            int sy = region->source.y + y - dst.y;
            if (sy < 0 || sy >= (int)MENU_HEIGHT) continue;
            for (int x = left; x < right; ++x) {
                int sx = region->source.x + (int)((int64_t)(x - dst.x) * region->source.width / dst.width);
                if (sx < 0 || sx >= (int)MENU_WIDTH) continue;
                size_t src = (size_t)sy * MENU_WIDTH + sx;
                if (presenter->owners[src] == i + 1)
                    presenter->menu_pixels[(size_t)y * width + x] = presenter->layer_pixels[src];
            }
        }
    }
    uint64_t signature = 14695981039346656037ull;
    for (size_t i = 0; i < (size_t)width * MENU_HEIGHT; ++i)
        signature = (signature ^ presenter->menu_pixels[i]) * 1099511628211ull;
    presenter->layer_signature = signature;
    return SDL_UpdateTexture(presenter->menu_layer, NULL, presenter->menu_pixels, (int)width * 4);
}

static SDL_FRect frect(const RRLayoutRect *rect)
{
    return (SDL_FRect){(float)rect->x, (float)rect->y, (float)rect->width, (float)rect->height};
}

static bool frame_view(const RRWidePresenter *presenter, const RRLayoutRect *rect, uint32_t mode_width,
                       uint32_t mode_height, RRLayoutRect *out)
{
    const RRRect *v = &presenter->frame.view;
    if (!presenter->frame.set || !presenter->frame.art || strcmp(presenter->frame.loaded, presenter->frame.path) ||
        !mode_width || !mode_height || v->x < 0 || v->y < 0 || (uint64_t)v->x + v->width > mode_width ||
        (uint64_t)v->y + v->height > mode_height || rect->width <= 0 || rect->height <= 0)
        return false;
    int64_t left = rect->x + (int64_t)v->x * rect->width / mode_width;
    int64_t top = rect->y + (int64_t)v->y * rect->height / mode_height;
    int64_t right = rect->x + ((int64_t)v->x + v->width) * rect->width / mode_width;
    int64_t bottom = rect->y + ((int64_t)v->y + v->height) * rect->height / mode_height;
    *out = (RRLayoutRect){(int32_t)left, (int32_t)top, (int32_t)(right - left), (int32_t)(bottom - top)};
    return out->width > 0 && out->height > 0;
}

/* The picture goes under the view and only the view is drawn: the game's own matte around it is
 * the part the picture replaces. */
static bool draw_frame(RRWidePresenter *presenter, SDL_Texture *frame_texture, const RRLayoutRect *view,
                       int output_width, int output_height)
{
    RRLayoutRect art = rr_wide_frame_place(view, presenter->frame.width, presenter->frame.height,
                                           &presenter->frame.window);
    if (!rr_wide_covers(&art, (uint32_t)output_width, (uint32_t)output_height) && presenter->frame.blur_ready)
        draw_fill(presenter, presenter->frame.blur, &art, output_width, output_height);
    const RRRect *v = &presenter->frame.view;
    SDL_FRect art_dst = frect(&art), view_dst = frect(view);
    SDL_FRect src = {(float)v->x, (float)v->y, (float)v->width, (float)v->height};
    return SDL_RenderTexture(presenter->renderer, presenter->frame.art, NULL, &art_dst) &&
           SDL_RenderTexture(presenter->renderer, frame_texture, &src, &view_dst);
}

static bool dim_menu_margins(RRWidePresenter *presenter, const RRLayoutRect *rect,
                             int output_width, int output_height)
{
    /* Results dim the entire backdrop, including the space outside the bounded UI canvas. */
    SDL_FRect margins[] = {
        {0, 0, (float)output_width, (float)rect->y},
        {0, (float)(rect->y + rect->height), (float)output_width,
         (float)(output_height - rect->y - rect->height)},
        {0, (float)rect->y, (float)rect->x, (float)rect->height},
        {(float)(rect->x + rect->width), (float)rect->y,
         (float)(output_width - rect->x - rect->width), (float)rect->height}
    };
    SDL_Renderer *renderer = presenter->renderer;
    SDL_BlendMode blend;
    if (!SDL_GetRenderDrawBlendMode(renderer, &blend)) return false;
    bool ok = SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND) &&
              SDL_SetRenderDrawColor(renderer, 0, 0, 0, 128);
    for (unsigned i = 0; ok && i < sizeof margins / sizeof *margins; ++i)
        if (margins[i].w > 0 && margins[i].h > 0) ok = SDL_RenderFillRect(renderer, &margins[i]);
    SDL_SetRenderDrawBlendMode(renderer, blend);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    return ok;
}

bool rr_wide_presenter_draw(RRWidePresenter *presenter, SDL_Texture *frame_texture, const RRSurfaceView *frame,
                            const uint32_t *frame_xrgb, uint32_t mode_width, uint32_t mode_height, bool integer_scaling,
                            SDL_Texture *overlay, const SDL_FRect *overlay_dst, bool overlay_menu)
{
    SDL_Renderer *renderer = presenter->renderer;
    int output_width = 0, output_height = 0;
    if (!SDL_SetRenderLogicalPresentation(renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED) ||
        !SDL_GetRenderOutputSize(renderer, &output_width, &output_height))
        return false;
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    if (!SDL_RenderClear(renderer)) return false;
    bool has_art = art_ready(presenter, mode_width, mode_height);
    bool use_art = has_art && build_layer(presenter, frame);
    RRLayoutRect rect, art_rect;
    layout(presenter, (uint32_t)output_width, (uint32_t)output_height, mode_width, mode_height, integer_scaling,
           use_art, &rect, &art_rect);
    SDL_FRect dst = frect(&rect);
    uint32_t ui_width = MENU_WIDTH;
    bool wide_ui = use_art && presenter->widescreen && !presenter->menu_centered &&
                   presenter->owners && presenter->menu_width > MENU_WIDTH;
    bool native = use_art && presenter->art_native;
    wide_ui = wide_ui && !native;
    SDL_Texture *menu_layer = presenter->layer;
    if (wide_ui) {
        ui_width = presenter->menu_width;
        if (!build_menu_layer(presenter, ui_width)) return false;
        menu_layer = presenter->menu_layer;
    }
    if (native) {
        if (presenter->widescreen && frame_xrgb &&
            !rr_wide_covers(&rect, (uint32_t)output_width, (uint32_t)output_height) &&
            build_blur(&presenter->frame_blur, frame_xrgb, mode_width, mode_width, mode_height))
            draw_fill(presenter, presenter->frame_blur, &rect, output_width, output_height);
        if (!SDL_RenderTexture(renderer, presenter->art, NULL, &dst) ||
            !SDL_RenderTexture(renderer, menu_layer, NULL, &dst))
            return false;
    } else if (use_art) {
        if (presenter->widescreen && !rr_wide_covers(&art_rect, (uint32_t)output_width, (uint32_t)output_height)) {
            if (presenter->art_blur_ready)
                draw_fill(presenter, presenter->art_blur, &art_rect, output_width, output_height);
        }
        SDL_FRect art_dst = frect(&art_rect);
        SDL_FRect art_src = {0, 0, (float)presenter->art_width, (float)presenter->art_height};
        /* Wide replacements remain usable in 4:3 without stretching or filling the side borders. */
        if (!presenter->widescreen && rr_wide_art_is_wide(presenter->art_width, presenter->art_height)) {
            art_src.w = art_src.h * MENU_WIDTH / MENU_HEIGHT;
            art_src.x = ((float)presenter->art_width - art_src.w) / 2;
            art_dst = dst;
        }
        if (!SDL_RenderTexture(renderer, presenter->art, &art_src, &art_dst) ||
            (wide_ui && presenter->base_dimmed &&
             !dim_menu_margins(presenter, &rect, output_width, output_height)) ||
            !SDL_RenderTexture(renderer, menu_layer, NULL, &dst))
            return false;
    } else {
        if (presenter->widescreen && presenter->menu && frame_xrgb &&
            !rr_wide_covers(&rect, (uint32_t)output_width, (uint32_t)output_height) &&
            build_blur(&presenter->frame_blur, frame_xrgb, mode_width, mode_width, mode_height))
            draw_fill(presenter, presenter->frame_blur, &rect, output_width, output_height);
        bool blended = presenter->smooth_race && presenter->smooth == SDL_SCALEMODE_LINEAR;
        if (presenter->smooth_race && !blended && !presenter->smooth_warned) {
            fprintf(stderr, "rr95: race picture: smooth needs a GPU renderer, so SDL's software renderer keeps it crisp\n");
            presenter->smooth_warned = true;
        }
        RRLayoutRect view = {0, 0, 0, 0};
        presenter->frame.shown = frame_view(presenter, &rect, mode_width, mode_height, &view);
        if (!SDL_SetTextureScaleMode(frame_texture, blended ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST) ||
            (presenter->frame.shown ? !draw_frame(presenter, frame_texture, &view, output_width, output_height) :
                                      !SDL_RenderTexture(renderer, frame_texture, NULL, &dst)))
            return false;
        presenter->race_blended = blended;
        SDL_Rect clip = {view.x, view.y, view.width, view.height};
        if (presenter->frame.shown && !SDL_SetRenderClipRect(renderer, &clip)) return false;
        presenter->race_sky_shown = presenter->race_sky_composed ||
                                    (presenter->race_sky_set && presenter->sky &&
                                     rr_sky_layer_draw(presenter->sky, &presenter->race_sky, frame, frame_xrgb,
                                                       mode_width, mode_height, &dst, blended));
        if (presenter->frame.shown && !SDL_SetRenderClipRect(renderer, NULL)) return false;
    }
    bool text_fits = presenter->text_native ?
                     presenter->text_width == (presenter->menu ? ui_width : mode_width) &&
                     presenter->text_height == (presenter->menu ? MENU_HEIGHT : mode_height) :
                     presenter->text_width == (uint32_t)rect.width && presenter->text_height == (uint32_t)rect.height;
    if (presenter->text_shown && presenter->text && text_fits &&
        !SDL_RenderTexture(renderer, presenter->text, NULL, &dst)) return false;
    const WideHud *huds[] = {&presenter->under_hud, &presenter->hud};
    for (int i = 0; i < 2 && !presenter->menu; ++i) {
        const WideHud *h = huds[i];
        if (!h->shown || !h->texture) continue;
        SDL_FRect at = {(float)(rect.x + h->x), (float)(rect.y + h->y), (float)h->width, (float)h->height};
        if (!SDL_RenderTexture(renderer, h->texture, NULL, &at)) return false;
    }
    if (overlay && overlay_dst && rect.width && rect.height) {
        RRLayoutRect anchor = rect;
        if (overlay_menu) {
            RRLayoutRect unused;
            bool sized = has_art && !presenter->art_native;
            rr_wide_menu_layout((uint32_t)output_width, (uint32_t)output_height, integer_scaling,
                                sized ? presenter->art_width : 0, sized ? presenter->art_height : 0,
                                &anchor, &unused);
            anchor.x = (output_width - anchor.width) / 2;
        }
        float sx = (float)anchor.width / (float)mode_width, sy = (float)anchor.height / (float)mode_height;
        SDL_FRect video = {(float)anchor.x + overlay_dst->x * sx, (float)anchor.y + overlay_dst->y * sy,
                           overlay_dst->w * sx, overlay_dst->h * sy};
        SDL_ScaleMode filter;
        /* SDL's software linear scaler reads past the source at odd output widths. */
        if (rr_sdl3_software_renderer(renderer) && SDL_GetTextureScaleMode(overlay, &filter) &&
            filter == SDL_SCALEMODE_LINEAR && video.w > 1 && ((int)video.w & 1)) {
            float width = (float)((int)video.w - 1);
            video.x += (video.w - width) / 2;
            video.w = width;
        }
        if (!SDL_RenderTexture(renderer, overlay, NULL, &video)) return false;
    }
    presenter->logical_rect = rect;
    presenter->logical_width = wide_ui ? ui_width : mode_width;
    presenter->logical_height = mode_height;
    presenter->hit_width = wide_ui ? ui_width : 0;
    presenter->hit_count = wide_ui && presenter->regions ? presenter->region_count : 0;
    if (presenter->hit_count)
        memcpy(presenter->hit_regions, presenter->regions, presenter->hit_count * sizeof *presenter->regions);
    presenter->drawn = true;
    presenter->art_shown = use_art;
    if (use_art) presenter->race_blended = false;
    presenter->have_views = false;
    presenter->race_sky_set = presenter->race_sky_composed = false;
    if (use_art) presenter->frame.shown = false;
    presenter->frame.set = false;
    return true;
}

static bool window_to_canvas(RRWidePresenter *presenter, float x, float y, float *logical_x, float *logical_y)
{
    if (!presenter || !presenter->drawn) return false;
    float px = x, py = y;
    if (!SDL_SetRenderLogicalPresentation(presenter->renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED) ||
        !SDL_RenderCoordinatesFromWindow(presenter->renderer, x, y, &px, &py))
        return false;
    rr_wide_to_logical(&presenter->logical_rect, presenter->logical_width, presenter->logical_height, px, py,
                       logical_x, logical_y);
    return true;
}

bool rr_wide_presenter_to_logical(RRWidePresenter *presenter, float x, float y, float *logical_x, float *logical_y)
{
    if (!window_to_canvas(presenter, x, y, logical_x, logical_y)) return false;
    rr_wide_menu_inverse(presenter->hit_regions, presenter->hit_count, presenter->hit_width,
                         *logical_x, *logical_y, logical_x, logical_y);
    return true;
}

bool rr_wide_presenter_to_control(RRWidePresenter *presenter, const RRRect *control, float x, float y,
                                  float *logical_x, float *logical_y)
{
    if (!control || !window_to_canvas(presenter, x, y, logical_x, logical_y)) return false;
    if (!presenter->hit_count) return true;
    for (uint32_t i = presenter->hit_count; i > 0; --i) {
        const RRMenuRegion *region = &presenter->hit_regions[i - 1];
        const RRRect *source = &region->source;
        if (region->hit_test && source->x == control->x && source->y == control->y &&
            source->width == control->width && source->height == control->height) {
            RRRect dst = rr_wide_menu_region(region, presenter->hit_width);
            if (!dst.width) return false;
            *logical_x = source->x + (*logical_x - dst.x) * source->width / dst.width;
            return true;
        }
    }
    return false;
}

uint64_t rr_wide_presenter_signature(const RRWidePresenter *presenter)
{
    if (!presenter || !presenter->drawn) return 0;
    const RRLayoutRect *r = &presenter->logical_rect;
    return ((uint64_t)(uint32_t)r->x << 48) ^ ((uint64_t)(uint32_t)r->y << 32) ^ ((uint64_t)(uint32_t)r->width << 16) ^
           (uint64_t)(uint32_t)r->height ^ ((uint64_t)presenter->art_shown << 63) ^
           (presenter->art_shown ? presenter->layer_signature ^ presenter->art_signature : 0) ^
           (presenter->text_shown ? presenter->text_generation * 0x9e3779b97f4a7c15ull ^
                                   (uint64_t)presenter->text_native << 62 : 0) ^
           (presenter->race_sky_shown ? rr_sky_layer_signature(&presenter->race_sky) : 0) ^
           (presenter->hud.shown ? (presenter->hud.generation + 1) * 0xc2b2ae3d27d4eb4full : 0) ^
           (presenter->under_hud.shown ? (presenter->under_hud.generation + 1) * 0x165667b19e3779f9ull ^
                                         ((uint64_t)(uint32_t)presenter->under_hud.x << 20) ^
                                         (uint64_t)(uint32_t)presenter->under_hud.y : 0) ^
           ((uint64_t)presenter->race_blended << 61) ^ ((uint64_t)presenter->frame.shown << 60);
}
