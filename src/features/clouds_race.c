#include <windows.h>
#include <ddraw.h>
#include <stdio.h>
#include <string.h>

#include "clouds.h"
#include "clouds_race.h"
#include "feature_files.h"
#include "full_color_sky.h"
#include "sky_gradient.h"
#include "../compat/clouds_bridge.h"
#include "../compat/race_resolution_bridge.h"
#include "../compat/native_120hz_bridge.h"
#include "../compat/widescreen_bridge.h"
#include "../renderer/twin_target.h"
#include "../shim/shim.h"
#include "RECORDS.H"

extern BYTE g_bHiRes, g_bBackBufferDDLocked;
extern int g_dwScreenWidth, g_dwInsetX, g_dwInsetY, g_nRaceTickCount, g_nHorizonHeight;
extern DWORD g_dwRaceLoopActive;
extern LPDIRECTDRAWSURFACE g_pBackBufferDDSurface;
extern LPDIRECTDRAWPALETTE g_pScreenPalette;
extern struct Racer *g_pPlayerRacer;

static char art_folder[MAX_PATH];
static bool lock_failed_logged;
static short small_skyline[RR_CLOUDS_SKY_WIDTH / 2];

static bool load_image(void *context, const char *path, uint32_t *width, uint32_t *height, uint8_t **rgba)
{
    (void)context;
    if (!rr95_file_exists(path)) return false;
    if (!g_shim.platform_api || !g_shim.platform_api->image_load_rgba) return false;
    return g_shim.platform_api->image_load_rgba(g_shim.platform, path, width, height, rgba) == RR_OK;
}

static void free_image(void *context, uint8_t *rgba)
{
    (void)context;
    if (g_shim.platform_api && g_shim.platform_api->image_free) g_shim.platform_api->image_free(rgba);
}

bool rr95_clouds_race_startup(RRSettings *settings)
{
    char probe[MAX_PATH * 2];
    rr95_exe_path(art_folder, sizeof art_folder, "rr95data\\3DO\\CLOUDS\\");
    snprintf(probe, sizeof probe, "%scloud00.png", art_folder);
    if (GetFileAttributesA(probe) == INVALID_FILE_ATTRIBUTES) {
        rr95_exe_path(probe, sizeof probe, "rr95data\\clouds\\3do\\cloud00.png");
        if (GetFileAttributesA(probe) != INVALID_FILE_ATTRIBUTES)
            rr95_exe_path(art_folder, sizeof art_folder, "rr95data\\clouds\\3do\\");
    }
    RRCloudsFiles files = {g_shim.data_directory, art_folder, load_image, free_image, NULL};
    rr95_clouds_seed((uint32_t)GetTickCount() ^ 0x9E3779B9u);
    bool sky = rr95_sky_startup(settings) && rr95_sky_style_startup(settings) && rr95_sky_filter_startup(settings);
    g_shim.race_sky_hook = rr95_clouds_race_sky;
    return rr95_clouds_startup(settings, &files) && sky;
}

unsigned char *rr95_clouds_horizon(const char *path, unsigned char *pixels, int width, int height)
{
    if (rr95_clouds_mode() != RR_CLOUDS_ORIGINAL) rr95_clouds_new_sky(path, pixels, width, height);
    const short *skyline = rr95_clouds_skyline();
    int k = width == RR_CLOUDS_SKY_WIDTH / 2 ? 2 : 1;
    if (skyline && k == 2) skyline = rr95_clouds_skyline_half(skyline, small_skyline);
    RRRaceSkyGradient gradient = {0};
    if (rr95_sky_style_choice() == RR_SKY_SATURN) {
        uint32_t depth = rr95_sky_gradient_depth(pixels, width, height, RR_SKY_INDEX);
        rr95_sky_gradient_for(path, depth, &gradient);
        gradient.rows = rr95_race_px(gradient.rows);
    }
    rr95_sky_set_gradient(&gradient);
    if (rr95_race_scale8 != RR_RACE_SCALE_ONE) {
        /* The indexed sky halves and the full-color layer must sample the same enlarged strip. */
        enum {
            MAX_STRIP_WIDTH = RR_CLOUDS_SKY_WIDTH * RR_RACE_SCALE_MAX / RR_RACE_SCALE_ONE,
            MAX_STRIP_HEIGHT = RR_CLOUDS_SKY_HEIGHT * RR_RACE_SCALE_MAX / RR_RACE_SCALE_ONE
        };
        static BYTE strip[MAX_STRIP_WIDTH * MAX_STRIP_HEIGHT];
        static short ridge[MAX_STRIP_WIDTH];
        int w = rr95_race_px(width);
        rr95_race_scale_art(strip, w, pixels, width, height);
        if (skyline) {
            for (int x = 0; x < w; ++x) ridge[x] = rr95_race_px(skyline[(x * 8 + 3) / rr95_race_scale8]);
            skyline = ridge;
        }
        pixels = strip;
        width = w;
        height = rr95_race_px(height);
    }
    rr95_sky_horizon(rr95_sky_enabled() ? pixels : NULL, width, height, skyline, rr95_race_px(RR_CLOUDS_HORIZON_Y / k));
    return pixels;
}

void rr95_clouds_after_sky(int pan)
{
    int speed = g_pPlayerRacer ? g_pPlayerRacer->nSpeed : 0;
    bool clouds = rr95_clouds_ready(), sky = rr95_sky_ready();
    if (!g_dwRaceLoopActive || (!clouds && !sky) || g_bBackBufferDDLocked || !g_pBackBufferDDSurface) return;
    const void *surface = shim_ddraw_surface_backend(g_pBackBufferDDSurface);
    DDSURFACEDESC desc;
    memset(&desc, 0, sizeof desc);
    desc.dwSize = sizeof desc;
    if (IDirectDrawSurface_Lock(g_pBackBufferDDSurface, NULL, &desc, DDLOCK_WAIT, NULL) != DD_OK || !desc.lpSurface) {
        if (!lock_failed_logged) shim_log("clouds: the race picture could not be locked, no clouds this frame");
        lock_failed_logged = true;
        return;
    }
    if (desc.ddpfPixelFormat.dwRGBBitCount == 8 || !desc.ddpfPixelFormat.dwRGBBitCount) {
        int wrap = rr95_race_px(g_bHiRes ? RR_CLOUDS_SKY_WIDTH : RR_CLOUDS_SKY_WIDTH / 2);
        pan = rr95_race_px(pan);
        RRCloudsView view = {(uint8_t *)desc.lpSurface, desc.lPitch, (int)desc.dwWidth, (int)desc.dwHeight,
                             rr95_wide_scene_inset(g_dwInsetX), g_dwInsetY, g_dwScreenWidth, pan,
                             wrap, rr95_native120_time(), speed};
        int placed = 0, art_count = 0;
        uint64_t art_generation = 0;
        RRRect dirty[RR_CLOUDS_MAX];
        int drawn = clouds ? rr95_clouds_draw(&view, rr_twin_target.twin ? dirty : NULL) : 0;
        const RRRaceSkyCloud *list = clouds ? rr95_clouds_placed(&placed) : NULL;
        const RRRaceSkyArt *art = rr95_clouds_sky_art(&art_count, &art_generation);
        int width = view.x + view.width > view.surface_width ? view.surface_width - view.x : view.width;
        int rows = rr95_race_px(g_nHorizonHeight);
        if (rows > view.surface_height - view.y) rows = view.surface_height - view.y;
        /* Horizon blits already populated the twin. Sync only where the indexed clouds drew over it. */
        for (int i = 0; rr_twin_target.twin && i < drawn; ++i) {
            RECT rect = {dirty[i].x, dirty[i].y, dirty[i].x + (int)dirty[i].width, dirty[i].y + (int)dirty[i].height};
            shim_twin_sync(g_pBackBufferDDSurface, &rect, RR_TWIN_TAG_CLOUD);
        }
        RRSkyBand band = {surface, view.bits, view.pitch, view.x, view.y, width, rows, pan,
                          g_shim.twin_enabled && !g_shim.twin_check};
        if (sky && (!clouds || art_count > 0))
            rr95_sky_record(&band, list, list ? placed : 0, art, art_count, art_generation);
    }
    IDirectDrawSurface_Unlock(g_pBackBufferDDSurface, NULL);
}

const RRRaceSky *rr95_clouds_race_sky(void)
{
    const void *shown = shim_ddraw_presented();
    RRColor tint = {255, 255, 255, 255};
    PALETTEENTRY entries[256];
    if (!shown || !rr95_sky_enabled()) return NULL;
    if (rr95_clouds_mode() != RR_CLOUDS_ORIGINAL && g_pScreenPalette &&
        IDirectDrawPalette_GetEntries(g_pScreenPalette, 0, 0, 256, entries) == DD_OK) {
        RRColor live[256];
        for (int i = 0; i < 256; ++i) live[i] = (RRColor){entries[i].peRed, entries[i].peGreen, entries[i].peBlue, 255};
        tint = rr95_clouds_tint(live);
    }
    return rr95_sky_presented(shown, tint);
}
