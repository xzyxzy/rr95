#include "options_shadow.h"
#include "../compat/options_shadow_bridge.h"
#include "SCREENSTATE.H"
#include "SCREENFLOW.H"

int rr95_options_shadow_spacing(int page, int count, int available, int *heights)
{
    if (page != 1 || count <= 0 || available <= 0 || !heights) return 0;
    /* Try a wider column before assigning equal rows if a translated label still wraps. */
    for (int i = 0; i < count; ++i)
        if (heights[i] > available / count) return -1;
    for (int i = 0; i < count; ++i)
        heights[i] = available * (i + 1) / count - available * i / count;
    return 1;
}

int rr95_options_shadow_width(int screen, int id, int width)
{
    if (screen != MENU_SCREEN_GRAPHICS || width <= 0) return width;
    MenuScreenState *menu = &g_aMenuScreens[screen];
    if (id != menu->nTextId || !menu->pControls) return width;
    for (int i = 0; i < menu->nCount; ++i) {
        const MenuControl *control = &menu->pControls[i];
        if (!control->nX && control->nH > 0 && control->nW > width) width = control->nW;
    }
    /* Options lays out fresh rows before measuring its heading, including the spacer. */
    for (int i = 0; i < menu->nCount; ++i) {
        MenuControl *control = &menu->pControls[i];
        if (!control->nX && control->nH > 0 && control->nW > 0) control->nW = width;
    }
    return width;
}
