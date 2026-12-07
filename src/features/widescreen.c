#include <windows.h>
#include <ddraw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "widescreen.h"
#include "full_color_pictures.h"
#include "full_color_sky.h"
#include "race_picture.h"
#include "race_resolution.h"
#include "../compat/race_resolution_bridge.h"
#include "sharp_text.h"
#include "../compat/widescreen_bridge.h"
#include "../renderer/wide_layout.h"
#include "feature_files.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"
#include "../shim/shim.h"
#include "SCREENFLOW.H"

extern int g_nViewWidth, g_nViewportBaseWidth, g_nViewHeight;
extern int g_dwScreenWidth, g_dwScreenHeight, g_dwInsetX, g_dwInsetY;
extern int g_nHorizonHalfWidth;
extern BYTE g_bHiRes, g_bInset, g_bBackBufferDDLocked;
extern LPDIRECTDRAWPALETTE g_pScreenPalette;
extern LPDIRECTDRAWSURFACE g_pBackBuffer, g_pOverlaySurface, g_pBackBufferDDSurface;
extern LPDIRECTDRAWSURFACE g_pPrimarySurface, g_pMenuFrontSurface;
extern char g_pBackupBuffer[MAX_PATH];
char InitResolution(void);
void LoadDashBackground(void);
void __fastcall ConfigureScaledViewport(int nWidth, int nHeight);

enum {
    LOW_RES_MAX_WIDTH = 1024, CHECK_MS = 100, SETTLE_MS = 250
};

static const char *const keys[] = {"RR95Widescreen", "RR95MenuArt"};
static const char *const shape_key = "RR95InsetShape";
static const char *const shape_words[] = {"classic", "wide"};
static const char *const frame_names[] = {"MATTE-wide.png", "MATTE-wide-169.png"};

static RRSettings *store;
static bool enabled = true, art_enabled = true;
static bool in_race, active;
static int base_width = 640, race_width = 640;
static int pending_width;
static uint64_t pending_since, last_check;
static char art_folders[2][MAX_PATH];
static char art_for[MAX_PATH], art_path[MAX_PATH * 3];
static bool art_for_wide;
static int art_state = -1;
static int art_available = -1;
static char frame_path[MAX_PATH * 3];
static int frame_state = -1;
static uint32_t inset_shape, inset_width = RR_WIDE_INSET_WIDTH;

enum { MENU_WIDTH = 640, MENU_HEIGHT = 480 };
static uint8_t work_backdrop[MENU_WIDTH * MENU_HEIGHT], front_backdrop[MENU_WIDTH * MENU_HEIGHT];
static void *backdrop_work, *backdrop_front, *backdrop_original, *backdrop_dimmed;
static bool backdrop_credits;
static uint8_t work_owners[MENU_WIDTH * MENU_HEIGHT], front_owners[MENU_WIDTH * MENU_HEIGHT];
static RRMenuRegion work_regions[RR_MENU_REGION_LIMIT], front_regions[RR_MENU_REGION_LIMIT];
static void *region_windows[RR_MENU_REGION_LIMIT];
static uint32_t region_count, front_region_count;
static uint8_t text_region;
static bool work_dimmed, front_dimmed;
static uint64_t background_generation;
static struct {
    RRRenderer *renderer;
    RRSurface *original, *dimmed;
    RRSurfaceDesc shape;
    uint64_t generation;
    char name[MAX_PATH];
    bool valid, credits;
} front_scene;

static void reset_work_regions(void)
{
    memset(work_owners, 0, sizeof work_owners);
    region_count = text_region = 0;
    work_dimmed = false;
}

static void reset_front_regions(void)
{
    memset(front_owners, 0, sizeof front_owners);
    front_region_count = 0;
    front_dimmed = false;
}

static void reset_regions(void)
{
    reset_work_regions();
    reset_front_regions();
}

static void clear_front_scene(void)
{
    if (front_scene.renderer == g_shim.renderer && g_shim.renderer_api && g_shim.renderer_api->surface_destroy) {
        if (front_scene.original) g_shim.renderer_api->surface_destroy(front_scene.original);
        if (front_scene.dimmed) g_shim.renderer_api->surface_destroy(front_scene.dimmed);
    }
    memset(&front_scene, 0, sizeof front_scene);
}

static bool copy_reference(RRSurface *source, RRSurface **copy, const RRSurfaceDesc *shape)
{
    const RRRendererApi *api = g_shim.renderer_api;
    if (!*copy && api->surface_create(g_shim.renderer, shape, copy) != RR_OK) return false;
    return api->surface_blit(*copy, NULL, source, NULL, RR_BLIT_NONE) == RR_OK;
}

/* RestoreBackBuffer rewrites its references before WM_PAINT publishes the menu. Keep the
 * comparison pixels and art name with that published frame, not the incoming scene. */
static void publish_front_scene(void)
{
    if (front_scene.valid && front_scene.renderer == g_shim.renderer &&
        front_scene.generation == background_generation && front_scene.credits == backdrop_credits &&
        !strcmp(front_scene.name, g_pBackupBuffer)) return;
    front_scene.valid = false;
    const RRRendererApi *api = g_shim.renderer_api;
    RRSurface *original = shim_ddraw_surface_backend(g_pBackBuffer);
    RRSurface *dimmed = shim_ddraw_surface_backend(backdrop_credits ? g_pBackBuffer : g_pOverlaySurface);
    RRSurfaceDesc shape, dark;
    if (!g_shim.renderer || !api || !api->surface_query || !api->surface_create || !api->surface_blit ||
        !api->surface_destroy || !original || !dimmed || api->surface_query(original, &shape) != RR_OK ||
        api->surface_query(dimmed, &dark) != RR_OK || shape.width != MENU_WIDTH || shape.height != MENU_HEIGHT ||
        (shape.format != RR_PIXEL_RGB555 && shape.format != RR_PIXEL_RGB565) ||
        dark.width != shape.width || dark.height != shape.height || dark.format != shape.format) return;
    if (front_scene.renderer != g_shim.renderer || front_scene.shape.width != shape.width ||
        front_scene.shape.height != shape.height || front_scene.shape.format != shape.format) clear_front_scene();
    front_scene.renderer = g_shim.renderer;
    front_scene.shape = shape;
    if (!copy_reference(original, &front_scene.original, &shape) ||
        !copy_reference(dimmed, &front_scene.dimmed, &shape)) return;
    snprintf(front_scene.name, sizeof front_scene.name, "%s", g_pBackupBuffer);
    front_scene.generation = background_generation;
    front_scene.credits = backdrop_credits;
    front_scene.valid = true;
}

static void sync_backdrop(void);

static void menu_region(void *window, const RECT *rect, RRMenuAnchor anchor, bool hit_test)
{
    sync_backdrop();
    text_region = 0;
    if (!window || !rect || rect->right <= rect->left || rect->bottom <= rect->top) return;
    uint32_t i = 0;
    while (i < region_count && region_windows[i] != window) ++i;
    if (i == RR_MENU_REGION_LIMIT) return;
    if (i == region_count) region_windows[region_count++] = window;
    work_regions[i] = (RRMenuRegion){{rect->left, rect->top, (uint32_t)(rect->right - rect->left),
                                    (uint32_t)(rect->bottom - rect->top)}, anchor, hit_test};
    text_region = (uint8_t)(i + 1);
}

static bool vertical_menu(void)
{
    return g_dwCurrentScreen == MENU_SCREEN_RESTROOM || g_dwCurrentScreen == MENU_SCREEN_JUKEBOX ||
           g_dwCurrentScreen == MENU_SCREEN_INPUT || g_dwCurrentScreen == MENU_SCREEN_GRAPHICS;
}

static bool bottom_grid(void)
{
    switch (g_dwCurrentScreen) {
    case MENU_SCREEN_MAIN:
    case MENU_SCREEN_TRACKS:
    case MENU_SCREEN_NETWORK_TRACKS:
    case MENU_SCREEN_CHARACTERS:
    case MENU_SCREEN_STREET:
    case MENU_SCREEN_OLLEYS:
    case MENU_SCREEN_RAT:
    case MENU_SCREEN_SPORT:
    case MENU_SCREEN_SUPER:
    case MENU_SCREEN_BIKE:
    case MENU_SCREEN_KLUB:
    case MENU_SCREEN_BULLETIN:
        return true;
    default:
        return false;
    }
}

void rr95_wide_menu_effects(void *window, const RECT *rect)
{
    text_region = 0;
    if (!rect) return;
    RRMenuAnchor anchor = RR_MENU_LEFT;
    if (rect->left == 0 && rect->right == MENU_WIDTH) anchor = RR_MENU_SPAN;
    /* Vertical menus keep their whole left column fixed. Their popups share the help's right
     * anchor, including lower rows and multi-column popup controls. */
    else if (vertical_menu() && rect->left > 0) anchor = RR_MENU_RIGHT;
    else if (bottom_grid() && rect->top >= 402 && rect->bottom <= MENU_HEIGHT) anchor = RR_MENU_GRID;
    menu_region(window, rect, anchor, true);
}

void rr95_wide_menu_control(void *pointer)
{
    MenuControl *control = pointer;
    RECT rect;
    text_region = 0;
    if (control && GetWindowRect(control->hWnd, &rect)) rr95_wide_menu_effects(control->hWnd, &rect);
}

void rr95_wide_menu_message(void *window, const RECT *rect, unsigned flags)
{
    RRMenuAnchor anchor = flags & 4 ? RR_MENU_SPAN : flags & 1 ? RR_MENU_CENTER :
                          flags & 2 ? RR_MENU_RIGHT : RR_MENU_LEFT;
    menu_region(window, rect, anchor, false);
}

void rr95_wide_menu_text(void *window, const RECT *rect, unsigned format, unsigned flags)
{
    RRMenuAnchor anchor = flags & 0x1000 ? RR_MENU_SPAN : flags & 0x900 ? RR_MENU_CENTER :
                          format & DT_RIGHT ? RR_MENU_RIGHT : RR_MENU_LEFT;
    menu_region(window, rect, anchor, false);
}

void rr95_wide_menu_stamp(void)
{
    static int stamp;
    RECT rect = {243, 0, MENU_WIDTH, MENU_HEIGHT};
    /* The flag is embedded in the centered postcard artwork, not aligned to the UI's right edge. */
    menu_region(&stamp, &rect, RR_MENU_CENTER, false);
}

void rr95_wide_menu_clear(void) { text_region = 0; }

bool rr95_wide_menu_text_region(RRMenuRegion *region)
{
    if (!text_region) return false;
    *region = work_regions[text_region - 1];
    return true;
}

static bool credits_screen(void)
{
    return g_dwCurrentScreen == MENU_SCREEN_CREDITS || g_dwCurrentScreen == MENU_SCREEN_END_CREDITS;
}

static void sync_backdrop(void)
{
    bool credits = credits_screen();
    void *work = credits ? (void *)g_pOverlaySurface : (void *)g_pPrimarySurface;
    bool front_changed = backdrop_front != (void *)g_pMenuFrontSurface ||
                         (front_scene.renderer && front_scene.renderer != g_shim.renderer);
    bool work_changed = backdrop_work != work || backdrop_original != (void *)g_pBackBuffer ||
                        backdrop_dimmed != (void *)g_pOverlaySurface || backdrop_credits != credits;
    if (front_changed) {
        /* A new front buffer is zero-filled by the backend, not a copy of the loaded artwork. */
        memset(front_backdrop, RR_MENU_BACKDROP_FILLED, sizeof front_backdrop);
        reset_front_regions();
        clear_front_scene();
    }
    if (front_changed || work_changed) {
        memset(work_backdrop, 0, sizeof work_backdrop);
        reset_work_regions();
        ++background_generation;
        backdrop_work = work;
        backdrop_front = g_pMenuFrontSurface;
        backdrop_original = g_pBackBuffer;
        backdrop_dimmed = g_pOverlaySurface;
        backdrop_credits = credits;
    }
}

void rr95_menu_art_surface_event(const ShimSurfaceChange *change)
{
    sync_backdrop();
    if (change->event == SHIM_SURFACE_FLIP) {
        memset(work_backdrop, 0, sizeof work_backdrop);
        memset(front_backdrop, 0, sizeof front_backdrop);
        reset_regions();
        clear_front_scene();
        ++background_generation;
        return;
    }
    if (change->event == SHIM_SURFACE_DESTROY) {
        if (change->surface == backdrop_front) {
            memset(front_backdrop, 0, sizeof front_backdrop);
            reset_front_regions();
            clear_front_scene();
            backdrop_front = NULL;
        }
        if (change->surface == backdrop_work || change->surface == backdrop_original || change->surface == backdrop_dimmed) {
            memset(work_backdrop, 0, sizeof work_backdrop);
            reset_work_regions();
            if (change->surface == backdrop_work) backdrop_work = NULL;
            if (change->surface == backdrop_original) backdrop_original = NULL;
            if (change->surface == backdrop_dimmed) backdrop_dimmed = NULL;
            ++background_generation;
        }
        return;
    }
    if ((change->surface == backdrop_original || change->surface == backdrop_dimmed) &&
        (change->event == SHIM_SURFACE_LOCK || change->event == SHIM_SURFACE_BLIT)) ++background_generation;
    uint8_t *dst = change->surface == backdrop_work ? work_backdrop :
                   change->surface == backdrop_front ? front_backdrop : NULL;
    if (!dst) return;
    const uint8_t *src = NULL;
    uint8_t kind = RR_MENU_BACKDROP_UNKNOWN;
    if (change->event == SHIM_SURFACE_BLIT) {
        if (!change->source) kind = RR_MENU_BACKDROP_FILLED;
        else if (change->source == backdrop_original) kind = RR_MENU_BACKDROP_ORIGINAL;
        else if (!backdrop_credits && change->source == backdrop_dimmed) kind = RR_MENU_BACKDROP_DIMMED;
        else if (change->source == backdrop_work) src = work_backdrop;
        else if (change->source == backdrop_front) src = front_backdrop;
    }
    if ((change->flags & RR_BLIT_SOURCE_COLOR_KEY) && !change->written) return;
    uint8_t *owners = dst == work_backdrop ? work_owners : front_owners;
    const uint8_t *source_owners = src == work_backdrop ? work_owners : src == front_backdrop ? front_owners : NULL;
    bool full = change->rect.left == 0 && change->rect.top == 0 &&
                change->rect.right == MENU_WIDTH && change->rect.bottom == MENU_HEIGHT;
    bool unkeyed = !(change->flags & RR_BLIT_SOURCE_COLOR_KEY);
    if (dst == work_backdrop && full && unkeyed && kind == RR_MENU_BACKDROP_ORIGINAL) {
        region_count = text_region = 0;
        work_dimmed = false;
    } else if (dst == work_backdrop && full && unkeyed && kind == RR_MENU_BACKDROP_DIMMED) {
        work_dimmed = true;
    }
    if (dst == work_backdrop && unkeyed && kind == RR_MENU_BACKDROP_ORIGINAL) {
        for (uint32_t i = 0; i < region_count; ++i) {
            const RRRect *r = &work_regions[i].source;
            if (change->rect.left <= r->x && change->rect.top <= r->y &&
                change->rect.right >= r->x + (int)r->width && change->rect.bottom >= r->y + (int)r->height)
                work_regions[i].hit_test = false;
        }
    }
    if (dst == front_backdrop && src == work_backdrop) {
        memcpy(front_regions, work_regions, sizeof front_regions);
        front_region_count = region_count;
        front_dimmed = work_dimmed;
    }
    int w = change->rect.right - change->rect.left, h = change->rect.bottom - change->rect.top;
    bool backwards = src == dst && change->rect.top > change->source_rect.top;
    for (int row = 0; row < h; ++row) {
        int y = backwards ? h - row - 1 : row;
        int dy = change->rect.top + y, sy = change->source_rect.top + y;
        bool reverse = src == dst && dy == sy && change->rect.left > change->source_rect.left;
        for (int col = 0; col < w; ++col) {
            int x = reverse ? w - col - 1 : col;
            int dx = change->rect.left + x, sx = change->source_rect.left + x;
            if (dx < 0 || dx >= MENU_WIDTH || dy < 0 || dy >= MENU_HEIGHT ||
                (change->written && !change->written[(size_t)y * w + x])) continue;
            bool source_inside = src && sx >= 0 && sx < MENU_WIDTH && sy >= 0 && sy < MENU_HEIGHT;
            dst[dy * MENU_WIDTH + dx] = source_inside ? src[sy * MENU_WIDTH + sx] : kind;
            uint8_t owner = source_inside && source_owners ? source_owners[sy * MENU_WIDTH + sx] : 0;
            if (!src && kind == RR_MENU_BACKDROP_DIMMED && text_region) {
                const RRRect *r = &work_regions[text_region - 1].source;
                if (dx >= r->x && dy >= r->y && dx < r->x + (int)r->width && dy < r->y + (int)r->height)
                    owner = text_region;
            }
            owners[dy * MENU_WIDTH + dx] = owner;
        }
    }
    /* The credits scroll on the overlay, but their first paint copies the primary surface. */
    if (dst == front_backdrop &&
        (src == work_backdrop || (backdrop_credits && change->source == (void *)g_pPrimarySurface)))
        publish_front_scene();
}

static RRStatus put(RRSettingsKey *key, const char *name, bool value)
{
    return rr_feature_value_put(key, name, value, true);
}

static bool save(void)
{
    if (!store) return false;
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key);
    if (status != RR_OK) return false;
    status = put(key, keys[0], enabled);
    if (status == RR_OK) status = put(key, keys[1], art_enabled);
    rr_settings_close_key(key);
    return status == RR_OK && rr_settings_flush(store) == RR_OK;
}

static void present_hook(void);

bool rr95_widescreen_startup(RRSettings *settings)
{
    store = settings;
    enabled = art_enabled = true;
    art_state = art_available = frame_state = -1;
    art_for[0] = art_path[0] = frame_path[0] = 0;
    inset_shape = 0;
    inset_width = RR_WIDE_INSET_WIDTH;
    clear_front_scene();
    background_generation = 0;
    backdrop_work = backdrop_front = backdrop_original = backdrop_dimmed = NULL;
    memset(work_backdrop, 0, sizeof work_backdrop);
    memset(front_backdrop, 0, sizeof front_backdrop);
    reset_regions();
    if (!settings) return false;
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key);
    if (status != RR_OK) return false;
    bool *values[] = {&enabled, &art_enabled};
    for (unsigned i = 0; i < 2 && status == RR_OK; ++i) {
        uint8_t flag = 0;
        RRStatus found = rr_feature_flag_read(key, keys[i], &flag);
        if (found == RR_ERROR_NOT_FOUND) status = put(key, keys[i], true);
        else if (found == RR_OK) *values[i] = flag;
        else if (found != RR_ERROR_ARGUMENT && found != RR_ERROR_BUFFER_SIZE) status = found;
    }
    if (status == RR_OK) {
        uint32_t stored = 0;
        RRStatus found = rr_feature_choice_get(key, shape_key, 2, &stored);
        if (found == RR_ERROR_NOT_FOUND) status = rr_feature_value_put(key, shape_key, inset_shape, false);
        else if (found == RR_OK) inset_shape = stored;
        else shim_log("widescreen: unreadable inset_shape, using classic");
    }
    rr_settings_close_key(key);
    rr95_exe_path(art_folders[0], sizeof art_folders[0], "rr95data\\IMAGES\\");
    rr95_exe_path(art_folders[1], sizeof art_folders[1], "rr95data\\hq\\");
    g_shim.present_hook = present_hook;
    shim_log("widescreen: %s, menu art %s (%s), inset shape %s", enabled ? "on" : "off",
             !art_enabled ? "off" : rr95_menu_art_available() ? "on" : "on, none installed", art_folders[0],
             shape_words[inset_shape]);
    return status == RR_OK && rr_settings_flush(store) == RR_OK;
}

bool rr95_widescreen_enabled(void)
{
    return enabled;
}

bool rr95_menu_art_enabled(void)
{
    return art_enabled;
}

bool rr95_inset_wide(void)
{
    return inset_shape == 1;
}

bool rr95_inset_wide_select(bool wide)
{
    if (!store) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = rr_feature_value_put(key, shape_key, wide, false);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) rr_feature_value_put(key, shape_key, inset_shape, false);
    rr_settings_close_key(key);
    if (status != RR_OK) return false;
    if (inset_shape != (uint32_t)wide) frame_state = -1;
    inset_shape = wide;
    shim_log("widescreen: inset shape %s", shape_words[inset_shape]);
    return true;
}

static bool has_files(const char *pattern)
{
    for (int i = 0; i < 2; ++i) {
        char path[MAX_PATH * 2];
        WIN32_FIND_DATAA found;
        snprintf(path, sizeof path, "%s%s", art_folders[i], pattern);
        HANDLE handle = FindFirstFileA(path, &found);
        if (handle == INVALID_HANDLE_VALUE) continue;
        FindClose(handle);
        return true;
    }
    return false;
}

bool rr95_menu_art_available(void)
{
    if (art_available < 0) art_available = has_files("*.png") || has_files("*\\*.png");
    return art_available > 0;
}

bool rr95_widescreen_select(bool value)
{
    bool old = enabled;
    enabled = value;
    if (!save()) {
        enabled = old;
        return false;
    }
    shim_log("widescreen: %s", enabled ? "on" : "off");
    shim_mark_display_dirty();
    return true;
}

bool rr95_menu_art_select(bool value)
{
    bool old = art_enabled;
    art_enabled = value;
    if (!save()) {
        art_enabled = old;
        return false;
    }
    shim_log("menu art: %s", art_enabled ? "on" : "off");
    shim_mark_display_dirty();
    return true;
}

static bool art_file(const char *relative, const char *suffix)
{
    for (int i = 0; i < 2; ++i) {
        int n = snprintf(art_path, sizeof art_path, "%s%s%s", art_folders[i], relative, suffix);
        if (n > 0 && (size_t)n < sizeof art_path && rr95_file_exists(art_path)) return true;
    }
    return false;
}

static bool find_art(const char *relative, bool lit)
{
    if (enabled && art_file(relative, "-wide.png")) return true;
    if (lit && art_file(relative, "-lit.png")) return true;
    if (art_file(relative, ".png")) return true;
    return !enabled && art_file(relative, "-wide.png");
}

static const char *art_for_background(const char *name)
{
    if (!art_enabled || !name || !*name || strlen(name) > 200) return NULL;
    if (art_state >= 0 && art_for_wide == enabled && !strcmp(art_for, name)) return art_state ? art_path : NULL;
    snprintf(art_for, sizeof art_for, "%s", name);
    art_for_wide = enabled;
    char relative[MAX_PATH];
    snprintf(relative, sizeof relative, "%s", name);
    for (char *p = relative; *p; ++p)
        if (*p == '/') *p = '\\';
    bool street = !_strnicmp(relative, "Street\\", 7);
    bool lit = street && (!_stricmp(relative + 7, "Klub") || !_stricmp(relative + 7, "Olley"));
    art_state = find_art(relative, lit);
    if (!art_state && street) art_state = find_art("Street", false);
    if (art_state) shim_log("menu art: %s shows %s", name, art_path);
    return art_state ? art_path : NULL;
}

static bool frame_window_of(const char *path, RRLayoutRect *window)
{
    uint32_t *pixels = NULL, width = 0, height = 0;
    bool found = rr95_load_premultiplied_png(path, &pixels, &width, &height) &&
                 rr_wide_frame_window(pixels, width, width, height, window);
    free(pixels);
    return found;
}

static void find_frame(void)
{
    frame_state = 0;
    inset_width = RR_WIDE_INSET_WIDTH;
    RRLayoutRect window = {0, 0, 0, 0};
    for (unsigned pick = 0; pick < 2 && !frame_state; ++pick) {
        const char *name = frame_names[pick ? !inset_shape : inset_shape];
        for (int i = 0; i < 2 && !frame_state; ++i) {
            int n = snprintf(frame_path, sizeof frame_path, "%s%s", art_folders[i], name);
            if (n <= 0 || (size_t)n >= sizeof frame_path || !rr95_file_exists(frame_path)) continue;
            frame_state = frame_window_of(frame_path, &window);
            if (!frame_state) shim_log("widescreen: inset race frame %s has no dark window from 4:3 to 8:3, skipped",
                                       frame_path);
        }
    }
    if (!frame_state) {
        frame_path[0] = 0;
        shim_log("widescreen: inset race frame not installed (%s asked), the original matte shows",
                 shape_words[inset_shape]);
        return;
    }
    inset_width = rr_wide_inset_width(&window);
    shim_log("widescreen: inset race frame %s (%s asked), window %dx%d at (%d,%d), view %ux%d", frame_path,
             shape_words[inset_shape], (int)window.width, (int)window.height, (int)window.x, (int)window.y,
             (unsigned)inset_width, RR_WIDE_INSET_HEIGHT);
}

/* The inset view's matte, replaced in races by a picture whose dark window fits the view. */
static const char *race_frame(void)
{
    if (!enabled || !art_enabled || !g_bInset || g_bHiRes) return NULL;
    if (frame_state < 0) find_frame();
    return frame_state ? frame_path : NULL;
}

static bool inset_race(void)
{
    return g_bInset && !g_bHiRes;
}

bool rr95_menu_art_active(void)
{
    /* Drawing into the working menu still needs the incoming scene's font policy. */
    return !in_race && g_pBackBuffer && g_pOverlaySurface && art_for_background(g_pBackupBuffer) != NULL;
}

static void present_hook(void)
{
    if (!g_shim.renderer || !g_shim.renderer_api->set_presentation) return;
    RRPresentation presentation = {.widescreen = enabled, .menu = !in_race};
    if (!in_race) {
        sync_backdrop();
        const char *name = front_scene.valid && front_scene.renderer == g_shim.renderer ? front_scene.name : NULL;
        const char *path = art_for_background(name);
        uint64_t generation = 0;
        const uint32_t *pixels = name && !path ? rr95_full_color_picture(name, &generation) : NULL;
        if (pixels) {
            presentation.art_pixels = pixels;
            presentation.art_generation = generation;
            presentation.art_original = front_scene.original;
            presentation.art_dimmed = front_scene.credits ? front_scene.original : front_scene.dimmed;
            presentation.art_backdrop = front_backdrop;
        } else if (path) {
            presentation.art_path = path;
            presentation.art_original = front_scene.original;
            presentation.art_dimmed = front_scene.credits ? front_scene.original : front_scene.dimmed;
            presentation.art_backdrop = front_backdrop;
            presentation.menu_centered = enabled && (front_scene.credits || !_stricmp(front_scene.name, "Splash"));
            if (enabled && !presentation.menu_centered) {
                presentation.menu_owners = front_owners;
                presentation.menu_regions = front_regions;
                presentation.menu_region_count = front_region_count;
                presentation.menu_base_dimmed = front_dimmed;
            }
        }
    }
    RRRect rect;
    if (!in_race && g_shim.renderer_api->menu_rect &&
        g_shim.renderer_api->menu_rect(g_shim.renderer, &presentation, &rect) == RR_OK) {
        if (presentation.menu_owners) presentation.menu_width = rr_wide_menu_width(&rect, rect.width);
        if (rr95_sharp_text_wanted()) rr95_sharp_text_layer(rect.width, rect.height, &presentation);
        if (g_shim.layer_hook) g_shim.layer_hook(&rect, &presentation);
    }
    if (in_race && g_shim.race_sky_hook) presentation.race_sky = g_shim.race_sky_hook();
    if (in_race && g_shim.race_haze_hook) presentation.race_haze = g_shim.race_haze_hook();
    presentation.smooth = in_race && rr95_race_picture_choice() == RR_RACE_PICTURE_SMOOTH;
    if (in_race && (presentation.frame_path = race_frame()) != NULL)
        presentation.frame_view = (RRRect){rr95_wide_scene_inset(g_dwInsetX), g_dwInsetY, (uint32_t)g_dwScreenWidth,
                                           (uint32_t)g_dwScreenHeight};
    if (g_shim.presentation_hook) g_shim.presentation_hook(&presentation);
    g_shim.renderer_api->set_presentation(g_shim.renderer, &presentation);
}

static int wanted_width(void)
{
    uint32_t output_width = 0, output_height = 0;
    if (inset_race()) return race_frame() ? base_width * (int)inset_width / RR_WIDE_INSET_WIDTH : base_width;
    if (!enabled || g_bInset || !g_shim.renderer || !g_shim.renderer_api->output_size ||
        g_shim.renderer_api->output_size(g_shim.renderer, &output_width, &output_height) != RR_OK)
        return base_width;
    bool extended = rr95_race_scale8 != RR_RACE_SCALE_ONE;
    return (int)rr_wide_race_width(output_width, output_height, !extended && g_shim.display.integer_scaling,
                                   (uint32_t)base_width, (uint32_t)base_width * 3 / 4,
                                   g_bHiRes ? RR_WIDE_RACE_MAX_WIDTH : LOW_RES_MAX_WIDTH);
}

int rr95_wide_screen_width(int original)
{
    in_race = true;
    rr95_sky_reset();
    rr95_race_resolution_begin(g_bHiRes != 0);
    if (rr95_race_scale8 != RR_RACE_SCALE_ONE) g_bInset = 0;
    base_width = rr95_race_px(original);
    race_width = wanted_width();
    active = race_width > base_width;
    /* Cull in 240-line world coordinates but clip raster writes to the exact surface. */
    int unit = rr95_race_scale8 << g_bHiRes;
    g_nViewWidth = g_nViewportBaseWidth = (race_width * 8 + unit - 1) / unit;
    ConfigureScaledViewport(g_nViewWidth, g_nViewHeight);
    pending_width = 0;
    shim_log("widescreen: race picture %dx%d (%s)", race_width, base_width * 3 / 4,
             active ? (inset_race() ? "inset view widened to its frame" : "widened") : !enabled ? "widescreen off" :
             g_bInset ? "inset view" : "window is 4:3 or taller");
    return race_width;
}

int rr95_wide_dash_inset(void)
{
    return active && !inset_race() ? rr95_race_native_px(race_width - base_width) / 2 : 0;
}

int rr95_wide_scene_inset(int inset)
{
    return active ? (inset_race() ? inset - (race_width - base_width) / 2 : 0) : inset;
}

int rr95_wide_active(void)
{
    return active && !inset_race();
}

int rr95_wide_raster_width(int width)
{
    return rr95_race_scale8 != RR_RACE_SCALE_ONE ? race_width : width;
}

int rr95_wide_sky_extend(int x, int y, struct IDirectDrawSurface **next, struct IDirectDrawSurface *other,
                         struct tagRECT *rect, int remaining)
{
    int half = g_nHorizonHalfWidth;
    if (!active || half <= 0) return remaining;
    rect->left = 0;
    rect->right = half;
    while (remaining > half) {
        IDirectDrawSurface_BltFast(g_pBackBufferDDSurface, (DWORD)x, (DWORD)y, *next, rect, DDBLTFAST_WAIT);
        x += half;
        remaining -= half;
        struct IDirectDrawSurface *swap = *next;
        *next = other;
        other = swap;
    }
    return remaining;
}

static void rebuild(int width)
{
    PALETTEENTRY live[256];
    bool have = g_pScreenPalette && IDirectDrawPalette_GetEntries(g_pScreenPalette, 0, 0, 256, live) == DD_OK;
    int old = race_width;
    uint64_t start = GetTickCount64();
    char ok = InitResolution();
    if (ok && have && g_pScreenPalette) IDirectDrawPalette_SetEntries(g_pScreenPalette, 0, 0, 256, live);
    if (ok) LoadDashBackground();
    shim_log("widescreen: window reshaped mid-race, race picture %d -> %d (wanted %d), rebuilt %s in %llu ms", old,
             race_width, width, ok ? "ok" : "FAILED", (unsigned long long)(GetTickCount64() - start));
}

void rr95_wide_race_frame(void)
{
    uint64_t now = GetTickCount64();
    if (!in_race || now - last_check < CHECK_MS || g_bBackBufferDDLocked) return;
    last_check = now;
    int want = wanted_width();
    if (want == race_width) {
        pending_width = 0;
        return;
    }
    if (want != pending_width) {
        pending_width = want;
        pending_since = now;
        return;
    }
    if (now - pending_since < SETTLE_MS) return;
    pending_width = 0;
    rebuild(want);
}

void rr95_wide_race_end(void)
{
    rr95_sky_reset();
    in_race = false;
    active = false;
    rr95_race_resolution_begin(false);
}
