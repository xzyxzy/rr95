#include "background_play.h"
#include "background_audio.h"
#include "../settings/feature_flags.h"
#include "../compat/race_state.h"
#include "../shim/shim.h"
#include "MENU.H"

extern DWORD g_dwRaceLoopActive, g_dwGameMode;
extern BYTE g_bGamePaused, g_bDemoMode, g_bHasJoinedNetwork, g_bIsNetworkHost;
extern int g_nCountdownStart, g_nCountdownRemaining;
extern HWND g_dwMainWindow;

static RRSettings *store;
static bool game;

bool rr95_background_play_startup(RRSettings *settings)
{
    store = settings;
    game = false;
    bool loaded = rr_feature_flag_load(settings, "RR95GameInBackground", &game);
    rr95_background_audio_allow(game);
    return loaded;
}

bool rr95_background_game_enabled(void) { return game; }

bool rr95_background_game_select(bool value)
{
    if (!rr_feature_flag_save(store, "RR95GameInBackground", value)) return false;
    game = value;
    rr95_background_audio_allow(value);
    shim_log("background: Game In Background %s", value ? "on" : "off");
    return true;
}

bool rr95_background_play_runs(bool focused) { return focused || game; }

bool rr95_background_play_pause_wanted(bool focused, const RRBackgroundRace *race)
{
    return !focused && !game && race && race->racing && !race->network && !race->demo && race->active &&
           !race->paused && !race->countdown_held;
}

void rr95_background_play_race_state(RRBackgroundRace *race)
{
    race->racing = g_dwRaceLoopActive != 0;
    race->network = g_dwGameMode == GAME_MODE_NETWORK || g_bHasJoinedNetwork || g_bIsNetworkHost;
    race->demo = g_bDemoMode || !g_dwGameMode;
    race->active = g_nGameRaceState == RR95_RACE_ACTIVE;
    race->paused = g_bGamePaused != 0;
    race->countdown_held = g_nCountdownStart == g_nCountdownRemaining;
}

bool rr95_background_play_focus(bool focused)
{
    RRBackgroundRace race;
    rr95_background_play_race_state(&race);
    if (!rr95_background_play_pause_wanted(focused, &race)) return false;
    shim_log("background: window lost focus, opening the pause screen");
    PostMessageA(g_dwMainWindow, WM_KEYUP, VK_ESCAPE, SHIM_KEY_UP_LPARAM);
    return true;
}
