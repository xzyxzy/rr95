#include <SDL3/SDL.h>
#include <ddraw.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "../src/platform/sdl3/platform_sdl3.h"
#include "../src/shim/shim.h"
#include "../src/renderer/twin_target.h"

void rr95_vsync_apply(void) {}

ShimState g_shim;

static int failures;

#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                         \
        }                                                                       \
    } while (0)

enum { WIDTH = 32, HEIGHT = 16 };

void shim_log(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
}

void shim_trace(const char *format, ...)
{
    (void)format;
}

void shim_not_implemented(const char *function, const char *detail)
{
    fprintf(stderr, "not implemented: %s (%s)\n", function, detail);
}

RRWindow *shim_platform_window_for(HWND hwnd)
{
    (void)hwnd;
    return g_shim.window;
}

void shim_pump_platform_events(void)
{
}

static void fill(IDirectDrawSurface *surface, DWORD value)
{
    DDBLTFX fx;
    memset(&fx, 0, sizeof fx);
    fx.dwSize = sizeof fx;
    fx.dwFillColor = value;
    CHECK(IDirectDrawSurface_Blt(surface, NULL, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &fx) == DD_OK);
}

static BYTE pixel(IDirectDrawSurface *surface, int x, int y)
{
    DDSURFACEDESC desc;
    memset(&desc, 0, sizeof desc);
    desc.dwSize = sizeof desc;
    if (IDirectDrawSurface_Lock(surface, NULL, &desc, DDLOCK_WAIT, NULL) != DD_OK) {
        ++failures;
        return 0xee;
    }
    BYTE value = ((BYTE *)desc.lpSurface)[y * desc.lPitch + x];
    IDirectDrawSurface_Unlock(surface, desc.lpSurface);
    return value;
}

static Uint32 captured_pixel(const char *directory, unsigned index, int x, int y)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/frame_%04u.png", directory, index);
    SDL_Surface *image = SDL_LoadPNG(path);
    if (!image) {
        ++failures;
        return 0;
    }
    SDL_Surface *rgb = SDL_ConvertSurface(image, SDL_PIXELFORMAT_XRGB8888);
    SDL_DestroySurface(image);
    if (!rgb) {
        ++failures;
        return 0;
    }
    Uint32 value = ((Uint32 *)((Uint8 *)rgb->pixels + y * rgb->pitch))[x] & 0xffffff;
    SDL_DestroySurface(rgb);
    return value;
}

static void test_caps(IDirectDraw *dd)
{
    DDCAPS driver, hel;
    memset(&driver, 0, sizeof driver);
    memset(&hel, 0, sizeof hel);
    driver.dwSize = hel.dwSize = sizeof driver;
    CHECK(IDirectDraw_GetCaps(dd, &driver, &hel) == DD_OK);
    CHECK(driver.dwVidMemTotal > 0x100000);
    CHECK(hel.dwVidMemTotal == 0);
    CHECK(driver.dwCKeyCaps & DDCKEYCAPS_SRCBLT);
}

static void test_flip_chain(IDirectDraw *dd, IDirectDrawPalette *palette, const char *directory)
{
    DDSURFACEDESC desc;
    memset(&desc, 0, sizeof desc);
    desc.dwSize = sizeof desc;
    desc.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT;
    desc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX;
    desc.dwBackBufferCount = 2;
    IDirectDrawSurface *front = NULL, *back = NULL, *again = NULL;
    CHECK(IDirectDraw_CreateSurface(dd, &desc, &front, NULL) == DD_OK);
    if (!front) {
        return;
    }
    CHECK(IDirectDraw_CreateSurface(dd, &desc, &again, NULL) == DDERR_PRIMARYSURFACEALREADYEXISTS);
    DDSCAPS caps = {DDSCAPS_BACKBUFFER};
    CHECK(IDirectDrawSurface_GetAttachedSurface(front, &caps, &back) == DD_OK);
    CHECK(IDirectDrawSurface_SetPalette(front, palette) == DD_OK);

    fill(front, 10);
    fill(back, 11);
    CHECK(IDirectDrawSurface_Flip(front, NULL, DDFLIP_WAIT) == DD_OK);
    CHECK(pixel(front, 0, 0) == 11);
    fill(back, 12);
    CHECK(IDirectDrawSurface_Flip(front, NULL, DDFLIP_WAIT) == DD_OK);
    CHECK(pixel(front, 0, 0) == 12);
    CHECK(pixel(back, 0, 0) == 10);
    CHECK(IDirectDrawSurface_Flip(front, NULL, DDFLIP_WAIT) == DD_OK);
    CHECK(pixel(front, 0, 0) == 10);
    CHECK(pixel(back, 0, 0) == 11);

    IDirectDrawSurface *sprite = NULL;
    DDSURFACEDESC sprite_desc;
    memset(&sprite_desc, 0, sizeof sprite_desc);
    sprite_desc.dwSize = sizeof sprite_desc;
    sprite_desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT;
    sprite_desc.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN;
    sprite_desc.dwWidth = 4;
    sprite_desc.dwHeight = 4;
    CHECK(IDirectDraw_CreateSurface(dd, &sprite_desc, &sprite, NULL) == DD_OK);
    if (sprite) {
        fill(sprite, 10);
        RECT hole = {1, 1, 3, 3};
        DDBLTFX fx;
        memset(&fx, 0, sizeof fx);
        fx.dwSize = sizeof fx;
        fx.dwFillColor = 0;
        CHECK(IDirectDrawSurface_Blt(sprite, &hole, NULL, NULL, DDBLT_COLORFILL, &fx) == DD_OK);
        DDCOLORKEY key = {0, 0};
        CHECK(IDirectDrawSurface_SetColorKey(sprite, DDCKEY_SRCBLT, &key) == DD_OK);
        fill(back, 9);
        CHECK(IDirectDrawSurface_BltFast(back, 2, 2, sprite, NULL, DDBLTFAST_SRCCOLORKEY | DDBLTFAST_WAIT) == DD_OK);
        CHECK(pixel(back, 2, 2) == 10);
        CHECK(pixel(back, 3, 3) == 9);
        CHECK(pixel(back, 4, 4) == 9);
        CHECK(pixel(back, 5, 5) == 10);
        RECT target = {10, 2, 14, 6};
        CHECK(IDirectDrawSurface_Blt(back, &target, sprite, NULL, DDBLT_KEYSRC | DDBLT_WAIT, NULL) == DD_OK);
        CHECK(pixel(back, 10, 2) == 10);
        CHECK(pixel(back, 11, 3) == 9);
        RECT plain = {20, 2, 24, 6};
        CHECK(IDirectDrawSurface_Blt(back, &plain, sprite, NULL, DDBLT_WAIT, NULL) == DD_OK);
        CHECK(pixel(back, 21, 3) == 0);
        CHECK(IDirectDrawSurface_Release(sprite) == 0);
    }

    PALETTEENTRY entries[2] = {{0x12, 0x34, 0x56, 0}, {0xff, 0x80, 0x00, 0}};
    CHECK(IDirectDrawPalette_SetEntries(palette, 0, 9, 2, entries) == DD_OK);
    CHECK(IDirectDrawSurface_Flip(front, NULL, DDFLIP_WAIT) == DD_OK);
    CHECK(rr_renderer_sdl3_captured_frames(g_shim.renderer) >= 1);
    unsigned last = rr_renderer_sdl3_captured_frames(g_shim.renderer) - 1;
    CHECK(captured_pixel(directory, last, 3, 3) == 0x123456);
    CHECK(captured_pixel(directory, last, 2, 2) == 0xff8000);
    PALETTEENTRY darker[1] = {{0x01, 0x02, 0x03, 0}};
    CHECK(IDirectDrawPalette_SetEntries(palette, 0, 9, 1, darker) == DD_OK);
    shim_present_if_dirty();
    CHECK(rr_renderer_sdl3_captured_frames(g_shim.renderer) == last + 2);
    CHECK(captured_pixel(directory, last + 1, 3, 3) == 0x010203);
    PALETTEENTRY read[2];
    CHECK(IDirectDrawPalette_GetEntries(palette, 0, 9, 2, read) == DD_OK);
    CHECK(read[0].peRed == 1 && read[1].peGreen == 0x80);

    CHECK(IDirectDrawSurface_Release(back) == 0);
    CHECK(IDirectDrawSurface_Release(back) == 0);
    CHECK(IDirectDrawSurface_Release(front) == 0);
    CHECK(IDirectDraw_CreateSurface(dd, &desc, &again, NULL) == DD_OK);
    if (again) {
        CHECK(IDirectDrawSurface_Release(again) == 0);
    }
}

static ShimSurfaceChange last_change;
static unsigned changes;
static uint8_t last_written[64];

static void surface_change(const ShimSurfaceChange *change)
{
    last_change = *change;
    ++changes;
    size_t count = (size_t)(change->rect.right - change->rect.left) * (change->rect.bottom - change->rect.top);
    if (change->written && count <= sizeof last_written) {
        memcpy(last_written, change->written, count);
        last_change.written = last_written;
    }
}

static void test_notifications(IDirectDraw *dd)
{
    CHECK(IDirectDraw_SetDisplayMode(dd, 640, 480, 16) == DD_OK);
    DDSURFACEDESC desc = {.dwSize = sizeof desc, .dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT,
                         .dwWidth = 640, .dwHeight = 480, .ddsCaps = {DDSCAPS_OFFSCREENPLAIN}};
    IDirectDrawSurface *dst = NULL, *src = NULL;
    CHECK(IDirectDraw_CreateSurface(dd, &desc, &dst, NULL) == DD_OK);
    desc.dwWidth = desc.dwHeight = 4;
    CHECK(IDirectDraw_CreateSurface(dd, &desc, &src, NULL) == DD_OK);
    if (!dst || !src) return;
    g_shim.surface_hook = surface_change;
    fill(src, 0xf800);
    CHECK(last_change.event == SHIM_SURFACE_BLIT && last_change.source == NULL);
    CHECK(last_change.rect.right == 4 && last_change.rect.bottom == 4);
    RECT source = {-2, -1, 6, 5}, target = {-1, 2, 7, 8};
    CHECK(IDirectDrawSurface_Blt(dst, &target, src, &source, DDBLT_WAIT, NULL) == DD_OK);
    RECT expected = {1, 3, 5, 7}, from = {0, 0, 4, 4};
    CHECK(EqualRect(&last_change.rect, &expected) && EqualRect(&last_change.source_rect, &from));
    unsigned before = changes;
    RECT stretch = {0, 0, 8, 8};
    CHECK(IDirectDrawSurface_Blt(dst, &stretch, src, NULL, DDBLT_WAIT, NULL) == DDERR_UNSUPPORTED);
    CHECK(IDirectDrawSurface_Blt(dst, NULL, NULL, NULL, DDBLT_COLORFILL, NULL) == DDERR_INVALIDPARAMS);
    CHECK(changes == before);
    DDSURFACEDESC locked = {.dwSize = sizeof locked};
    CHECK(IDirectDrawSurface_Lock(src, NULL, &locked, DDLOCK_WAIT, NULL) == DD_OK);
    CHECK(last_change.event == SHIM_SURFACE_LOCK);
    before = changes;
    CHECK(IDirectDrawSurface_BltFast(dst, 0, 0, src, NULL, DDBLTFAST_WAIT) == DDERR_SURFACEBUSY);
    CHECK(changes == before);
    CHECK(IDirectDrawSurface_Unlock(src, NULL) == DD_OK);
    DDBLTFX fx = {.dwSize = sizeof fx, .dwFillColor = 0};
    RECT hole = {1, 1, 2, 2};
    CHECK(IDirectDrawSurface_Blt(src, &hole, NULL, NULL, DDBLT_COLORFILL, &fx) == DD_OK);
    DDCOLORKEY key = {0, 0};
    CHECK(IDirectDrawSurface_SetColorKey(src, DDCKEY_SRCBLT, &key) == DD_OK);
    CHECK(IDirectDrawSurface_BltFast(dst, 638, 478, src, NULL,
                                    DDBLTFAST_WAIT | DDBLTFAST_SRCCOLORKEY) == DD_OK);
    expected = (RECT){638, 478, 640, 480};
    from = (RECT){0, 0, 2, 2};
    CHECK(EqualRect(&last_change.rect, &expected) && EqualRect(&last_change.source_rect, &from));
    CHECK(last_change.flags == RR_BLIT_SOURCE_COLOR_KEY && last_change.written);
    CHECK(last_written[0] && last_written[1] && last_written[2] && !last_written[3]);
    before = changes;
    CHECK(IDirectDrawSurface_BltFast(dst, 640, 480, src, NULL, DDBLTFAST_WAIT) == DD_OK);
    CHECK(changes == before);
    fill(dst, 0xf800);
    CHECK(IDirectDrawSurface_Blt(dst, &hole, NULL, NULL, DDBLT_COLORFILL, &fx) == DD_OK);
    CHECK(IDirectDrawSurface_SetColorKey(dst, DDCKEY_SRCBLT, &key) == DD_OK);
    from = (RECT){0, 0, 4, 4};
    CHECK(IDirectDrawSurface_BltFast(dst, 1, 0, dst, &from,
                                    DDBLTFAST_WAIT | DDBLTFAST_SRCCOLORKEY) == DD_OK);
    CHECK(last_change.written && !last_written[5] && last_written[6]);
    CHECK(IDirectDrawSurface_Release(src) == 0);
    CHECK(last_change.event == SHIM_SURFACE_DESTROY && last_change.surface == src);
    CHECK(IDirectDrawSurface_Release(dst) == 0);
    CHECK(last_change.event == SHIM_SURFACE_DESTROY && last_change.surface == dst);
    g_shim.surface_hook = NULL;
}

static uint8_t twin_reference[1024];
static IDirectDrawSurface *twin_sky;

static const uint8_t *reference_hook(void)
{
    return twin_reference;
}

static uint8_t source_hook(void *source)
{
    return source == twin_sky ? RR_TWIN_TAG_SKY : RR_TWIN_TAG_HUD;
}

static uint32_t reference_color(uint8_t index)
{
    return (uint32_t)twin_reference[index * 4] << 16 | (uint32_t)twin_reference[index * 4 + 1] << 8 |
           twin_reference[index * 4 + 2];
}

/* The twin pixel behind x, y, read through the door target a lock publishes. */
static uint32_t twin_pixel(IDirectDrawSurface *surface, int x, int y)
{
    DDSURFACEDESC desc = {.dwSize = sizeof desc};
    if (IDirectDrawSurface_Lock(surface, NULL, &desc, DDLOCK_WAIT, NULL) != DD_OK) {
        ++failures;
        return 0xdeadbeef;
    }
    uint32_t *twin = rr_twin_at((BYTE *)desc.lpSurface + y * desc.lPitch + x);
    uint32_t value = twin ? *twin : 0xdeadbeef;
    IDirectDrawSurface_Unlock(surface, desc.lpSurface);
    return value;
}

static void set_palette_scaled(IDirectDrawPalette *palette, int shift, bool odd)
{
    PALETTEENTRY entries[256];
    for (int i = 0; i < 256; ++i)
        entries[i] = (PALETTEENTRY){(BYTE)(twin_reference[i * 4] >> shift), (BYTE)(twin_reference[i * 4 + 1] >> shift),
                                    (BYTE)(twin_reference[i * 4 + 2] >> shift), 0};
    if (odd) entries[7].peRed ^= 0x55;
    CHECK(IDirectDrawPalette_SetEntries(palette, 0, 0, 256, entries) == DD_OK);
}

static ShimTwinStats present_checked(IDirectDrawSurface *front)
{
    CHECK(IDirectDrawSurface_Flip(front, NULL, DDFLIP_WAIT) == DD_OK);
    ShimTwinStats stats;
    shim_twin_stats(&stats);
    return stats;
}

static void test_twin(IDirectDraw *dd)
{
    for (int i = 0; i < 256; ++i) {
        twin_reference[i * 4] = (BYTE)((i * 7 + 3) & 0xfc);
        twin_reference[i * 4 + 1] = (BYTE)(255 - i);
        twin_reference[i * 4 + 2] = (BYTE)(i * 13);
    }
    g_shim.twin_enabled = g_shim.twin_check = true;
    g_shim.twin_reference_hook = reference_hook;
    g_shim.twin_source_tag = source_hook;
    CHECK(IDirectDraw_SetDisplayMode(dd, WIDTH, HEIGHT, 8) == DD_OK);
    DDSURFACEDESC desc = {.dwSize = sizeof desc, .dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT, .dwBackBufferCount = 1,
                          .ddsCaps = {DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX}};
    IDirectDrawSurface *front = NULL, *back = NULL;
    IDirectDrawPalette *palette = NULL;
    CHECK(IDirectDraw_CreateSurface(dd, &desc, &front, NULL) == DD_OK);
    DDSCAPS caps = {DDSCAPS_BACKBUFFER};
    if (!front || IDirectDrawSurface_GetAttachedSurface(front, &caps, &back) != DD_OK) {
        ++failures;
        return;
    }
    PALETTEENTRY entries[256];
    memset(entries, 0, sizeof entries);
    CHECK(IDirectDraw_CreatePalette(dd, DDPCAPS_8BIT | DDPCAPS_ALLOW256, entries, &palette, NULL) == DD_OK);
    CHECK(IDirectDrawSurface_SetPalette(front, palette) == DD_OK);
    set_palette_scaled(palette, 0, false);

    /* Color fill door. */
    fill(back, 5);
    CHECK(twin_pixel(back, 0, 0) == (reference_color(5) | (uint32_t)RR_TWIN_TAG_FILL << 24));

    /* Lock publishes the target; a door write lands in the twin; unlock withdraws it. */
    DDSURFACEDESC locked = {.dwSize = sizeof locked};
    CHECK(IDirectDrawSurface_Lock(back, NULL, &locked, DDLOCK_WAIT, NULL) == DD_OK);
    CHECK(rr_twin_target.twin && rr_twin_target.base == locked.lpSurface && rr_twin_target.pitch == locked.lPitch);
    BYTE *pixel8 = (BYTE *)locked.lpSurface + 3 * locked.lPitch + 4;
    *pixel8 = 9;
    *rr_twin_at(pixel8) = RR_TWIN_PIXEL(rr_twin_target.lut, 9, RR_TWIN_TAG_RIDER);
    CHECK(IDirectDrawSurface_Unlock(back, NULL) == DD_OK);
    CHECK(rr_twin_target.twin == NULL);
    CHECK(twin_pixel(back, 4, 3) == (reference_color(9) | (uint32_t)RR_TWIN_TAG_RIDER << 24));

    /* Keyed blit from a sky strip, a plain blit from a dashboard surface, and a self blit. */
    DDSURFACEDESC strip = {.dwSize = sizeof strip, .dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT, .dwWidth = 6,
                           .dwHeight = 3, .ddsCaps = {DDSCAPS_OFFSCREENPLAIN}};
    IDirectDrawSurface *dash = NULL;
    CHECK(IDirectDraw_CreateSurface(dd, &strip, &twin_sky, NULL) == DD_OK);
    CHECK(IDirectDraw_CreateSurface(dd, &strip, &dash, NULL) == DD_OK);
    if (twin_sky && dash) {
        fill(twin_sky, 40);
        RECT hole = {2, 1, 4, 2};
        DDBLTFX fx = {.dwSize = sizeof fx, .dwFillColor = 0};
        CHECK(IDirectDrawSurface_Blt(twin_sky, &hole, NULL, NULL, DDBLT_COLORFILL, &fx) == DD_OK);
        DDCOLORKEY key = {0, 0};
        CHECK(IDirectDrawSurface_SetColorKey(twin_sky, DDCKEY_SRCBLT, &key) == DD_OK);
        CHECK(IDirectDrawSurface_BltFast(back, 10, 5, twin_sky, NULL, DDBLTFAST_SRCCOLORKEY | DDBLTFAST_WAIT) == DD_OK);
        CHECK(twin_pixel(back, 10, 5) == (reference_color(40) | (uint32_t)RR_TWIN_TAG_SKY << 24));
        CHECK(twin_pixel(back, 12, 6) == (reference_color(5) | (uint32_t)RR_TWIN_TAG_FILL << 24));
        fill(dash, 77);
        RECT to = {28, 12, 40, 20};
        CHECK(IDirectDrawSurface_Blt(back, &to, dash, NULL, DDBLT_WAIT, NULL) == DDERR_UNSUPPORTED);
        RECT from = {0, 0, 4, 4};
        CHECK(IDirectDrawSurface_BltFast(back, 28, 12, dash, &from, DDBLTFAST_WAIT) == DD_OK);
        CHECK(twin_pixel(back, 31, 14) == (reference_color(77) | (uint32_t)RR_TWIN_TAG_HUD << 24));
        CHECK(twin_pixel(back, 27, 14) == (reference_color(5) | (uint32_t)RR_TWIN_TAG_FILL << 24));
        RECT self = {8, 4, 16, 8};
        CHECK(IDirectDrawSurface_BltFast(back, 9, 5, back, &self, DDBLTFAST_WAIT) == DD_OK);
        CHECK(pixel(back, 11, 6) == 40 && pixel(back, 13, 7) == 5);
        CHECK(twin_pixel(back, 11, 6) == (reference_color(40) | (uint32_t)RR_TWIN_TAG_SKY << 24));
        CHECK(twin_pixel(back, 13, 7) == (reference_color(5) | (uint32_t)RR_TWIN_TAG_FILL << 24));
        CHECK(IDirectDrawSurface_Release(dash) == 0);
    }

    /* GDI text door: only pixels GDI changed take the text tag. */
    HDC dc = NULL;
    CHECK(IDirectDrawSurface_GetDC(back, &dc) == DD_OK);
    if (dc) {
        RECT box = {20, 1, 24, 3};
        HBRUSH brush = CreateSolidBrush(RGB(twin_reference[60 * 4], twin_reference[60 * 4 + 1], twin_reference[60 * 4 + 2]));
        FillRect(dc, &box, brush);
        DeleteObject(brush);
        CHECK(IDirectDrawSurface_ReleaseDC(back, dc) == DD_OK);
    }
    CHECK(pixel(back, 21, 2) == 60);
    CHECK(twin_pixel(back, 21, 2) == (reference_color(60) | (uint32_t)RR_TWIN_TAG_TEXT << 24));
    CHECK(twin_pixel(back, 25, 2) == (reference_color(5) | (uint32_t)RR_TWIN_TAG_FILL << 24));

    /* Every frame shown from the twin matches the 8-bit picture: full bright, dimmed, faded to black. */
    ShimTwinStats stats = present_checked(front);
    CHECK(stats.twin_frames == 1 && stats.checked_frames == 1 && stats.check.mismatched == 0);
    CHECK(stats.check.pixels == (uint64_t)WIDTH * HEIGHT);
    CHECK(twin_pixel(front, 21, 2) == (reference_color(60) | (uint32_t)RR_TWIN_TAG_TEXT << 24));
    set_palette_scaled(palette, 1, false);
    fill(back, 33);
    stats = present_checked(front);
    CHECK(stats.twin_frames == 2 && stats.toned_frames == 1 && stats.check.mismatched == 0);
    set_palette_scaled(palette, 8, false);
    stats = present_checked(front);
    CHECK(stats.twin_frames == 3 && stats.toned_frames == 2 && stats.check.mismatched == 0);

    /* A palette that is not a brightness step falls back to the 8-bit picture. */
    set_palette_scaled(palette, 0, true);
    stats = present_checked(front);
    CHECK(stats.twin_frames == 3 && stats.fallback_frames == 1);
    set_palette_scaled(palette, 0, false);

    /* A new reference resyncs both twins, tags kept. */
    for (int i = 0; i < 1024; ++i) twin_reference[i] ^= (BYTE)(i * 31);
    set_palette_scaled(palette, 0, false);
    stats = present_checked(front);
    CHECK(stats.twin_frames == 4 && stats.check.mismatched == 0);

    /* See-through shadows: the 8-bit side takes the table, the twin the 3DO blend, twice where two
     * overlap; a self blit carries them, and the check expects the blend at full bright and dimmed. */
    BYTE shade_table[256];
    for (int i = 0; i < 256; ++i) shade_table[i] = (BYTE)(i * 29 + 3);
    CHECK(IDirectDrawSurface_Lock(back, NULL, &locked, DDLOCK_WAIT, NULL) == DD_OK);
    CHECK(rr_twin_target.side != NULL);
    BYTE *shade_row = (BYTE *)locked.lpSurface + 10 * locked.lPitch;
    BYTE shade_under = shade_row[4];
    for (int x = 2; x < 10; ++x) {
        uint32_t *one = rr_twin_at(shade_row + x);
        rr_twin_shade_pixel(shade_row + x, shade_table, one, rr_twin_side_of(one));
    }
    for (int x = 4; x < 8; ++x) {
        uint32_t *one = rr_twin_at(shade_row + x);
        rr_twin_shade_pixel(shade_row + x, shade_table, one, rr_twin_side_of(one));
    }
    CHECK(IDirectDrawSurface_Unlock(back, NULL) == DD_OK);
    CHECK(pixel(back, 4, 10) == shade_table[shade_table[shade_under]]);
    CHECK(twin_pixel(back, 4, 10) ==
          (rr_twin_shade(rr_twin_shade(reference_color(shade_under))) | (uint32_t)RR_TWIN_TAG_SHADE << 24));
    RECT shade_from = {2, 10, 10, 11};
    CHECK(IDirectDrawSurface_BltFast(back, 20, 12, back, &shade_from, DDBLTFAST_WAIT) == DD_OK);
    CHECK(twin_pixel(back, 22, 12) == twin_pixel(back, 4, 10));
    ShimTwinStats shade_before = stats;
    stats = present_checked(front);
    CHECK(stats.check.mismatched == 0 && stats.check.shaded == shade_before.check.shaded + 16);
    CHECK(twin_pixel(front, 4, 10) ==
          (rr_twin_shade(rr_twin_shade(reference_color(shade_under))) | (uint32_t)RR_TWIN_TAG_SHADE << 24));
    set_palette_scaled(palette, 1, false);
    present_checked(front);
    stats = present_checked(front);
    CHECK(stats.toned_frames >= shade_before.toned_frames + 2);
    CHECK(stats.check.mismatched == 0 && stats.check.shaded == shade_before.check.shaded + 32);
    set_palette_scaled(palette, 0, false);
    stats = present_checked(front);
    CHECK(stats.check.mismatched == 0);

    /* A write that bypasses every door is caught with the tag of the pixel it hid, then a sync repairs it. */
    CHECK(IDirectDrawSurface_Lock(back, NULL, &locked, DDLOCK_WAIT, NULL) == DD_OK);
    BYTE *ghost = (BYTE *)locked.lpSurface + 7 * locked.lPitch + 30;
    uint8_t old = *ghost;
    *ghost = (BYTE)(old + 1);
    CHECK(IDirectDrawSurface_Unlock(back, NULL) == DD_OK);
    stats = present_checked(front);
    CHECK(stats.check.mismatched == 1 && stats.mismatched_frames == 1);
    CHECK(stats.check.first_x == 30 && stats.check.first_y == 7);
    CHECK(stats.check.by_tag[RR_TWIN_TAG_FILL] == 1);
    RECT row = {0, 7, WIDTH, 8};
    shim_twin_sync(front, &row, RR_TWIN_TAG_FRAME);
    CHECK(twin_pixel(front, 30, 7) == (reference_color((uint8_t)(old + 1)) | (uint32_t)RR_TWIN_TAG_FRAME << 24));
    CHECK(twin_pixel(front, 29, 7) == (reference_color(old) | (uint32_t)RR_TWIN_TAG_FILL << 24));

    if (twin_sky) CHECK(IDirectDrawSurface_Release(twin_sky) == 0);
    twin_sky = NULL;
    CHECK(IDirectDrawSurface_Release(back) == 0);
    CHECK(IDirectDrawSurface_Release(front) == 0);
    CHECK(IDirectDrawPalette_Release(palette) == 0);

    /* Switched off: no twin and the frame goes the 8-bit way. */
    g_shim.twin_enabled = false;
    CHECK(IDirectDraw_CreateSurface(dd, &desc, &front, NULL) == DD_OK);
    CHECK(IDirectDraw_CreatePalette(dd, DDPCAPS_8BIT | DDPCAPS_ALLOW256, entries, &palette, NULL) == DD_OK);
    if (front && palette) {
        CHECK(IDirectDrawSurface_SetPalette(front, palette) == DD_OK);
        CHECK(IDirectDrawSurface_GetAttachedSurface(front, &caps, &back) == DD_OK);
        DDSURFACEDESC off = {.dwSize = sizeof off};
        CHECK(IDirectDrawSurface_Lock(back, NULL, &off, DDLOCK_WAIT, NULL) == DD_OK);
        CHECK(rr_twin_target.twin == NULL);
        CHECK(IDirectDrawSurface_Unlock(back, NULL) == DD_OK);
        ShimTwinStats before;
        shim_twin_stats(&before);
        CHECK(IDirectDrawSurface_Flip(front, NULL, DDFLIP_WAIT) == DD_OK);
        shim_twin_stats(&stats);
        CHECK(stats.twin_frames == before.twin_frames && stats.fallback_frames == before.fallback_frames);
        CHECK(IDirectDrawSurface_Release(back) == 0);
        CHECK(IDirectDrawSurface_Release(front) == 0);
        CHECK(IDirectDrawPalette_Release(palette) == 0);
    }
    g_shim.twin_check = false;
    g_shim.twin_reference_hook = NULL;
    g_shim.twin_source_tag = NULL;
}

int main(int argc, char **argv)
{
    const char *directory = argc > 1 ? argv[1] : ".";
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    SDL_CreateDirectory(directory);
    g_shim.platform_api = rr_platform_sdl3();
    g_shim.renderer_api = rr_renderer_sdl3();
    g_shim.main_thread = GetCurrentThreadId();
    RRPlatformDesc platform_desc = {"data"};
    if (g_shim.platform_api->initialize(&platform_desc, &g_shim.platform) != RR_OK) {
        fprintf(stderr, "offscreen SDL3 platform failed to start\n");
        return 1;
    }
    RRWindowDesc window_desc = {"rr95 DirectDraw shim test", WIDTH, HEIGHT, 0};
    CHECK(g_shim.platform_api->window_create(g_shim.platform, &window_desc, &g_shim.window) == RR_OK);

    IDirectDraw *dd = NULL;
    CHECK(DirectDrawCreate(NULL, &dd, NULL) == DD_OK);
    if (!dd || !g_shim.window) {
        return 1;
    }
    test_caps(dd);
    CHECK(IDirectDraw_SetCooperativeLevel(dd, (HWND)(uintptr_t)0x410000, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN) == DD_OK);
    CHECK(IDirectDraw_SetDisplayMode(dd, WIDTH, HEIGHT, 8) == DD_OK);
    CHECK(g_shim.renderer != NULL);
    if (g_shim.renderer) {
        CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, directory, 16) == RR_OK);
        PALETTEENTRY initial[256];
        memset(initial, 0, sizeof initial);
        IDirectDrawPalette *palette = NULL;
        CHECK(IDirectDraw_CreatePalette(dd, DDPCAPS_8BIT | DDPCAPS_ALLOW256, initial, &palette, NULL) == DD_OK);
        if (palette) {
            test_flip_chain(dd, palette, directory);
            CHECK(IDirectDrawPalette_Release(palette) == 0);
        }
        test_notifications(dd);
        test_twin(dd);
        CHECK(g_shim.renderer_api->set_integer_scaling(g_shim.renderer, true) == RR_OK);
        CHECK(IDirectDraw_SetDisplayMode(dd, 640, 480, 8) == DD_OK);
        CHECK(IDirectDraw_SetDisplayMode(dd, 320, 240, 8) == DD_OK);
        RRWindowSettings window_size;
        CHECK(g_shim.platform_api->window_query(g_shim.window, &window_size) == RR_OK);
        CHECK(window_size.width == WIDTH && window_size.height == HEIGHT);
        g_shim.renderer_api->shutdown(g_shim.renderer);
    }
    IDirectDraw_Release(dd);
    g_shim.platform_api->window_destroy(g_shim.window);
    g_shim.platform_api->shutdown(g_shim.platform);
    if (failures) {
        fprintf(stderr, "%d DirectDraw shim checks failed\n", failures);
        return 1;
    }
    puts("DirectDraw shim checks passed");
    return 0;
}
