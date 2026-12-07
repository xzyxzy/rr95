#include <windows.h>
#include <ddraw.h>

#include "distance_haze.h"
#include "../compat/distance_haze_bridge.h"
#include "../compat/widescreen_bridge.h"
#include "../compat/race_resolution_bridge.h"
#include "../shim/shim.h"

extern BYTE *g_pFrameBuffer;
extern int g_dwRenderPitch, g_dwInsetX, g_dwInsetY;
extern LPDIRECTDRAWSURFACE g_pBackBufferDDSurface;
extern DWORD g_dwRenderNodeCoordShift;

static bool fallback_logged;

static const RRRaceHaze *race_haze(void)
{
    return rr95_distance_haze_presented(shim_ddraw_presented());
}

static bool twin_shown(double *unit)
{
    *unit = (rr95_race_scale8 / 8.0) / (1u << g_dwRenderNodeCoordShift);
    return g_shim.twin_enabled;
}

void rr95_distance_haze_race_startup(void)
{
    g_shim.race_haze_hook = race_haze;
    rr95_distance_haze_full_color(twin_shown);
}

void rr95_distance_haze_raster(void)
{
    if (rr95_distance_haze_choice() != RR_DISTANCE_HAZE_3DO) {
        rr95_distance_haze_end();
        return;
    }
    const RRRendererApi *api = g_shim.renderer_api;
    const RRSurface *surface = g_pBackBufferDDSurface && g_shim.renderer && api && api->set_presentation &&
                               api->surface_query && g_shim.race_haze_hook ?
                               shim_ddraw_surface_identity(g_pBackBufferDDSurface) : NULL;
    RRSurfaceDesc desc;
    long inset_x = rr95_wide_scene_inset(g_dwInsetX);
    BYTE *origin = g_pFrameBuffer - (long)g_dwRenderPitch * g_dwInsetY - inset_x;
    bool full_color = surface && g_pFrameBuffer && api->surface_query(surface, &desc) == RR_OK &&
                      desc.format == RR_PIXEL_INDEX8 &&
                      rr95_distance_haze_begin_at(surface, origin, g_dwRenderPitch, (long)desc.width, (long)desc.height,
                                                  inset_x, (long)g_dwInsetY);
    if (!full_color) {
        rr95_distance_haze_end();
        if (!fallback_logged) shim_log("distance haze: full-color presentation unavailable, using nearest colors");
        fallback_logged = true;
    }
}
