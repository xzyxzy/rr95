#include "../src/features/fork_cop_fix.h"
#include "../src/compat/fork_cop_fix_bridge.h"
#include "../src/settings/feature_flags.h"
#include <windows.h>
#include "RECORDS.H"
#include "ANIMCHAN.H"
#include "OBJPOOL.H"
#include "RENDERREC.H"

#include <stdio.h>
#include <string.h>

static int failures, created, lanes[2];
static struct Racer bike;
static struct Rider rider;

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

BYTE g_abLocalPlayer[32], g_bIsNetworkHost, g_bHasJoinedNetwork;
DWORD g_dwGameMode;
struct Racer *g_pPlayerRacer = &bike;

struct EntityTemplate;
struct Racer *__fastcall CreateBikeRiderPair(BYTE *pBikeTemplate, BYTE *pRiderTemplate, BYTE *pOwner, int nRoadX, int nKind,
                                             char bRacer, BYTE bSlot);

struct Entity *__fastcall CreateEntity(ObjList *pPool, struct EntityTemplate *pTemplate, int nLane, int nOffset,
                                       struct RoadTile *pOwner)
{
    (void)pPool; (void)pTemplate; (void)nOffset; (void)pOwner;
    if (created < 2) lanes[created] = nLane;
    return created++ ? (struct Entity *)&rider : (struct Entity *)&bike;
}
void __fastcall ClearRiderCommands(struct Racer *pBike) { (void)pBike; }
void __fastcall SetupOpponentAI(struct Rider *pRider, int nStyle, int nRoadX, char bRacer)
{ (void)pRider; (void)nStyle; (void)nRoadX; (void)bRacer; }
int GetRandomInt(void) { return 0; }
int rr95_opponents_lane_style(void *tile, int style) { (void)tile; return style; }
DWORD *__fastcall PoolAlloc(unsigned int nBytes) { (void)nBytes; return NULL; }
int __fastcall ReleaseGameResources(int nCode) { (void)nCode; return 0; }
void __fastcall PlaceNodeAtNativeScale(struct RenderNode *pNode, int nX, int nY) { (void)pNode; (void)nX; (void)nY; }
void __fastcall InitializeRacerState(struct Racer *pRacer) { (void)pRacer; }
void __fastcall LoadRacerSpecs(struct Racer *pBike, int nWeight, int nType) { (void)pBike; (void)nWeight; (void)nType; }
void __fastcall InitRacerAnimChannel(AnimChannel *pChannel, int nKind) { (void)pChannel; (void)nKind; }
void __fastcall TickAnimSequenceState(AnimChannel *pChannel) { (void)pChannel; }

static bool seat(int center, int road_x, int expected)
{
    static struct RoadTile tile;
    memset(&tile, 0, sizeof tile);
    memset(&bike, 0, sizeof bike);
    memset(&rider, 0, sizeof rider);
    tile.nCenter = center;
    bike.pTile = (BYTE *)&tile;
    created = 0;
    lanes[0] = lanes[1] = 0x7fffffff;
    bool ok = CreateBikeRiderPair((BYTE *)&tile, (BYTE *)&tile, (BYTE *)&tile, road_x, 2, 0, 0) == &bike;
    return ok && created == 2 && lanes[0] == expected && lanes[1] == expected;
}

static bool reload(const char *path, int value)
{
    RRSettings *settings = NULL;
    bool ok = rr_settings_open(path, &settings) == RR_OK;
    if (ok && value >= 0) ok = rr_feature_flag_save(settings, "RR95ForkCopFix", value != 0);
    ok = ok && rr95_fork_cop_fix_startup(settings);
    if (settings) ok = rr_settings_close(settings) == RR_OK && ok;
    return ok;
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "fork-cop-fix-test.ini";
    remove(path);
    CHECK(reload(path, -1) && rr95_fork_cop_fix_enabled());

    CHECK(seat(0, 0, 0));
    CHECK(seat(0, 0x6000, 0x6000));
    CHECK(seat(1125, 0, 1125 * 256));
    CHECK(seat(1125, -0x4000, 1125 * 256 - 0x4000));
    CHECK(seat(-1125, 0, -1125 * 256));
    CHECK(rr95_fork_cop_fix_x(1125, 0) == 288000);

    CHECK(reload(path, 0) && !rr95_fork_cop_fix_enabled());
    CHECK(seat(0, 0, 0));
    CHECK(seat(0, 0x6000, 0x6000));
    CHECK(seat(1125, 0, 1125));
    CHECK(seat(1125, -0x4000, 1125 - 0x4000));
    CHECK(seat(-1125, 0, -1125));
    CHECK(rr95_fork_cop_fix_x(1125, 0) == 1125);

    CHECK(reload(path, -1) && !rr95_fork_cop_fix_enabled());
    CHECK(reload(path, 1) && rr95_fork_cop_fix_enabled());
    remove(path);
    puts("Default-on tile center in lane units, the original unscaled center when off, single-road tiles unchanged, and the saved switch checked.");
    return failures ? 1 : 0;
}
