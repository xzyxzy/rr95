#include <windows.h>

#include "achievements.h"
#include "cop_aggression.h"
#include "cop_frequency.h"
#include "rider_aggression.h"
#include "../compat/achievements_bridge.h"
#include "../compat/opponents_bridge.h"
#include "RECORDS.H"
#include "RACERFLOW.H"

void shim_log(const char *format, ...);
extern BYTE g_abLocalPlayer[32];
extern DWORD g_dwGameMode;
extern BYTE g_bDemoMode, g_bKeyCommandsUnlocked, g_bPlayerFinishOrder;
extern int g_nGameRaceState;

static bool network(void)
{
    return (g_bHasJoinedNetwork | g_bIsNetworkHost) != 0 || g_dwGameMode == RR_ACH_MODE_NETWORK;
}

void rr95_achievements_race_begin(void)
{
    bool net = network();
    RRRaceFacts facts = {
        .mode = (int)g_dwGameMode,
        .course = g_abLocalPlayer[PLAYER_COURSE],
        .level = g_abLocalPlayer[PLAYER_LEVEL],
        .character = g_abLocalPlayer[PLAYER_CHARACTER],
        .riders = rr95_opponents_race_riders(),
        .cop_frequency = net ? RR_COP_FREQUENCY_NORMAL : (int)rr95_cop_frequency_choice(),
        .cop_aggression = (int)rr_cop_aggression_effective(rr95_cop_aggression_choice(), net),
        .rider_aggression = (int)rr_rider_aggression_effective(rr95_rider_aggression_choice(), true, net),
        .demo = g_bDemoMode != 0,
        .cheats = g_bKeyCommandsUnlocked != 0,
        .network = net,
    };
    rr_ach_race_begin(&facts);
    shim_log("achievements: race on course %d at level %d, mode %d, %d riders, cops %d/%d, riders %d, %s",
             facts.course, facts.level + 1, facts.mode, facts.riders, facts.cop_frequency, facts.cop_aggression,
             facts.rider_aggression, rr_ach_counts(&facts) ? "counts" : "does not count");
}

void rr95_achievements_race_end(void)
{
    int place = rr95_opponents_place(g_bPlayerFinishOrder);
    shim_log("achievements: race ended with outcome %d, place %d", g_nGameRaceState, place + 1);
    rr_ach_race_end(g_nGameRaceState, place);
}

int rr95_achievements_game_beaten(int screen)
{
    shim_log("achievements: the ending in mode %d with character %d", (int)g_dwGameMode,
             g_abLocalPlayer[PLAYER_CHARACTER]);
    rr_ach_game_beaten((int)g_dwGameMode, g_abLocalPlayer[PLAYER_CHARACTER], g_bDemoMode != 0,
                       g_bKeyCommandsUnlocked != 0, network());
    return screen;
}

void rr95_achievements_mode(int mode)
{
    if ((DWORD)mode != g_dwGameMode) rr_ach_mode_change(mode);
}
