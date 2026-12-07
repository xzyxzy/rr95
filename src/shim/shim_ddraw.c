#include "shim.h"
#include "../renderer/twin.h"
#include "../features/vsync.h"

#include <ddraw.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_CHAIN = 4, VIDEO_MEMORY_BYTES = 16 * 1024 * 1024 };

typedef struct ShimPalette {
    IDirectDrawPalette iface;
    LONG references;
    RRPalette *palette;
    PALETTEENTRY entries[256];
} ShimPalette;

typedef struct ShimSurface {
    IDirectDrawSurface iface;
    LONG references;
    RRSurface *surface;
    RRPixelFormat format;
    DWORD width, height;
    DWORD caps;
    bool primary;
    struct ShimSurface *front;
    struct ShimSurface *chain[MAX_CHAIN];
    int chain_count;
    ShimPalette *palette;
    DDCOLORKEY source_key;
    bool has_source_key;
    bool locked, lock_read_only;
    HDC dc;
    HBITMAP dib;
    HGDIOBJ dib_previous;
    void *dib_bits;
    uint32_t *twin;
    int32_t twin_pitch;
    bool twin_sided;
} ShimSurface;

typedef struct ShimDirectDraw {
    IDirectDraw iface;
    LONG references;
    HWND cooperative_window;
    DWORD cooperative_flags;
    RRRenderMode mode;
    bool mode_set;
} ShimDirectDraw;

static ShimSurface *g_primary;
static volatile LONG g_display_dirty;
static CRITICAL_SECTION display_lock;
static bool display_lock_ready;
static IDirectDrawSurfaceVtbl surface_vtbl;
static IDirectDrawPaletteVtbl palette_vtbl;
static IDirectDrawVtbl ddraw_vtbl;

typedef struct ShimTwin {
    uint8_t reference[1024];
    bool has_reference;
    uint32_t lut[256];
    RRTwinTone tone;
    bool tone_valid, tone_dirty, fallback_logged;
    int mismatches_logged;
    ShimTwinStats stats, race;
    uint64_t race_frames, race_start_ms, race_cpu_start;
} ShimTwin;

static ShimTwin g_twin;

static RRStatus twin_present(void);

static uint64_t process_cpu_100ns(void)
{
    FILETIME created, exited, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) return 0;
    return ((uint64_t)kernel.dwHighDateTime << 32 | kernel.dwLowDateTime) +
           ((uint64_t)user.dwHighDateTime << 32 | user.dwLowDateTime);
}

void shim_mark_display_dirty(void)
{
    InterlockedExchange(&g_display_dirty, 1);
}

static void report_failure(const char *method, RRStatus status)
{
    const char *error = g_shim.renderer ? g_shim.renderer_api->last_error(g_shim.renderer) : "no renderer";
    shim_log("%s failed through the renderer contract (status %d): %s", method, (int)status, error);
}

static HRESULT status_to_hresult(RRStatus status)
{
    switch (status) {
    case RR_OK: return DD_OK;
    case RR_ERROR_ARGUMENT: return DDERR_INVALIDPARAMS;
    case RR_ERROR_MEMORY: return DDERR_OUTOFMEMORY;
    case RR_ERROR_STATE: return DDERR_SURFACEBUSY;
    case RR_ERROR_UNSUPPORTED: return DDERR_UNSUPPORTED;
    default: return DDERR_GENERIC;
    }
}

static void describe_format(RRPixelFormat format, DDPIXELFORMAT *out)
{
    RRPixelFormatInfo info;
    memset(out, 0, sizeof *out);
    out->dwSize = sizeof *out;
    out->dwFlags = DDPF_RGB;
    g_shim.renderer_api->format_info(g_shim.renderer, format, &info);
    if (format == RR_PIXEL_INDEX8) {
        out->dwFlags |= DDPF_PALETTEINDEXED8;
    }
    out->dwRGBBitCount = info.bits_per_pixel;
    out->dwRBitMask = info.red_mask;
    out->dwGBitMask = info.green_mask;
    out->dwBBitMask = info.blue_mask;
    out->dwRGBAlphaBitMask = info.alpha_mask;
}

static bool format_from_pixel_format(const DDPIXELFORMAT *format, RRPixelFormat *out)
{
    if (format->dwFlags & DDPF_PALETTEINDEXED8) {
        *out = RR_PIXEL_INDEX8;
        return true;
    }
    if ((format->dwFlags & DDPF_RGB) && format->dwRGBBitCount == 16) {
        if (format->dwRBitMask == 0xf800 && format->dwGBitMask == 0x07e0 && format->dwBBitMask == 0x1f) {
            *out = RR_PIXEL_RGB565;
            return true;
        }
        if (format->dwRBitMask == 0x7c00 && format->dwGBitMask == 0x03e0 && format->dwBBitMask == 0x1f) {
            *out = RR_PIXEL_RGB555;
            return true;
        }
    }
    if ((format->dwFlags & DDPF_RGB) && format->dwRGBBitCount == 8) {
        *out = RR_PIXEL_INDEX8;
        return true;
    }
    return false;
}

static bool is_display(const ShimSurface *surface)
{
    return g_primary && surface == g_primary;
}

void shim_present_if_dirty(void)
{
    if (!g_display_dirty || !g_primary || !g_shim.renderer || g_primary->locked || g_primary->dc ||
        !display_lock_ready) {
        return;
    }
    EnterCriticalSection(&display_lock);
    InterlockedExchange(&g_display_dirty, 0);
    if (g_shim.present_hook) g_shim.present_hook();
    RRStatus status = twin_present();
    LeaveCriticalSection(&display_lock);
    if (status != RR_OK) {
        static int reported;
        if (reported++ < 5) {
            report_failure("present", status);
        }
    }
}

static HRESULT WINAPI unknown_query(void *self, REFIID iid, void **out)
{
    (void)self; (void)iid;
    if (out) *out = NULL;
    shim_not_implemented("DirectDraw QueryInterface", "interfaces beyond the original IDirectDraw set");
    return E_NOINTERFACE;
}

static ULONG WINAPI palette_add_ref(IDirectDrawPalette *self)
{
    return (ULONG)InterlockedIncrement(&((ShimPalette *)self)->references);
}

static ULONG WINAPI palette_release(IDirectDrawPalette *self)
{
    ShimPalette *palette = (ShimPalette *)self;
    LONG count = InterlockedDecrement(&palette->references);
    if (!count) {
        if (g_shim.renderer && palette->palette) {
            g_shim.renderer_api->palette_destroy(palette->palette);
        }
        free(palette);
    }
    return (ULONG)count;
}

static HRESULT WINAPI palette_get_caps(IDirectDrawPalette *self, LPDWORD caps)
{
    (void)self;
    if (!caps) return DDERR_INVALIDPARAMS;
    *caps = DDPCAPS_8BIT | DDPCAPS_ALLOW256;
    return DD_OK;
}

static HRESULT WINAPI palette_get_entries(IDirectDrawPalette *self, DWORD flags, DWORD first,
                                          DWORD count, LPPALETTEENTRY entries)
{
    (void)flags;
    ShimPalette *palette = (ShimPalette *)self;
    if (!entries || first > 256 || count > 256 - first) return DDERR_INVALIDPARAMS;
    memcpy(entries, palette->entries + first, count * sizeof *entries);
    return DD_OK;
}

static HRESULT WINAPI palette_initialize(IDirectDrawPalette *self, LPDIRECTDRAW dd, DWORD flags,
                                         LPPALETTEENTRY entries)
{
    (void)self; (void)dd; (void)flags; (void)entries;
    return DDERR_ALREADYINITIALIZED;
}

static HRESULT WINAPI palette_set_entries(IDirectDrawPalette *self, DWORD flags, DWORD first,
                                          DWORD count, LPPALETTEENTRY entries)
{
    (void)flags;
    ShimPalette *palette = (ShimPalette *)self;
    if (!entries || first > 256 || count > 256 - first) return DDERR_INVALIDPARAMS;
    EnterCriticalSection(&display_lock);
    memcpy(palette->entries + first, entries, count * sizeof *entries);
    RRColor colors[256];
    for (DWORD i = 0; i < count; ++i) {
        colors[i].red = entries[i].peRed;
        colors[i].green = entries[i].peGreen;
        colors[i].blue = entries[i].peBlue;
        colors[i].alpha = 255;
    }
    RRStatus status = g_shim.renderer_api->palette_set_entries(palette->palette, first, count, colors);
    if (status == RR_OK && g_primary && g_primary->palette == palette) {
        g_twin.tone_dirty = true;
        InterlockedExchange(&g_display_dirty, 1);
    }
    LeaveCriticalSection(&display_lock);
    if (status != RR_OK) {
        report_failure("IDirectDrawPalette::SetEntries", status);
        return status_to_hresult(status);
    }
    return DD_OK;
}

static ShimSurface *from_iface(IDirectDrawSurface *iface)
{
    return (ShimSurface *)iface;
}

static uint32_t *twin_side(const ShimSurface *surface)
{
    return surface->twin && surface->twin_sided ? surface->twin + (size_t)surface->twin_pitch * surface->height : NULL;
}

static bool twin_view(ShimSurface *surface, uint8_t **pixels, int32_t *pitch, bool *mapped)
{
    *mapped = false;
    if (surface->locked) {
        if (rr_twin_target.twin != surface->twin || !surface->twin) return false;
        *pixels = rr_twin_target.base;
        *pitch = rr_twin_target.pitch;
        return true;
    }
    RRSurfaceMap map;
    if (g_shim.renderer_api->surface_map(surface->surface, RR_MAP_READ, &map) != RR_OK) return false;
    *pixels = map.pixels;
    *pitch = map.pitch_bytes;
    *mapped = true;
    return true;
}

static void twin_resync(ShimSurface *surface)
{
    uint8_t *pixels;
    int32_t pitch;
    bool mapped;
    if (!surface->twin || !twin_view(surface, &pixels, &pitch, &mapped)) return;
    for (DWORD y = 0; y < surface->height; ++y) {
        const uint8_t *from = pixels + (ptrdiff_t)y * pitch;
        uint32_t *to = surface->twin + (ptrdiff_t)y * surface->twin_pitch;
        for (DWORD x = 0; x < surface->width; ++x) {
            uint32_t tag = to[x] >> 24;
            if (tag == RR_TWIN_TAG_SHADE || tag == RR_TWIN_TAG_LIVERY) tag = RR_TWIN_TAG_SYNC;
            to[x] = tag << 24 | g_twin.lut[from[x]];
        }
    }
    if (mapped) g_shim.renderer_api->surface_unmap(surface->surface);
}

static void twin_refresh_reference(void)
{
    const uint8_t *reference = g_shim.twin_reference_hook ? g_shim.twin_reference_hook() : NULL;
    if (!reference) {
        g_twin.has_reference = false;
        return;
    }
    if (g_twin.has_reference && !memcmp(reference, g_twin.reference, sizeof g_twin.reference)) return;
    memcpy(g_twin.reference, reference, sizeof g_twin.reference);
    rr_twin_lut_from_entries(g_twin.reference, g_twin.lut);
    g_twin.has_reference = true;
    g_twin.tone_dirty = true;
    if (!g_primary) return;
    if (!g_primary->chain_count) twin_resync(g_primary);
    for (int i = 0; i < g_primary->chain_count; ++i) twin_resync(g_primary->chain[i]);
}

static bool twin_attach(ShimSurface *surface)
{
    RRSurfaceMap map;
    if (g_shim.renderer_api->surface_map(surface->surface, RR_MAP_READ, &map) != RR_OK) return false;
    surface->twin_pitch = map.pitch_bytes;
    surface->twin_sided = g_shim.twin_check;
    surface->twin = calloc((size_t)map.pitch_bytes * surface->height * (surface->twin_sided ? 2u : 1u),
                           sizeof *surface->twin);
    g_shim.renderer_api->surface_unmap(surface->surface);
    return surface->twin != NULL;
}

static void twin_log_race(void)
{
    if (!g_twin.race_frames) return;
    uint64_t wall = GetTickCount64() - g_twin.race_start_ms;
    double cpu = (double)(process_cpu_100ns() - g_twin.race_cpu_start) / 10000.0;
    shim_log("race picture: %llu frames in %llu ms (%.1f per second), %.3f ms of process CPU per frame, twin %s",
             (unsigned long long)g_twin.race_frames, (unsigned long long)wall,
             wall ? (double)g_twin.race_frames * 1000.0 / (double)wall : 0.0, cpu / (double)g_twin.race_frames,
             g_shim.twin_enabled ? (g_shim.twin_check ? "on, checked" : "on") : "off");
    if (g_shim.twin_enabled) {
        const ShimTwinStats *race = &g_twin.race;
        char tags[512] = "";
        size_t used = 0;
        for (int t = 0; t < RR_TWIN_TAG_LIMIT && used < sizeof tags; ++t)
            if (race->check.by_tag[t])
                used += (size_t)snprintf(tags + used, sizeof tags - used, " %s %llu", rr_twin_tag_name((uint8_t)t),
                                         (unsigned long long)race->check.by_tag[t]);
        shim_log("full-color twin: %llu frames from the twin (%llu of them dimmed or faded), %llu from the 8-bit "
                 "picture, %llu checked, %llu pixels compared (%llu of them see-through shadows, %llu true-color rider "
                 "pixels), %llu mismatched in "
                 "%llu frames%s%s",
                 (unsigned long long)race->twin_frames, (unsigned long long)race->toned_frames,
                 (unsigned long long)race->fallback_frames,
                 (unsigned long long)race->checked_frames, (unsigned long long)race->check.pixels,
                 (unsigned long long)race->check.shaded, (unsigned long long)race->check.painted,
                 (unsigned long long)race->check.mismatched, (unsigned long long)race->mismatched_frames,
                 used ? ", by tag:" : "", tags);
        if (race->check.sky_frames)
            shim_log("full-color sky by tag: %llu frames, %llu pixels tagged sky, %llu changed outside them; the "
                     "palette-index rule would have kept %llu of them 8-bit and shown sky over %llu others",
                     (unsigned long long)race->check.sky_frames, (unsigned long long)race->check.sky_pixels,
                     (unsigned long long)race->check.sky_outside, (unsigned long long)race->check.sky_gained,
                     (unsigned long long)race->check.sky_lost);
        if (race->check.cloud_pixels)
            shim_log("full-color sky: %llu cloud pixels drawn crisp, %llu of them blended",
                     (unsigned long long)race->check.cloud_pixels, (unsigned long long)race->check.cloud_blended);
        if (race->check.haze_pixels)
            shim_log("smooth haze: %llu hazed pixels checked, %llu of them changed from the 8-bit haze, %llu not "
                     "between their two 8-bit haze colors", (unsigned long long)race->check.haze_pixels,
                     (unsigned long long)race->check.haze_smoothed, (unsigned long long)race->check.haze_mismatched);
    }
    memset(&g_twin.race, 0, sizeof g_twin.race);
    g_twin.race_frames = 0;
}

void shim_twin_stats(ShimTwinStats *out)
{
    if (out) *out = g_twin.stats;
}

void shim_twin_sync(void *iface, const RECT *rect, uint8_t tag)
{
    ShimSurface *surface = (ShimSurface *)iface;
    if (!surface || surface->iface.lpVtbl != &surface_vtbl || !surface->twin) return;
    twin_refresh_reference();
    LONG left = 0, top = 0, right = (LONG)surface->width, bottom = (LONG)surface->height;
    if (rect) {
        if (rect->left > left) left = rect->left;
        if (rect->top > top) top = rect->top;
        if (rect->right < right) right = rect->right;
        if (rect->bottom < bottom) bottom = rect->bottom;
    }
    if (left >= right || top >= bottom) return;
    uint8_t *pixels;
    int32_t pitch;
    bool mapped;
    if (!twin_view(surface, &pixels, &pitch, &mapped)) return;
    rr_twin_sync_rect(pixels, pitch, surface->twin, surface->twin_pitch, g_twin.lut, (uint32_t)left, (uint32_t)top,
                      (uint32_t)(right - left), (uint32_t)(bottom - top), tag);
    if (mapped) g_shim.renderer_api->surface_unmap(surface->surface);
}

static bool twin_tone_ready(void)
{
    if (!g_twin.has_reference || !g_primary || !g_primary->palette) return false;
    if (g_twin.tone_dirty) {
        RRColor live[256];
        for (int i = 0; i < 256; ++i)
            live[i] = (RRColor){g_primary->palette->entries[i].peRed, g_primary->palette->entries[i].peGreen,
                                g_primary->palette->entries[i].peBlue, 255};
        g_twin.tone_valid = rr_twin_tone_build(g_twin.lut, live, &g_twin.tone);
        g_twin.tone_dirty = false;
        if (!g_twin.tone_valid && !g_twin.fallback_logged) {
            shim_log("full-color twin: the race palette is not a brightness step of the full-bright palette, "
                     "showing the 8-bit picture");
            g_twin.fallback_logged = true;
        }
    }
    return g_twin.tone_valid;
}

static void twin_add(ShimTwinStats *to, const RRTwinCheck *check, bool checked)
{
    ++to->twin_frames;
    if (!g_twin.tone.identity) ++to->toned_frames;
    if (!checked) return;
    ++to->checked_frames;
    if (check->mismatched && !to->check.mismatched) {
        to->check.first_x = check->first_x;
        to->check.first_y = check->first_y;
        to->check.first_shown = check->first_shown;
        to->check.first_expected = check->first_expected;
        to->check.first_tag = check->first_tag;
    }
    if (check->mismatched) ++to->mismatched_frames;
    to->check.pixels += check->pixels;
    to->check.mismatched += check->mismatched;
    to->check.shaded += check->shaded;
    to->check.painted += check->painted;
    for (int t = 0; t < RR_TWIN_TAG_LIMIT; ++t) to->check.by_tag[t] += check->by_tag[t];
    to->check.sky_frames += check->sky_frames;
    to->check.sky_pixels += check->sky_pixels;
    to->check.sky_outside += check->sky_outside;
    to->check.sky_gained += check->sky_gained;
    to->check.sky_lost += check->sky_lost;
    to->check.cloud_pixels += check->cloud_pixels;
    to->check.cloud_blended += check->cloud_blended;
    to->check.haze_pixels += check->haze_pixels;
    to->check.haze_smoothed += check->haze_smoothed;
    to->check.haze_mismatched += check->haze_mismatched;
}

static RRStatus twin_present(void)
{
    ShimSurface *shown = g_primary;
    if (shown->format == RR_PIXEL_INDEX8) ++g_twin.race_frames;
    if (!shown->twin) return g_shim.renderer_api->present(g_shim.renderer, shown->surface);
    twin_refresh_reference();
    if (!g_shim.renderer_api->present_twin || !twin_tone_ready()) {
        ++g_twin.stats.fallback_frames;
        ++g_twin.race.fallback_frames;
        return g_shim.renderer_api->present(g_shim.renderer, shown->surface);
    }
    RRTwinFrame frame = {shown->twin, shown->twin_pitch, shown->width, shown->height,
                         &g_twin.tone, g_shim.twin_check, twin_side(shown), g_twin.lut, rr_twin_true_colors};
    RRTwinCheck check;
    memset(&check, 0, sizeof check);
    RRStatus status = g_shim.renderer_api->present_twin(g_shim.renderer, shown->surface, &frame, &check);
    if (status != RR_OK) return status;
    twin_add(&g_twin.stats, &check, frame.check);
    twin_add(&g_twin.race, &check, frame.check);
    if (check.mismatched && g_twin.mismatches_logged < 20) {
        ++g_twin.mismatches_logged;
        shim_log("full-color twin: frame %llu has %llu mismatched pixels, first at %u,%u drawn by %s: twin %06x, "
                 "expected %06x", (unsigned long long)g_twin.stats.twin_frames, (unsigned long long)check.mismatched,
                 check.first_x, check.first_y, rr_twin_tag_name(check.first_tag), (unsigned)check.first_shown,
                 (unsigned)check.first_expected);
    }
    return RR_OK;
}

static void twin_blit_rows(ShimSurface *dst, ShimSurface *src, const ShimSurfaceChange *change, const uint8_t *pixels,
                           int32_t pitch, const uint32_t *source_twin, int32_t source_twin_pitch,
                           const uint32_t *source_side)
{
    uint32_t *dst_side = twin_side(dst);
    bool keyed = (change->flags & RR_BLIT_SOURCE_COLOR_KEY) != 0;
    DWORD key = src->source_key.dwColorSpaceLowValue;
    uint8_t tag = source_twin ? RR_TWIN_TAG_COPY
                              : g_shim.twin_source_tag ? g_shim.twin_source_tag(&src->iface) : RR_TWIN_TAG_HUD;
    LONG width = change->rect.right - change->rect.left;
    for (LONG y = 0; y < change->rect.bottom - change->rect.top; ++y) {
        const uint8_t *from = pixels + (ptrdiff_t)y * pitch;
        uint32_t *to = dst->twin + (ptrdiff_t)(change->rect.top + y) * dst->twin_pitch + change->rect.left;
        if (source_twin) {
            const uint32_t *twin_from = source_twin + (ptrdiff_t)y * source_twin_pitch;
            for (LONG x = 0; x < width; ++x)
                if (!keyed || from[x] != key) to[x] = twin_from[x];
            if (dst_side && source_side) {
                const uint32_t *side_from = source_side + (ptrdiff_t)y * source_twin_pitch;
                uint32_t *side_to = dst_side + (to - dst->twin);
                for (LONG x = 0; x < width; ++x)
                    if ((!keyed || from[x] != key) &&
                        (twin_from[x] >> 24 == RR_TWIN_TAG_SHADE || twin_from[x] >> 24 == RR_TWIN_TAG_LIVERY))
                        side_to[x] = side_from[x];
            }
        } else if (keyed) {
            for (LONG x = 0; x < width; ++x)
                if (from[x] != key) to[x] = RR_TWIN_PIXEL(g_twin.lut, from[x], tag);
        } else {
            for (LONG x = 0; x < width; ++x) to[x] = RR_TWIN_PIXEL(g_twin.lut, from[x], tag);
        }
    }
}

/* The clipped source rectangle, 8-bit and twin, copied before a blit that may overwrite it. */
typedef struct TwinSource {
    uint8_t *pixels;
    uint32_t *twin, *side;
    LONG width, height;
} TwinSource;

static bool twin_source_take(ShimSurface *src, const ShimSurfaceChange *change, TwinSource *out)
{
    memset(out, 0, sizeof *out);
    out->width = change->source_rect.right - change->source_rect.left;
    out->height = change->source_rect.bottom - change->source_rect.top;
    uint8_t *pixels;
    int32_t pitch;
    bool mapped;
    out->pixels = malloc((size_t)out->width * out->height);
    const uint32_t *side = twin_side(src);
    if (src->twin) out->twin = malloc((size_t)out->width * out->height * sizeof *out->twin);
    if (side) out->side = malloc((size_t)out->width * out->height * sizeof *out->side);
    if (!out->pixels || (src->twin && !out->twin) || (side && !out->side) || !twin_view(src, &pixels, &pitch, &mapped)) {
        free(out->pixels);
        free(out->twin);
        free(out->side);
        return false;
    }
    for (LONG y = 0; y < out->height; ++y) {
        LONG sy = change->source_rect.top + y;
        memcpy(out->pixels + (size_t)y * out->width, pixels + (ptrdiff_t)sy * pitch + change->source_rect.left,
               (size_t)out->width);
        if (out->twin)
            memcpy(out->twin + (size_t)y * out->width,
                   src->twin + (ptrdiff_t)sy * src->twin_pitch + change->source_rect.left,
                   (size_t)out->width * sizeof *out->twin);
        if (out->side)
            memcpy(out->side + (size_t)y * out->width, side + (ptrdiff_t)sy * src->twin_pitch + change->source_rect.left,
                   (size_t)out->width * sizeof *out->side);
    }
    if (mapped) g_shim.renderer_api->surface_unmap(src->surface);
    return true;
}

static void twin_blit_from(ShimSurface *dst, ShimSurface *src, const ShimSurfaceChange *change, const TwinSource *copy)
{
    if (change->rect.right <= change->rect.left || change->rect.bottom <= change->rect.top) return;
    if (copy) {
        twin_blit_rows(dst, src, change, copy->pixels, copy->width, copy->twin, copy->width, copy->side);
        return;
    }
    uint8_t *pixels;
    int32_t pitch;
    bool mapped;
    if (!twin_view(src, &pixels, &pitch, &mapped)) return;
    const uint8_t *from = pixels + (ptrdiff_t)change->source_rect.top * pitch + change->source_rect.left;
    const uint32_t *twin_from = src->twin ? src->twin + (ptrdiff_t)change->source_rect.top * src->twin_pitch +
                                                change->source_rect.left : NULL;
    const uint32_t *side = twin_side(src);
    const uint32_t *side_from = side ? side + (ptrdiff_t)change->source_rect.top * src->twin_pitch +
                                           change->source_rect.left : NULL;
    twin_blit_rows(dst, src, change, from, pitch, twin_from, src->twin_pitch, side_from);
    if (mapped) g_shim.renderer_api->surface_unmap(src->surface);
}

static void twin_fill(ShimSurface *dst, const ShimSurfaceChange *change, DWORD color)
{
    uint32_t pixel = RR_TWIN_PIXEL(g_twin.lut, color, RR_TWIN_TAG_FILL);
    for (LONG y = change->rect.top; y < change->rect.bottom; ++y) {
        uint32_t *to = dst->twin + (ptrdiff_t)y * dst->twin_pitch;
        for (LONG x = change->rect.left; x < change->rect.right; ++x) to[x] = pixel;
    }
}

HDC shim_ddraw_surface_dc(void *iface)
{
    ShimSurface *surface = (ShimSurface *)iface;
    return surface && surface->iface.lpVtbl == &surface_vtbl ? surface->dc : NULL;
}

RRSurface *shim_ddraw_surface_backend(void *iface)
{
    ShimSurface *surface = (ShimSurface *)iface;
    return surface && surface->iface.lpVtbl == &surface_vtbl && !surface->locked && !surface->dc ? surface->surface
                                                                                                  : NULL;
}

const void *shim_ddraw_surface_identity(void *iface)
{
    ShimSurface *surface = (ShimSurface *)iface;
    return surface && surface->iface.lpVtbl == &surface_vtbl ? surface->surface : NULL;
}

RRSurface *shim_ddraw_presented(void)
{
    return g_primary ? g_primary->surface : NULL;
}

static ULONG WINAPI surface_add_ref(IDirectDrawSurface *self)
{
    return (ULONG)InterlockedIncrement(&from_iface(self)->references);
}

static void notify_surface(ShimSurfaceEvent event, ShimSurface *surface)
{
    if (!g_shim.surface_hook) return;
    ShimSurfaceChange change = {.event = event, .surface = &surface->iface,
                                .rect = {0, 0, (LONG)surface->width, (LONG)surface->height}};
    g_shim.surface_hook(&change);
}

static void destroy_surface(ShimSurface *surface)
{
    notify_surface(SHIM_SURFACE_DESTROY, surface);
    if (surface == g_primary && surface->format == RR_PIXEL_INDEX8) twin_log_race();
    if (surface->twin && rr_twin_target.twin == surface->twin) memset(&rr_twin_target, 0, sizeof rr_twin_target);
    free(surface->twin);
    if (surface->dib) {
        DeleteObject(surface->dib);
    }
    if (surface->palette) {
        palette_release(&surface->palette->iface);
    }
    if (g_shim.renderer && surface->surface) {
        g_shim.renderer_api->surface_destroy(surface->surface);
    }
    if (g_primary == surface) {
        g_primary = NULL;
    }
    free(surface);
}

static ULONG WINAPI surface_release(IDirectDrawSurface *self)
{
    ShimSurface *surface = from_iface(self);
    if (surface->front && surface->front != surface) {
        LONG count = surface->references;
        while (count > 0 && InterlockedCompareExchange(&surface->references, count - 1, count) != count) {
            count = surface->references;
        }
        return (ULONG)(count > 0 ? count - 1 : 0);
    }
    LONG count = InterlockedDecrement(&surface->references);
    if (!count) {
        for (int i = 1; i < surface->chain_count; ++i) {
            destroy_surface(surface->chain[i]);
        }
        destroy_surface(surface);
    }
    return (ULONG)count;
}

static HRESULT unsupported_surface(const char *method)
{
    shim_not_implemented(method, "not used by the original renderer path yet");
    return DDERR_UNSUPPORTED;
}

static HRESULT WINAPI surface_add_attached(IDirectDrawSurface *self, LPDIRECTDRAWSURFACE other)
{
    (void)self; (void)other;
    return unsupported_surface("IDirectDrawSurface::AddAttachedSurface");
}

static HRESULT WINAPI surface_add_overlay_dirty(IDirectDrawSurface *self, LPRECT rect)
{
    (void)self; (void)rect;
    return unsupported_surface("IDirectDrawSurface::AddOverlayDirtyRect");
}

static bool to_rr_rect(const RECT *rect, RRRect *out)
{
    if (!rect) return false;
    if (rect->right < rect->left || rect->bottom < rect->top) {
        out->x = out->y = 0;
        out->width = out->height = 0;
        return true;
    }
    out->x = rect->left;
    out->y = rect->top;
    out->width = (uint32_t)(rect->right - rect->left);
    out->height = (uint32_t)(rect->bottom - rect->top);
    return true;
}

static ShimSurfaceChange blit_change(ShimSurface *dst, const RRRect *dr, ShimSurface *src,
                                     const RRRect *sr, uint32_t flags)
{
    int64_t sx = sr ? sr->x : 0, sy = sr ? sr->y : 0;
    int64_t dx = dr ? dr->x : 0, dy = dr ? dr->y : 0;
    int64_t w = src ? (sr ? sr->width : src->width) : (dr ? dr->width : dst->width);
    int64_t h = src ? (sr ? sr->height : src->height) : (dr ? dr->height : dst->height);
    if (src && sx < 0) { dx -= sx; w += sx; sx = 0; }
    if (src && sy < 0) { dy -= sy; h += sy; sy = 0; }
    if (dx < 0) { sx -= dx; w += dx; dx = 0; }
    if (dy < 0) { sy -= dy; h += dy; dy = 0; }
    if (src && sx + w > src->width) w = src->width - sx;
    if (src && sy + h > src->height) h = src->height - sy;
    if (dx + w > dst->width) w = dst->width - dx;
    if (dy + h > dst->height) h = dst->height - dy;
    if (w < 0) w = 0;
    if (h < 0) h = 0;
    return (ShimSurfaceChange){.event = SHIM_SURFACE_BLIT, .surface = &dst->iface,
        .rect = {(LONG)dx, (LONG)dy, (LONG)(dx + w), (LONG)(dy + h)},
        .source = src ? &src->iface : NULL,
        .source_rect = {(LONG)sx, (LONG)sy, (LONG)(sx + w), (LONG)(sy + h)},
        .flags = flags};
}

static uint8_t *key_coverage(const ShimSurfaceChange *change, ShimSurface *src, ShimSurface *dst)
{
    /* Only the 16-bit menu needs provenance. Race sprites remain on the indexed fast path. */
    if (!g_shim.surface_hook || !(change->flags & RR_BLIT_SOURCE_COLOR_KEY) ||
        dst->width != 640 || dst->height != 480 ||
        (src->format != RR_PIXEL_RGB555 && src->format != RR_PIXEL_RGB565)) return NULL;
    int w = change->rect.right - change->rect.left, h = change->rect.bottom - change->rect.top;
    if (w <= 0 || h <= 0) return NULL;
    uint8_t *written = malloc((size_t)w * h);
    if (!written) return NULL;
    RRSurfaceMap map;
    if (g_shim.renderer_api->surface_map(src->surface, RR_MAP_READ, &map) != RR_OK) {
        free(written);
        return NULL;
    }
    for (int y = 0; y < h; ++y) {
        const uint8_t *row = (const uint8_t *)map.pixels +
            (ptrdiff_t)(change->source_rect.top + y) * map.pitch_bytes + change->source_rect.left * 2;
        for (int x = 0; x < w; ++x)
            written[(size_t)y * w + x] = ((uint32_t)row[x * 2] | (uint32_t)row[x * 2 + 1] << 8) !=
                                        src->source_key.dwColorSpaceLowValue;
    }
    g_shim.renderer_api->surface_unmap(src->surface);
    return written;
}

static void notify_blit(const ShimSurfaceChange *change)
{
    if (g_shim.surface_hook && change->rect.right > change->rect.left &&
        change->rect.bottom > change->rect.top) g_shim.surface_hook(change);
}

static HRESULT WINAPI surface_blt(IDirectDrawSurface *self, LPRECT dst_rect, LPDIRECTDRAWSURFACE src_iface,
                                  LPRECT src_rect, DWORD flags, LPDDBLTFX fx)
{
    ShimSurface *dst = from_iface(self);
    if (dst->locked || dst->dc) return DDERR_SURFACEBUSY;
    RRRect dr, sr;
    bool has_dst = to_rr_rect(dst_rect, &dr);
    RRStatus status;
    ShimSurfaceChange change;
    uint8_t *written = NULL;
    ShimSurface *src = NULL;
    TwinSource copy;
    bool copied = false;
    if (dst->twin) twin_refresh_reference();
    if (flags & DDBLT_COLORFILL) {
        if (!fx) return DDERR_INVALIDPARAMS;
        change = blit_change(dst, has_dst ? &dr : NULL, NULL, NULL, 0);
        status = g_shim.renderer_api->surface_fill(dst->surface, has_dst ? &dr : NULL, fx->dwFillColor);
        if (status == RR_OK && dst->twin) twin_fill(dst, &change, fx->dwFillColor);
    } else if (src_iface) {
        src = from_iface(src_iface);
        if (src->locked || src->dc) return DDERR_SURFACEBUSY;
        bool has_src = to_rr_rect(src_rect, &sr);
        DWORD known = DDBLT_WAIT | DDBLT_KEYSRC | DDBLT_ASYNC;
        if (flags & ~known) {
            shim_not_implemented("IDirectDrawSurface::Blt", "blit flags beyond WAIT, ASYNC and KEYSRC");
            return DDERR_UNSUPPORTED;
        }
        change = blit_change(dst, has_dst ? &dr : NULL, src, has_src ? &sr : NULL,
                             (flags & DDBLT_KEYSRC) && src->has_source_key ? RR_BLIT_SOURCE_COLOR_KEY : 0);
        written = key_coverage(&change, src, dst);
        change.written = written;
        if (dst->twin && src == dst && src->format == RR_PIXEL_INDEX8 && change.rect.right > change.rect.left &&
            change.rect.bottom > change.rect.top)
            copied = twin_source_take(src, &change, &copy);
        status = g_shim.renderer_api->surface_blit(dst->surface, has_dst ? &dr : NULL, src->surface,
                                                   has_src ? &sr : NULL,
                                                   (flags & DDBLT_KEYSRC) ? RR_BLIT_SOURCE_COLOR_KEY : 0);
        if (status == RR_OK && dst->twin && src->format == RR_PIXEL_INDEX8 && (src != dst || copied))
            twin_blit_from(dst, src, &change, copied ? &copy : NULL);
        if (copied) {
            free(copy.pixels);
            free(copy.twin);
            free(copy.side);
        }
    } else {
        shim_not_implemented("IDirectDrawSurface::Blt", "raster operations without a source");
        return DDERR_UNSUPPORTED;
    }
    if (status == RR_OK) notify_blit(&change);
    free(written);
    if (status != RR_OK) {
        report_failure("IDirectDrawSurface::Blt", status);
        return status_to_hresult(status);
    }
    if (is_display(dst)) InterlockedExchange(&g_display_dirty, 1);
    return DD_OK;
}

static HRESULT WINAPI surface_blt_batch(IDirectDrawSurface *self, LPDDBLTBATCH batch, DWORD count, DWORD flags)
{
    (void)self; (void)batch; (void)count; (void)flags;
    return unsupported_surface("IDirectDrawSurface::BltBatch");
}

static HRESULT WINAPI surface_blt_fast(IDirectDrawSurface *self, DWORD x, DWORD y,
                                       LPDIRECTDRAWSURFACE src_iface, LPRECT src_rect, DWORD trans)
{
    ShimSurface *dst = from_iface(self);
    if (!src_iface) return DDERR_INVALIDPARAMS;
    ShimSurface *src = from_iface(src_iface);
    if (dst->locked || dst->dc || src->locked || src->dc) return DDERR_SURFACEBUSY;
    RRRect sr, dr;
    bool has_src = to_rr_rect(src_rect, &sr);
    dr.x = (int32_t)x;
    dr.y = (int32_t)y;
    dr.width = has_src ? sr.width : src->width;
    dr.height = has_src ? sr.height : src->height;
    if (trans & DDBLTFAST_DESTCOLORKEY) {
        shim_not_implemented("IDirectDrawSurface::BltFast", "destination color keys");
        return DDERR_UNSUPPORTED;
    }
    ShimSurfaceChange change = blit_change(dst, &dr, src, has_src ? &sr : NULL,
        (trans & DDBLTFAST_SRCCOLORKEY) && src->has_source_key ? RR_BLIT_SOURCE_COLOR_KEY : 0);
    uint8_t *written = key_coverage(&change, src, dst);
    change.written = written;
    TwinSource copy;
    bool copied = false;
    if (dst->twin) twin_refresh_reference();
    if (dst->twin && src == dst && src->format == RR_PIXEL_INDEX8 && change.rect.right > change.rect.left &&
        change.rect.bottom > change.rect.top)
        copied = twin_source_take(src, &change, &copy);
    RRStatus status = g_shim.renderer_api->surface_blit(dst->surface, &dr, src->surface, has_src ? &sr : NULL,
        (trans & DDBLTFAST_SRCCOLORKEY) ? RR_BLIT_SOURCE_COLOR_KEY : 0);
    if (status == RR_OK && dst->twin && src->format == RR_PIXEL_INDEX8 && (src != dst || copied))
        twin_blit_from(dst, src, &change, copied ? &copy : NULL);
    if (copied) {
        free(copy.pixels);
        free(copy.twin);
        free(copy.side);
    }
    if (status == RR_OK) notify_blit(&change);
    free(written);
    if (status != RR_OK) {
        report_failure("IDirectDrawSurface::BltFast", status);
        return status_to_hresult(status);
    }
    if (is_display(dst)) InterlockedExchange(&g_display_dirty, 1);
    return DD_OK;
}

static HRESULT WINAPI surface_delete_attached(IDirectDrawSurface *self, DWORD flags, LPDIRECTDRAWSURFACE other)
{
    (void)self; (void)flags; (void)other;
    return unsupported_surface("IDirectDrawSurface::DeleteAttachedSurface");
}

static HRESULT WINAPI surface_enum_attached(IDirectDrawSurface *self, LPVOID context, LPDDENUMSURFACESCALLBACK callback)
{
    (void)self; (void)context; (void)callback;
    return unsupported_surface("IDirectDrawSurface::EnumAttachedSurfaces");
}

static HRESULT WINAPI surface_enum_overlay(IDirectDrawSurface *self, DWORD flags, LPVOID context,
                                           LPDDENUMSURFACESCALLBACK callback)
{
    (void)self; (void)flags; (void)context; (void)callback;
    return unsupported_surface("IDirectDrawSurface::EnumOverlayZOrders");
}

static HRESULT WINAPI surface_flip(IDirectDrawSurface *self, LPDIRECTDRAWSURFACE target, DWORD flags)
{
    (void)flags;
    ShimSurface *front = from_iface(self);
    if (!front->primary || front->chain_count < 2) return DDERR_NOTFLIPPABLE;
    if (target) {
        shim_not_implemented("IDirectDrawSurface::Flip", "explicit flip targets");
        return DDERR_UNSUPPORTED;
    }
    for (int i = 0; i < front->chain_count; ++i) {
        if (front->chain[i]->locked || front->chain[i]->dc) return DDERR_SURFACEBUSY;
    }
    notify_surface(SHIM_SURFACE_FLIP, front);
    RRSurface *shown = front->chain[1]->surface;
    uint32_t *shown_twin = front->chain[1]->twin;
    for (int i = 1; i + 1 < front->chain_count; ++i) {
        front->chain[i]->surface = front->chain[i + 1]->surface;
        front->chain[i]->twin = front->chain[i + 1]->twin;
    }
    front->chain[front->chain_count - 1]->surface = front->surface;
    front->chain[front->chain_count - 1]->twin = front->twin;
    front->surface = shown;
    front->twin = shown_twin;
    InterlockedExchange(&g_display_dirty, 1);
    shim_present_if_dirty();
    shim_pump_platform_events();
    return DD_OK;
}

static HRESULT WINAPI surface_get_attached(IDirectDrawSurface *self, LPDDSCAPS caps, LPDIRECTDRAWSURFACE *out)
{
    ShimSurface *surface = from_iface(self);
    if (!caps || !out) return DDERR_INVALIDPARAMS;
    *out = NULL;
    if (!(caps->dwCaps & DDSCAPS_BACKBUFFER) || surface->chain_count < 2) {
        return DDERR_NOTFOUND;
    }
    *out = &surface->chain[1]->iface;
    surface_add_ref(*out);
    return DD_OK;
}

static HRESULT WINAPI surface_get_blt_status(IDirectDrawSurface *self, DWORD flags)
{
    (void)self; (void)flags;
    return DD_OK;
}

static HRESULT WINAPI surface_get_caps(IDirectDrawSurface *self, LPDDSCAPS caps)
{
    if (!caps) return DDERR_INVALIDPARAMS;
    caps->dwCaps = from_iface(self)->caps;
    return DD_OK;
}

static HRESULT WINAPI surface_get_clipper(IDirectDrawSurface *self, LPDIRECTDRAWCLIPPER *out)
{
    (void)self;
    if (out) *out = NULL;
    return DDERR_NOCLIPPERATTACHED;
}

static HRESULT WINAPI surface_get_color_key(IDirectDrawSurface *self, DWORD flags, LPDDCOLORKEY key)
{
    ShimSurface *surface = from_iface(self);
    if (!key || flags != DDCKEY_SRCBLT) return DDERR_INVALIDPARAMS;
    if (!surface->has_source_key) return DDERR_NOCOLORKEY;
    *key = surface->source_key;
    return DD_OK;
}

static HRESULT WINAPI surface_get_dc(IDirectDrawSurface *self, HDC *out)
{
    ShimSurface *surface = from_iface(self);
    if (!out) return DDERR_INVALIDPARAMS;
    *out = NULL;
    if (surface->locked || surface->dc) return DDERR_DCALREADYCREATED;
    RRPixelFormatInfo info;
    g_shim.renderer_api->format_info(g_shim.renderer, surface->format, &info);
    if (!surface->dib) {
        struct {
            BITMAPINFOHEADER header;
            RGBQUAD colors[256];
        } bitmap;
        memset(&bitmap, 0, sizeof bitmap);
        bitmap.header.biSize = sizeof bitmap.header;
        bitmap.header.biWidth = (LONG)surface->width;
        bitmap.header.biHeight = -(LONG)surface->height;
        bitmap.header.biPlanes = 1;
        bitmap.header.biBitCount = (WORD)info.bits_per_pixel;
        if (info.bits_per_pixel == 16 || info.bits_per_pixel == 32) {
            DWORD *masks = (DWORD *)bitmap.colors;
            bitmap.header.biCompression = BI_BITFIELDS;
            masks[0] = info.red_mask;
            masks[1] = info.green_mask;
            masks[2] = info.blue_mask;
        } else {
            bitmap.header.biCompression = BI_RGB;
            bitmap.header.biClrUsed = 256;
        }
        surface->dib = CreateDIBSection(NULL, (BITMAPINFO *)&bitmap, DIB_RGB_COLORS, &surface->dib_bits, NULL, 0);
        if (!surface->dib) {
            shim_log("GetDC: CreateDIBSection failed (%lu)", GetLastError());
            return DDERR_CANTCREATEDC;
        }
    }
    HDC dc = CreateCompatibleDC(NULL);
    if (!dc) {
        return DDERR_CANTCREATEDC;
    }
    surface->dib_previous = SelectObject(dc, surface->dib);
    if (surface->format == RR_PIXEL_INDEX8) {
        ShimPalette *palette = surface->palette ? surface->palette : (g_primary ? g_primary->palette : NULL);
        RGBQUAD colors[256];
        memset(colors, 0, sizeof colors);
        if (palette) {
            for (int i = 0; i < 256; ++i) {
                colors[i].rgbRed = palette->entries[i].peRed;
                colors[i].rgbGreen = palette->entries[i].peGreen;
                colors[i].rgbBlue = palette->entries[i].peBlue;
            }
        }
        SetDIBColorTable(dc, 0, 256, colors);
    }
    RRSurfaceMap map;
    RRStatus status = g_shim.renderer_api->surface_map(surface->surface, RR_MAP_READ, &map);
    if (status != RR_OK) {
        SelectObject(dc, surface->dib_previous);
        DeleteDC(dc);
        report_failure("IDirectDrawSurface::GetDC", status);
        return status_to_hresult(status);
    }
    size_t row = ((surface->width * info.bits_per_pixel + 31) / 32) * 4;
    size_t copy = (size_t)surface->width * (info.bits_per_pixel / 8);
    for (DWORD y = 0; y < surface->height; ++y) {
        memcpy((BYTE *)surface->dib_bits + y * row, (BYTE *)map.pixels + (ptrdiff_t)y * map.pitch_bytes, copy);
    }
    g_shim.renderer_api->surface_unmap(surface->surface);
    surface->dc = dc;
    *out = dc;
    return DD_OK;
}

static HRESULT WINAPI surface_release_dc(IDirectDrawSurface *self, HDC dc)
{
    ShimSurface *surface = from_iface(self);
    if (!surface->dc || surface->dc != dc) return DDERR_NODC;
    GdiFlush();
    RRPixelFormatInfo info;
    g_shim.renderer_api->format_info(g_shim.renderer, surface->format, &info);
    RRSurfaceMap map;
    RRStatus status = g_shim.renderer_api->surface_map(surface->surface, RR_MAP_WRITE, &map);
    if (status == RR_OK) {
        size_t row = ((surface->width * info.bits_per_pixel + 31) / 32) * 4;
        size_t copy = (size_t)surface->width * (info.bits_per_pixel / 8);
        if (surface->twin) twin_refresh_reference();
        for (DWORD y = 0; y < surface->height; ++y) {
            BYTE *to = (BYTE *)map.pixels + (ptrdiff_t)y * map.pitch_bytes;
            const BYTE *from = (BYTE *)surface->dib_bits + y * row;
            if (!surface->twin) {
                memcpy(to, from, copy);
            } else if (memcmp(to, from, copy)) {
                uint32_t *twin = surface->twin + (ptrdiff_t)y * surface->twin_pitch;
                for (DWORD x = 0; x < surface->width; ++x) {
                    if (to[x] == from[x]) continue;
                    to[x] = from[x];
                    twin[x] = RR_TWIN_PIXEL(g_twin.lut, from[x], RR_TWIN_TAG_TEXT);
                }
            }
        }
        g_shim.renderer_api->surface_unmap(surface->surface);
    } else {
        report_failure("IDirectDrawSurface::ReleaseDC", status);
    }
    SelectObject(dc, surface->dib_previous);
    DeleteDC(dc);
    surface->dc = NULL;
    if (is_display(surface)) InterlockedExchange(&g_display_dirty, 1);
    return status_to_hresult(status);
}

static HRESULT WINAPI surface_get_flip_status(IDirectDrawSurface *self, DWORD flags)
{
    (void)self; (void)flags;
    return DD_OK;
}

static HRESULT WINAPI surface_get_overlay_position(IDirectDrawSurface *self, LPLONG x, LPLONG y)
{
    (void)self; (void)x; (void)y;
    return DDERR_NOTAOVERLAYSURFACE;
}

static HRESULT WINAPI surface_get_palette(IDirectDrawSurface *self, LPDIRECTDRAWPALETTE *out)
{
    ShimSurface *surface = from_iface(self);
    if (!out) return DDERR_INVALIDPARAMS;
    *out = NULL;
    if (!surface->palette) return DDERR_NOPALETTEATTACHED;
    palette_add_ref(&surface->palette->iface);
    *out = &surface->palette->iface;
    return DD_OK;
}

static HRESULT WINAPI surface_get_pixel_format(IDirectDrawSurface *self, LPDDPIXELFORMAT out)
{
    if (!out) return DDERR_INVALIDPARAMS;
    describe_format(from_iface(self)->format, out);
    return DD_OK;
}

static void fill_desc(ShimSurface *surface, DDSURFACEDESC *desc)
{
    memset(desc, 0, sizeof *desc);
    desc->dwSize = sizeof *desc;
    desc->dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT | DDSD_PITCH;
    desc->dwWidth = surface->width;
    desc->dwHeight = surface->height;
    desc->ddsCaps.dwCaps = surface->caps;
    describe_format(surface->format, &desc->ddpfPixelFormat);
    if (surface->chain_count > 1) {
        desc->dwFlags |= DDSD_BACKBUFFERCOUNT;
        desc->dwBackBufferCount = (DWORD)surface->chain_count - 1;
    }
}

static HRESULT WINAPI surface_get_desc(IDirectDrawSurface *self, LPDDSURFACEDESC desc)
{
    if (!desc) return DDERR_INVALIDPARAMS;
    ShimSurface *surface = from_iface(self);
    fill_desc(surface, desc);
    RRSurfaceMap map;
    if (g_shim.renderer_api->surface_map(surface->surface, RR_MAP_READ, &map) == RR_OK) {
        desc->lPitch = map.pitch_bytes;
        g_shim.renderer_api->surface_unmap(surface->surface);
    }
    return DD_OK;
}

static HRESULT WINAPI surface_initialize(IDirectDrawSurface *self, LPDIRECTDRAW dd, LPDDSURFACEDESC desc)
{
    (void)self; (void)dd; (void)desc;
    return DDERR_ALREADYINITIALIZED;
}

static HRESULT WINAPI surface_is_lost(IDirectDrawSurface *self)
{
    (void)self;
    return DD_OK;
}

static HRESULT WINAPI surface_lock(IDirectDrawSurface *self, LPRECT rect, LPDDSURFACEDESC desc, DWORD flags, HANDLE event)
{
    (void)event;
    ShimSurface *surface = from_iface(self);
    if (!desc) return DDERR_INVALIDPARAMS;
    if (surface->locked || surface->dc) return DDERR_SURFACEBUSY;
    bool read_only = (flags & DDLOCK_READONLY) != 0;
    if (!read_only && surface->twin) twin_refresh_reference();
    RRSurfaceMap map;
    RRStatus status = g_shim.renderer_api->surface_map(surface->surface, read_only ? RR_MAP_READ : RR_MAP_READ_WRITE, &map);
    if (status != RR_OK) {
        report_failure("IDirectDrawSurface::Lock", status);
        return status_to_hresult(status);
    }
    fill_desc(surface, desc);
    desc->lPitch = map.pitch_bytes;
    BYTE *pixels = map.pixels;
    if (rect) {
        pixels += (ptrdiff_t)rect->top * map.pitch_bytes + (ptrdiff_t)rect->left * (map.format.bits_per_pixel / 8);
    }
    desc->lpSurface = pixels;
    desc->dwFlags |= DDSD_LPSURFACE;
    surface->locked = true;
    surface->lock_read_only = read_only;
    if (!read_only && surface->twin) {
        rr_twin_target = (RRTwinTarget){map.pixels, (size_t)map.pitch_bytes * surface->height, map.pitch_bytes,
                                        surface->twin, g_twin.lut, 0, twin_side(surface), NULL};
    }
    if (!read_only && g_shim.surface_hook) {
        RRRect covered;
        bool has_rect = to_rr_rect(rect, &covered);
        ShimSurfaceChange change = blit_change(surface, has_rect ? &covered : NULL, NULL, NULL, 0);
        change.event = SHIM_SURFACE_LOCK;
        notify_blit(&change);
    }
    return DD_OK;
}

static HRESULT WINAPI surface_unlock(IDirectDrawSurface *self, LPVOID data)
{
    (void)data;
    ShimSurface *surface = from_iface(self);
    if (!surface->locked) return DDERR_NOTLOCKED;
    bool read_only = surface->lock_read_only;
    surface->locked = false;
    if (!read_only && surface->twin && rr_twin_target.twin == surface->twin)
        memset(&rr_twin_target, 0, sizeof rr_twin_target);
    RRStatus status = g_shim.renderer_api->surface_unmap(surface->surface);
    if (!read_only && is_display(surface)) InterlockedExchange(&g_display_dirty, 1);
    return status_to_hresult(status);
}

static HRESULT WINAPI surface_restore(IDirectDrawSurface *self)
{
    (void)self;
    return DD_OK;
}

static HRESULT WINAPI surface_set_clipper(IDirectDrawSurface *self, LPDIRECTDRAWCLIPPER clipper)
{
    (void)self; (void)clipper;
    return unsupported_surface("IDirectDrawSurface::SetClipper");
}

static HRESULT WINAPI surface_set_color_key(IDirectDrawSurface *self, DWORD flags, LPDDCOLORKEY key)
{
    ShimSurface *surface = from_iface(self);
    if ((flags & ~DDCKEY_COLORSPACE) != DDCKEY_SRCBLT) {
        shim_not_implemented("IDirectDrawSurface::SetColorKey", "keys other than DDCKEY_SRCBLT");
        return DDERR_UNSUPPORTED;
    }
    if (key && key->dwColorSpaceLowValue != key->dwColorSpaceHighValue) {
        shim_not_implemented("IDirectDrawSurface::SetColorKey", "color key ranges");
        return DDERR_UNSUPPORTED;
    }
    surface->has_source_key = key != NULL;
    if (key) surface->source_key = *key;
    RRStatus status = g_shim.renderer_api->surface_set_color_key(surface->surface, key != NULL,
                                                                 key ? key->dwColorSpaceLowValue : 0);
    return status_to_hresult(status);
}

static HRESULT WINAPI surface_set_overlay_position(IDirectDrawSurface *self, LONG x, LONG y)
{
    (void)self; (void)x; (void)y;
    return DDERR_NOTAOVERLAYSURFACE;
}

static HRESULT WINAPI surface_set_palette(IDirectDrawSurface *self, LPDIRECTDRAWPALETTE palette_iface)
{
    ShimSurface *surface = from_iface(self);
    ShimPalette *palette = (ShimPalette *)palette_iface;
    if (surface->format != RR_PIXEL_INDEX8) return DDERR_INVALIDPIXELFORMAT;
    int count = surface->chain_count ? surface->chain_count : 1;
    for (int i = 0; i < count; ++i) {
        ShimSurface *member = surface->chain_count ? surface->chain[i] : surface;
        if (palette) palette_add_ref(&palette->iface);
        if (member->palette) palette_release(&member->palette->iface);
        member->palette = palette;
        g_shim.renderer_api->surface_attach_palette(member->surface, palette ? palette->palette : NULL);
    }
    g_twin.tone_dirty = true;
    if (is_display(surface)) InterlockedExchange(&g_display_dirty, 1);
    return DD_OK;
}

static HRESULT WINAPI surface_update_overlay(IDirectDrawSurface *self, LPRECT src, LPDIRECTDRAWSURFACE dst,
                                             LPRECT dst_rect, DWORD flags, LPDDOVERLAYFX fx)
{
    (void)self; (void)src; (void)dst; (void)dst_rect; (void)flags; (void)fx;
    return DDERR_NOTAOVERLAYSURFACE;
}

static HRESULT WINAPI surface_update_overlay_display(IDirectDrawSurface *self, DWORD flags)
{
    (void)self; (void)flags;
    return DDERR_NOTAOVERLAYSURFACE;
}

static HRESULT WINAPI surface_update_overlay_z(IDirectDrawSurface *self, DWORD flags, LPDIRECTDRAWSURFACE ref)
{
    (void)self; (void)flags; (void)ref;
    return DDERR_NOTAOVERLAYSURFACE;
}

static ShimSurface *new_surface(RRPixelFormat format, DWORD width, DWORD height, DWORD caps, HRESULT *result)
{
    ShimSurface *surface = calloc(1, sizeof *surface);
    if (!surface) {
        *result = DDERR_OUTOFMEMORY;
        return NULL;
    }
    RRSurfaceDesc desc = {width, height, format};
    RRStatus status = g_shim.renderer_api->surface_create(g_shim.renderer, &desc, &surface->surface);
    if (status != RR_OK) {
        report_failure("IDirectDraw::CreateSurface", status);
        free(surface);
        *result = status_to_hresult(status);
        return NULL;
    }
    surface->iface.lpVtbl = &surface_vtbl;
    surface->references = 1;
    surface->format = format;
    surface->width = width;
    surface->height = height;
    surface->caps = caps;
    return surface;
}

static ShimDirectDraw *dd_from(IDirectDraw *iface)
{
    return (ShimDirectDraw *)iface;
}

static ULONG WINAPI dd_add_ref(IDirectDraw *self)
{
    return (ULONG)InterlockedIncrement(&dd_from(self)->references);
}

static ULONG WINAPI dd_release(IDirectDraw *self)
{
    LONG count = InterlockedDecrement(&dd_from(self)->references);
    if (!count) {
        free(self);
    }
    return (ULONG)count;
}

static HRESULT unsupported_dd(const char *method)
{
    shim_not_implemented(method, "not used by the original renderer path yet");
    return DDERR_UNSUPPORTED;
}

static HRESULT WINAPI dd_compact(IDirectDraw *self)
{
    (void)self;
    return DD_OK;
}

static HRESULT WINAPI dd_create_clipper(IDirectDraw *self, DWORD flags, LPDIRECTDRAWCLIPPER *out, IUnknown *outer)
{
    (void)self; (void)flags; (void)outer;
    if (out) *out = NULL;
    return unsupported_dd("IDirectDraw::CreateClipper");
}

static HRESULT WINAPI dd_create_palette(IDirectDraw *self, DWORD flags, LPPALETTEENTRY entries,
                                        LPDIRECTDRAWPALETTE *out, IUnknown *outer)
{
    (void)self; (void)outer;
    if (!out) return DDERR_INVALIDPARAMS;
    *out = NULL;
    if (!(flags & DDPCAPS_8BIT)) {
        shim_not_implemented("IDirectDraw::CreatePalette", "palettes smaller than 256 entries");
        return DDERR_UNSUPPORTED;
    }
    if (!g_shim.renderer) return DDERR_NOCOOPERATIVELEVELSET;
    ShimPalette *palette = calloc(1, sizeof *palette);
    if (!palette) return DDERR_OUTOFMEMORY;
    RRColor colors[256];
    memset(colors, 0, sizeof colors);
    if (entries) {
        memcpy(palette->entries, entries, sizeof palette->entries);
        for (int i = 0; i < 256; ++i) {
            colors[i].red = entries[i].peRed;
            colors[i].green = entries[i].peGreen;
            colors[i].blue = entries[i].peBlue;
            colors[i].alpha = 255;
        }
    }
    RRStatus status = g_shim.renderer_api->palette_create(g_shim.renderer, colors, &palette->palette);
    if (status != RR_OK) {
        free(palette);
        report_failure("IDirectDraw::CreatePalette", status);
        return status_to_hresult(status);
    }
    palette->iface.lpVtbl = &palette_vtbl;
    palette->references = 1;
    *out = &palette->iface;
    return DD_OK;
}

static HRESULT WINAPI dd_create_surface(IDirectDraw *self, LPDDSURFACEDESC desc, LPDIRECTDRAWSURFACE *out,
                                        IUnknown *outer)
{
    ShimDirectDraw *dd = dd_from(self);
    (void)outer;
    if (!desc || !out) return DDERR_INVALIDPARAMS;
    *out = NULL;
    if (!dd->mode_set || !g_shim.renderer) return DDERR_NOCOOPERATIVELEVELSET;
    DWORD caps = (desc->dwFlags & DDSD_CAPS) ? desc->ddsCaps.dwCaps : 0;
    HRESULT result = DD_OK;
    if (caps & DDSCAPS_PRIMARYSURFACE) {
        if (g_primary) return DDERR_PRIMARYSURFACEALREADYEXISTS;
        int backs = 0;
        if (caps & DDSCAPS_FLIP) {
            if (!(desc->dwFlags & DDSD_BACKBUFFERCOUNT) || !desc->dwBackBufferCount ||
                desc->dwBackBufferCount >= MAX_CHAIN) {
                return DDERR_INVALIDPARAMS;
            }
            backs = (int)desc->dwBackBufferCount;
        }
        ShimSurface *front = new_surface(dd->mode.format, dd->mode.width, dd->mode.height,
                                         caps | DDSCAPS_VISIBLE | DDSCAPS_FRONTBUFFER, &result);
        if (!front) return result;
        front->primary = true;
        front->front = front;
        if (backs) {
            front->chain[0] = front;
            front->chain_count = 1;
            for (int i = 0; i < backs; ++i) {
                DWORD back_caps = (i == 0 ? DDSCAPS_BACKBUFFER : 0) | DDSCAPS_FLIP | DDSCAPS_COMPLEX;
                ShimSurface *back = new_surface(dd->mode.format, dd->mode.width, dd->mode.height, back_caps, &result);
                if (!back) {
                    for (int j = 1; j < front->chain_count; ++j) destroy_surface(front->chain[j]);
                    destroy_surface(front);
                    return result;
                }
                back->front = front;
                back->references = 0;
                front->chain[front->chain_count++] = back;
            }
        }
        if (dd->mode.format == RR_PIXEL_INDEX8 && g_shim.twin_enabled) {
            bool attached = twin_attach(front);
            for (int i = 1; attached && i < front->chain_count; ++i) attached = twin_attach(front->chain[i]);
            if (!attached) {
                shim_log("full-color twin: out of memory, this race shows the 8-bit picture");
                for (int i = 0; i < (front->chain_count ? front->chain_count : 1); ++i) {
                    ShimSurface *member = front->chain_count ? front->chain[i] : front;
                    free(member->twin);
                    member->twin = NULL;
                }
            }
        }
        if (dd->mode.format == RR_PIXEL_INDEX8) {
            g_twin.race_frames = 0;
            g_twin.race_start_ms = GetTickCount64();
            g_twin.race_cpu_start = process_cpu_100ns();
            memset(&g_twin.race, 0, sizeof g_twin.race);
        }
        g_twin.tone_dirty = true;
        g_twin.has_reference = false;
        g_primary = front;
        InterlockedExchange(&g_display_dirty, 1);
        *out = &front->iface;
        shim_trace("CreateSurface primary %lux%lu, %d back buffers", dd->mode.width, dd->mode.height, backs);
        return DD_OK;
    }
    if (!(desc->dwFlags & DDSD_WIDTH) || !(desc->dwFlags & DDSD_HEIGHT) || !desc->dwWidth || !desc->dwHeight) {
        return DDERR_INVALIDPARAMS;
    }
    RRPixelFormat format = dd->mode.format;
    if ((desc->dwFlags & DDSD_PIXELFORMAT) && !format_from_pixel_format(&desc->ddpfPixelFormat, &format)) {
        shim_not_implemented("IDirectDraw::CreateSurface", "pixel formats other than 8-bit indexed, RGB555 and RGB565");
        return DDERR_INVALIDPIXELFORMAT;
    }
    if (caps & (DDSCAPS_OVERLAY | DDSCAPS_TEXTURE | DDSCAPS_ZBUFFER | DDSCAPS_3DDEVICE)) {
        shim_not_implemented("IDirectDraw::CreateSurface", "overlay, texture and 3D surfaces");
        return DDERR_UNSUPPORTED;
    }
    ShimSurface *surface = new_surface(format, desc->dwWidth, desc->dwHeight,
                                       caps ? caps : DDSCAPS_OFFSCREENPLAIN, &result);
    if (!surface) return result;
    *out = &surface->iface;
    return DD_OK;
}

static HRESULT WINAPI dd_duplicate_surface(IDirectDraw *self, LPDIRECTDRAWSURFACE src, LPDIRECTDRAWSURFACE *out)
{
    (void)self; (void)src;
    if (out) *out = NULL;
    return unsupported_dd("IDirectDraw::DuplicateSurface");
}

static HRESULT WINAPI dd_enum_display_modes(IDirectDraw *self, DWORD flags, LPDDSURFACEDESC desc, LPVOID context,
                                            LPDDENUMMODESCALLBACK callback)
{
    (void)self; (void)flags; (void)desc; (void)context; (void)callback;
    return unsupported_dd("IDirectDraw::EnumDisplayModes");
}

static HRESULT WINAPI dd_enum_surfaces(IDirectDraw *self, DWORD flags, LPDDSURFACEDESC desc, LPVOID context,
                                       LPDDENUMSURFACESCALLBACK callback)
{
    (void)self; (void)flags; (void)desc; (void)context; (void)callback;
    return unsupported_dd("IDirectDraw::EnumSurfaces");
}

static HRESULT WINAPI dd_flip_to_gdi(IDirectDraw *self)
{
    (void)self;
    return unsupported_dd("IDirectDraw::FlipToGDISurface");
}

static HRESULT WINAPI dd_get_caps(IDirectDraw *self, LPDDCAPS driver, LPDDCAPS hel)
{
    (void)self;
    DDCAPS *targets[2] = {driver, hel};
    for (int i = 0; i < 2; ++i) {
        DDCAPS *caps = targets[i];
        if (!caps) continue;
        DWORD size = caps->dwSize;
        if (size < sizeof(DWORD) || size > sizeof *caps) return DDERR_INVALIDPARAMS;
        memset(caps, 0, size);
        caps->dwSize = size;
        caps->dwCaps = DDCAPS_BLT | DDCAPS_BLTCOLORFILL | DDCAPS_COLORKEY | DDCAPS_PALETTE;
        caps->dwCKeyCaps = DDCKEYCAPS_SRCBLT;
        caps->dwPalCaps = DDPCAPS_8BIT | DDPCAPS_ALLOW256;
        caps->ddsCaps.dwCaps = DDSCAPS_BACKBUFFER | DDSCAPS_COMPLEX | DDSCAPS_FLIP | DDSCAPS_FRONTBUFFER |
                               DDSCAPS_OFFSCREENPLAIN | DDSCAPS_PALETTE | DDSCAPS_PRIMARYSURFACE |
                               DDSCAPS_SYSTEMMEMORY;
        if (caps == driver && size >= offsetof(DDCAPS, dwVidMemFree) + sizeof caps->dwVidMemFree) {
            caps->dwVidMemTotal = VIDEO_MEMORY_BYTES;
            caps->dwVidMemFree = VIDEO_MEMORY_BYTES;
        }
    }
    return DD_OK;
}

static HRESULT WINAPI dd_get_display_mode(IDirectDraw *self, LPDDSURFACEDESC desc)
{
    ShimDirectDraw *dd = dd_from(self);
    if (!desc) return DDERR_INVALIDPARAMS;
    if (!dd->mode_set) return DDERR_NOCOOPERATIVELEVELSET;
    memset(desc, 0, sizeof *desc);
    desc->dwSize = sizeof *desc;
    desc->dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
    desc->dwWidth = dd->mode.width;
    desc->dwHeight = dd->mode.height;
    describe_format(dd->mode.format, &desc->ddpfPixelFormat);
    return DD_OK;
}

static HRESULT WINAPI dd_get_fourcc(IDirectDraw *self, LPDWORD count, LPDWORD codes)
{
    (void)self; (void)codes;
    if (count) *count = 0;
    return DD_OK;
}

static HRESULT WINAPI dd_get_gdi_surface(IDirectDraw *self, LPDIRECTDRAWSURFACE *out)
{
    (void)self;
    if (out) *out = NULL;
    return DDERR_NOTFOUND;
}

static HRESULT WINAPI dd_get_monitor_frequency(IDirectDraw *self, LPDWORD frequency)
{
    (void)self; (void)frequency;
    return unsupported_dd("IDirectDraw::GetMonitorFrequency");
}

static HRESULT WINAPI dd_get_scan_line(IDirectDraw *self, LPDWORD line)
{
    (void)self; (void)line;
    return unsupported_dd("IDirectDraw::GetScanLine");
}

static HRESULT WINAPI dd_get_vblank_status(IDirectDraw *self, LPBOOL in_vblank)
{
    (void)self; (void)in_vblank;
    return unsupported_dd("IDirectDraw::GetVerticalBlankStatus");
}

static HRESULT WINAPI dd_initialize(IDirectDraw *self, GUID *guid)
{
    (void)self; (void)guid;
    return DDERR_ALREADYINITIALIZED;
}

static HRESULT WINAPI dd_restore_display_mode(IDirectDraw *self)
{
    (void)self;
    return DD_OK;
}

static HRESULT WINAPI dd_set_cooperative_level(IDirectDraw *self, HWND hwnd, DWORD flags)
{
    ShimDirectDraw *dd = dd_from(self);
    if (!shim_platform_window_for(hwnd)) {
        shim_log("SetCooperativeLevel: no SDL window backs %p", hwnd);
        return DDERR_INVALIDPARAMS;
    }
    dd->cooperative_window = hwnd;
    dd->cooperative_flags = flags;
    return DD_OK;
}

static HRESULT WINAPI dd_set_display_mode(IDirectDraw *self, DWORD width, DWORD height, DWORD bpp)
{
    ShimDirectDraw *dd = dd_from(self);
    if (!dd->cooperative_window) return DDERR_NOCOOPERATIVELEVELSET;
    RRRenderMode mode = {width, height, RR_PIXEL_INDEX8};
    if (bpp == 16) {
        mode.format = RR_PIXEL_RGB565;
    } else if (bpp != 8) {
        shim_not_implemented("IDirectDraw::SetDisplayMode", "depths other than 8 and 16 bits");
        return DDERR_INVALIDMODE;
    }
    RRStatus status;
    if (!g_shim.renderer) {
        status = g_shim.renderer_api->initialize(shim_platform_window_for(dd->cooperative_window), &mode,
                                                 &g_shim.renderer);
        if (status == RR_OK)
            status = g_shim.renderer_api->set_integer_scaling(g_shim.renderer, g_shim.display.integer_scaling);
        if (status == RR_OK) rr95_vsync_apply();
        if (status == RR_OK && g_shim.renderer_ready) {
            g_shim.renderer_ready(g_shim.renderer);
        }
    } else {
        status = g_shim.renderer_api->set_mode(g_shim.renderer, &mode);
    }
    if (status != RR_OK) {
        report_failure("IDirectDraw::SetDisplayMode", status);
        return DDERR_INVALIDMODE;
    }
    dd->mode = mode;
    dd->mode_set = true;
    shim_log("display mode %lux%lu, %lu bits per pixel", width, height, bpp);
    return DD_OK;
}

static HRESULT WINAPI dd_wait_vblank(IDirectDraw *self, DWORD flags, HANDLE event)
{
    (void)self; (void)flags; (void)event;
    return unsupported_dd("IDirectDraw::WaitForVerticalBlank");
}

HRESULT WINAPI DirectDrawCreate(GUID *guid, LPDIRECTDRAW *out, IUnknown *outer)
{
    (void)outer;
    if (!out) return DDERR_INVALIDPARAMS;
    *out = NULL;
    if (guid) {
        shim_not_implemented("DirectDrawCreate", "specific display drivers");
        return DDERR_INVALIDDIRECTDRAWGUID;
    }
    if (!display_lock_ready) {
        InitializeCriticalSection(&display_lock);
        display_lock_ready = true;
    }
    ShimDirectDraw *dd = calloc(1, sizeof *dd);
    if (!dd) return DDERR_OUTOFMEMORY;
    dd->iface.lpVtbl = &ddraw_vtbl;
    dd->references = 1;
    *out = &dd->iface;
    shim_log("DirectDrawCreate: DirectDraw runs on the renderer contract");
    return DD_OK;
}

static IDirectDrawVtbl ddraw_vtbl = {
    (void *)unknown_query, dd_add_ref, dd_release, dd_compact, dd_create_clipper, dd_create_palette,
    dd_create_surface, dd_duplicate_surface, dd_enum_display_modes, dd_enum_surfaces, dd_flip_to_gdi,
    dd_get_caps, dd_get_display_mode, dd_get_fourcc, dd_get_gdi_surface, dd_get_monitor_frequency,
    dd_get_scan_line, dd_get_vblank_status, dd_initialize, dd_restore_display_mode,
    dd_set_cooperative_level, dd_set_display_mode, dd_wait_vblank,
};

static IDirectDrawSurfaceVtbl surface_vtbl = {
    (void *)unknown_query, surface_add_ref, surface_release, surface_add_attached, surface_add_overlay_dirty,
    surface_blt, surface_blt_batch, surface_blt_fast, surface_delete_attached, surface_enum_attached,
    surface_enum_overlay, surface_flip, surface_get_attached, surface_get_blt_status, surface_get_caps,
    surface_get_clipper, surface_get_color_key, surface_get_dc, surface_get_flip_status,
    surface_get_overlay_position, surface_get_palette, surface_get_pixel_format, surface_get_desc,
    surface_initialize, surface_is_lost, surface_lock, surface_release_dc, surface_restore,
    surface_set_clipper, surface_set_color_key, surface_set_overlay_position, surface_set_palette,
    surface_unlock, surface_update_overlay, surface_update_overlay_display, surface_update_overlay_z,
};

static IDirectDrawPaletteVtbl palette_vtbl = {
    (void *)unknown_query, palette_add_ref, palette_release, palette_get_caps, palette_get_entries,
    palette_initialize, palette_set_entries,
};
