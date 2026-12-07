#include <SDL3/SDL.h>
#include <ddraw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/shim/shim.h"
#include "../src/platform/sdl3/platform_sdl3.h"
#include "../src/features/widescreen.h"
#include "../src/features/race_resolution.h"
#include "../src/compat/race_resolution_bridge.h"
#include "../src/features/full_color_pictures.h"
#include "../src/features/sharp_text.h"
#include "../src/settings/settings_schema.h"
#include "../src/settings/feature_flags.h"
#include "../src/compat/widescreen_bridge.h"
#include "../src/renderer/wide_layout.h"
#include "MENUINPUT.H"
#include "jpeg_fixture.h"

void rr95_vsync_apply(void) {}

ShimState g_shim;
LPDIRECTDRAWSURFACE g_pPrimarySurface, g_pMenuFrontSurface, g_pBackBuffer, g_pOverlaySurface;
LPDIRECTDRAWSURFACE g_pBackBufferDDSurface;
LPDIRECTDRAWPALETTE g_pScreenPalette;
int g_nViewWidth, g_nViewportBaseWidth, g_nViewHeight, g_dwScreenWidth, g_dwInsetY, g_nHorizonHalfWidth;
int g_dwInsetX, g_dwScreenHeight;
BYTE g_bHiRes, g_bInset, g_bBackBufferDDLocked;
int g_dwCurrentScreen = MENU_SCREEN_RESTROOM;
char g_pBackupBuffer[MAX_PATH] = "Test";
char g_szGamePath[256];

char InitResolution(void) { return 1; }
void LoadDashBackground(void) {}
void __fastcall ConfigureScaledViewport(int width, int height) { (void)width; (void)height; }
void shim_log(const char *format, ...) { (void)format; }
void shim_trace(const char *format, ...) { (void)format; }
void shim_not_implemented(const char *function, const char *detail) { (void)function; (void)detail; }
RRWindow *shim_platform_window_for(HWND hwnd) { (void)hwnd; return g_shim.window; }
void shim_pump_platform_events(void) {}

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static const RRRendererApi *real_renderer;
static RRRendererApi renderer_api;
static RRPlatformApi platform_api;
static const char *asset_root;
static RRPresentation last;
static HFONT font;
static RRSettings *settings;
static IDirectDraw *dd;

static const char *executable_directory(const RRPlatform *platform)
{
    (void)platform;
    return asset_root;
}

static RRStatus set_presentation(RRRenderer *renderer, const RRPresentation *presentation)
{
    last = *presentation;
    return real_renderer->set_presentation(renderer, presentation);
}

static IDirectDrawSurface *surface(bool primary)
{
    DDSURFACEDESC desc = {.dwSize = sizeof desc, .dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT,
        .dwWidth = 640, .dwHeight = 480, .ddsCaps = {primary ? DDSCAPS_PRIMARYSURFACE : DDSCAPS_OFFSCREENPLAIN}};
    IDirectDrawSurface *result = NULL;
    CHECK(IDirectDraw_CreateSurface(dd, &desc, &result, NULL) == DD_OK);
    return result;
}

static void fill(IDirectDrawSurface *target, const RECT *rect, DWORD color)
{
    DDBLTFX fx = {.dwSize = sizeof fx, .dwFillColor = color};
    CHECK(IDirectDrawSurface_Blt(target, (RECT *)rect, NULL, NULL, DDBLT_COLORFILL, &fx) == DD_OK);
}

static void restore(IDirectDrawSurface *source, const RECT *rect)
{
    CHECK(IDirectDrawSurface_BltFast(g_pPrimarySurface, rect ? rect->left : 0, rect ? rect->top : 0,
                                    source, (RECT *)rect, DDBLTFAST_WAIT) == DD_OK);
}

static void publish(void)
{
    CHECK(IDirectDrawSurface_BltFast(g_pMenuFrontSurface, 0, 0, g_pPrimarySurface, NULL, DDBLTFAST_WAIT) == DD_OK);
    g_shim.present_hook();
}

static void configure(const char *path, bool art, bool sharp)
{
    if (settings) CHECK(rr_settings_close(settings) == RR_OK);
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) {
        fprintf(file, "[Display]\nwidescreen = false\n[Features]\nmenu_art = %s\nsharp_text = %s\n",
                art ? "true" : "false", sharp ? "true" : "false");
        fclose(file);
    }
    CHECK(rr_settings_open(path, &settings) == RR_OK);
    CHECK(rr95_widescreen_startup(settings));
    CHECK(rr95_sharp_text_startup(settings));
    CHECK(rr95_sharp_text_enabled() == sharp);
    CHECK(rr95_sharp_text_select(!sharp) && rr95_sharp_text_enabled() != sharp);
    CHECK(rr95_sharp_text_select(sharp) && rr95_sharp_text_enabled() == sharp);
    memset(&last, 0, sizeof last);
    fill(g_pBackBuffer, NULL, 0);
    fill(g_pOverlaySurface, NULL, 0);
    restore(g_pBackBuffer, NULL);
}

static void draw_on(IDirectDrawSurface *target, const char *text, RECT rect, COLORREF color, UINT flags)
{
    HDC dc = NULL;
    CHECK(IDirectDrawSurface_GetDC(target, &dc) == DD_OK);
    if (!dc) return;
    HGDIOBJ old = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    DrawTextA(dc, text, -1, &rect, flags);
    SelectObject(dc, old);
    CHECK(IDirectDrawSurface_ReleaseDC(target, dc) == DD_OK);
}

static void draw(const char *text, RECT rect, COLORREF color, UINT flags)
{
    draw_on(g_pPrimarySurface, text, rect, color, flags);
}

static size_t colored_pixels(IDirectDrawSurface *target)
{
    RRSurface *backend = shim_ddraw_surface_backend(target);
    RRSurfaceMap map;
    CHECK(real_renderer->surface_map(backend, RR_MAP_READ, &map) == RR_OK);
    size_t count = 0;
    for (uint32_t y = 0; y < map.height; ++y) {
        const WORD *row = (const WORD *)((const BYTE *)map.pixels + y * map.pitch_bytes);
        for (uint32_t x = 0; x < map.width; ++x) count += row[x] != 0;
    }
    CHECK(real_renderer->surface_unmap(backend) == RR_OK);
    return count;
}

static void art_fixture(const char *folder, const char *name, uint32_t color, bool wide)
{
    char path[1100];
    snprintf(path, sizeof path, "%s/rr95data/%s/%s", asset_root, folder, name);
    SDL_Surface *image = SDL_CreateSurface(wide ? 1672 : 640, wide ? 941 : 480, SDL_PIXELFORMAT_XRGB8888);
    CHECK(image && SDL_FillSurfaceRect(image, NULL, color) && SDL_SavePNG(image, path));
    if (image) SDL_DestroySurface(image);
}

static void street_fixture(const char *name, uint32_t color, bool wide)
{
    art_fixture("IMAGES", name, color, wide);
}

static void remove_art_fixture(const char *folder, const char *name)
{
    char path[1100];
    snprintf(path, sizeof path, "%s/rr95data/%s/%s", asset_root, folder, name);
    CHECK(DeleteFileA(path));
}

static void remove_street_fixture(const char *name)
{
    remove_art_fixture("IMAGES", name);
}

static bool near_color(SDL_Surface *image, int x, int y, uint32_t expected)
{
    Uint8 r, g, b, a;
    if (!SDL_ReadSurfacePixel(image, x, y, &r, &g, &b, &a)) return false;
    return abs((int)r - (int)(expected >> 16 & 255)) <= 2 &&
           abs((int)g - (int)(expected >> 8 & 255)) <= 2 && abs((int)b - (int)(expected & 255)) <= 2;
}

static void street_scene(const char *name, const char *file, uint32_t color)
{
    strcpy(g_pBackupBuffer, name);
    restore(g_pBackBuffer, NULL);
    RECT panel = {0, 0, 229, 431};
    restore(g_pOverlaySurface, &panel);
    publish();
    if (file) {
        CHECK(last.art_path != NULL && rr95_menu_art_active());
        if (last.art_path) {
            size_t size = strlen(last.art_path), suffix = strlen(file);
            CHECK(size >= suffix && !_stricmp(last.art_path + size - suffix, file));
        }
    } else CHECK(last.art_path == NULL && !rr95_menu_art_active());
    RRRect rect;
    CHECK(real_renderer->menu_rect(g_shim.renderer, &last, &rect) == RR_OK);
    CHECK(real_renderer->present(g_shim.renderer, shim_ddraw_surface_backend(g_pMenuFrontSurface)) == RR_OK);
    uint32_t count = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    CHECK(count > 0);
    if (!count) return;
    char path[1100];
    snprintf(path, sizeof path, "%s/street-capture/frame_%04u.png", asset_root, (unsigned)count - 1);
    SDL_Surface *image = SDL_LoadPNG(path);
    CHECK(image != NULL);
    if (image) {
        CHECK(near_color(image, rect.x + 350 * rect.width / 640, rect.y + 220 * rect.height / 480, color));
        uint32_t dim = ((color >> 16 & 255) / 2 << 16) | ((color >> 8 & 255) / 2 << 8) | ((color & 255) / 2);
        CHECK(near_color(image, rect.x + 100 * rect.width / 640, rect.y + 100 * rect.height / 480, dim));
        if (!rr95_widescreen_enabled()) {
            CHECK(rect.x == (image->w - (int)rect.width) / 2);
            CHECK(abs((int)rect.width * 3 - (int)rect.height * 4) <= 4);
            if (rect.x > 0) {
                CHECK(near_color(image, rect.x - 1, image->h / 2, 0));
                CHECK(near_color(image, rect.x + rect.width, image->h / 2, 0));
            }
        }
        SDL_DestroySurface(image);
    }
}

static void test_street_art(const char *path)
{
    configure(path, true, false);
    g_dwCurrentScreen = MENU_SCREEN_STREET;
    char folder[1100];
    snprintf(folder, sizeof folder, "%s/rr95data/IMAGES/Street", asset_root);
    CHECK(SDL_CreateDirectory(folder));
    street_fixture("STREET-wide.png", 0x2040e0, true);
    street_fixture("Street/Klub-lit.png", 0xe04020, true);
    street_fixture("Street/Olley-lit.png", 0x20e040, true);
    snprintf(folder, sizeof folder, "%s/street-capture", asset_root);
    CHECK(SDL_CreateDirectory(folder));
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, 100) == RR_OK);
    CHECK(rr95_widescreen_select(true));
    for (int size = 0; size < 2; ++size) {
        CHECK(platform_api.window_set_size(g_shim.window, size ? 1000 : 960, size ? 700 : 720) == RR_OK);
        street_scene("Street", "Street-wide.png", 0x2040e0);
        street_scene("Street/Klub", "Street\\Klub-lit.png", 0xe04020);
        street_scene("Street/Olley", "Street\\Olley-lit.png", 0x20e040);
        street_scene("Street/Home", "Street-wide.png", 0x2040e0);
        street_scene("street\\klub", "Street\\Klub-lit.png", 0xe04020);
        street_scene("STREET\\OLLEY", "Street\\Olley-lit.png", 0x20e040);
    }
    char legacy[1100];
    snprintf(legacy, sizeof legacy, "%s/rr95data/hq/Street", asset_root);
    CHECK(SDL_CreateDirectory(legacy));
    art_fixture("hq", "Street/Klub-lit.png", 0x808020, true);
    street_scene("Street/Klub", "IMAGES\\Street\\Klub-lit.png", 0xe04020);
    street_scene("Street/Home", "IMAGES\\Street-wide.png", 0x2040e0);
    remove_street_fixture("Street/Klub-lit.png");
    street_scene("Street/Klub", "hq\\Street\\Klub-lit.png", 0x808020);
    street_fixture("Street/Klub-lit.png", 0xe04020, true);
    remove_art_fixture("hq", "Street/Klub-lit.png");
    CHECK(SDL_RemovePath(legacy));
    street_fixture("Street/Klub.png", 0xc040c0, false);
    street_fixture("Street/Klub-wide.png", 0x40c0c0, true);
    street_scene("Street/Home", "Street-wide.png", 0x2040e0);
    street_scene("Street/Klub", "Street\\Klub-wide.png", 0x40c0c0);
    CHECK(rr95_widescreen_select(false));
    street_scene("Street/Klub", "Street\\Klub-lit.png", 0xe04020);
    street_scene("Street/Home", "Street-wide.png", 0x2040e0);
    street_fixture("Street.png", 0xc0c040, false);
    street_scene("Street", "Street.png", 0xc0c040);
    street_scene("Street/Home", "Street.png", 0xc0c040);
    CHECK(rr95_widescreen_select(true));
    street_scene("Street/Home", "Street-wide.png", 0x2040e0);
    remove_street_fixture("Street/Klub-wide.png");
    remove_street_fixture("Street/Klub-lit.png");
    street_scene("Street/Klub", "Street\\Klub.png", 0xc040c0);
    remove_street_fixture("Street/Klub.png");
    street_scene("Street/Home", "Street-wide.png", 0x2040e0);
    street_scene("Street/Klub", "Street-wide.png", 0x2040e0);
    CHECK(rr95_menu_art_select(false));
    street_scene("Street/Olley", NULL, 0);
    CHECK(rr95_menu_art_select(true));
    street_scene("Street/Olley", "Street\\Olley-lit.png", 0x20e040);
    street_scene("Postcard/Klub", NULL, 0);
    remove_street_fixture("Street/Olley-lit.png");
    remove_street_fixture("STREET-wide.png");
    remove_street_fixture("Street.png");
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, 0) == RR_OK);
    uint32_t count = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    for (uint32_t i = 0; i < count; ++i) {
        char capture[1200];
        snprintf(capture, sizeof capture, "%s/frame_%04u.png", folder, (unsigned)i);
        CHECK(DeleteFileA(capture));
    }
    CHECK(SDL_RemovePath(folder));
    snprintf(folder, sizeof folder, "%s/rr95data/IMAGES/Street", asset_root);
    CHECK(SDL_RemovePath(folder));
    strcpy(g_pBackupBuffer, "Test");
    g_dwCurrentScreen = MENU_SCREEN_RESTROOM;
    CHECK(platform_api.window_set_size(g_shim.window, 960, 720) == RR_OK);
}

static void test_postcard_art(const char *path)
{
    configure(path, true, false);
    g_dwCurrentScreen = MENU_SCREEN_TRACKS;
    char folder[1100], file[1200];
    snprintf(folder, sizeof folder, "%s/rr95data/IMAGES/Postcard", asset_root);
    CHECK(SDL_CreateDirectory(folder));
    const char *names[] = {"POSTCARD-wide.png", "Postcard/City-wide.png", "Postcard/QCity-wide.png"};
    const uint32_t colors[] = {0xc08020, 0x2040e0, 0xe04020};
    for (int i = 0; i < 3; ++i) {
        snprintf(file, sizeof file, "%s/rr95data/IMAGES/%s", asset_root, names[i]);
        SDL_Surface *image = SDL_CreateSurface(i ? 992 : 680, 941, SDL_PIXELFORMAT_XRGB8888);
        CHECK(image && SDL_FillSurfaceRect(image, NULL, colors[i]) && SDL_SavePNG(image, file));
        SDL_DestroySurface(image);
    }
    snprintf(folder, sizeof folder, "%s/postcard-capture", asset_root);
    CHECK(SDL_CreateDirectory(folder));
    uint32_t first = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, first + 20) == RR_OK);
    for (int wide = 0; wide < 2; ++wide) {
        CHECK(rr95_widescreen_select(wide != 0));
        CHECK(platform_api.window_set_size(g_shim.window, wide ? 1280 : 960, 720) == RR_OK);
        for (int art = 0; art < 2; ++art) for (int scene = 1; scene < 3; ++scene) {
            CHECK(rr95_menu_art_select(art != 0));
            strcpy(g_pBackupBuffer, scene == 1 ? "Postcard/City" : "Postcard/QCity");
            restore(g_pBackBuffer, NULL);
            RECT panel = {0, 0, 229, 431};
            restore(g_pOverlaySurface, &panel);
            publish();
            CHECK(rr95_menu_art_active() == (art != 0));
            RRRect rect;
            CHECK(real_renderer->menu_rect(g_shim.renderer, &last, &rect) == RR_OK);
            CHECK(real_renderer->present(g_shim.renderer, shim_ddraw_surface_backend(g_pMenuFrontSurface)) == RR_OK);
            uint32_t count = rr_renderer_sdl3_captured_frames(g_shim.renderer);
            snprintf(file, sizeof file, "%s/frame_%04u.png", folder, (unsigned)count - 1);
            SDL_Surface *image = SDL_LoadPNG(file);
            CHECK(image != NULL);
            if (image) {
                CHECK(near_color(image, rect.x + 100 * rect.width / 640, rect.y + 100 * rect.height / 480,
                                 art ? 0x604010 : 0));
                CHECK(near_color(image, rect.x + 500 * rect.width / 640, rect.y + 200 * rect.height / 480,
                                 art ? colors[scene] : 0));
                SDL_DestroySurface(image);
            }
        }
    }
    uint32_t count = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, 0) == RR_OK);
    for (uint32_t i = first; i < count; ++i) {
        snprintf(file, sizeof file, "%s/frame_%04u.png", folder, (unsigned)i);
        CHECK(DeleteFileA(file));
    }
    CHECK(SDL_RemovePath(folder));
    for (int i = 0; i < 3; ++i) remove_art_fixture("IMAGES", names[i]);
    snprintf(folder, sizeof folder, "%s/rr95data/IMAGES/Postcard", asset_root);
    CHECK(SDL_RemovePath(folder));
    strcpy(g_pBackupBuffer, "Test");
    g_dwCurrentScreen = MENU_SCREEN_RESTROOM;
    CHECK(platform_api.window_set_size(g_shim.window, 960, 720) == RR_OK);
}

static void test_street_regions(const char *path)
{
    configure(path, true, false);
    g_dwCurrentScreen = MENU_SCREEN_STREET;
    char folder[1100], file[1200];
    snprintf(folder, sizeof folder, "%s/rr95data/IMAGES/Street", asset_root);
    CHECK(SDL_CreateDirectory(folder));
    street_fixture("STREET-wide.png", 0x2040e0, true);
    const char *names[] = {"Street/Klub-lit.png", "Street/Olley-lit.png"};
    const char *metadata[] = {"RR95_REGION 1 555 518 1672 941\n", "RR95_REGION 1 875 521 1672 941\n"};
    const uint32_t colors[] = {0xe04020, 0x20e040};
    for (int i = 0; i < 2; ++i) {
        snprintf(file, sizeof file, "%s/rr95data/IMAGES/%s", asset_root, names[i]);
        SDL_Surface *image = SDL_CreateSurface(i ? 102 : 114, i ? 306 : 138, SDL_PIXELFORMAT_XRGB8888);
        CHECK(image && SDL_FillSurfaceRect(image, NULL, colors[i]) && SDL_SavePNG(image, file));
        SDL_DestroySurface(image);
        snprintf(file, sizeof file, "%s/rr95data/IMAGES/Street/%s-lit.rect", asset_root, i ? "Olley" : "Klub");
        FILE *rect = fopen(file, "wb");
        CHECK(rect != NULL);
        if (rect) { fputs(metadata[i], rect); fclose(rect); }
    }
    snprintf(folder, sizeof folder, "%s/street-region-capture", asset_root);
    CHECK(SDL_CreateDirectory(folder));
    uint32_t first = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, first + 24) == RR_OK);
    const char *scenes[] = {"Street/Home", "Street/Klub", "Street/Olley", "Street/Home"};
    for (int wide = 0; wide < 2; ++wide) {
        CHECK(rr95_widescreen_select(wide != 0));
        CHECK(platform_api.window_set_size(g_shim.window, wide ? 1280 : 960, 720) == RR_OK);
        for (int art = 0; art < 2; ++art) for (int scene = 0; scene < 4; ++scene) {
            CHECK(rr95_menu_art_select(art != 0));
            strcpy(g_pBackupBuffer, scenes[scene]);
            restore(g_pBackBuffer, NULL);
            publish();
            CHECK(real_renderer->present(g_shim.renderer, shim_ddraw_surface_backend(g_pMenuFrontSurface)) == RR_OK);
            uint32_t count = rr_renderer_sdl3_captured_frames(g_shim.renderer);
            snprintf(file, sizeof file, "%s/frame_%04u.png", folder, (unsigned)count - 1);
            SDL_Surface *image = SDL_LoadPNG(file);
            CHECK(image != NULL);
            if (image) {
                double scale = image->h / 941.0, left = (image->w - 1672 * scale) / 2;
                CHECK(near_color(image, (int)(left + 610 * scale), (int)(580 * scale),
                                 !art ? 0 : scene == 1 ? colors[0] : 0x2040e0));
                CHECK(near_color(image, (int)(left + 925 * scale), (int)(650 * scale),
                                 !art ? 0 : scene == 2 ? colors[1] : 0x2040e0));
                SDL_DestroySurface(image);
            }
        }
    }
    uint32_t count = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, 0) == RR_OK);
    for (uint32_t i = first; i < count; ++i) {
        snprintf(file, sizeof file, "%s/frame_%04u.png", folder, (unsigned)i);
        CHECK(DeleteFileA(file));
    }
    CHECK(SDL_RemovePath(folder));
    remove_street_fixture("STREET-wide.png");
    for (int i = 0; i < 2; ++i) {
        remove_street_fixture(names[i]);
        snprintf(file, sizeof file, "%s/rr95data/IMAGES/Street/%s-lit.rect", asset_root, i ? "Olley" : "Klub");
        CHECK(DeleteFileA(file));
    }
    snprintf(folder, sizeof folder, "%s/rr95data/IMAGES/Street", asset_root);
    CHECK(SDL_RemovePath(folder));
    strcpy(g_pBackupBuffer, "Test");
    g_dwCurrentScreen = MENU_SCREEN_RESTROOM;
    CHECK(platform_api.window_set_size(g_shim.window, 960, 720) == RR_OK);
}

static void test_menu_art_switch(const char *path)
{
    char folder[1100];
    snprintf(folder, sizeof folder, "%s/rr95data/IMAGES/Street", asset_root);
    CHECK(SDL_CreateDirectory(folder));
    street_fixture("STREET-wide.png", 0x2040e0, true);
    street_fixture("Street/Klub-lit.png", 0xe04020, true);
    street_fixture("Street/Olley-lit.png", 0x20e040, true);
    snprintf(folder, sizeof folder, "%s/street-capture", asset_root);
    CHECK(SDL_CreateDirectory(folder));
    uint32_t first_capture = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, first_capture + 100) == RR_OK);
    street_fixture("HQ-wide.png", 0x40c0e0, true);
    g_dwCurrentScreen = MENU_SCREEN_STREET;
    const char *names[] = {"Street/Klub", "Street/Olley"};
    const char *files[] = {"Street\\Klub-lit.png", "Street\\Olley-lit.png"};
    const uint32_t colors[] = {0xe04020, 0x20e040};
    for (int sharp = 0; sharp < 2; ++sharp) for (int wide = 0; wide < 2; ++wide) {
        configure(path, false, sharp != 0);
        CHECK(rr95_widescreen_select(wide != 0));
        street_scene("HQ", NULL, 0);
        street_scene("Street", NULL, 0);
        street_scene("Street/Home", NULL, 0);
        street_scene("Street/Klub", NULL, 0);
        street_scene("Street/Olley", NULL, 0);
        CHECK(rr95_menu_art_select(true));
        street_scene("HQ", "HQ-wide.png", 0x40c0e0);
        street_scene("Street", "Street-wide.png", 0x2040e0);
        street_scene("Street/Home", "Street-wide.png", 0x2040e0);
        CHECK(rr95_menu_art_select(false));
        street_scene("HQ", NULL, 0);
        for (unsigned i = 0; i < sizeof names / sizeof *names; ++i) {
            CHECK(rr95_menu_art_select(true));
            street_scene(names[i], files[i], colors[i]);
            CHECK(rr95_menu_art_select(false));
            street_scene(names[i], NULL, 0);
            CHECK(!rr95_menu_art_enabled());
            CHECK(rr95_widescreen_startup(settings));
            CHECK(!rr95_menu_art_enabled());
            street_scene(names[i], NULL, 0);
            CHECK(rr95_menu_art_select(true));
            street_scene(names[i], files[i], colors[i]);
            CHECK(rr95_menu_art_select(false));
        }
    }
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, 0) == RR_OK);
    uint32_t count = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    for (uint32_t i = first_capture; i < count; ++i) {
        char capture[1200];
        snprintf(capture, sizeof capture, "%s/frame_%04u.png", folder, (unsigned)i);
        CHECK(DeleteFileA(capture));
    }
    CHECK(SDL_RemovePath(folder));
    remove_street_fixture("STREET-wide.png");
    remove_street_fixture("HQ-wide.png");
    remove_street_fixture("Street/Klub-lit.png");
    remove_street_fixture("Street/Olley-lit.png");
    snprintf(folder, sizeof folder, "%s/rr95data/IMAGES/Street", asset_root);
    CHECK(SDL_RemovePath(folder));
}

static void test_backdrop(const char *path)
{
    configure(path, true, false);
    RECT panel = {0, 0, 229, 431}, help = {316, 122, 607, 191};
    restore(g_pOverlaySurface, &panel);
    restore(g_pOverlaySurface, &help);
    publish();
    CHECK(last.art_backdrop != NULL);
    if (!last.art_backdrop) return;
    for (int y = 0; y < 480; ++y)
        for (int x = 0; x < 640; ++x) {
            POINT p = {x, y};
            int expected = PtInRect(&panel, p) || PtInRect(&help, p) ?
                           RR_MENU_BACKDROP_DIMMED : RR_MENU_BACKDROP_ORIGINAL;
            CHECK(last.art_backdrop[y * 640 + x] == expected);
        }

    RECT erase = {223, 421, 229, 431};
    restore(g_pBackBuffer, &erase);
    publish();
    CHECK(last.art_backdrop[430 * 640 + 228] == RR_MENU_BACKDROP_ORIGINAL);
    CHECK(last.art_backdrop[420 * 640 + 228] == RR_MENU_BACKDROP_DIMMED);
    CHECK(last.art_backdrop[430 * 640 + 222] == RR_MENU_BACKDROP_DIMMED);

    RECT source = {220, 420, 231, 433};
    CHECK(IDirectDrawSurface_BltFast(g_pMenuFrontSurface, 600, 460, g_pPrimarySurface, &source, DDBLTFAST_WAIT) == DD_OK);
    g_shim.present_hook();
    CHECK(last.art_backdrop[460 * 640 + 600] == RR_MENU_BACKDROP_DIMMED);
    CHECK(last.art_backdrop[470 * 640 + 608] == RR_MENU_BACKDROP_ORIGINAL);

    uint8_t copied[11 * 13];
    for (int y = 0; y < 13; ++y) for (int x = 0; x < 11; ++x)
        copied[y * 11 + x] = last.art_backdrop[(420 + y) * 640 + 220 + x];
    CHECK(IDirectDrawSurface_BltFast(g_pPrimarySurface, 221, 421, g_pPrimarySurface, &source, DDBLTFAST_WAIT) == DD_OK);
    publish();
    for (int y = 0; y < 13; ++y) for (int x = 0; x < 11; ++x)
        CHECK(last.art_backdrop[(421 + y) * 640 + 221 + x] == copied[y * 11 + x]);

    fill(g_pBackBuffer, NULL, 0x8410);
    RECT hole = {10, 10, 12, 12};
    fill(g_pBackBuffer, &hole, 0);
    DDCOLORKEY key = {0, 0};
    CHECK(IDirectDrawSurface_SetColorKey(g_pBackBuffer, DDCKEY_SRCBLT, &key) == DD_OK);
    RECT keyed = {8, 8, 14, 14};
    CHECK(IDirectDrawSurface_BltFast(g_pPrimarySurface, 8, 8, g_pBackBuffer, &keyed,
                                    DDBLTFAST_WAIT | DDBLTFAST_SRCCOLORKEY) == DD_OK);
    publish();
    CHECK(last.art_backdrop[8 * 640 + 8] == RR_MENU_BACKDROP_ORIGINAL);
    CHECK(last.art_backdrop[10 * 640 + 10] == RR_MENU_BACKDROP_DIMMED);
    CHECK(last.art_backdrop[11 * 640 + 11] == RR_MENU_BACKDROP_DIMMED);

    RECT lock = {20, 20, 23, 24};
    DDSURFACEDESC desc = {.dwSize = sizeof desc};
    CHECK(IDirectDrawSurface_Lock(g_pPrimarySurface, &lock, &desc, DDLOCK_WAIT, NULL) == DD_OK);
    CHECK(IDirectDrawSurface_Unlock(g_pPrimarySurface, NULL) == DD_OK);
    publish();
    CHECK(last.art_backdrop[20 * 640 + 20] == RR_MENU_BACKDROP_UNKNOWN);
    CHECK(last.art_backdrop[20 * 640 + 19] == RR_MENU_BACKDROP_DIMMED);

    CHECK(IDirectDrawSurface_Release(g_pPrimarySurface) == 0);
    g_pPrimarySurface = surface(false);
    fill(g_pPrimarySurface, NULL, 0);
    publish();
    CHECK(last.art_backdrop[20 * 640 + 19] == RR_MENU_BACKDROP_FILLED);
    restore(g_pBackBuffer, NULL);
    publish();
    CHECK(last.art_backdrop[20 * 640 + 19] == RR_MENU_BACKDROP_ORIGINAL);

    RECT filled = {20, 20, 31, 33};
    fill(g_pPrimarySurface, &filled, 0);
    publish();
    CHECK(last.art_backdrop[20 * 640 + 20] == RR_MENU_BACKDROP_FILLED);
    CHECK(last.art_backdrop[20 * 640 + 19] == RR_MENU_BACKDROP_ORIGINAL);
    CHECK(IDirectDrawSurface_BltFast(g_pPrimarySurface, 21, 21, g_pPrimarySurface, &filled, DDBLTFAST_WAIT) == DD_OK);
    publish();
    CHECK(last.art_backdrop[33 * 640 + 31] == RR_MENU_BACKDROP_FILLED);
    CHECK(last.art_backdrop[34 * 640 + 31] == RR_MENU_BACKDROP_ORIGINAL);
    CHECK(IDirectDrawSurface_BltFast(g_pMenuFrontSurface, 635, 477, g_pPrimarySurface, &filled, DDBLTFAST_WAIT) == DD_OK);
    g_shim.present_hook();
    CHECK(last.art_backdrop[479 * 640 + 639] == RR_MENU_BACKDROP_FILLED);
    CHECK(last.art_backdrop[476 * 640 + 639] == RR_MENU_BACKDROP_ORIGINAL);
    fill(g_pMenuFrontSurface, NULL, 0);
    g_shim.present_hook();
    CHECK(last.art_backdrop[0] == RR_MENU_BACKDROP_FILLED);
    CHECK(last.art_backdrop[479 * 640 + 639] == RR_MENU_BACKDROP_FILLED);
    restore(g_pBackBuffer, NULL);
    publish();
    CHECK(last.art_backdrop[0] == RR_MENU_BACKDROP_ORIGINAL);
    CHECK(last.art_backdrop[479 * 640 + 639] == RR_MENU_BACKDROP_ORIGINAL);
}

static void glyph_box(void *context, const RRRect *rect, uint32_t glyph)
{
    (void)glyph;
    HDC dc = context;
    RECT box = {rect->x,rect->y,rect->x+(LONG)rect->width,rect->y+(LONG)rect->height};
    HBRUSH brush = CreateSolidBrush(GetTextColor(dc));
    CHECK(brush != NULL);
    if (brush) { FillRect(dc,&box,brush); DeleteObject(brush); }
}
static void test_glyph_capture(const char *path)
{
    configure(path,false,true);
    HDC dc = NULL;
    CHECK(IDirectDrawSurface_GetDC(g_pPrimarySurface,&dc) == DD_OK);
    RRRect glyph = {30,40,60,28};
    rr95_sharp_text_glyph(dc,&glyph,7,RGB(0,255,0),glyph_box);
    CHECK(IDirectDrawSurface_ReleaseDC(g_pPrimarySurface,dc) == DD_OK);
    CHECK(colored_pixels(g_pPrimarySurface) == 0);
    publish();
    CHECK(last.text_pixels && !last.text_native);
    if (last.text_pixels) CHECK(last.text_pixels[65 * last.text_width + 50] == 0xff00ff00);
    RECT erase = {30,40,90,68};
    restore(g_pBackBuffer,&erase);
    publish();
    CHECK(!last.text_pixels && !rr95_sharp_text_wanted());
    configure(path,false,false);
    CHECK(IDirectDrawSurface_GetDC(g_pPrimarySurface,&dc) == DD_OK);
    rr95_sharp_text_glyph(dc,&glyph,7,RGB(0,255,0),glyph_box);
    CHECK(IDirectDrawSurface_ReleaseDC(g_pPrimarySurface,dc) == DD_OK);
    publish();
    CHECK(colored_pixels(g_pPrimarySurface) > 0 && !last.text_pixels);
}

static void test_mixer_outline_capture(const char *path)
{
    for (int art = 0; art < 2; ++art) for (int sharp = 0; sharp < 2; ++sharp) {
        configure(path, art != 0, sharp != 0);
        publish();
        HDC dc = NULL;
        CHECK(IDirectDrawSurface_GetDC(g_pPrimarySurface, &dc) == DD_OK);
        const RRRect parts[] = {{30, 40, 116, 12}, {31, 41, 114, 10}, {60, 35, 6, 22}, {61, 36, 4, 20},
                                {200, 40, 14, 14}, {202, 42, 10, 10}};
        const COLORREF colors[] = {0, RGB(64, 64, 64), 0, RGB(255, 255, 255), 0, RGB(64, 64, 64)};
        for (unsigned i = 0; i < sizeof parts / sizeof parts[0]; ++i)
            rr95_sharp_text_glyph(dc, &parts[i], 0, colors[i], glyph_box);
        CHECK(IDirectDrawSurface_ReleaseDC(g_pPrimarySurface, dc) == DD_OK);
        publish();
        if (art || sharp) {
            CHECK(last.text_pixels != NULL);
            if (last.text_pixels) {
                const POINT samples[] = {{40, 40}, {40, 43}, {60, 38}, {62, 38}, {200, 45}, {204, 45}};
                const uint32_t expected[] = {0xff000000, 0xff404040, 0xff000000, 0xffffffff, 0xff000000, 0xff404040};
                for (unsigned i = 0; i < sizeof samples / sizeof samples[0]; ++i) {
                    int x = (samples[i].x * (int)last.text_width + 320) / 640;
                    int y = (samples[i].y * (int)last.text_height + 240) / 480;
                    CHECK(last.text_pixels[y * last.text_width + x] == expected[i]);
                }
            }
        } else CHECK(colored_pixels(g_pPrimarySurface) > 0);
        RECT row = {20, 30, 220, 60};
        restore(g_pBackBuffer, &row);
        publish();
        CHECK(!last.text_pixels);
    }
}

static void test_image_capture(const char *path)
{
    static const uint32_t pixels[]={0x80ff0000,0x80ff0000,0x80ff0000,0x80ff0000};
    RRRect image={30,40,60,28};
    configure(path,false,true);
    HDC dc=NULL;
    CHECK(IDirectDrawSurface_GetDC(g_pPrimarySurface,&dc)==DD_OK);
    rr95_sharp_text_image(dc,&image,pixels,2,2);
    CHECK(IDirectDrawSurface_ReleaseDC(g_pPrimarySurface,dc)==DD_OK);
    CHECK(colored_pixels(g_pPrimarySurface)==0);
    publish();
    CHECK(last.text_pixels && !last.text_native);
    if (last.text_pixels) CHECK(last.text_pixels[65*last.text_width+50]==0x80800000);
    RECT erased={30,40,90,68};
    restore(g_pBackBuffer,&erased); publish(); CHECK(!last.text_pixels);
    configure(path,false,false);
    CHECK(IDirectDrawSurface_GetDC(g_pPrimarySurface,&dc)==DD_OK);
    rr95_sharp_text_image(dc,&image,pixels,2,2);
    CHECK(IDirectDrawSurface_ReleaseDC(g_pPrimarySurface,dc)==DD_OK);
    publish(); CHECK(colored_pixels(g_pPrimarySurface)>0 && !last.text_pixels);
}

static void test_live_font_toggle(const char *path)
{
    configure(path, false, true);
    RECT title = {30, 40, 290, 84};
    draw("Title", title, RGB(255, 255, 255), DT_SINGLELINE);
    publish();
    CHECK(last.text_pixels && !last.text_native && last.text_width == 960);
    CHECK(rr95_sharp_text_select(false));
    publish();
    CHECK(last.text_pixels && last.text_native && last.text_width == 640);
    unsigned visible = 0;
    if (last.text_pixels)
        for (size_t i = 0; i < (size_t)last.text_width * last.text_height; ++i) visible += last.text_pixels[i] != 0;
    CHECK(visible > 0);
    CHECK(rr95_sharp_text_select(true));
    publish();
    CHECK(last.text_pixels && !last.text_native && last.text_width == 960);
}

static void test_text(const char *path)
{
    for (int art = 0; art < 2; ++art) for (int sharp = 0; sharp < 2; ++sharp) {
        configure(path, art, sharp);
        RECT box = {30, 40, 290, 84}, shadow = {32, 42, 292, 86};
        draw("Go Home", shadow, RGB(0, 0, 0), DT_SINGLELINE);
        draw("Go Home", box, RGB(255, 255, 255), DT_SINGLELINE);
        publish();
        CHECK((colored_pixels(g_pPrimarySurface) > 0) == (!art && !sharp));
        CHECK((last.text_pixels != NULL) == (art || sharp));
        if (last.text_pixels) {
            CHECK(last.text_native == !sharp);
            CHECK(last.text_width == (sharp ? 960u : 640u));
            CHECK(last.text_height == (sharp ? 720u : 480u));
            unsigned shadows = 0, edges = 0, solid = 0;
            for (size_t i = 0; i < (size_t)last.text_width * last.text_height; ++i) {
                uint32_t pixel = last.text_pixels[i], a = pixel >> 24;
                if (!a) continue;
                shadows += (pixel & 0xffffff) == 0;
                edges += a < 255;
                solid += a == 255;
                CHECK((pixel & 0xff) <= a && (pixel >> 8 & 0xff) <= a && (pixel >> 16 & 0xff) <= a);
                CHECK((pixel & 0xff) == (pixel >> 8 & 0xff) && (pixel & 0xff) == (pixel >> 16 & 0xff));
            }
            CHECK(shadows > 0 && edges > 0 && solid > 0);
        }
        RECT erase = {0, 0, 300, 100};
        restore(g_pBackBuffer, &erase);
        publish();
        CHECK(last.text_pixels == NULL && !rr95_sharp_text_wanted());
    }

    configure(path, true, false);
    strcpy(g_pBackupBuffer, "Missing");
    RECT box = {30, 40, 290, 84};
    draw("Done", box, RGB(255, 255, 255), DT_SINGLELINE);
    publish();
    CHECK(last.art_path == NULL && last.text_pixels == NULL && colored_pixels(g_pPrimarySurface) > 0);
    strcpy(g_pBackupBuffer, "Broken");
    restore(g_pBackBuffer, NULL);
    draw("Done", box, RGB(255, 255, 255), DT_SINGLELINE);
    publish();
    CHECK(last.art_path != NULL && last.text_pixels != NULL && last.text_native);
    CHECK(colored_pixels(g_pPrimarySurface) == 0);
    shim_present_if_dirty();
    CHECK(rr_renderer_sdl3_present_count(g_shim.renderer) > 0);
    strcpy(g_pBackupBuffer, "Test");
}

static size_t alpha_pixels(const RECT *rect)
{
    if (!last.text_pixels) return 0;
    size_t count = 0;
    for (LONG y = rect->top; y < rect->bottom; ++y)
        for (LONG x = rect->left; x < rect->right; ++x)
            count += (last.text_pixels[y * last.text_width + x] >> 24) != 0;
    return count;
}

static void test_snapshot_read(const char *path)
{
    configure(path, true, true);
    RECT label = {20, 120, 200, 150};
    draw("Options", label, RGB(255, 255, 255), DT_SINGLELINE);
    publish();
    shim_present_if_dirty();
    uint64_t text_generation = last.text_generation;
    uint64_t presents = rr_renderer_sdl3_present_count(g_shim.renderer);
    CHECK(last.text_pixels && !last.text_native && rr95_sharp_text_wanted());
    CHECK(last.art_backdrop && last.art_backdrop[0] == RR_MENU_BACKDROP_ORIGINAL);

    DDSURFACEDESC desc = {.dwSize = sizeof desc};
    CHECK(IDirectDrawSurface_Lock(g_pMenuFrontSurface, NULL, &desc, DDLOCK_WAIT | DDLOCK_READONLY, NULL) == DD_OK);
    CHECK(desc.lpSurface && desc.lPitch >= 640 * 2);
    CHECK(IDirectDrawSurface_Unlock(g_pMenuFrontSurface, NULL) == DD_OK);
    shim_present_if_dirty();
    CHECK(rr_renderer_sdl3_present_count(g_shim.renderer) == presents);

    /* An expose can redraw the window without rebuilding any menu surfaces. */
    shim_mark_display_dirty();
    shim_present_if_dirty();
    CHECK(rr_renderer_sdl3_present_count(g_shim.renderer) == presents + 1);
    CHECK(last.text_pixels && last.text_generation == text_generation);
    CHECK(last.art_backdrop && last.art_backdrop[0] == RR_MENU_BACKDROP_ORIGINAL);

    CHECK(IDirectDrawSurface_Lock(g_pMenuFrontSurface, NULL, &desc, DDLOCK_WAIT, NULL) == DD_OK);
    CHECK(IDirectDrawSurface_Unlock(g_pMenuFrontSurface, NULL) == DD_OK);
    shim_present_if_dirty();
    CHECK(!last.text_pixels && !rr95_sharp_text_wanted());
}

static void test_redraw(const char *path)
{
    configure(path, true, false);
    RECT label = {20, 120, 200, 150}, help = {316, 122, 607, 191}, popup = {316, 300, 600, 350};
    restore(g_pOverlaySurface, &help);
    draw("Options", label, RGB(222, 255, 240), DT_SINGLELINE);
    draw("Choose the music quality.", help, RGB(222, 255, 240), DT_WORDBREAK);
    draw("High quality", popup, RGB(255, 255, 0), DT_SINGLELINE);
    publish();
    CHECK(last.text_native && alpha_pixels(&label) && alpha_pixels(&help) && alpha_pixels(&popup));
    uint64_t generation = last.text_generation;
    restore(g_pOverlaySurface, &help);
    draw("New help", help, RGB(222, 255, 240), DT_WORDBREAK);
    restore(g_pBackBuffer, &popup);
    publish();
    CHECK(last.text_generation != generation && alpha_pixels(&label) && alpha_pixels(&help));
    CHECK(alpha_pixels(&popup) == 0);
    CHECK(last.art_backdrop[300 * 640 + 316] == RR_MENU_BACKDROP_ORIGINAL);
    CHECK(last.art_backdrop[122 * 640 + 316] == RR_MENU_BACKDROP_DIMMED);

    HDC dc = NULL;
    CHECK(IDirectDrawSurface_GetDC(g_pPrimarySurface, &dc) == DD_OK);
    if (dc) {
        HGDIOBJ old = SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 0));
        SetTextAlign(dc, TA_LEFT | TA_TOP);
        CHECK(TextOutA(dc, 10, 180, ">", 1));
        RECT rect = {20, 200, 290, 240};
        DRAWTEXTPARAMS params = {.cbSize = sizeof params, .iLeftMargin = 8};
        CHECK(DrawTextExA(dc, "Sound Mix", -1, &rect, DT_SINGLELINE, &params) > 0);
        SelectObject(dc, old);
        CHECK(IDirectDrawSurface_ReleaseDC(g_pPrimarySurface, dc) == DD_OK);
    }
    publish();
    RECT arrow = {10, 180, 40, 210}, mix = {20, 200, 290, 240};
    CHECK(alpha_pixels(&arrow) && alpha_pixels(&mix));
    CHECK(colored_pixels(g_pPrimarySurface) == 0);

    g_dwCurrentScreen = MENU_SCREEN_GRAPHICS;
    restore(g_pBackBuffer, NULL);
    draw("Done", label, RGB(222, 255, 240), DT_SINGLELINE);
    publish();
    CHECK(alpha_pixels(&label) && !alpha_pixels(&help) && !alpha_pixels(&arrow));
    CHECK(rr95_menu_art_select(false));
    restore(g_pBackBuffer, NULL);
    draw("Done", label, RGB(222, 255, 240), DT_SINGLELINE);
    publish();
    CHECK(!last.art_path && !last.text_pixels && colored_pixels(g_pPrimarySurface) > 0);
    g_dwCurrentScreen = MENU_SCREEN_RESTROOM;
}

static SDL_Surface *capture_menu(const char *folder)
{
    CHECK(real_renderer->present(g_shim.renderer, shim_ddraw_surface_backend(g_pMenuFrontSurface)) == RR_OK);
    uint32_t count = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    CHECK(count > 0);
    char path[1200];
    snprintf(path, sizeof path, "%s/frame_%04u.png", folder, (unsigned)count - 1);
    SDL_Surface *image = SDL_LoadPNG(path);
    CHECK(image != NULL);
    return image;
}

static bool same_image(SDL_Surface *a, SDL_Surface *b)
{
    if (!a || !b || a->w != b->w || a->h != b->h) return false;
    SDL_Surface *left = SDL_ConvertSurface(a, SDL_PIXELFORMAT_XRGB8888);
    SDL_Surface *right = SDL_ConvertSurface(b, SDL_PIXELFORMAT_XRGB8888);
    bool same = left && right;
    for (int y = 0; same && y < left->h; ++y)
        same = !memcmp((uint8_t *)left->pixels + (size_t)y * left->pitch,
                       (uint8_t *)right->pixels + (size_t)y * right->pitch, (size_t)left->w * 4);
    SDL_DestroySurface(left);
    SDL_DestroySurface(right);
    return same;
}

static void incoming_scene(const char *name, int lamp)
{
    RECT window = {146, 230, 404, 480};
    fill(g_pBackBuffer, NULL, 0x3186);
    fill(g_pBackBuffer, &window, lamp & 1 ? 0xf800 : 0x001f);
    fill(g_pOverlaySurface, NULL, 0x18c3);
    fill(g_pOverlaySurface, &window, lamp & 1 ? 0x7800 : 0x000f);
    snprintf(g_pBackupBuffer, sizeof g_pBackupBuffer, "%s", name);
}

static void publish_scene(void)
{
    RECT panel = {0, 0, 229, 431}, mark = {450, 340, 470, 360};
    restore(g_pBackBuffer, NULL);
    restore(g_pOverlaySurface, &panel);
    fill(g_pPrimarySurface, &mark, 0xffff);
    RECT label = {430, 300, 620, 330};
    draw("Published Scene", label, RGB(255, 255, 255), DT_SINGLELINE);
    publish();
}

static void test_pending_scene(const char *path)
{
    char folder[1100];
    snprintf(folder, sizeof folder, "%s/rr95data/IMAGES/Street", asset_root);
    CHECK(SDL_CreateDirectory(folder));
    snprintf(folder, sizeof folder, "%s/rr95data/IMAGES/Postcard", asset_root);
    CHECK(SDL_CreateDirectory(folder));
    street_fixture("STREET-wide.png", 0x2040e0, true);
    street_fixture("Street/Klub-lit.png", 0xe04020, true);
    street_fixture("Street/Olley-lit.png", 0x20e040, true);
    street_fixture("Postcard/City-wide.png", 0xc040c0, true);
    street_fixture("Postcard/QCity-wide.png", 0x40c0c0, true);
    snprintf(folder, sizeof folder, "%s/scene-capture", asset_root);
    CHECK(SDL_CreateDirectory(folder));
    uint32_t first = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, first + 100) == RR_OK);
    const char *scenes[] = {"Street/Klub", "Street/Olley", "Street/Home", "Street/Klub",
                           "Postcard/City", "Postcard/QCity", "Street/Olley", "Street/Olley"};
    for (int wide = 0; wide < 2; ++wide) for (int art = 0; art < 2; ++art) {
        configure(path, art != 0, false);
        g_dwCurrentScreen = MENU_SCREEN_STREET;
        CHECK(rr95_widescreen_select(wide != 0));
        CHECK(platform_api.window_set_size(g_shim.window, wide ? 1280 : 960, 720) == RR_OK);
        incoming_scene(scenes[0], 0);
        publish_scene();
        SDL_Surface *before = capture_menu(folder);
        for (int i = 1; i < (int)(sizeof scenes / sizeof scenes[0]); ++i) {
            uint32_t count = rr_renderer_sdl3_captured_frames(g_shim.renderer);
            char previous[1100];
            snprintf(previous, sizeof previous, "%s", last.art_path ? last.art_path : "");
            incoming_scene(scenes[i], i);
            g_shim.present_hook();
            if (art) CHECK(last.art_path && !strcmp(last.art_path, previous));
            SDL_Surface *pending = capture_menu(folder);
            CHECK(same_image(before, pending));
            CHECK(rr_renderer_sdl3_captured_frames(g_shim.renderer) == count);
            SDL_DestroySurface(pending);
            publish_scene();
            SDL_Surface *next = capture_menu(folder);
            CHECK(rr_renderer_sdl3_captured_frames(g_shim.renderer) == count + 1);
            SDL_DestroySurface(before);
            before = next;
        }
        SDL_DestroySurface(before);
    }
    uint32_t count = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, 0) == RR_OK);
    for (uint32_t i = first; i < count; ++i) {
        char file[1200];
        snprintf(file, sizeof file, "%s/frame_%04u.png", folder, (unsigned)i);
        CHECK(DeleteFileA(file));
    }
    CHECK(SDL_RemovePath(folder));
    const char *files[] = {"STREET-wide.png", "Street/Klub-lit.png", "Street/Olley-lit.png",
                          "Postcard/City-wide.png", "Postcard/QCity-wide.png"};
    for (int i = 0; i < 5; ++i) remove_street_fixture(files[i]);
    snprintf(folder, sizeof folder, "%s/rr95data/IMAGES/Street", asset_root);
    CHECK(SDL_RemovePath(folder));
    snprintf(folder, sizeof folder, "%s/rr95data/IMAGES/Postcard", asset_root);
    CHECK(SDL_RemovePath(folder));
    strcpy(g_pBackupBuffer, "Test");
    g_dwCurrentScreen = MENU_SCREEN_RESTROOM;
    CHECK(platform_api.window_set_size(g_shim.window, 960, 720) == RR_OK);
}

static RRStatus refuse_reference(RRRenderer *renderer, const RRSurfaceDesc *desc, RRSurface **out)
{
    (void)renderer; (void)desc;
    *out = NULL;
    return RR_ERROR_MEMORY;
}

static void test_scene_snapshot_failure(const char *path)
{
    configure(path, true, false);
    char folder[1100];
    snprintf(folder, sizeof folder, "%s/snapshot-failure-capture", asset_root);
    CHECK(SDL_CreateDirectory(folder));
    uint32_t first = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, first + 8) == RR_OK);
    CHECK(platform_api.window_set_size(g_shim.window, 960, 720) == RR_OK);
    strcpy(g_pBackupBuffer, "Test");
    renderer_api.surface_create = refuse_reference;
    publish_scene();
    CHECK(last.art_path == NULL);
    SDL_Surface *image = capture_menu(folder);
    if (image) { CHECK(near_color(image, 100, 100, 0)); SDL_DestroySurface(image); }
    renderer_api.surface_create = real_renderer->surface_create;
    publish_scene();
    CHECK(last.art_path != NULL);
    image = capture_menu(folder);
    if (image) { CHECK(near_color(image, 100, 100, 0x102070)); SDL_DestroySurface(image); }
    uint32_t count = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, 0) == RR_OK);
    for (uint32_t i = first; i < count; ++i) {
        char file[1200];
        snprintf(file, sizeof file, "%s/frame_%04u.png", folder, (unsigned)i);
        CHECK(DeleteFileA(file));
    }
    CHECK(SDL_RemovePath(folder));
}

static void check_black_frame(SDL_Surface *image)
{
    if (!image) return;
    SDL_Surface *rgb = SDL_ConvertSurface(image, SDL_PIXELFORMAT_XRGB8888);
    CHECK(rgb != NULL);
    if (rgb) {
        unsigned wrong = 0;
        for (int y = 0; y < rgb->h; ++y) {
            const uint32_t *row = (const uint32_t *)((const uint8_t *)rgb->pixels + y * rgb->pitch);
            for (int x = 0; x < rgb->w; ++x) wrong += (row[x] & 0xffffff) != 0;
        }
        CHECK(wrong == 0);
        if (wrong) fprintf(stderr, "black menu frame: %u exposed pixels\n", wrong);
        SDL_DestroySurface(rgb);
    }
    SDL_DestroySurface(image);
}

static void test_video_clear(const char *path)
{
    char folder[1100];
    snprintf(folder, sizeof folder, "%s/video-clear-capture", asset_root);
    strcpy(g_pBackupBuffer, "Test");
    CHECK(SDL_CreateDirectory(folder));
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder,
                                      rr_renderer_sdl3_captured_frames(g_shim.renderer) + 512) == RR_OK);
    uint32_t first_capture = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    const int sizes[][2] = {{960, 720}, {1280, 720}, {1000, 700}};
    const uint32_t video[] = {0xffffff, 0xffffff, 0xffffff, 0xffffff};
    RRRect destination = {0, 0, 640, 480};
    for (int art = 0; art < 2; ++art) for (int sharp = 0; sharp < 2; ++sharp)
        for (unsigned i = 0; i < sizeof sizes / sizeof *sizes; ++i) {
            configure(path, art != 0, sharp != 0);
            CHECK(rr95_widescreen_select(true));
            CHECK(platform_api.window_set_size(g_shim.window, sizes[i][0], sizes[i][1]) == RR_OK);
            CHECK(IDirectDrawSurface_Release(g_pMenuFrontSurface) == 0);
            g_pMenuFrontSurface = surface(true);
            g_shim.present_hook();
            check_black_frame(capture_menu(folder));
            RECT title = {30, 40, 290, 84};
            draw("Old Menu", title, RGB(255, 255, 255), DT_SINGLELINE);
            publish();
            fill(g_pPrimarySurface, NULL, 0);
            publish();
            CHECK(!last.text_pixels);
            CHECK(real_renderer->overlay_set_fill(g_shim.renderer, true) == RR_OK);
            CHECK(real_renderer->overlay_set(g_shim.renderer, video, 2, 2, &destination) == RR_OK);
            CHECK(real_renderer->present(g_shim.renderer, shim_ddraw_surface_backend(g_pMenuFrontSurface)) == RR_OK);
            CHECK(real_renderer->overlay_set(g_shim.renderer, NULL, 0, 0, NULL) == RR_OK);
            g_shim.present_hook();
            check_black_frame(capture_menu(folder));
            restore(g_pBackBuffer, NULL);
            publish();
            SDL_Surface *image = capture_menu(folder);
            if (image) {
                CHECK(near_color(image, image->w / 2, image->h / 2, art ? 0x2040e0 : 0));
                SDL_DestroySurface(image);
            }
        }
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, 0) == RR_OK);
    uint32_t count = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    for (uint32_t i = first_capture; i < count; ++i) {
        char capture[1200];
        snprintf(capture, sizeof capture, "%s/frame_%04u.png", folder, (unsigned)i);
        CHECK(DeleteFileA(capture));
    }
    CHECK(SDL_RemovePath(folder));
    CHECK(platform_api.window_set_size(g_shim.window, 960, 720) == RR_OK);
}

static void check_showroom_frame(SDL_Surface *image, RRLayoutRect canvas)
{
    if (!image) return;
    int left = canvas.x, right = canvas.x + canvas.width;
    int top = canvas.y + canvas.height * 20 / 480;
    int bottom = canvas.y + canvas.height * 364 / 480;
    CHECK(near_color(image, left + 4, top + 4, 0xffffff));
    CHECK(near_color(image, right - 4, bottom - 4, 0xffffff));
    CHECK(near_color(image, (left + right) / 2, top - 4, 0));
    CHECK(near_color(image, (left + right) / 2, bottom + 4, 0));
    if (left > 4) CHECK(near_color(image, left - 4, (top + bottom) / 2, 0));
    if (right + 4 < image->w) CHECK(near_color(image, right + 4, (top + bottom) / 2, 0));
    SDL_DestroySurface(image);
}

static void test_showroom_overlay(const char *path)
{
    char folder[1100];
    snprintf(folder, sizeof folder, "%s/showroom-capture", asset_root);
    CHECK(SDL_CreateDirectory(folder));
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, 2000) == RR_OK);
    uint32_t first_capture = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    const int sizes[][2] = {{960, 720}, {1280, 720}, {1000, 700}};
    const uint32_t sources[][2] = {{320, 172}, {640, 344}, {1338, 720}};
    uint32_t *video = malloc((size_t)1338 * 720 * sizeof *video);
    CHECK(video != NULL);
    if (!video) return;
    for (size_t i = 0; i < (size_t)1338 * 720; ++i) video[i] = 0xffffff;
    const RRRect destination = {0, 20, 640, 344};
    for (int art = 0; art < 2; ++art) for (int wide = 0; wide < 2; ++wide)
        for (int integer = 0; integer < 2; ++integer) for (unsigned size = 0; size < sizeof sizes / sizeof *sizes; ++size) {
            strcpy(g_pBackupBuffer, "Test");
            configure(path, art != 0, false);
            CHECK(rr95_widescreen_select(wide != 0));
            CHECK(platform_api.window_set_size(g_shim.window, sizes[size][0], sizes[size][1]) == RR_OK);
            CHECK(real_renderer->set_integer_scaling(g_shim.renderer, integer != 0) == RR_OK);
            fill(g_pPrimarySurface, NULL, 0);
            publish();
            CHECK(real_renderer->overlay_set_fill(g_shim.renderer, false) == RR_OK);
            CHECK(real_renderer->overlay_set_menu(g_shim.renderer, true) == RR_OK);
            RRLayoutRect canvas = rr_wide_fit((uint32_t)sizes[size][0], (uint32_t)sizes[size][1], 640, 480,
                                              integer && !art);
            for (unsigned quality = 0; quality < sizeof sources / sizeof *sources; ++quality) {
                CHECK(real_renderer->overlay_set_smooth(g_shim.renderer, quality != 0) == RR_OK);
                CHECK(real_renderer->overlay_set(g_shim.renderer, video, sources[quality][0], sources[quality][1],
                                                &destination) == RR_OK);
                g_shim.present_hook();
                check_showroom_frame(capture_menu(folder), canvas);
            }
            CHECK(real_renderer->overlay_hold(g_shim.renderer) == RR_OK);
            g_shim.present_hook();
            check_showroom_frame(capture_menu(folder), canvas);
            fill(g_pPrimarySurface, NULL, 0x07e0);
            publish();
            SDL_Surface *image = capture_menu(folder);
            if (image) {
                CHECK(near_color(image, image->w / 2, image->h / 2, 0x00ff00));
                SDL_DestroySurface(image);
            }
            CHECK(real_renderer->overlay_set(g_shim.renderer, NULL, 0, 0, NULL) == RR_OK);
        }
    free(video);
    CHECK(real_renderer->overlay_set_menu(g_shim.renderer, false) == RR_OK);
    CHECK(real_renderer->set_integer_scaling(g_shim.renderer, false) == RR_OK);
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, 0) == RR_OK);
    uint32_t count = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    for (uint32_t i = first_capture; i < count; ++i) {
        char capture[1200];
        snprintf(capture, sizeof capture, "%s/frame_%04u.png", folder, (unsigned)i);
        CHECK(DeleteFileA(capture));
    }
    CHECK(SDL_RemovePath(folder));
    CHECK(platform_api.window_set_size(g_shim.window, 960, 720) == RR_OK);
}

static RECT ink_bounds(void)
{
    RECT bounds = {(LONG)last.text_width, (LONG)last.text_height, 0, 0};
    if (!last.text_pixels) return bounds;
    for (uint32_t y = 0; y < last.text_height; ++y) for (uint32_t x = 0; x < last.text_width; ++x) {
        if (!(last.text_pixels[(size_t)y * last.text_width + x] >> 24)) continue;
        if ((LONG)x < bounds.left) bounds.left = (LONG)x;
        if ((LONG)y < bounds.top) bounds.top = (LONG)y;
        if ((LONG)x + 1 > bounds.right) bounds.right = (LONG)x + 1;
        if ((LONG)y + 1 > bounds.bottom) bounds.bottom = (LONG)y + 1;
    }
    return bounds;
}

static void test_wide_regions(const char *path)
{
    char folder[1100];
    snprintf(folder, sizeof folder, "%s/layout-capture", asset_root);
    CHECK(SDL_CreateDirectory(folder));
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder,
                                      rr_renderer_sdl3_captured_frames(g_shim.renderer) + 256) == RR_OK);
    street_fixture("Layout-wide.png", 0x2040e0, true);
    uint32_t first_capture = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    const int widths[] = {1280, 1920, 2560};
    for (int sharp = 0; sharp < 2; ++sharp) for (unsigned size = 0; size < sizeof widths / sizeof *widths; ++size) {
        int offset = (widths[size] - 1280) / 2;
        configure(path, true, sharp);
        strcpy(g_pBackupBuffer, "Layout");
        CHECK(platform_api.window_set_size(g_shim.window, (uint32_t)widths[size], 720) == RR_OK);
        CHECK(rr95_widescreen_select(true));
        RECT title = {400, 0, 640, 90}, text = {416, 16, 634, 70};
        rr95_wide_menu_message((void *)(uintptr_t)1, &title, 2);
        restore(g_pOverlaySurface, &title);
        draw("Bike", text, RGB(255, 255, 255), DT_RIGHT | DT_SINGLELINE);
        rr95_wide_menu_clear();
        publish();
        CHECK(last.menu_width == 853 && last.menu_region_count == 1);
        RRRect canvas;
        CHECK(real_renderer->menu_rect(g_shim.renderer, &last, &canvas) == RR_OK);
        CHECK(canvas.x == offset && canvas.y == 0 && canvas.width == 1280 && canvas.height == 720);
        CHECK(last.text_width == (sharp ? 1280u : 853u));
        RECT bounds = ink_bounds();
        double scale = last.text_height / 480.0;
        CHECK(bounds.left > 640 * scale && bounds.right > bounds.left);
        SDL_Surface *image = capture_menu(folder);
        if (image) {
            CHECK(near_color(image, offset + 1275, 10, 0x102070));
            CHECK(near_color(image, offset + 610, 10, 0x2040e0));
            SDL_DestroySurface(image);
        }
        uint64_t generation = last.text_generation;
        CHECK(rr95_widescreen_select(false));
        publish();
        RECT stock = ink_bounds();
        CHECK(stock.right <= 640 * scale);
        CHECK(last.text_generation != generation);
        CHECK(bounds.right - bounds.left == stock.right - stock.left);
        CHECK(rr95_widescreen_select(true));
        publish();
        CHECK(ink_bounds().left == bounds.left);

        restore(g_pBackBuffer, NULL);
        rr95_wide_menu_stamp();
        HDC stamp_dc = NULL;
        CHECK(IDirectDrawSurface_GetDC(g_pPrimarySurface, &stamp_dc) == DD_OK);
        if (stamp_dc) {
            HGDIOBJ previous = SelectObject(stamp_dc, font);
            SetBkMode(stamp_dc, TRANSPARENT);
            SetTextColor(stamp_dc, 0);
            CHECK(TextOutA(stamp_dc, 452, 272, "QUALIFIED", 9));
            SetTextColor(stamp_dc, RGB(255, 255, 0));
            CHECK(TextOutA(stamp_dc, 450, 270, "QUALIFIED", 9));
            SelectObject(stamp_dc, previous);
            CHECK(IDirectDrawSurface_ReleaseDC(g_pPrimarySurface, stamp_dc) == DD_OK);
        }
        rr95_wide_menu_clear();
        publish();
        CHECK(last.menu_regions[0].anchor == RR_MENU_CENTER && !last.menu_regions[0].hit_test);
        RECT qualified = ink_bounds();
        CHECK(qualified.left >= 556 * scale - 1 && qualified.left < 560 * scale);
        CHECK(rr95_widescreen_select(false));
        publish();
        RECT original_stamp = ink_bounds();
        CHECK(original_stamp.left >= 450 * scale - 1 && original_stamp.left < 454 * scale);
        CHECK(qualified.right - qualified.left == original_stamp.right - original_stamp.left);
        CHECK(qualified.top == original_stamp.top && qualified.bottom == original_stamp.bottom);
        CHECK(rr95_widescreen_select(true));

        restore(g_pBackBuffer, NULL);
        RECT dialogue = {316, 122, 616, 210};
        rr95_wide_menu_text((void *)(uintptr_t)2, &dialogue, DT_RIGHT, 4);
        draw("I'm rich, so sue me.", dialogue, RGB(255, 255, 255), DT_SINGLELINE);
        rr95_wide_menu_clear();
        publish();
        bounds = ink_bounds();
        CHECK(bounds.left >= 529 * scale - 2 && bounds.right > bounds.left);
        CHECK(last.menu_regions[0].anchor == RR_MENU_RIGHT);

        g_dwCurrentScreen = MENU_SCREEN_TRACKS;
        restore(g_pBackBuffer, NULL);
        for (int row = 0; row < 2; ++row) for (int col = 0; col < 3; ++col) {
            int x0 = col * 640 / 3, x1 = (col + 1) * 640 / 3;
            RECT cell = {x0, 420 + row * 30, x1, 450 + row * 30};
            rr95_wide_menu_effects((void *)(uintptr_t)(1 + row * 3 + col), &cell);
            restore(g_pOverlaySurface, &cell);
            RECT label = {x0 + 25, cell.top + 2, x1, cell.bottom};
            draw("Course", label, RGB(255, 255, 255), DT_SINGLELINE);
            if (col == 2 && row == 1) {
                HDC dc = NULL;
                CHECK(IDirectDrawSurface_GetDC(g_pPrimarySurface, &dc) == DD_OK);
                if (dc) {
                    HGDIOBJ old = SelectObject(dc, font);
                    SetBkMode(dc, TRANSPARENT);
                    SetTextColor(dc, RGB(255, 255, 0));
                    CHECK(TextOutA(dc, x0 + 3, cell.top + 4, ">", 1));
                    SelectObject(dc, old);
                    CHECK(IDirectDrawSurface_ReleaseDC(g_pPrimarySurface, dc) == DD_OK);
                }
            }
            rr95_wide_menu_clear();
        }
        publish();
        CHECK(last.menu_region_count == 6);
        image = capture_menu(folder);
        if (image) {
            CHECK(near_color(image, offset + 1275, 710, 0x102070));
            CHECK(near_color(image, offset + 1275, 610, 0x2040e0));
            SDL_DestroySurface(image);
        }
        RECT right_label = {(LONG)(590 * scale), (LONG)(452 * scale), (LONG)(800 * scale), (LONG)(480 * scale)};
        CHECK(alpha_pixels(&right_label) > 0);
        float x, y;
        CHECK(real_renderer->window_to_logical(g_shim.renderer, offset + 1100, 690, &x, &y) == RR_OK);
        CHECK(x > 426 && x < 640 && y == 460);
        /* A keyed restore whose pixels are all holes must leave the panel and hit area intact. */
        RECT removed = {426, 450, 640, 480};
        DDCOLORKEY key = {0, 0};
        CHECK(IDirectDrawSurface_SetColorKey(g_pBackBuffer, DDCKEY_SRCBLT, &key) == DD_OK);
        CHECK(IDirectDrawSurface_BltFast(g_pPrimarySurface, 426, 450, g_pBackBuffer, &removed,
                                        DDBLTFAST_WAIT | DDBLTFAST_SRCCOLORKEY) == DD_OK);
        publish();
        image = capture_menu(folder);
        if (image) { CHECK(near_color(image, offset + 1275, 710, 0x102070)); SDL_DestroySurface(image); }
        CHECK(alpha_pixels(&right_label) > 0);
        CHECK(real_renderer->window_to_logical(g_shim.renderer, offset + 1100, 690, &x, &y) == RR_OK && x > 426);
        /* Removing a control removes its relocated panel, text and mouse target too. */
        restore(g_pBackBuffer, &removed);
        publish();
        image = capture_menu(folder);
        if (image) { CHECK(near_color(image, offset + 1275, 710, 0x2040e0)); SDL_DestroySurface(image); }
        CHECK(alpha_pixels(&right_label) == 0);
        CHECK(real_renderer->window_to_logical(g_shim.renderer, offset + 1100, 690, &x, &y) == RR_OK && x == -1);

        restore(g_pBackBuffer, NULL);
        RECT strip = {0, 410, 640, 480};
        rr95_wide_menu_effects((void *)(uintptr_t)1, &strip);
        restore(g_pOverlaySurface, &strip);
        draw("Finished in First Place", strip, RGB(255, 255, 255), DT_CENTER | DT_SINGLELINE);
        rr95_wide_menu_clear();
        publish();
        bounds = ink_bounds();
        CHECK(abs((int)(bounds.left + bounds.right) - (int)(853 * scale)) <= 4);
        image = capture_menu(folder);
        if (image) {
            CHECK(near_color(image, offset + 1275, 710, 0x102070));
            if (offset) {
                CHECK(near_color(image, offset - 3, 710, 0x213bc0));
                CHECK(near_color(image, offset + 1283, 710, 0x213bc0));
            }
            SDL_DestroySurface(image);
        }

        restore(g_pBackBuffer, NULL);
        restore(g_pOverlaySurface, NULL);
        rr95_wide_menu_clear();
        publish();
        CHECK(last.menu_base_dimmed);
        image = capture_menu(folder);
        if (image) {
            CHECK(near_color(image, offset + 1275, 200, 0x102070));
            if (offset) {
                CHECK(near_color(image, offset - 3, 200, 0x101e60));
                CHECK(near_color(image, offset + 1283, 200, 0x101e60));
            }
            SDL_DestroySurface(image);
        }

        /* A decode failure uses the original 4:3 layout, including native text. */
        strcpy(g_pBackupBuffer, "Broken");
        restore(g_pBackBuffer, NULL);
        rr95_wide_menu_message((void *)(uintptr_t)1, &title, 2);
        draw("Bike", text, RGB(255, 255, 255), DT_RIGHT | DT_SINGLELINE);
        rr95_wide_menu_clear();
        publish();
        CHECK(last.menu_width == 640 && last.text_width == (sharp ? 960u : 640u));
    }
    remove_street_fixture("Layout-wide.png");
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, 0) == RR_OK);
    uint32_t count = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    for (uint32_t i = first_capture; i < count; ++i) {
        char capture[1200];
        snprintf(capture, sizeof capture, "%s/frame_%04u.png", folder, (unsigned)i);
        CHECK(DeleteFileA(capture));
    }
    CHECK(SDL_RemovePath(folder));
    strcpy(g_pBackupBuffer, "Test");
    g_dwCurrentScreen = MENU_SCREEN_RESTROOM;
    CHECK(platform_api.window_set_size(g_shim.window, 960, 720) == RR_OK);
}

static void smooth_blocks(uint32_t bx, uint32_t by, uint8_t *c)
{
    c[0] = (uint8_t)(61 + bx * 2 + by);
    c[1] = (uint8_t)(101 + by * 2);
    c[2] = (uint8_t)(171 - bx);
}

static void write_surface(IDirectDrawSurface *target, const uint32_t *pixels, bool half)
{
    RRSurface *backend = shim_ddraw_surface_backend(target);
    RRSurfaceMap map;
    CHECK(real_renderer->surface_map(backend, RR_MAP_WRITE, &map) == RR_OK);
    for (uint32_t y = 0; y < map.height; ++y) {
        WORD *row = (WORD *)((BYTE *)map.pixels + y * map.pitch_bytes);
        for (uint32_t x = 0; x < map.width; ++x) {
            uint32_t p = pixels[y * 640 + x], r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255;
            if (half) r /= 2, g /= 2, b /= 2;
            row[x] = (WORD)((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3));
            if (x >= 496 && x < 544 && y >= 16 && y < 64) row[x] = half ? 0x7800 : 0xf800;
        }
    }
    CHECK(real_renderer->surface_unmap(backend) == RR_OK);
}

static SDL_Surface *original_scene(const char *folder, const uint32_t *pixels, RRRect *rect)
{
    strcpy(g_pBackupBuffer, "Smooth");
    write_surface(g_pBackBuffer, pixels, false);
    write_surface(g_pOverlaySurface, pixels, true);
    restore(g_pBackBuffer, NULL);
    RECT panel = {0, 296, 296, 400}, label = {24, 312, 296, 344};
    restore(g_pOverlaySurface, &panel);
    draw("Full Color", label, RGB(255, 255, 0), DT_SINGLELINE);
    publish();
    CHECK(real_renderer->menu_rect(g_shim.renderer, &last, rect) == RR_OK);
    return capture_menu(folder);
}

static uint32_t read_pixel(SDL_Surface *image, int x, int y)
{
    Uint8 r = 0, g = 0, b = 0, a = 0;
    SDL_ReadSurfacePixel(image, x, y, &r, &g, &b, &a);
    return (uint32_t)r << 16 | (uint32_t)g << 8 | b;
}

static bool close_to(uint32_t a, uint32_t b, int slack)
{
    for (int shift = 0; shift < 24; shift += 8)
        if (abs((int)(a >> shift & 255) - (int)(b >> shift & 255)) > slack) return false;
    return true;
}

static bool packed(uint32_t p)
{
    uint32_t r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255;
    return r == ((r >> 3) << 3 | r >> 5) && g == ((g >> 2) << 2 | g >> 6) && b == ((b >> 3) << 3 | b >> 5);
}

static uint32_t dimmed(uint32_t p)
{
    uint32_t out = 0;
    for (int shift = 0; shift < 24; shift += 8) out |= ((p >> shift & 255) * 127 + 127) / 255 << shift;
    return out;
}

static void test_full_color_originals(const char *path)
{
    char folder[1100], images[1100], picture[1200];
    snprintf(images, sizeof images, "%s/Images", asset_root);
    CHECK(SDL_CreateDirectory(images));
    snprintf(picture, sizeof picture, "%s/Smooth.JPG", images);
    static uint8_t jpeg[1 << 16];
    size_t size = test_jpeg(jpeg, 640, 480, 3, smooth_blocks);
    FILE *file = fopen(picture, "wb");
    CHECK(file && fwrite(jpeg, 1, size, file) == size);
    if (file) fclose(file);
    snprintf(g_szGamePath, sizeof g_szGamePath, "%s", asset_root);
    snprintf(folder, sizeof folder, "%s/original-capture", asset_root);
    CHECK(SDL_CreateDirectory(folder));
    uint32_t first_capture = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, first_capture + 100) == RR_OK);
    const uint32_t *pixels = rr95_full_color_picture("Smooth", NULL);
    CHECK(pixels != NULL);
    static uint32_t full[640 * 480];
    if (pixels) memcpy(full, pixels, sizeof full);
    const int widths[] = {960, 1280, 1920};
    for (int sharp = 0; sharp < 2; ++sharp) for (int wide = 0; wide < 2; ++wide) for (int scaled = 0; scaled < 2; ++scaled)
    for (unsigned size = 0; size < sizeof widths / sizeof *widths; ++size) {
        configure(path, false, sharp != 0);
        CHECK(rr95_widescreen_select(wide != 0));
        CHECK(real_renderer->set_integer_scaling(g_shim.renderer, scaled != 0) == RR_OK);
        CHECK(platform_api.window_set_size(g_shim.window, (uint32_t)widths[size], widths[size] * 9 / 16) == RR_OK);
        CHECK(rr95_full_color_pictures_startup(settings) && rr95_full_color_pictures_enabled());
        CHECK(rr_feature_flag_save(settings, "RR95FullColorPictures", false));
        CHECK(rr95_full_color_pictures_startup(settings) && !rr95_full_color_pictures_enabled());
        RRRect before_rect, after_rect;
        SDL_Surface *before = original_scene(folder, full, &before_rect);
        CHECK(last.art_pixels == NULL && last.art_path == NULL);
        CHECK(rr_feature_flag_save(settings, "RR95FullColorPictures", true));
        CHECK(rr95_full_color_pictures_startup(settings) && rr95_full_color_pictures_enabled());
        SDL_Surface *after = original_scene(folder, full, &after_rect);
        CHECK(last.art_pixels != NULL && last.art_path == NULL && last.art_generation != 0);
        CHECK(!rr95_menu_art_active() && last.menu_owners == NULL && last.menu_width == 0);
        CHECK(!memcmp(&before_rect, &after_rect, sizeof before_rect));
        if (before && after) {
            RRRect r = after_rect;
            uint32_t text = 0, outside = 0, art = 0, dim = 0, red = 0, odd = 0;
            for (int y = 0; y < after->h; ++y) {
                for (int x = 0; x < after->w; ++x) {
                    uint32_t a = read_pixel(before, x, y), b = read_pixel(after, x, y);
                    bool inside = x >= r.x && y >= r.y && x < r.x + (int)r.width && y < r.y + (int)r.height;
                    if (!inside) {
                        outside += a != b;
                        continue;
                    }
                    int sx = (x - r.x) * 640 / (int)r.width, sy = (y - r.y) * 480 / (int)r.height;
                    if (sx % 8 == 0 || sx % 8 == 7 || sy % 8 == 0 || sy % 8 == 7) continue;
                    bool in_panel = sx < 296 && sy >= 296 && sy < 400;
                    bool in_label = in_panel && sx >= 16 && sy >= 304 && sy < 352;
                    bool in_red = sx >= 496 && sx < 544 && sy >= 16 && sy < 64;
                    if (in_label && a == 0xffff00) text += b != a;
                    else if (in_label) continue;
                    else if (in_red) red += b != a;
                    else if (in_panel) dim += !close_to(b, dimmed(full[sy * 640 + sx]), 2);
                    else {
                        art += b != full[sy * 640 + sx];
                        odd += !packed(b);
                    }
                }
            }
            CHECK(text == 0);
            CHECK(outside == 0);
            CHECK(art == 0);
            CHECK(dim == 0);
            CHECK(red == 0);
            CHECK(odd > 1000);
        }
        if (before) SDL_DestroySurface(before);
        if (after) SDL_DestroySurface(after);
    }
    strcpy(g_pBackupBuffer, "Test");
    CHECK(real_renderer->set_integer_scaling(g_shim.renderer, false) == RR_OK);
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, 0) == RR_OK);
    uint32_t count = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    for (uint32_t i = first_capture; i < count; ++i) {
        char capture[1200];
        snprintf(capture, sizeof capture, "%s/frame_%04u.png", folder, (unsigned)i);
        CHECK(DeleteFileA(capture));
    }
    CHECK(SDL_RemovePath(folder));
    CHECK(DeleteFileA(picture));
    CHECK(SDL_RemovePath(images));
    g_szGamePath[0] = 0;
    CHECK(platform_api.window_set_size(g_shim.window, 960, 720) == RR_OK);
}

static void test_vertical_regions(const char *path)
{
    const int screens[] = {MENU_SCREEN_RESTROOM, MENU_SCREEN_JUKEBOX, MENU_SCREEN_INPUT, MENU_SCREEN_GRAPHICS};
    char folder[1100];
    snprintf(folder, sizeof folder, "%s/vertical-capture", asset_root);
    CHECK(SDL_CreateDirectory(folder));
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder,
                                      rr_renderer_sdl3_captured_frames(g_shim.renderer) + 256) == RR_OK);
    street_fixture("Vertical-wide.png", 0x2040e0, true);
    uint32_t first_capture = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    const int widths[] = {960, 1280, 1920, 2560};
    for (int sharp = 0; sharp < 2; ++sharp) for (unsigned size = 0; size < sizeof widths / sizeof *widths; ++size) {
        bool wide = widths[size] > 960;
        int canvas_width = wide ? 1280 : 960;
        int offset = (widths[size] - canvas_width) / 2;
        for (unsigned screen = 0; screen < sizeof screens / sizeof *screens; ++screen) {
            g_dwCurrentScreen = screens[screen];
            configure(path, true, sharp);
            strcpy(g_pBackupBuffer, "Vertical");
            CHECK(platform_api.window_set_size(g_shim.window, (uint32_t)widths[size], 720) == RR_OK);
            CHECK(rr95_widescreen_select(true));
            int column = screens[screen] == MENU_SCREEN_GRAPHICS ? 180 : 230;
            RECT done = {0, 422, column, 450}, label = {25, 424, column, 450};
            rr95_wide_menu_effects((void *)(uintptr_t)1, &done);
            restore(g_pOverlaySurface, &done);
            draw("Done", label, RGB(255, 255, 255), DT_SINGLELINE);
            rr95_wide_menu_clear();
            publish();
            CHECK(last.menu_regions[0].anchor == RR_MENU_LEFT);
            CHECK(last.menu_width == (wide ? 853u : 640u));
            RECT bounds = ink_bounds();
            double text_scale = last.text_height / 480.0;
            CHECK(bounds.left >= 25 * text_scale - 1 && bounds.right <= column * text_scale);
            SDL_Surface *image = capture_menu(folder);
            if (image) {
                CHECK(near_color(image, offset + column * 3 / 2 - 2, 670, 0x102070));
                CHECK(near_color(image, offset + column * 3 / 2 + 2, 670, 0x2040e0));
                SDL_DestroySurface(image);
            }
            RECT home = {0, 450, column, 480}, home_text = {25, 452, column, 480};
            rr95_wide_menu_effects((void *)(uintptr_t)2, &home);
            restore(g_pOverlaySurface, &home);
            draw("Go Home", home_text, RGB(255, 255, 255), DT_SINGLELINE);
            rr95_wide_menu_clear();
            publish();
            CHECK(last.menu_regions[1].anchor == RR_MENU_LEFT);
            image = capture_menu(folder);
            if (image) {
                CHECK(near_color(image, offset + column * 3 / 2 - 2, 710, 0x102070));
                CHECK(near_color(image, offset + column * 3 / 2 + 2, 710, 0x2040e0));
                SDL_DestroySurface(image);
            }

            RECT help = {316, 122, 616, 266};
            rr95_wide_menu_text((void *)(uintptr_t)3, &help, DT_RIGHT, 4);
            restore(g_pOverlaySurface, &help);
            draw("Choose the video quality.", help, RGB(255, 255, 255), DT_WORDBREAK);
            rr95_wide_menu_clear();
            /* All four rows, including the row at y=408, must move by the help's same offset. */
            for (int row = 0; row < 4; ++row) {
                RECT rect = {316, 300 + row * 36, 576, 330 + row * 36};
                RECT text = {341, rect.top + 2, rect.right, rect.bottom};
                rr95_wide_menu_effects((void *)(uintptr_t)(4 + row), &rect);
                restore(g_pOverlaySurface, &rect);
                draw(row == 3 ? "Hi-res upscaled videos" : "Videos", text, RGB(255, 255, 255), DT_SINGLELINE);
                rr95_wide_menu_clear();
            }
            publish();
            CHECK(last.menu_region_count == 7);
            for (int row = 0; row < 4; ++row) {
                CHECK(last.menu_regions[3 + row].anchor == RR_MENU_RIGHT);
                RRRect dst = rr_wide_menu_region(&last.menu_regions[3 + row], last.menu_width);
                RRRect parent = rr_wide_menu_region(&last.menu_regions[2], last.menu_width);
                CHECK(dst.x == parent.x && dst.width == 260 && dst.y == 300 + row * 36);
            }
            int left = wide ? 529 : 316;
            image = capture_menu(folder);
            if (image) {
                CHECK(near_color(image, offset + left * 3 / 2 + 3, 710, 0x2040e0));
                for (int row = 0; row < 4; ++row)
                    CHECK(near_color(image, offset + left * 3 / 2 + 3, (300 + row * 36) * 3 / 2 + 10, 0x102070));
                if (wide) CHECK(near_color(image, offset + 316 * 3 / 2 + 3, 630, 0x2040e0));
                SDL_DestroySurface(image);
            }
            float x, y;
            float click_x = offset + (left + 10) * (float)canvas_width / last.menu_width;
            if (offset) {
                CHECK(real_renderer->window_to_logical(g_shim.renderer, offset - 2.0f, 670, &x, &y) == RR_OK && x == -1);
                CHECK(real_renderer->window_to_logical(g_shim.renderer, offset + canvas_width + 2.0f, 670, &x, &y) == RR_OK && x == -1);
            }
            CHECK(real_renderer->window_to_logical(g_shim.renderer, click_x, 423 * 1.5f, &x, &y) == RR_OK);
            CHECK(x > 325.8f && x < 326.2f && y == 423);
            RRRect captured = {316, 408, 260, 30};
            CHECK(real_renderer->window_to_control != NULL);
            for (int delta = -100; delta <= 300; delta += 200) {
                float outside_x = offset + (left + delta) * (float)canvas_width / last.menu_width;
                CHECK(real_renderer->window_to_control(g_shim.renderer, &captured, outside_x, 750, &x, &y) == RR_OK);
                CHECK(x > 315.8f + delta && x < 316.2f + delta && y == 500);
            }
            if (wide) {
                int resized_width = widths[size] == 1280 ? 2560 : 1280;
                int resized_offset = (resized_width - 1280) / 2;
                CHECK(platform_api.window_set_size(g_shim.window, (uint32_t)resized_width, 720) == RR_OK);
                publish();
                RRRect resized;
                CHECK(real_renderer->menu_rect(g_shim.renderer, &last, &resized) == RR_OK);
                CHECK(resized.x == resized_offset && resized.width == 1280 && last.menu_width == 853);
                image = capture_menu(folder);
                if (image) {
                    CHECK(near_color(image, resized_offset + left * 3 / 2 + 3, 630, 0x102070));
                    SDL_DestroySurface(image);
                }
                CHECK(real_renderer->window_to_logical(g_shim.renderer,
                      resized_offset + (left + 10) * 1280.0f / last.menu_width, 423 * 1.5f, &x, &y) == RR_OK);
                CHECK(x > 325.8f && x < 326.2f && y == 423);
                CHECK(platform_api.window_set_size(g_shim.window, (uint32_t)widths[size], 720) == RR_OK);
                publish();
                image = capture_menu(folder);
                if (image) SDL_DestroySurface(image);
            }
            for (int row = 0; row < 4; ++row) {
                RECT rect = {316, 300 + row * 36, 576, 330 + row * 36};
                restore(g_pBackBuffer, &rect);
            }
            publish();
            image = capture_menu(folder);
            if (image) { CHECK(near_color(image, offset + left * 3 / 2 + 3, 630, 0x2040e0)); SDL_DestroySurface(image); }
            if (wide) {
                CHECK(real_renderer->window_to_logical(g_shim.renderer, click_x, 423 * 1.5f, &x, &y) == RR_OK);
                CHECK(x == -1);
            }
        }
    }
    remove_street_fixture("Vertical-wide.png");
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, 0) == RR_OK);
    uint32_t count = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    for (uint32_t i = first_capture; i < count; ++i) {
        char capture[1200];
        snprintf(capture, sizeof capture, "%s/frame_%04u.png", folder, (unsigned)i);
        CHECK(DeleteFileA(capture));
    }
    CHECK(SDL_RemovePath(folder));
    strcpy(g_pBackupBuffer, "Test");
    g_dwCurrentScreen = MENU_SCREEN_RESTROOM;
    CHECK(platform_api.window_set_size(g_shim.window, 960, 720) == RR_OK);
}

static void test_centered_intro(const char *path)
{
    char folder[1100];
    snprintf(folder, sizeof folder, "%s/intro-capture", asset_root);
    CHECK(SDL_CreateDirectory(folder));
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder,
                                      rr_renderer_sdl3_captured_frames(g_shim.renderer) + 256) == RR_OK);
    street_fixture("Splash-wide.png", 0x2040e0, true);
    street_fixture("Splash.png", 0x2040e0, false);
    street_fixture("Credits-wide.png", 0x2040e0, true);
    street_fixture("Credits.png", 0x2040e0, false);
    uint32_t first_capture = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    for (int sharp = 0; sharp < 2; ++sharp) for (int wide = 0; wide < 2; ++wide) {
        g_dwCurrentScreen = 0;
        configure(path, true, sharp);
        CHECK(platform_api.window_set_size(g_shim.window, wide ? 1280 : 960, 720) == RR_OK);
        CHECK(rr95_widescreen_select(true));
        strcpy(g_pBackupBuffer, "Splash");
        RECT title = {0, 36, 640, 72};
        draw("A Buzz Puppet Production", title, RGB(255, 255, 255), DT_CENTER | DT_SINGLELINE);
        publish();
        CHECK(last.menu_centered && last.menu_owners == NULL && last.menu_width == 0);
        CHECK(last.text_width == (sharp ? 960u : 640u));
        RRRect rect;
        CHECK(real_renderer->menu_rect(g_shim.renderer, &last, &rect) == RR_OK);
        CHECK(rect.x == (wide ? 160 : 0) && rect.width == 960 && rect.height == 720);
        RECT ink = ink_bounds();
        CHECK(abs((int)(ink.left + ink.right) - (int)last.text_width) <= 4);
        SDL_Surface *image = capture_menu(folder);
        if (image) {
            CHECK(near_color(image, 2, 400, 0x2040e0));
            CHECK(near_color(image, image->w - 3, 400, 0x2040e0));
            SDL_DestroySurface(image);
        }

        g_dwCurrentScreen = MENU_SCREEN_CREDITS;
        strcpy(g_pBackupBuffer, "Credits");
        CHECK(IDirectDrawSurface_BltFast(g_pOverlaySurface, 0, 0, g_pBackBuffer, NULL, DDBLTFAST_WAIT) == DD_OK);
        RECT paragraph = {36, 48, 616, 144};
        draw_on(g_pOverlaySurface, "Road Rash PC credits remain left aligned inside a centered block.",
                paragraph, RGB(255, 255, 255), DT_WORDBREAK);
        CHECK(IDirectDrawSurface_BltFast(g_pMenuFrontSurface, 0, 0, g_pOverlaySurface, NULL, DDBLTFAST_WAIT) == DD_OK);
        g_shim.present_hook();
        CHECK(last.menu_centered && last.menu_owners == NULL && last.text_pixels != NULL);
        CHECK(real_renderer->menu_rect(g_shim.renderer, &last, &rect) == RR_OK);
        CHECK(rect.x == (wide ? 160 : 0) && rect.width == 960);
        ink = ink_bounds();
        double scale = last.text_height / 480.0;
        CHECK(ink.left >= 36 * scale - 3 && ink.left <= 36 * scale + 3);
        CHECK(ink.right < 616 * scale + 3);
        image = capture_menu(folder);
        if (image) { CHECK(near_color(image, 2, 400, 0x2040e0)); SDL_DestroySurface(image); }

        CHECK(rr95_widescreen_select(false));
        g_shim.present_hook();
        CHECK(!last.menu_centered && last.menu_owners == NULL);
        CHECK(real_renderer->menu_rect(g_shim.renderer, &last, &rect) == RR_OK);
        CHECK(rect.x == (wide ? 160 : 0) && rect.width == 960);
        CHECK(rr95_widescreen_select(true));
        strcpy(g_pBackupBuffer, "Broken");
        g_shim.present_hook();
        CHECK(last.menu_centered);
        CHECK(real_renderer->menu_rect(g_shim.renderer, &last, &rect) == RR_OK);
        CHECK(rect.x == (wide ? 160 : 0) && rect.width == 960);
    }
    remove_street_fixture("Splash-wide.png");
    remove_street_fixture("Splash.png");
    remove_street_fixture("Credits-wide.png");
    remove_street_fixture("Credits.png");
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, 0) == RR_OK);
    uint32_t count = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    for (uint32_t i = first_capture; i < count; ++i) {
        char capture[1200];
        snprintf(capture, sizeof capture, "%s/frame_%04u.png", folder, (unsigned)i);
        CHECK(DeleteFileA(capture));
    }
    CHECK(SDL_RemovePath(folder));
    strcpy(g_pBackupBuffer, "Test");
    g_dwCurrentScreen = MENU_SCREEN_RESTROOM;
    CHECK(platform_api.window_set_size(g_shim.window, 960, 720) == RR_OK);
}

static void test_credits(const char *path)
{
    configure(path, true, true);
    g_dwCurrentScreen = MENU_SCREEN_CREDITS;
    CHECK(IDirectDrawSurface_BltFast(g_pOverlaySurface, 0, 0, g_pBackBuffer, NULL, DDBLTFAST_WAIT) == DD_OK);
    CHECK(IDirectDrawSurface_BltFast(g_pMenuFrontSurface, 0, 0, g_pOverlaySurface, NULL, DDBLTFAST_WAIT) == DD_OK);
    g_shim.present_hook();
    CHECK(last.art_original == last.art_dimmed);
    CHECK(last.art_backdrop && last.art_backdrop[0] == RR_MENU_BACKDROP_ORIGINAL);
    g_dwCurrentScreen = MENU_SCREEN_RESTROOM;
}

static void credits_picture(uint16_t ground, uint16_t window_color, const char *name)
{
    RECT window = {146, 230, 404, 480};
    fill(g_pBackBuffer, NULL, ground);
    fill(g_pBackBuffer, &window, window_color);
    fill(g_pOverlaySurface, NULL, (ground >> 1) & 0x7bef);
    fill(g_pOverlaySurface, &window, (window_color >> 1) & 0x7bef);
    snprintf(g_pBackupBuffer, sizeof g_pBackupBuffer, "%s", name);
    restore(g_pBackBuffer, NULL);
}

static bool ends_with(const char *text, const char *tail)
{
    size_t a = text ? strlen(text) : 0, b = strlen(tail);
    return a >= b && !_stricmp(text + a - b, tail);
}

static size_t off_color(SDL_Surface *image, RRRect rect, uint32_t expected)
{
    size_t count = 0;
    for (uint32_t y = 4; y + 4 < rect.height; y += 8)
        for (uint32_t x = 4; x + 4 < rect.width; x += 8)
            count += !near_color(image, rect.x + (int)x, rect.y + (int)y, expected);
    return count;
}

static void test_credits_first_paint(const char *path)
{
    char folder[1100];
    snprintf(folder, sizeof folder, "%s/credits-capture", asset_root);
    CHECK(SDL_CreateDirectory(folder));
    uint32_t first = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, first + 64) == RR_OK);
    street_fixture("Splash-wide.png", 0x2040e0, true);
    street_fixture("Credits-wide.png", 0xe08020, true);
    for (int sharp = 0; sharp < 2; ++sharp) for (int wide = 0; wide < 2; ++wide) {
        g_dwCurrentScreen = 0;
        configure(path, true, sharp);
        CHECK(rr95_widescreen_select(wide != 0));
        CHECK(platform_api.window_set_size(g_shim.window, wide ? 1280 : 960, 720) == RR_OK);
        credits_picture(0x3186, 0xf800, "Splash");
        publish();
        CHECK(ends_with(last.art_path, "Splash-wide.png"));

        g_dwCurrentScreen = MENU_SCREEN_CREDITS;
        credits_picture(0x3186, 0x001f, "Credits");
        publish();
        CHECK(ends_with(last.art_path, "Credits-wide.png"));
        CHECK(last.art_original == last.art_dimmed);
        RRRect rect;
        CHECK(real_renderer->menu_rect(g_shim.renderer, &last, &rect) == RR_OK);
        SDL_Surface *image = capture_menu(folder);
        if (image) {
            CHECK(off_color(image, rect, 0xe08020) == 0);
            SDL_DestroySurface(image);
        }

        CHECK(IDirectDrawSurface_BltFast(g_pOverlaySurface, 0, 0, g_pBackBuffer, NULL, DDBLTFAST_WAIT) == DD_OK);
        RECT line = {0, 48, 640, 72};
        draw_on(g_pOverlaySurface, "Road Rash PC", line, RGB(255, 255, 255), DT_CENTER | DT_SINGLELINE);
        CHECK(IDirectDrawSurface_BltFast(g_pMenuFrontSurface, 0, 0, g_pOverlaySurface, NULL, DDBLTFAST_WAIT) == DD_OK);
        g_shim.present_hook();
        CHECK(ends_with(last.art_path, "Credits-wide.png"));
        image = capture_menu(folder);
        if (image) {
            RRRect lower = {rect.x, rect.y + (int)rect.height / 4, rect.width, rect.height * 3 / 4};
            CHECK(off_color(image, lower, 0xe08020) == 0);
            SDL_DestroySurface(image);
        }
    }
    remove_street_fixture("Splash-wide.png");
    remove_street_fixture("Credits-wide.png");
    CHECK(rr_renderer_sdl3_set_capture(g_shim.renderer, folder, 0) == RR_OK);
    uint32_t count = rr_renderer_sdl3_captured_frames(g_shim.renderer);
    for (uint32_t i = first; i < count; ++i) {
        char capture[1200];
        snprintf(capture, sizeof capture, "%s/frame_%04u.png", folder, (unsigned)i);
        CHECK(DeleteFileA(capture));
    }
    CHECK(SDL_RemovePath(folder));
    strcpy(g_pBackupBuffer, "Test");
    g_dwCurrentScreen = MENU_SCREEN_RESTROOM;
    CHECK(platform_api.window_set_size(g_shim.window, 960, 720) == RR_OK);
}

static void test_sharp_text_repair(const char *path)
{
    static const uint8_t stored[][4] = {{2}, {0xff}, {1, 0, 0, 0}};
    static const size_t sizes[] = {1, 1, 4};
    for (int i = 0; i < 3; ++i) {
        if (settings) CHECK(rr_settings_close(settings) == RR_OK);
        settings = NULL;
        remove(path);
        CHECK(rr_settings_open(path, &settings) == RR_OK);
        RRSettingsKey *key = NULL;
        CHECK(rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) == RR_OK);
        CHECK(rr_settings_set(key, "RR95SharpText", RR_SETTING_BINARY, stored[i], sizes[i]) == RR_OK);
        CHECK(rr95_sharp_text_startup(settings) && rr95_sharp_text_enabled());
        uint8_t value[4] = {9};
        size_t size = sizeof value;
        RRSettingType type;
        CHECK(rr_settings_get(key, "RR95SharpText", &type, value, &size) == RR_OK);
        CHECK(type == RR_SETTING_BINARY && size == 1 && value[0] == 1);
        CHECK(rr95_sharp_text_select(false) && !rr95_sharp_text_enabled());
        CHECK(rr95_sharp_text_select(true) && rr95_sharp_text_enabled());
        rr_settings_close_key(key);
    }
}

static RRStatus widescreen_output(RRRenderer *renderer, uint32_t *width, uint32_t *height)
{
    (void)renderer;
    *width = 1920;
    *height = 1080;
    return RR_OK;
}

static void test_race_resolutions(const char *path)
{
    configure(path, false, false);
    CHECK(rr95_race_resolution_startup(settings));
    CHECK(rr95_race_resolution_enabled() && rr95_race_resolution_choice() == RR_RACE_480P);
    renderer_api.output_size = widescreen_output;
    g_bHiRes = 1;
    static const int heights[] = {480, 540, 720, 1080};
    for (int i = RR_RACE_540P; i < RR_RACE_HEIGHTS; ++i) {
        int h = heights[i];
        CHECK(rr95_race_resolution_select((RRRaceResolution)i));
        CHECK(rr_settings_close(settings) == RR_OK);
        CHECK(rr_settings_open(path, &settings) == RR_OK);
        CHECK(rr95_race_resolution_startup(settings) && rr95_race_resolution_choice() == (RRRaceResolution)i);
        CHECK(rr95_widescreen_startup(settings));
        for (int wide = 0; wide <= 1; ++wide) {
            CHECK(rr95_widescreen_select(wide));
            for (int integer = 0; integer <= 1; ++integer) {
                g_shim.display.integer_scaling = integer;
                g_bInset = 1;
                int width = rr95_wide_screen_width(640);
                CHECK(width == (wide ? h * 16 / 9 : h * 4 / 3) && rr95_race_px(480) == h);
                CHECK(rr95_wide_raster_width(g_nViewWidth * 2) == width);
                CHECK(!g_bInset && rr95_wide_scene_inset(rr95_wide_dash_inset()) == 0);
                rr95_wide_race_end();
            }
        }
    }
    g_bHiRes = 0;
    g_bInset = 1;
    CHECK(rr95_wide_screen_width(320) == 320 && rr95_race_px(240) == 240 && g_bInset);
    rr95_wide_race_end();
    g_bInset = 0;
    g_shim.display.integer_scaling = false;
    renderer_api.output_size = real_renderer->output_size;
}

int main(int argc, char **argv)
{
    const char *directory = argc > 1 ? argv[1] : "menu-compositing";
    char art_folder[1024], art_path[1100], settings_path[1100];
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    SDL_CreateDirectory(directory);
    snprintf(art_folder, sizeof art_folder, "%s/rr95data/IMAGES", directory);
    SDL_CreateDirectory(art_folder);
    snprintf(art_folder, sizeof art_folder, "%s/rr95data/hq", directory);
    SDL_CreateDirectory(art_folder);
    snprintf(art_path, sizeof art_path, "%s/Test.png", art_folder);
    SDL_Surface *image = SDL_CreateSurface(640, 480, SDL_PIXELFORMAT_XRGB8888);
    CHECK(image && SDL_FillSurfaceRect(image, NULL, 0x2040e0) && SDL_SavePNG(image, art_path));
    if (image) SDL_DestroySurface(image);
    snprintf(art_path, sizeof art_path, "%s/Broken.png", art_folder);
    FILE *file = fopen(art_path, "wb");
    CHECK(file != NULL);
    if (file) { fputs("not a PNG", file); fclose(file); }
    snprintf(settings_path, sizeof settings_path, "%s/test.ini", directory);
    asset_root = directory;
    platform_api = *rr_platform_sdl3();
    platform_api.executable_directory = executable_directory;
    real_renderer = rr_renderer_sdl3();
    renderer_api = *real_renderer;
    renderer_api.set_presentation = set_presentation;
    g_shim.platform_api = &platform_api;
    g_shim.renderer_api = &renderer_api;
    g_shim.main_thread = GetCurrentThreadId();
    RRPlatformDesc platform = {"data"};
    CHECK(platform_api.initialize(&platform, &g_shim.platform) == RR_OK);
    RRWindowDesc window = {"menu composition", 960, 720, RR_WINDOW_RESIZABLE};
    CHECK(platform_api.window_create(g_shim.platform, &window, &g_shim.window) == RR_OK);
    CHECK(DirectDrawCreate(NULL, &dd, NULL) == DD_OK);
    CHECK(IDirectDraw_SetCooperativeLevel(dd, (HWND)(uintptr_t)1, DDSCL_NORMAL) == DD_OK);
    CHECK(IDirectDraw_SetDisplayMode(dd, 640, 480, 16) == DD_OK);
    g_pMenuFrontSurface = surface(true);
    g_pPrimarySurface = surface(false);
    g_pBackBuffer = surface(false);
    g_pOverlaySurface = surface(false);
    font = CreateFontA(24, 0, 0, 0, FW_BOLD, 0, 0, 0, ANSI_CHARSET, OUT_TT_PRECIS,
                       CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, "Arial");
    CHECK(font != NULL);
    test_street_art(settings_path);
    test_postcard_art(settings_path);
    test_street_regions(settings_path);
    test_pending_scene(settings_path);
    test_scene_snapshot_failure(settings_path);
    test_backdrop(settings_path);
    test_glyph_capture(settings_path);
    test_mixer_outline_capture(settings_path);
    test_image_capture(settings_path);
    test_live_font_toggle(settings_path);
    test_text(settings_path);
    test_snapshot_read(settings_path);
    test_redraw(settings_path);
    test_wide_regions(settings_path);
    test_vertical_regions(settings_path);
    test_centered_intro(settings_path);
    test_credits(settings_path);
    test_credits_first_paint(settings_path);
    test_video_clear(settings_path);
    test_showroom_overlay(settings_path);
    test_menu_art_switch(settings_path);
    test_sharp_text_repair(settings_path);
    test_full_color_originals(settings_path);
    test_race_resolutions(settings_path);
    DeleteObject(font);
    CHECK(IDirectDrawSurface_Release(g_pPrimarySurface) == 0);
    CHECK(IDirectDrawSurface_Release(g_pMenuFrontSurface) == 0);
    CHECK(IDirectDrawSurface_Release(g_pBackBuffer) == 0);
    CHECK(IDirectDrawSurface_Release(g_pOverlaySurface) == 0);
    CHECK(rr_settings_close(settings) == RR_OK);
    IDirectDraw_Release(dd);
    real_renderer->shutdown(g_shim.renderer);
    platform_api.window_destroy(g_shim.window);
    platform_api.shutdown(g_shim.platform);
    if (failures) { fprintf(stderr, "%d menu composition checks failed\n", failures); return 1; }
    puts("Menu composition checks passed");
    return 0;
}
