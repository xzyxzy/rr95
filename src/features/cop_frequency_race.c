#include <windows.h>

#include "cop_frequency.h"
#include "../compat/cop_frequency_bridge.h"
#include "../compat/race_state.h"
#include "RECORDS.H"
#include "RACERFLOW.H"
#include "RENDERREC.H"

enum { COP_TRIGGER_KIND = 11 };

void shim_log(const char *format, ...);
struct RoadTile;
void __fastcall SpawnHazardActor(int nKind, int nSprite, int nLane, int nOffset, struct RoadTile *pTile);
extern int g_nFinishLinePosition;
extern int g_nRenderFarClip;

static DWORD last_frame = (DWORD)-1;
static bool waiting, held_logged;

static bool spawn_road_clear(const struct Racer *player)
{
    const struct RoadTile *tile = (const struct RoadTile *)player->pTile;
    int first, last;
    if (!rr_cop_frequency_spawn_steps(tile->pSegment->nPosition >> 8, g_nRenderFarClip >> 8, &first, &last)) return false;
    for (int step = 0; step <= last; ++step, tile = tile->apNext[2]) {
        if (step >= first && !rr_cop_frequency_tile_clear(tile->pSegment->bBranchCount, tile->nCenter,
                                                          tile->anRoadEdge[0], tile->anRoadEdge[1]))
            return false;
    }
    return true;
}

int rr95_cop_frequency_refuse(void)
{
    if (!rr_cop_frequency_refuses(rr95_cop_frequency_choice(), (g_bHasJoinedNetwork | g_bIsNetworkHost) != 0)) return 0;
    shim_log("cop frequency: off, no cop sent at frame %lu", (unsigned long)g_dwFrameCounter);
    return 1;
}

void rr95_cop_frequency_tick(void)
{
    struct Racer *player = g_pPlayerRacer;
    DWORD frame = g_dwFrameCounter;
    if (frame == last_frame) return;
    if (frame < last_frame || last_frame == (DWORD)-1) waiting = held_logged = false;
    last_frame = frame;
    if (g_nGameRaceState != RR95_RACE_ACTIVE || !player || !player->pRider ||
        (player->pRider->bFlags & RACER_FLOW_FINISHED))
        return;
    RRCopFrequency choice = rr95_cop_frequency_choice();
    bool network = (g_bHasJoinedNetwork | g_bIsNetworkHost) != 0;
    bool clear = !(waiting || rr_cop_frequency_extra_due(choice, frame, network, g_pCopRacer != NULL,
                                                         player->pRider->nZ, g_nFinishLinePosition)) ||
                 spawn_road_clear(player);
    if (!rr_cop_frequency_extra_ready(choice, frame, network, g_pCopRacer != NULL, player->pRider->nZ,
                                      g_nFinishLinePosition, clear, &waiting)) {
        if (waiting && !held_logged) {
            held_logged = true;
            shim_log("cop frequency: extra cop held at frame %lu, a fork is where it would appear", (unsigned long)frame);
        }
        return;
    }
    held_logged = false;
    SpawnHazardActor(COP_TRIGGER_KIND, 0, 0, 0, NULL);
    if (g_pCopRacer)
        shim_log("cop frequency: extra cop ahead at frame %lu (%s), %d ahead of the player", (unsigned long)frame,
                 rr95_cop_frequency_name(choice), g_pCopRacer->nZ - player->pRider->nZ);
    else
        shim_log("cop frequency: extra cop at frame %lu (%s) was not created", (unsigned long)frame,
                 rr95_cop_frequency_name(choice));
}
