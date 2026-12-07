#include <windows.h>
#include <ddraw.h>
#include <string.h>

#include "full_color_twin.h"
#include "bike_shadows.h"
#include "rider_colors.h"
#include "../compat/full_color_twin_bridge.h"
#include "../renderer/twin_target.h"
#include "../settings/feature_flags.h"
#include "../shim/shim.h"
#include "DYNFRAME.H"
#include "RENDERREC.H"
#include "SKINBLIT.H"

extern unsigned char g_abFullBrightPalette[1024];
extern LPDIRECTDRAWSURFACE g_pBackBufferDDSurface, g_pSceneSurface2, g_pSceneSurface3;
extern int g_nMaxRacerCount;

enum { SKIN_PITCH = 256 };
_Static_assert(RR_LIVERY_TRUE == RR_TWIN_TRUE, "a livery true color must read as a twin true color");

static bool enabled, checking;
static RRSettings *store;

static const uint8_t *reference(void)
{
    return g_abFullBrightPalette;
}

uint8_t rr95_twin_source_tag(void *source)
{
    if (source && (source == (void *)g_pSceneSurface2 || source == (void *)g_pSceneSurface3)) return RR_TWIN_TAG_SKY;
    return RR_TWIN_TAG_HUD;
}

bool rr95_twin_startup(RRSettings *settings, bool check)
{
    enabled = false;
    store = settings;
    checking = check;
    bool ok = !settings || rr_feature_flag_load_default(settings, "RR95FullColorTwin", true, &enabled);
    enabled = enabled || check;
    g_shim.twin_enabled = enabled;
    g_shim.twin_check = check;
    g_shim.twin_reference_hook = reference;
    g_shim.twin_source_tag = rr95_twin_source_tag;
    shim_log("full-color twin: %s", !enabled ? "off, races are shown from the 8-bit picture"
                                    : check ? "on, every race frame is compared with the 8-bit picture"
                                            : "on");
    return ok;
}

bool rr95_twin_enabled(void)
{
    return enabled;
}

bool rr95_twin_select(bool value)
{
    if (!rr_feature_flag_save(store, "RR95FullColorTwin", value)) return false;
    enabled = value || checking;
    g_shim.twin_enabled = enabled;
    shim_log("full-color twin: %s from the next race", enabled ? "on" : "off");
    return true;
}

void rr95_twin_after_matte(void)
{
    shim_twin_sync(g_pBackBufferDDSurface, NULL, RR_TWIN_TAG_FRAME);
}

/* The player's rider texture was just made from a frame through its paint row; origin keeps that frame's indices. */
static const RRTwinPaint *true_paint(unsigned sprite, const void *node)
{
    static uint8_t origin[SKIN_PITCH * 256];
    static RRTwinPaint paint;
    const struct QuadQueueNode *quad = node;
    const uint32_t *colors;
    int row = rr95_rider_colors_true_row(&colors);
    if (!quad || !rr_twin_target.twin || row < 0 || (int)sprite != row || (int)sprite >= g_nMaxRacerCount - 1 ||
        quad->nFrame < 0 || quad->nFrame >= BIKER_FRAME_COUNT || !quad->pTexture)
        return NULL;
    const BikerFrame *frame = &g_aBobBikerFrames[quad->nFrame];
    const BYTE *texels = ((const struct DynamicFrame *)quad->pTexture)->pPixels;
    if (!frame->pPixels || !texels) return NULL;
    for (int y = 0; y < frame->nHeight; ++y) {
        memcpy(origin + y * SKIN_PITCH, frame->pPixels + y * frame->nWidth, frame->nWidth);
        memset(origin + y * SKIN_PITCH + frame->nWidth, 0, SKIN_PITCH - frame->nWidth);
    }
    paint = (RRTwinPaint){texels, (size_t)SKIN_PITCH * frame->nHeight, origin, g_abRiderSkinRemap[row], colors};
    rr_twin_true_colors = colors;
    return &paint;
}

void rr95_twin_quad(int skin, unsigned sprite, const void *node)
{
    uint8_t tag = 0;
    if (skin) tag = sprite == RR_BIKE_SHADOW_COP || sprite == RR_BIKE_SHADOW_RIDER ? RR_TWIN_TAG_SHADOW : RR_TWIN_TAG_RIDER;
    rr_twin_target.quad_tag = tag;
    rr_twin_target.paint = skin && tag == RR_TWIN_TAG_RIDER ? true_paint(sprite, node) : NULL;
}
