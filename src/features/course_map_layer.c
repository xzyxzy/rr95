#include <windows.h>
#include <ddraw.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "course_map.h"
#include "../shim/shim.h"

void shim_log(const char *format, ...);

extern int g_dwScreenWidth, g_dwScreenHeight;
extern BYTE g_bGamePaused;
extern BYTE g_abFullBrightPalette[0x400];
extern LPDIRECTDRAWPALETTE g_pScreenPalette;

static RRRect race_rect;
static uint32_t rect_output_w, rect_output_h;
static int rect_screen_w, rect_screen_h;
static bool rect_ready, logged;
static uint32_t *route, *canvas;
static size_t capacity;
static int canvas_w, canvas_h;
static const RRCourseMap *route_map;
static unsigned route_serial;
static float route_scale;
static uint64_t generation;

static bool picture_rect(const RRPresentation *presentation, RRRect *out)
{
    uint32_t width = 0, height = 0;
    if (!g_shim.renderer || !g_shim.renderer_api || !g_shim.renderer_api->output_size || !g_shim.renderer_api->menu_rect ||
        g_shim.renderer_api->output_size(g_shim.renderer, &width, &height) != RR_OK)
        return false;
    if (!rect_ready || width != rect_output_w || height != rect_output_h || g_dwScreenWidth != rect_screen_w ||
        g_dwScreenHeight != rect_screen_h) {
        RRPresentation copy = *presentation;
        copy.hud_pixels = NULL;
        copy.under_hud.pixels = NULL;
        if (g_shim.renderer_api->menu_rect(g_shim.renderer, &copy, &race_rect) != RR_OK) return false;
        rect_output_w = width;
        rect_output_h = height;
        rect_screen_w = g_dwScreenWidth;
        rect_screen_h = g_dwScreenHeight;
        rect_ready = true;
    }
    *out = race_rect;
    return true;
}

static float picture_light(void)
{
    PALETTEENTRY live[256];
    if (!g_pScreenPalette || IDirectDrawPalette_GetEntries(g_pScreenPalette, 0, 0, 256, live) != DD_OK) return 1.0f;
    long shown = 0, full = 0;
    for (int i = 0; i < 256; i++) {
        shown += live[i].peRed + live[i].peGreen + live[i].peBlue;
        full += g_abFullBrightPalette[i * 4] + g_abFullBrightPalette[i * 4 + 1] + g_abFullBrightPalette[i * 4 + 2];
    }
    if (full <= 0 || shown >= full) return 1.0f;
    return (float)shown / (float)full;
}

static void dim(uint32_t *pixels, size_t count, float light)
{
    uint32_t k = (uint32_t)lroundf(light * 256.0f);
    for (size_t i = 0; i < count; i++) {
        uint32_t p = pixels[i];
        pixels[i] = (p & 0xff000000u) | ((((p >> 16) & 0xff) * k >> 8) << 16) | ((((p >> 8) & 0xff) * k >> 8) << 8) |
                    ((p & 0xff) * k >> 8);
    }
}

static bool room_for(int width, int height)
{
    size_t need = (size_t)width * (size_t)height;
    if (need <= capacity) return true;
    uint32_t *a = realloc(route, need * sizeof *a), *b = a ? realloc(canvas, need * sizeof *b) : NULL;
    if (a) route = a;
    if (b) canvas = b;
    if (!a || !b) return false;
    capacity = need;
    return true;
}

void rr95_course_map_layer(RRPresentation *presentation)
{
    if (!presentation) return;
    presentation->under_hud = (RRHudLayer){0};
    RRMapFrame frame;
    RRRect rect;
    if (presentation->menu || g_bGamePaused || !rr95_course_map_smooth() || !rr95_course_map_frame(&frame) || frame.picture_h <= 0 ||
        frame.picture_w <= 0 || !picture_rect(presentation, &rect) || !rect.width || !rect.height) {
        if (presentation->menu) rect_ready = false;
        return;
    }
    float scale = rect.height / (float)frame.picture_h, across = rect.width / (float)frame.picture_w;
    float unit = scale * frame.map->view_height / 480.0f;
    int width, height;
    rr_course_map_smooth_size(frame.map, scale, &width, &height);
    if (width > 4096 || height > 4096 || !room_for(width, height)) return;
    if (route_map != frame.map || route_serial != frame.layout_serial || route_scale != scale || width != canvas_w ||
        height != canvas_h) {
        RRMapCanvas cache = {route, width, height};
        if (!rr_course_map_smooth_route(frame.map, scale, unit, &cache)) return;
        route_map = frame.map;
        route_serial = frame.layout_serial;
        route_scale = scale;
        canvas_w = width;
        canvas_h = height;
        if (!logged) shim_log("course map: drawn at the window's resolution, %dx%d, %.2f pixels a race row", width, height, scale);
        logged = true;
    }
    memcpy(canvas, route, (size_t)width * height * sizeof *canvas);
    RRMapCanvas out = {canvas, width, height};
    for (int i = 0; i < frame.dot_count; i++)
        rr_course_map_smooth_dot(&out, frame.dots[i].x * scale, frame.dots[i].y * scale, unit, frame.dots[i].kind);
    /* The race picture fades through its palette; follow it so the map does not glow over a dark screen. */
    float light = picture_light();
    if (light < 0.995f) dim(canvas, (size_t)width * height, light);
    presentation->under_hud = (RRHudLayer){canvas, (uint32_t)width, (uint32_t)height,
                                           (int32_t)lroundf(frame.x * across) - RR_MAP_SMOOTH_PAD,
                                           (int32_t)lroundf(frame.y * scale) - RR_MAP_SMOOTH_PAD, ++generation, {0}};
}
