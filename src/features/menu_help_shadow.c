#include <windows.h>
#include <ddraw.h>
#include <stdbool.h>

#include "../compat/menu_help_shadow_bridge.h"
#include "SCREENFLOW.H"

extern int g_dwCurrentScreen;
extern HWND g_dwHudWindow;
extern LPDIRECTDRAWSURFACE g_pOverlaySurface;
void __fastcall InvalidateWindowArea(HWND window, LPDIRECTDRAWSURFACE source, const RECT *rect);

enum { BUTTON_TOP = 420 };

static bool main_help(void *window)
{
    return g_dwCurrentScreen == MENU_SCREEN_MAIN && window == g_dwHudWindow;
}

int rr95_menu_help_shadow_height(void *window, int y, int height)
{
    if (main_help(window) && y >= 0 && y < BUTTON_TOP && height > BUTTON_TOP - y)
        return BUTTON_TOP - y;
    return height;
}

void rr95_menu_help_shadow_draw(void *window, const RECT *rect)
{
    if (!rect) return;
    RECT shade = *rect;
    /* The text fits above the buttons; only its background padding must stop here. */
    if (main_help(window) && shade.top < BUTTON_TOP && shade.bottom > BUTTON_TOP)
        shade.bottom = BUTTON_TOP;
    InvalidateWindowArea(NULL, g_pOverlaySurface, &shade);
}
