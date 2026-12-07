#include <windows.h>
#include <stdlib.h>

#include "../shim/shim.h"
#include "race_autopilot.h"
#include "race_state.h"
#include "HUDDRAW.H"
#include "RACERCONTROL.H"
#include "RECORDS.H"
#include "RENDERREC.H"

enum { LOG_INTERVAL_MS = 2000 };

extern BYTE g_bGamePaused;
extern int g_nCountdownStart;
extern int g_nCountdownRemaining;
extern BYTE g_bPlayerFinishOrder;
void DespawnCopRacer(void);

enum { STEERING_BITS = 0x0205 };

typedef struct HeldKey {
    RRKey key;
    bool down;
} HeldKey;

static HeldKey held[3] = {{RR_KEY_UP, false}, {RR_KEY_LEFT, false}, {RR_KEY_RIGHT, false}};
static int previous_lane;
static bool have_previous;
static uint64_t next_log_ms;
static DWORD last_frame;
static bool outcome_logged;
static bool use_pad;
static bool idle;
static bool no_cops;
static bool left_route;
static int pad_steer;
static bool pad_throttle;
static DWORD logged_mask;
static int logged_attack;
static int logged_place;

void rr95_autopilot_use_pad(bool enabled)
{
    use_pad = enabled;
}

void rr95_autopilot_idle(bool enabled)
{
    idle = enabled;
}

void rr95_autopilot_no_cops(bool enabled)
{
    no_cops = enabled;
}

void rr95_autopilot_left(bool enabled)
{
    left_route = enabled;
}

static void set_pad(bool throttle, int steer)
{
    if (!g_shim.set_pad_axis || !g_shim.platform) {
        return;
    }
    if (throttle != pad_throttle) {
        pad_throttle = throttle;
        g_shim.set_pad_axis(g_shim.platform, RR_PAD_RIGHT_TRIGGER, throttle ? 32767 : 0);
    }
    if (steer != pad_steer) {
        pad_steer = steer;
        g_shim.set_pad_axis(g_shim.platform, RR_PAD_LEFT_X, steer);
    }
}

static void log_controls(const struct Racer *bike)
{
    DWORD mask = g_dwInputMask & ~(DWORD)STEERING_BITS;
    int attack = bike->pRider ? bike->pRider->nAttack : 0;
    if (mask != logged_mask || attack != logged_attack) {
        logged_mask = mask;
        logged_attack = attack;
        shim_log("autopilot: frame %lu, input mask 0x%04lx, attack %d, speed %d, mount %d",
                 (unsigned long)g_dwFrameCounter, (unsigned long)g_dwInputMask, attack, bike->nSpeed,
                 bike->nMountState);
    }
}

static void set_key(int index, bool down)
{
    if (held[index].down == down || !g_shim.inject_key || !g_shim.window) {
        return;
    }
    held[index].down = down;
    g_shim.inject_key(g_shim.platform, g_shim.window, held[index].key, down, false);
}

static void release_all(void)
{
    for (int i = 0; i < 3; ++i) {
        set_key(i, false);
    }
    if (use_pad) {
        set_pad(false, 0);
    }
    have_previous = false;
}

void rr95_autopilot_step(void)
{
    struct Racer *bike = g_pPlayerRacer;
    if (!g_dwRaceLoopActive) {
        outcome_logged = false;
    } else if (!outcome_logged && g_nGameRaceState != RR95_RACE_ACTIVE && bike) {
        outcome_logged = true;
        shim_log("autopilot: race outcome %d at frame %lu, z %d, finish order %d, place %d", g_nGameRaceState,
                 (unsigned long)g_dwFrameCounter, bike->nZ >> 8, (int)g_bPlayerFinishOrder,
                 bike->pRider ? bike->pRider->nPlace : 0);
    }
    bool racing = g_dwRaceLoopActive && !g_bGamePaused && g_nGameRaceState == RR95_RACE_ACTIVE &&
                  g_nCountdownStart != g_nCountdownRemaining && bike && bike->pTile;
    if (!racing) {
        release_all();
        return;
    }
    if (g_dwFrameCounter == last_frame) {
        return;
    }
    last_frame = g_dwFrameCounter;
    const struct RoadTile *tile = (const struct RoadTile *)bike->pTile;
    int right = tile->anRoadEdge[1];
    bool approaching_fork = tile->pSegment->bBranchCount == 2;
    const struct RoadTile *ahead = tile;
    for (int i = 0; left_route && !approaching_fork && i < 24; ++i) {
        if (ahead->apNext[0] != ahead->apNext[1]) approaching_fork = true;
        ahead = ahead->apNext[0];
        if (!ahead || ahead == tile) break;
    }
    int edge = left_route && approaching_fork ? tile->anRoadEdge[0] : right;
    int target = (tile->nCenter + (edge - tile->nCenter) / 2) << 8;
    int lane = bike->nLane;
    int drift = have_previous ? lane - previous_lane : 0;
    previous_lane = lane;
    have_previous = true;
    int error = lane + drift * 4 - target;
    bool mounted = bike->nMountState == 0 && !idle;
    if (use_pad) {
        int steer = 0;
        if (mounted && (error > 0x800 || error < -0x800)) {
            steer = -error * 4;
            steer = steer > 32767 ? 32767 : steer < -32768 ? -32768 : steer;
        }
        set_pad(mounted, steer);
    } else {
        set_key(0, mounted);
        set_key(1, mounted && error > 0x1800);
        set_key(2, mounted && error < -0x1800);
    }
    log_controls(bike);
    if (no_cops && g_pCopRacer && !(g_bHasJoinedNetwork | g_bIsNetworkHost)) {
        DespawnCopRacer();
        shim_log("autopilot: frame %lu, cop removed", (unsigned long)g_dwFrameCounter);
    }
    if (idle && bike->pRider && bike->pRider->nPlace != logged_place) {
        logged_place = bike->pRider->nPlace;
        shim_log("autopilot: frame %lu, place %d", (unsigned long)g_dwFrameCounter, logged_place);
    }
    uint64_t now = g_shim.platform_api->ticks_ms(g_shim.platform);
    if (now >= next_log_ms) {
        next_log_ms = now + LOG_INTERVAL_MS;
        shim_log("autopilot: frame %lu, z %d, lane %d, road %d..%d, speed %d, mount %d, health %d, "
                 "input mask 0x%04lx, place %d, tile %d, branches %u, lane flags %u, shape %u, "
                 "grade %d, rise %d, vertical %d, ground %d", (unsigned long)g_dwFrameCounter, bike->nZ >> 8, lane >> 8,
                 tile->anRoadEdge[0], right, bike->nSpeed, bike->nMountState, bike->nBikeHealth,
                 (unsigned long)g_dwInputMask, bike->pRider ? bike->pRider->nPlace : 0,
                 tile->pSegment->nPosition >> 8, (unsigned)tile->pSegment->bBranchCount,
                 (unsigned)tile->bLaneFlags, (unsigned)tile->bShape, tile->nGrade,
                 bike->nRise, bike->nVerticalSpeed, bike->nGroundContact);
    }
}
