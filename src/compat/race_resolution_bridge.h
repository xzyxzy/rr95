#ifndef RR95_RACE_RESOLUTION_BRIDGE_H
#define RR95_RACE_RESOLUTION_BRIDGE_H

#include <windows.h>
#include <ddraw.h>

/* The high-res game's artwork and HUD use 480-line coordinates. Scale is in eighths. */
enum {
    RR_RACE_SCALE_ONE = 8, RR_RACE_SCALE_MAX = 18,
    RR_RACE_MAX_HEIGHT = 480 * RR_RACE_SCALE_MAX / RR_RACE_SCALE_ONE
};
extern int rr95_race_scale8;

static inline int rr95_race_px(int native)
{
    return (native * rr95_race_scale8 + 4) >> 3;
}

static inline int rr95_race_native_px(int pixel)
{
    return (pixel * 8 + rr95_race_scale8 / 2) / rr95_race_scale8;
}

void rr95_race_project(int points[8], const int corners[8]);
void rr95_race_scale_art(BYTE *dest, int pitch, const BYTE *source, int width, int height);
void rr95_race_hud_dc(HDC dc);
void rr95_race_hud_blt(LPDIRECTDRAWSURFACE dest, int x, int y, LPDIRECTDRAWSURFACE source, RECT *rect, DWORD flags);
extern signed char g_bMiniDash;
void rr95_race_minidash_health(LPDIRECTDRAWSURFACE dest, int x, int y, LPDIRECTDRAWSURFACE meter,
                               const RECT *background, const RECT *fill);

#endif
