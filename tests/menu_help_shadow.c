#include <windows.h>
#include <ddraw.h>

#include "../src/compat/menu_help_shadow_bridge.h"
#include "SCREENFLOW.H"

#include <stdio.h>
#include <string.h>

int g_dwCurrentScreen = MENU_SCREEN_MAIN;
HWND g_dwHudWindow = (HWND)1;
LPDIRECTDRAWSURFACE g_pOverlaySurface = (LPDIRECTDRAWSURFACE)2;
static RECT last;
static int failures, shades;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

void __fastcall InvalidateWindowArea(HWND window, LPDIRECTDRAWSURFACE source, const RECT *rect)
{
    CHECK(!window && source == g_pOverlaySurface && rect);
    if (rect) last = *rect;
    ++shades;
}

int main(void)
{
    RECT text = {8, 122, 324, 426}, original = text;
    CHECK(rr95_menu_help_shadow_height(g_dwHudWindow, 122, 304) == 298);
    CHECK(rr95_menu_help_shadow_height(g_dwHudWindow, 122, 298) == 298);
    CHECK(rr95_menu_help_shadow_height(g_dwHudWindow, 122, 160) == 160);
    CHECK(rr95_menu_help_shadow_height(g_dwHudWindow, -1, 304) == 304);
    rr95_menu_help_shadow_draw(g_dwHudWindow, &text);
    CHECK(last.left == text.left && last.top == text.top && last.right == text.right && last.bottom == 420);
    CHECK(!memcmp(&text, &original, sizeof text));
    RECT short_text = {8, 122, 324, 250};
    rr95_menu_help_shadow_draw(g_dwHudWindow, &short_text);
    CHECK(!memcmp(&last, &short_text, sizeof last));

    for (int screen = -1; screen <= 36; ++screen) {
        if (screen == MENU_SCREEN_MAIN) continue;
        g_dwCurrentScreen = screen;
        CHECK(rr95_menu_help_shadow_height(g_dwHudWindow, 122, 304) == 304);
        rr95_menu_help_shadow_draw(g_dwHudWindow, &text);
        CHECK(!memcmp(&last, &text, sizeof last));
    }
    g_dwCurrentScreen = MENU_SCREEN_MAIN;
    CHECK(rr95_menu_help_shadow_height((void *)3, 122, 304) == 304);
    rr95_menu_help_shadow_draw((void *)3, &text);
    CHECK(!memcmp(&last, &text, sizeof last));
    int before = shades;
    rr95_menu_help_shadow_draw(g_dwHudWindow, NULL);
    CHECK(shades == before);
    CHECK(!memcmp(&text, &original, sizeof text));
    return failures ? 1 : 0;
}
