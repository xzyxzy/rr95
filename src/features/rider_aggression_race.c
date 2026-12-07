#include <windows.h>

#include "rider_aggression.h"
#include "../compat/rider_aggression_bridge.h"
#include "RECORDS.H"
#include "RACERFLOW.H"

extern struct Racer *g_pPlayerRacer, *g_pCopRacer;
extern BYTE g_bIsNetworkHost, g_bHasJoinedNetwork;

static bool network(void) { return (g_bHasJoinedNetwork | g_bIsNetworkHost) != 0; }

static RRRiderAggression active(const struct Racer *bike)
{
    bool computer = bike && bike->nRacerKind == RACER_KIND_OPPONENT &&
                    !(g_pCopRacer && (g_pCopRacer == bike || g_pCopRacer->pRider == bike->pRider));
    return rr_rider_aggression_effective(rr95_rider_aggression_choice(), computer, network());
}

int rr95_rider_aggression_refuse(struct Racer *attacker, struct Racer *target)
{
    return target && target == g_pPlayerRacer && rr_rider_aggression_refuses(active(attacker), true);
}

int rr95_rider_aggression_chance(struct Racer *attacker, int chance)
{
    return rr_rider_aggression_chance(active(attacker), chance);
}

int rr95_rider_aggression_threshold(struct Racer *rater, int threshold)
{
    return rr_rider_aggression_threshold(active(rater), threshold);
}

int rr95_rider_aggression_guard(struct Racer *attacker, int frames)
{
    return rr_rider_aggression_guard(active(attacker), frames);
}

int rr95_rider_aggression_response(int threshold)
{
    return rr_rider_aggression_threshold(rr_rider_aggression_effective(rr95_rider_aggression_choice(), true, network()),
                                         threshold);
}
