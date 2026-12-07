#include "art_png_sdl3.h"
#include "../../renderer/detail_art.h"

#include <string.h>

static struct {
    char path[1024];
    SDL_Time modified;
    Sint64 size;
    SDL_Surface *surface;
} base_cache;

static SDL_Surface *to_rgba(SDL_Surface *loaded)
{
    SDL_Surface *rgba = loaded ? SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_ABGR8888) : NULL;
    if (loaded) SDL_DestroySurface(loaded);
    return rgba;
}

static SDL_Surface *load_base(const char *path)
{
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(path, &info)) return NULL;
    if (!base_cache.surface || strcmp(base_cache.path, path) || base_cache.modified != info.modify_time ||
        base_cache.size != (Sint64)info.size) {
        SDL_DestroySurface(base_cache.surface);
        base_cache.surface = to_rgba(SDL_LoadPNG(path));
        SDL_strlcpy(base_cache.path, path, sizeof base_cache.path);
        base_cache.modified = info.modify_time;
        base_cache.size = (Sint64)info.size;
    }
    return base_cache.surface ? SDL_DuplicateSurface(base_cache.surface) : NULL;
}

static SDL_Surface *canvas_with_left(SDL_Surface *left, Uint32 width)
{
    SDL_Surface *canvas = SDL_CreateSurface((int)width, left->h, SDL_PIXELFORMAT_ABGR8888);
    if (!canvas) return NULL;
    SDL_FillSurfaceRect(canvas, NULL, SDL_MapSurfaceRGBA(canvas, 0, 0, 0, 255));
    for (int row = 0; row < left->h; ++row)
        memcpy((Uint8 *)canvas->pixels + (size_t)row * canvas->pitch,
               (const Uint8 *)left->pixels + (size_t)row * left->pitch, (size_t)left->w * 4);
    return canvas;
}

SDL_Surface *rr_sdl3_load_art_png(const char *path)
{
    SDL_Surface *art = path ? SDL_LoadPNG(path) : NULL;
    if (!art || (!rr_detail_art_is_detail((Uint32)art->w, (Uint32)art->h) && !rr_detail_art_has_region(path)))
        return art;
    if (rr_detail_art_is_postcard_left(path)) {
        Uint32 width;
        if (!rr_detail_art_left_canvas(path, (Uint32)art->w, (Uint32)art->h, &width)) {
            SDL_SetError("missing matching postcard right section: %s", path);
            SDL_DestroySurface(art);
            return NULL;
        }
        SDL_Surface *left = to_rgba(art);
        SDL_Surface *canvas = left ? canvas_with_left(left, width) : NULL;
        SDL_DestroySurface(left);
        return canvas;
    }
    char base_path[1024];
    if (!rr_detail_art_base(path, base_path, sizeof base_path)) {
        if (!rr_detail_art_is_postcard(path) && !rr_detail_art_has_region(path)) return art;
        SDL_SetError("missing %s: %s", rr_detail_art_is_postcard(path) ? "postcard left section" : "Street region base", path);
        SDL_DestroySurface(art);
        return NULL;
    }
    SDL_Surface *detail = to_rgba(art);
    SDL_Surface *base = detail ? load_base(base_path) : NULL;
    Uint32 x = 0, y = 0, width = 0, height = 0;
    if (!base || !rr_detail_art_canvas(path, (Uint32)base->w, (Uint32)base->h, (Uint32)detail->w,
                                       (Uint32)detail->h, &width, &height) ||
        !rr_detail_art_place(path, (Uint32)base->w, (Uint32)base->h, (Uint32)detail->w, (Uint32)detail->h, &x, &y)) {
        if (base) SDL_SetError("detail %dx%d, base %dx%d: %s", detail->w, detail->h, base->w, base->h, path);
        SDL_DestroySurface(base);
        SDL_DestroySurface(detail);
        return NULL;
    }
    bool joined = width != (Uint32)base->w;
    if (joined) {
        SDL_Surface *canvas = canvas_with_left(base, width);
        SDL_DestroySurface(base);
        base = canvas;
    }
    if (base) for (int row = 0; row < detail->h; ++row) {
        Uint8 *dst = (Uint8 *)base->pixels + (size_t)base->pitch * (y + (size_t)row) + (size_t)x * 4;
        const Uint8 *src = (const Uint8 *)detail->pixels + (size_t)detail->pitch * (size_t)row;
        if (joined) memcpy(dst, src, (size_t)detail->w * 4);
        else rr_detail_art_compose(dst, src, (size_t)detail->w);
    }
    SDL_DestroySurface(detail);
    return base;
}
