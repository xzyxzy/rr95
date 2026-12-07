#include "skip_intro_credits.h"
#include "../settings/feature_flags.h"
#include "MENUINPUT.H"
#include "VIDEO.H"

static RRSettings *store;
static bool enabled;
extern BYTE g_bIntroPending;
extern MenuControl g_SplashControl;
DWORD __fastcall AdvanceLevelOrGetModeScreen(MenuControl *control);

bool rr95_skip_intro_startup(RRSettings *settings)
{
    store = settings;
    enabled = false;
    return rr_feature_flag_load(settings, "RR95SkipIntroCredits", &enabled);
}

bool rr95_skip_intro_enabled(void) { return enabled; }

bool rr95_skip_intro_select(bool value)
{
    if (!rr_feature_flag_save(store, "RR95SkipIntroCredits", value)) return false;
    enabled = value;
    return true;
}

int rr95_skip_intro(void)
{
    if (!enabled) return 0;
    /* Intro normally starts the menu music after video playback finishes. */
    StartMusicThread(4);
    g_bIntroPending = 0;
    return 1;
}

int rr95_skip_credits_screen(int screen)
{
    if (!enabled) return screen;
    for (int i = 0; i < 2 && (screen == MENU_SCREEN_CREDITS || screen == MENU_SCREEN_END_CREDITS); ++i)
        screen = (int)AdvanceLevelOrGetModeScreen(&g_SplashControl);
    return screen;
}
