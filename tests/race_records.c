#include "RACERFLOW.H"
#include "RACERCONTACT.H"
#include "RACECOLL.H"
#include "RENDERREC.H"
#include "TILENODE.H"
#include "RACEMOVE.H"
#include "ANIMCHAN.H"
#include "GAMEEVENT.H"
#include "../src/compat/native_120hz_bridge.h"
#include "../src/compat/opponents_bridge.h"
#include "../src/compat/race_finish_entry.h"
#include "../src/compat/vibration_bridge.h"
#include <stdio.h>
#include <stdlib.h>
#if defined(_WIN64)
#include <string.h>
#include "RACERSPEC.H"
#include "../src/compat/racer_data_native.h"
#endif

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

typedef struct CollisionBox { int nLeft, nBottom, nRight, nTop; } CollisionBox;
typedef struct RaceResultRow { int nBikerId; DWORD dwTime; } RaceResultRow;
extern RaceFinishEntry g_aRaceFinishOrder[15];
extern RaceResultRow g_aTopFourRaceResults[4];
extern int g_nRaceFinishCount;
extern BYTE g_bPlayerFinishPlace, g_bPlayerHasFinished;
void ResetRaceFinishTracking(void);
void __fastcall MarkRacerFinished(struct Rider *rider);
void __fastcall CalculateRaceStandings(int frame);

struct Racer *g_pPlayerRacer, *g_pCopRacer;
DWORD g_dwFrameCounter;
BYTE g_bHasJoinedNetwork, g_bIsNetworkHost, g_bPlayerFinishOrder;
int g_nGameRaceState, g_nMaxRacerCount, g_anRacerNameLocaleIds[RACER_SLOT_COUNT];
static char racer_name[] = "Opponent";
static char *names[] = {racer_name};
char **g_pLocaleStrings = names;

RR95Field rr95_field = {g_apRacers.apBikes, g_apRacers.apRiders, RACER_SLOT_COUNT};
static RaceFinishEntry expanded[20];
static int use_expanded;
static unsigned recorded, contacts, vibrations;

void *rr95_opponents_finish_order(void *stock)
{
    REQUIRE(stock == g_aRaceFinishOrder);
    return use_expanded ? expanded : stock;
}
int rr95_opponents_finish_slots(int stock) { return use_expanded ? 20 : stock; }
int rr95_opponents_count(int stock) { return stock; }
char *rr95_opponents_result_name(struct Rider *rider, char *stock)
{
    REQUIRE(rider);
    return stock;
}

void __fastcall RecordRaceResult(int slot, const char *name, int result, DWORD time, char local)
{
    REQUIRE(!local && !result && time >= 200);
    REQUIRE((slot == 0 && !name) || (slot > 0 && name == racer_name));
    ++recorded;
}

int __fastcall UpdateRacerFinishDistance(struct Rider *rider) { return rider->nFinishDistance; }

void rr95_native120_contact(void *entity, void *other)
{
    REQUIRE(entity && other == &g_SyntheticCollisionBody);
}

bool rr95_native120_contact_effects(void *entity, void *other)
{
    REQUIRE(entity && other == &g_SyntheticCollisionBody);
    return true;
}

void rr95_native120_contact_end(void *entity, void *other)
{
    REQUIRE(entity && other == &g_SyntheticCollisionBody);
}

void __fastcall UpdateRacerNode(struct Entity *entity, int distance);
void __fastcall SendForkChoice(struct Racer *racer, int branch, int position)
{
    (void)racer; (void)branch; (void)position;
    REQUIRE(0);
}

void __fastcall LatchForkBranch(int branch)
{
    (void)branch;
    REQUIRE(0);
}

void __fastcall MoveRacerForward(struct Entity *entity, int distance, BYTE integrate)
{
    REQUIRE(!integrate);
    entity->nZ += distance;
}

void __fastcall QueueAudioEvent(DWORD type, const DWORD *position, const DWORD *velocity)
{
    (void)type; (void)position; (void)velocity;
    REQUIRE(0);
}

char __fastcall SetRacerAnimation(AnimChannel *channel, signed char sequence)
{
    (void)channel; (void)sequence;
    REQUIRE(0);
    return 0;
}

char __fastcall SetRacerNextAnimation(AnimChannel *channel, signed char sequence)
{
    return SetRacerAnimation(channel, sequence);
}

int GetRandomInt(void) { return 0; }

char __fastcall ApplyBikeImpact(struct Racer *bike, int health, int damage, int reason)
{
    (void)bike; (void)health; (void)damage; (void)reason;
    REQUIRE(0);
    return 0;
}

void __fastcall ThrowRiderFromBike(struct Racer *bike, const int *rider, const int *motion, int reason)
{
    (void)bike; (void)rider; (void)motion; (void)reason;
    REQUIRE(0);
}

void rr95_vibration_contact(void *bike, uint16_t strength, uint32_t milliseconds)
{
    REQUIRE(bike == g_pPlayerRacer && strength == 16000 && milliseconds == 150);
    ++vibrations;
}

void rr95_vibration_collision(void *bike, int damage, int reason, uint32_t kind)
{
    (void)bike; (void)damage; (void)reason; (void)kind;
    REQUIRE(0);
}

static struct Fixture {
    struct Entity body;
    struct RoadTile tile, next_tile;
    struct TileNode course;
    struct Racer bikes[3];
    struct Rider riders[3];
    struct RacerSpec spec;
} *fixture;

static void __fastcall fixed_contact(struct Entity *entity)
{
    const struct Entity *body = entity->pCollider;
    REQUIRE(entity == &fixture->body && body == &g_SyntheticCollisionBody);
    REQUIRE(body->dwKind == COLLISION_FIXED_KIND && !body->pfnCollide && body->nMass == 0x1000000);
    REQUIRE(body->pTile == (BYTE *)&fixture->tile && body->pPrevTile == body->pTile);
    REQUIRE(body->pStepFromTile == body->pTile && body->pStepToTile == body->pTile);
    REQUIRE(body->nZ == 0x1380 && body->nHalfWidth == 256 && body->nHalfHeight == 256);
    ++contacts;
}

static void __fastcall bike_contact(struct Entity *entity)
{
    REQUIRE(entity == (struct Entity *)g_pPlayerRacer && entity->pCollider == &g_SyntheticCollisionBody);
    HandleBikeCollisionResponse(g_pPlayerRacer);
}

static void collisions(void)
{
    struct Entity *body = &fixture->body;
    body->dwKind = COLLISION_BIKE_KIND;
    body->nZ = body->nPrevZ = 0x1380;
    body->nHalfWidth = body->nHalfLength = body->nHalfHeight = 256;
    body->nVelForward = 2000;
    body->nMass = 256;
    body->pStepToTile = (BYTE *)&fixture->tile;
    body->pfnCollide = fixed_contact;
    CollisionBox box = {-128, 0, 128, 256};
    CollideWithFixedObstacle(body, 0, &box);
    REQUIRE(g_bCollisionResolved && contacts == 1 && body->nImpulseForward == -2000);

    struct RoadTile *tile = &fixture->tile;
    tile->bHazardCount = 2;
    struct TileHazard *slick = &tile->aHazard[1];
    slick->bKind = 4;
    slick->bShape = 17;
    slick->bBoxCount = 1;
    slick->pBoxes = (int *)&box;
    struct Racer *bike = g_pPlayerRacer = fixture->bikes;
    struct Rider *rider = bike->pRider = fixture->riders;
    rider->pBike = bike;
    rider->nContactTile = -1;
    bike->dwKind = COLLISION_BIKE_KIND;
    bike->nSpeed = 3000;
    bike->nZ = 0x1380;
    bike->nHalfWidth = bike->nHalfHeight = 256;
    bike->pStepToTile = (BYTE *)tile;
    bike->pfnCollide = bike_contact;
    g_bCollisionResolved = 0;
    CheckRoadsideObjectCollisions((struct Entity *)bike);
    REQUIRE(!g_bCollisionResolved && vibrations == 1);
    REQUIRE(g_SyntheticCollisionBody.dwKind == 2 && g_SyntheticCollisionBody.pHazard == (BYTE *)slick);
    REQUIRE(!g_SyntheticCollisionBody.pfnCollide && bike->nGripLossTimer == 120);
    REQUIRE(rider->bContactSeq == 17 && rider->bContactFrame == 1 && rider->nContactTile == 0x13);
    rider->pCollider = &g_SyntheticCollisionBody;
    rider->nSpeed = 35000;
    HandleRiderCollisionResponse(rider);
    REQUIRE(rider->nSpeed == 30000);

    bike->pCollider = NULL;
    bike->dwKind = COLLISION_TRAFFIC_MASK;
    CheckRoadsideObjectCollisions((struct Entity *)bike);
    REQUIRE(!bike->pCollider && vibrations == 1);
}

static void downed_bike_collision(void)
{
    struct Racer bike = {0};
    bike.pRider = fixture->riders;
    bike.pCollider = &fixture->body;
    bike.nMountState = 1;
    bike.nImpulseForward = -2048;
    bike.nImpulseLateral = 1024;
    bike.nImpulseVertical = 1024;
    bike.nLateralSpeed = 40;
    bike.nImpactRoll = 128;
    bike.nSteerLean = 10;
    bike.nLeanLimit = 100;
    HandleBikeCollisionResponse(&bike);
    REQUIRE(bike.nSteerLean == 46 && bike.nVerticalSpeed == 0x150);
    REQUIRE(!bike.nImpulseForward && !bike.nImpulseLateral && !bike.nImpulseVertical);
}

static void track_cursor(void)
{
    struct Racer bike = {0};
    struct RoadTile *next = &fixture->next_tile;
    fixture->tile.apNext[0] = fixture->tile.apNext[1] = next;
    next->pNode = &fixture->course;
    next->nNodePosition = 0x1900;
    bike.pStepToTile = (BYTE *)&fixture->tile;
    bike.dwKind = COLLISION_BIKE_KIND;
    bike.nZ = 0x3880;
    UpdateRacerNode((struct Entity *)&bike, 256);
    REQUIRE(bike.pTile == (BYTE *)next && bike.nZ == 0x3980);
    REQUIRE(bike.pCourseNode == &fixture->course && bike.nCourseOffset == 0x1900);
}

static void finish_order(int alternative)
{
    use_expanded = alternative;
    RaceFinishEntry *order = alternative ? expanded : g_aRaceFinishOrder;
    ResetRaceFinishTracking();
    recorded = 0;
    g_nMaxRacerCount = 4; /* Three entrants and the reserved cop slot. */
    g_dwFrameCounter = 120;
    for (int i = 0; i < 3; ++i) {
        struct Rider *rider = g_apRacers.apRiders[i] = &fixture->riders[i];
        struct Racer *bike = g_apRacers.apBikes[i] = &fixture->bikes[i];
        rider->pBike = bike;
        rider->pSpec = &fixture->spec;
        rider->bFlags = bike->bFlags = 0;
        rider->nFinishDistance = (3 - i) * 1200;
        bike->nPaceDistance = 100;
        bike->nPaceTicks = 1;
        bike->bSlot = (BYTE)i;
    }
    MarkRacerFinished(fixture->riders);
    MarkRacerFinished(fixture->riders);
    REQUIRE(recorded == 1 && g_bPlayerHasFinished && g_bPlayerFinishPlace == 1);
    REQUIRE(order[0].pRacer == fixture->riders && order[0].nFrame == 120);
    CalculateRaceStandings(120);
    REQUIRE(recorded == 3 && g_nRaceFinishCount == 3);
    REQUIRE(order[1].pRacer == &fixture->riders[2] && order[1].nFrame == 132);
    REQUIRE(order[2].pRacer == &fixture->riders[1] && order[2].nFrame == 144);
    REQUIRE(g_aTopFourRaceResults[0].dwTime == 200 && g_aTopFourRaceResults[2].dwTime == 240);
}

#if defined(_WIN64)
static void check_racer_data(void)
{
    BYTE specs[RACER_SPEC_COUNT * RACER_SPEC_BYTES] = {0};
    BYTE stats[RACER_SLOT_COUNT * 0x40] = {0};
    DWORD attitudes[RACER_SPEC_COUNT * ATTITUDE_WORDS];
    const DWORD ignored_pointer = 0xdeadbeef;
    const int speed = 600, weight = 190;
    memcpy(specs + 0x168, &ignored_pointer, sizeof(ignored_pointer));
    memcpy(specs + 0x1bc, &speed, sizeof(speed));
    memcpy(stats + (RACER_SLOT_COUNT - 1) * 0x40 + 12, &weight, sizeof(weight));
    rr95_initialize_racer_data(specs, stats, GetRandomInt);
    REQUIRE(!rr95_racer_specs[0].pTarget && rr95_racer_specs[0].anMaxSpeedByLevel[0] == speed);
    REQUIRE(rr95_jittered_specs[JITTERED_SPEC_COUNT - 1].anMaxSpeedByLevel[0] == speed - 6);
    REQUIRE(rr95_rider_stats[RACER_SLOT_COUNT - 1].nWeight == weight && !rr95_rider_stats[15].pSprite);
    REQUIRE(!memcmp(specs + 0x168, &ignored_pointer, sizeof(ignored_pointer)));
    for (int i = 0; i < RACER_SPEC_COUNT; ++i) rr95_racer_specs[i].aanAttitude[2][1] = -i - 1;
    rr95_save_racer_attitudes(attitudes, 2);
    REQUIRE((int)attitudes[(RACER_SPEC_COUNT - 1) * ATTITUDE_WORDS + 1] == -RACER_SPEC_COUNT);
    rr95_load_racer_attitudes(attitudes, 6);
    for (int i = 0; i < RACER_SPEC_COUNT; ++i) {
        REQUIRE(rr95_racer_specs[i].aanAttitude[6][1] == -i - 1);
        REQUIRE(rr95_racer_specs[i].aanAttitude[2][1] == -i - 1);
        REQUIRE(!rr95_racer_specs[i].aanAttitude[5][1]);
    }
}
#endif

int main(void)
{
#if defined(_WIN64)
    check_racer_data();
#endif
    fixture = VirtualAlloc(NULL, sizeof(*fixture), MEM_RESERVE | MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
    REQUIRE(fixture);
#if defined(_WIN64)
    REQUIRE((uintptr_t)fixture > UINT32_MAX && (uintptr_t)&g_SyntheticCollisionBody > UINT32_MAX);
#endif
    collisions();
    downed_bike_collision();
    track_cursor();
    finish_order(0);
    finish_order(1);
    REQUIRE(VirtualFree(fixture, 0, MEM_RELEASE));
    puts("Fixed and slick collision bodies, bike/rider callbacks and both finish tables passed.");
    return 0;
}
