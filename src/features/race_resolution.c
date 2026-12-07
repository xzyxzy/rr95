#include "race_resolution.h"
#include "../compat/race_resolution_bridge.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"

static const char height_key[] = "RR95RaceHeight";
static RRSettings *store;
static bool enabled = true;
static RRRaceResolution choice;
int rr95_race_scale8 = RR_RACE_SCALE_ONE;

bool rr95_race_resolution_startup(RRSettings *settings)
{
    store = settings;
    choice = RR_RACE_480P;
    if (!rr_feature_flag_load_default(store, "RR95ExtendedResolutions", true, &enabled)) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    uint32_t value;
    RRStatus found = rr_feature_choice_get(key, height_key, RR_RACE_HEIGHTS, &value);
    RRStatus status = RR_OK;
    if (found == RR_OK) choice = (RRRaceResolution)value;
    else if (found == RR_ERROR_NOT_FOUND) status = rr_feature_value_put(key, height_key, choice, false);
    rr_settings_close_key(key);
    return status == RR_OK && rr_settings_flush(store) == RR_OK;
}

bool rr95_race_resolution_enabled(void) { return enabled; }
RRRaceResolution rr95_race_resolution_choice(void) { return enabled ? choice : RR_RACE_480P; }

bool rr95_race_resolution_select(RRRaceResolution value)
{
    if ((unsigned)value >= RR_RACE_HEIGHTS || (!enabled && value != RR_RACE_480P)) return false;
    if (value == rr95_race_resolution_choice()) return true;
    RRSettingsKey *key = NULL;
    if (!store || rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = rr_feature_value_put(key, height_key, value, false);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) rr_feature_value_put(key, height_key, choice, false);
    rr_settings_close_key(key);
    if (status != RR_OK) return false;
    choice = value;
    return true;
}

void rr95_race_resolution_begin(bool full_high_res)
{
    static const int scales[RR_RACE_HEIGHTS] = {RR_RACE_SCALE_ONE, 9, 12, RR_RACE_SCALE_MAX};
    rr95_race_scale8 = full_high_res ? scales[rr95_race_resolution_choice()] : RR_RACE_SCALE_ONE;
}

void rr95_race_project(int points[8], const int corners[8])
{
    /* Project from the original 240-line 16.16 coordinates before rounding to a pixel. */
    for (int i = 0; i < 8; ++i) {
        int pixel = (int)(((int64_t)corners[i] * rr95_race_scale8) >> 18);
        /* Texture vertices use signed words. An offscreen corner must not wrap back into view. */
        points[i] = pixel < INT16_MIN ? INT16_MIN : pixel > INT16_MAX ? INT16_MAX : pixel;
    }
}

void rr95_race_scale_art(BYTE *dest, int pitch, const BYTE *source, int width, int height)
{
    int w = rr95_race_px(width), h = rr95_race_px(height);
    for (int y = 0; y < h; ++y) {
        const BYTE *row = source + (y * 8 + 3) / rr95_race_scale8 * width;
        for (int x = 0; x < w; ++x) dest[x] = row[(x * 8 + 3) / rr95_race_scale8];
        dest += pitch;
    }
}

void rr95_race_hud_dc(HDC dc)
{
    if (rr95_race_scale8 == RR_RACE_SCALE_ONE) return;
    SetMapMode(dc, MM_ANISOTROPIC);
    SetWindowExtEx(dc, 8, 8, NULL);
    SetViewportExtEx(dc, rr95_race_scale8, rr95_race_scale8, NULL);
}

static RECT scaled_rect(const RECT *rect)
{
    return (RECT){rr95_race_px(rect->left), rr95_race_px(rect->top), rr95_race_px(rect->right), rr95_race_px(rect->bottom)};
}

void rr95_race_hud_blt(LPDIRECTDRAWSURFACE dest, int x, int y, LPDIRECTDRAWSURFACE source, RECT *rect, DWORD flags)
{
    RECT src = scaled_rect(rect);
    IDirectDrawSurface_BltFast(dest, rr95_race_px(x), rr95_race_px(y), source, &src, flags);
}

void rr95_race_minidash_health(LPDIRECTDRAWSURFACE dest, int x, int y, LPDIRECTDRAWSURFACE meter,
                               const RECT *background, const RECT *fill)
{
    RECT frame = scaled_rect(background), bar = scaled_rect(fill);
    /* The meter strip is two pixels narrower than its backing. Scale the strip, not the border. */
    frame.right = rr95_race_px(background->right - 2) + 2;
    frame.bottom = frame.top + (bar.bottom - bar.top) + 2;
    if (bar.right > frame.right - 2) bar.right = frame.right - 2;
    x = rr95_race_px(x);
    y = rr95_race_px(y);
    IDirectDrawSurface_BltFast(dest, x, y, meter, &frame, DDBLTFAST_WAIT);
    if (bar.right > bar.left) IDirectDrawSurface_BltFast(dest, x + 1, y + 1, meter, &bar, DDBLTFAST_WAIT);
}
