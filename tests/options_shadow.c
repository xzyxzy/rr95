#include "../src/features/options_shadow.h"
#include "../src/compat/options_shadow_bridge.h"
#include "SCREENSTATE.H"
#include "SCREENFLOW.H"

#include <stdio.h>
#include <string.h>

MenuScreenState g_aMenuScreens[MENU_SCREEN_COUNT];
static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static void page(MenuControl controls[5], int width)
{
    memset(controls, 0, 5 * sizeof *controls);
    controls[0] = (MenuControl){.dwCtrlId = 72, .nY = 134, .nW = width, .nH = 48, .bEnabled = 1};
    controls[1] = (MenuControl){.dwCtrlId = 86, .nY = 450, .nW = width, .nH = 30, .dwFlags = 0x800c};
    controls[2] = (MenuControl){.nY = 114, .nW = 180, .nH = 20};
    controls[3] = (MenuControl){.dwCtrlId = 88, .nX = 316, .nY = 300, .nW = 260, .nH = 30};
    controls[4] = (MenuControl){.nY = 480};
    g_aMenuScreens[MENU_SCREEN_GRAPHICS] = (MenuScreenState){5, controls, 394, 0, 0};
}

static void aligned(MenuControl controls[5], int width)
{
    CHECK(controls[0].nW == width);
    CHECK(controls[1].nW == width);
    CHECK(controls[2].nW == width);
    CHECK(controls[3].nX == 316 && controls[3].nW == 260);
    CHECK(controls[4].nW == 0);
    CHECK(controls[0].nY == 134 && controls[0].nH == 48 && controls[0].bEnabled == 1);
    CHECK(controls[1].nY == 450 && controls[1].nH == 30 && controls[1].dwFlags == 0x800c);
}

int main(void)
{
    int heights[10] = {24, 24, 24, 44, 24, 24, 24, 24, 24, 24};
    int original[10];
    memcpy(original, heights, sizeof original);
    CHECK(rr95_options_shadow_spacing(0, 10, 346, heights) == 0);
    CHECK(!memcmp(original, heights, sizeof original));
    CHECK(rr95_options_shadow_spacing(1, 10, 346, heights) == -1);
    CHECK(!memcmp(original, heights, sizeof original));
    heights[3] = 24;
    CHECK(rr95_options_shadow_spacing(1, 10, 346, heights) == 1);
    int y = 0;
    for (int i = 0; i < 10; ++i) {
        CHECK(y == 346 * i / 10);
        CHECK(heights[i] == 34 || heights[i] == 35);
        y += heights[i];
    }
    CHECK(y == 346);
    CHECK(rr95_options_shadow_spacing(1, 0, 346, heights) == 0);
    CHECK(rr95_options_shadow_spacing(1, 10, 0, heights) == 0);
    CHECK(rr95_options_shadow_spacing(1, 10, 346, NULL) == 0);
    MenuControl controls[5], before[5];
    page(controls, 180);
    CHECK(rr95_options_shadow_width(MENU_SCREEN_GRAPHICS, 394, 202) == 202);
    aligned(controls, 202);
    CHECK(rr95_options_shadow_width(MENU_SCREEN_GRAPHICS, 394, 202) == 202);
    aligned(controls, 202);

    page(controls, 260);
    CHECK(rr95_options_shadow_width(MENU_SCREEN_GRAPHICS, 394, 190) == 260);
    aligned(controls, 260);
    page(controls, 180);
    CHECK(rr95_options_shadow_width(MENU_SCREEN_GRAPHICS, 394, 170) == 180);
    aligned(controls, 180);

    page(controls, 220);
    memcpy(before, controls, sizeof before);
    for (int screen = -1; screen <= MENU_SCREEN_COUNT; ++screen) {
        if (screen == MENU_SCREEN_GRAPHICS) continue;
        CHECK(rr95_options_shadow_width(screen, 394, 200) == 200);
        CHECK(!memcmp(before, controls, sizeof before));
    }
    CHECK(rr95_options_shadow_width(MENU_SCREEN_GRAPHICS, 395, 300) == 300);
    CHECK(rr95_options_shadow_width(MENU_SCREEN_GRAPHICS, 394, 0) == 0);
    CHECK(rr95_options_shadow_width(MENU_SCREEN_GRAPHICS, 394, -1) == -1);
    CHECK(!memcmp(before, controls, sizeof before));
    g_aMenuScreens[MENU_SCREEN_GRAPHICS].pControls = NULL;
    CHECK(rr95_options_shadow_width(MENU_SCREEN_GRAPHICS, 394, 200) == 200);

    return failures ? 1 : 0;
}
