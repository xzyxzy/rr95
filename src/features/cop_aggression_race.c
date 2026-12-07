#include <windows.h>

#include "cop_aggression.h"
#include "../compat/cop_aggression_bridge.h"
#include "../compat/race_state.h"
#include "RECORDS.H"
#include "RACERFLOW.H"

void shim_log(const char *format, ...);
extern BYTE g_abLocalPlayer[32];

static RRCopAggression active(void)
{
    return rr_cop_aggression_effective(rr95_cop_aggression_choice(), (g_bHasJoinedNetwork | g_bIsNetworkHost) != 0);
}

void rr95_cop_aggression_spawn(void)
{
    struct Racer *cop = g_pCopRacer, *player = g_pPlayerRacer;
    RRCopAggression choice = active();
    if (choice == RR_COP_AGGRESSION_NORMAL || !cop || !player) return;
    struct RacerSpec *spec = cop->pRider->pSpec;
    int row = player->pRider->pSpec->bBikerId;
    spec->nMaxSpeed = rr_cop_aggression_top_speed(choice, spec->nMaxSpeed);
    if (row >= 0 && row < ATTITUDE_BIKERS)
        spec->aanAttitude[row][1] = rr_cop_aggression_start_grudge(choice, spec->aanAttitudeGoal[row][1]);
    shim_log("cop aggression: %s cop at frame %lu, top speed %d, grudge %d over resting", rr95_cop_aggression_name(choice),
             (unsigned long)g_dwFrameCounter, spec->nMaxSpeed,
             row >= 0 && row < ATTITUDE_BIKERS ? spec->aanAttitude[row][1] - spec->aanAttitudeGoal[row][1] : 0);
}

int rr95_cop_aggression_sag(struct RacerSpec *spec)
{
    RRCopAggression choice = active();
    if (choice == RR_COP_AGGRESSION_CALM)
        for (int i = 0; i < ATTITUDE_BIKERS; ++i)
            spec->aanAttitude[i][1] = rr_cop_aggression_fade(choice, spec->aanAttitude[i][1], spec->aanAttitudeGoal[i][1]);
    return rr_cop_aggression_sag(choice, &spec->nMaxSpeed, spec->anMaxSpeedByLevel[g_abLocalPlayer[PLAYER_LEVEL]]);
}

int rr95_cop_aggression_follow(int stock)
{
    return rr_cop_aggression_range(active(), stock);
}
