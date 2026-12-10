#include "../src/features/draw_distance.h"
#include "draw_distance_bridge.h"
#if defined(__x86_64__)
#include "maf_family_native.h"
#endif
#include "RENDERVIEW.H"
#include "CAMERAFRAME.H"
#include "TRAFFICVIEW.H"
#include "HAZARDANIM.H"
#include "OBJPOOL.H"
#define RR_DISPLAY_RECORDS
#include "DISPLIST.H"
#define RR_RESIDENCY_RECORDS_ONLY
#include "TRACKREC.H"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
enum { RING = 128, FIRST = 121 };
static struct RingSegment ring[RING];
struct RingSegment *g_pSegmentTable[RING];
struct RenderBucket g_RenderBucketTemplate;
struct RenderNode *g_pRenderPoolFirstEmptySlot;
struct Racer *g_pPlayerRacer;
struct Entity *rr95_visible_entities[50];
int rr95_visible_cap(void) { return 50; }
int g_nEntityScanStart, g_nEntityScanResumeIndex;
extern ObjList *g_pEntityList;
int g_anCameraFrame[10], g_anRenderCameraSnapshot[10];
int g_nViewWidth = 320, g_nViewHeight = 240, g_nFullDetailCutoffSegment, g_nMinRenderSlotClipY;
int g_nLatchedForkBranch, g_nDepthRampLast, g_nMatteLoadCount;
BYTE g_bCamInTunnel, g_bHiRes;
POINT g_aptTunnelArchProfile[6];
void *g_apCrossStreetRoadShapes[3];

/* The same packed sprite number changes families halfway along this node. */
static struct {
    struct ResidencyChunk chunk;
    struct ResidencyRecord more[2];
} residency = {{.nCount = 3, .aRecords = {{.bState = 1, .dwFamily = 1}}}, {
    {.nTile = 31, .bState = 2, .dwFamily = 1}, {.nTile = 32, .bState = 1, .dwFamily = 2}
}};
static struct CourseSegment course = {.pResidency = &residency};
static struct SegmentChunk segments = {.nCount = 1, .pRecords = &course};
struct SegmentChunk *g_pCourseSgsChunk = &segments;
static struct TileNode node = {.pSegment = &course};
DWORD g_dwMafFamilyChunkCount = 2;
static int loads, drawn_roads, drawn_entities, skies, expected;
static bool fail_flush, fail_art;

void ResetRenderBuckets(void);
void UpdateLevelRender(void);
void UpdateRenderList(void);
RRStatus __real_rr_settings_flush(RRSettings *store);
RRStatus __wrap_rr_settings_flush(RRSettings *store) { return fail_flush ? RR_ERROR_IO : __real_rr_settings_flush(store); }

void shim_log(const char *format, ...) { (void)format; }
#if defined(__x86_64__)
DWORD g_adwReciprocalTable[1024];
BYTE g_abFloorLog2[257];
static uint64_t art_epoch;
uint64_t rr95_maf_render_epoch(void) { return art_epoch; }
static int far_passes;
void rr95_far_texture_colors_maf_family(int family, const RR95MafFamily *bound)
{
    CHECK(bound && bound->image_size == 72 && ((const DWORD *)bound->image)[10] == (DWORD)family);
    ++far_passes;
}

int rr95_maf_image_sizes(int id, DWORD *decoded, DWORD *packed)
{
    *decoded = *packed = 72;
    return fail_art && id == 2;
}

static void put_u32(BYTE *data, unsigned offset, DWORD value)
{
    data[offset] = (BYTE)value;
    data[offset + 1] = (BYTE)(value >> 8);
    data[offset + 2] = (BYTE)(value >> 16);
    data[offset + 3] = (BYTE)(value >> 24);
}
int rr95_maf_read_image(int id, void *out, size_t capacity, size_t *written)
{
    BYTE *data = out;
    CHECK(capacity == 72);
    /* Three native-view tables: scalar art, an empty table, and two tagged leaves. */
    put_u32(data, 0, 3); put_u32(data, 4, 16); put_u32(data, 8, 24); put_u32(data, 12, 28);
    put_u32(data, 16, 1); put_u32(data, 20, 20);
    put_u32(data, 24, 0);
    put_u32(data, 28, 1); put_u32(data, 32, 16);
    put_u32(data, 36, UINT32_C(0x414e494d)); put_u32(data, 40, (DWORD)id);
    put_u32(data, 44, 2); put_u32(data, 48, 12); put_u32(data, 52, 20);
    put_u32(data, 56, UINT32_C(0x414e494d)); put_u32(data, 60, (DWORD)id);
    /* Animation selection is stubbed here, so use opaque tagged leaves. */
    put_u32(data, 64, UINT32_C(0x464f524d)); put_u32(data, 68, (DWORD)id + 10);
    ++loads;
    *written = 72;
    return 0;
}
#else
DWORD *__fastcall GetFamilyChunkHeader(int id)
{
    static DWORD header[] = {56, 56, 0, 0};
    return fail_art && id == 2 ? NULL : header;
}
DWORD *__fastcall LoadMafFamilyChunk(int id, DWORD **out)
{
    DWORD *data = *out;
    /* Table 0 identifies this family. Table 2 holds a pedestrian's two animation leaves. */
    data[0] = 3;
    data[1] = (DWORD)&data[5];
    data[2] = 0;
    data[3] = (DWORD)&data[8];
    data[4] = 1;
    data[5] = (DWORD)&data[6];
    data[6] = id;
    data[7] = 1;
    data[8] = (DWORD)&data[10];
    data[9] = 2;
    data[10] = (DWORD)&data[12];
    data[11] = (DWORD)&data[13];
    data[12] = id;
    data[13] = id + 10;
    ++loads;
    return *out;
}
DWORD *__fastcall RelocateResourceChunkTree(DWORD *data) { return data; }
#endif
void rr95_far_texture_colors_begin(int family, void *data) { (void)family; (void)data; }
void rr95_far_texture_colors_family(int family) { (void)family; }
void *__fastcall GetMafEntry(DWORD entry, DWORD table) { (void)entry; (void)table; return NULL; }
void *__fastcall GetMafLeaf(DWORD entry, DWORD table, DWORD leaf) { (void)leaf; return GetMafEntry(entry, table); }
void *__fastcall GetMafGroupLeaf(DWORD entry, DWORD table, DWORD group, DWORD leaf)
{ (void)group; return GetMafLeaf(entry, table, leaf); }
void TouchPoolPages(void) {}
void UpdateRaceHUD(void) {}
void ResetEntityScan(void);
void ResumeEntityScan(void);
void __fastcall DrawViewEntitiesInRange(struct TileView *view, int lo, int hi);
static int scan_hazards, scan_scenery, scan_sprites;
void __fastcall EmitTileHazards(struct TileView *view, DWORD kinds, int lo, int hi)
{ (void)view; (void)kinds; (void)lo; (void)hi; ++scan_hazards; }
void __fastcall DispatchTileSpriteList(struct TileView *view, int lo, int hi)
{ (void)view; (void)lo; (void)hi; ++scan_scenery; }
void FindNearestRacers(void) {}
int __fastcall ComputeVectorAngle(int x, int y) { (void)x; (void)y; return 0; }
int __fastcall ProjectHillProfile(struct TileView *view) { return view->nScreenY; }
void __fastcall BindRoadsideSprites(struct RoadTile *tile, struct TileView *view) { (void)tile; (void)view; }
void __fastcall BindRoadsideWallShapes(struct TileView *view) { (void)view; }
void __fastcall BindTunnelArchShapes(struct TileView *view) { (void)view; }
void __fastcall DrawHorizonBitmap(int x, int y) { (void)x; (void)y; ++skies; }
void rr95_clouds_after_sky(int x) { (void)x; }
void rr95_distance_haze_depth(const void *cursor, int depth) { (void)cursor; CHECK(depth >= -1 && depth < expected); }
int __fastcall FillTerrainBands(struct RenderSlot *slot, int side)
{ CHECK(slot == &rr95_draw_slots[expected] && side == 0); return 0; }

void __fastcall DrawSlotRoad(struct RenderSlot *slot)
{
    int i = expected - 1 - drawn_roads++;
    CHECK(slot == &rr95_draw_slots[i] && slot->nTile == FIRST + i);
    CHECK(slot->nBranchCount == slot->pSegment->bBranchCount);
    for (int b = 0; b < slot->nBranchCount; ++b) {
        struct TileView *v = slot->apViews[b];
        CHECK(v->pOwner == slot && v->pTile == slot->pSegment->apTiles[b]);
        CHECK(v->apNext[0] && v->apNext[1] && v->nScale > 0 && v->pBucket->nKey == slot->nTile);
        CHECK(v->nDepth == (i + 1) * 256 - (g_nCameraZ & 255));
        if (i) CHECK(v->nScale <= rr95_draw_slots[i - 1].apViews[0]->nScale);
        if (b) CHECK(v->pBucket != slot->apViews[0]->pBucket);
        if (expected > 32) {
            const DWORD *art = rr95_draw_art(v->pTile, 0, 0, -1, -1);
#if defined(__x86_64__)
            CHECK(art && art[0] == UINT32_C(0x414e494d) && art[1] == (DWORD)(i < 32 ? 1 : 2));
#else
            CHECK(art && *art == (i < 32 ? 1u : 2u));
#endif
        }
    }
}
void __fastcall DrawSlotEntities(struct RenderSlot *slot)
{ CHECK(slot->nTile == FIRST + expected - 1 - drawn_entities++); }
static void __fastcall sprite(BYTE *entity, void *view) { (void)entity; (void)view; ++scan_sprites; }

static void check_entity_scan(void)
{
    struct RoadTile tile = {.bHazardCount = 1, .scenery = {.bCount = 1}};
    struct RenderSlot slot = {.nTile = 50};
    struct TileView view = {.pTile = &tile, .pOwner = &slot, .nDepth = 256};
    struct Entity entity = {.nDrawZ = 49 * 256, .pDrawTile = (BYTE *)&tile, .pfnDraw = sprite};
    g_nVisibleEntityCount = 0;
    ResetEntityScan();
    DrawViewEntitiesInRange(&view, -10, 10);
    CHECK(g_nEntityScanResumeIndex == -1 && scan_hazards == 2 && scan_scenery == 1 && !scan_sprites);
    rr95_visible_entities[0] = &entity;
    g_nVisibleEntityCount = 1;
    ResetEntityScan();
    DrawViewEntitiesInRange(&view, -10, 10);
    CHECK(g_nEntityScanResumeIndex == 0 && !scan_sprites);
    --slot.nTile;
    ResumeEntityScan();
    DrawViewEntitiesInRange(&view, -10, 10);
    CHECK(g_nEntityScanResumeIndex == -1 && scan_sprites == 1);
    ResumeEntityScan();
    DrawViewEntitiesInRange(&view, -10, 10);
    CHECK(scan_sprites == 1 && scan_hazards == 8 && scan_scenery == 4);
    rr95_visible_entities[0] = NULL;
}

int g_aHazardActorAnimIds[58];
static int actor_family, actor_pose, actor_draws;
char __fastcall ResolveAnimVariantSet(AnimChunkPair *art, const int *id, AnimFrame *frame)
{
    actor_family =
#if defined(__x86_64__)
        ((DWORD *)art->pAnim)[1];
#else
        *(int *)art->pAnim;
#endif
#if defined(__x86_64__)
    CHECK(((DWORD *)art->pCans)[1] == (DWORD)actor_family + 10);
#else
    CHECK(*(int *)art->pCans == actor_family + 10);
#endif
    actor_pose = (int)(id - g_aHazardActorAnimIds);
    frame->nGroup = actor_pose;
    return 1;
}
void __fastcall SelectRacerAnimFrame(struct Entity *entity, struct TileView *view)
{
    CHECK(view == rr95_draw_slots[32].apViews[0]);
    CHECK(((AnimFrame *)entity->pDrawFrame)->nGroup == actor_pose);
    entity->pSpriteShape = &course;
}
void __fastcall EmitTrackSpriteQuad(struct TileView *view, struct SpriteState *sprite, int scale, int x, int y, DWORD z, char clip)
{
    CHECK(view == rr95_draw_slots[32].apViews[0] && sprite->pShape == (void *)&course);
    CHECK(scale == SPRITE_SCALE_DEFAULT && x == 2 && y == 3 && z == (FIRST + 32) * 256 && clip);
    ++actor_draws;
}

static void distant_actor(int tiles)
{
    struct TileView *near_view = rr95_draw_slots[31].apViews[0], *far_view = rr95_draw_slots[32].apViews[0];
    struct HazardActor actor = {.nDrawLane = 512, .nDrawRise = 256, .nDrawHeight = 2, .nDrawZ = (FIRST + 32) * 256};
    CHECK(!rr95_draw_far_actor(&actor, near_view));
    if (tiles == 32) { CHECK(!rr95_draw_far_actor(&actor, far_view)); return; }
    actor_draws = 0;
    CHECK(rr95_draw_far_actor(&actor, far_view) && actor_draws == 1 && actor_family == 2 && actor_pose == 12);
    CHECK(!actor.bAnimReady && !actor.pDrawFrame && !actor.pSpriteShape);
    /* The actor stepped across the family boundary. Its pose still belongs to its spawn tile. */
    actor.pAnchorTile = (BYTE *)near_view->pTile;
#if defined(__x86_64__)
    actor.pDrawFrame = (AnimFrame *)(uintptr_t)1;
#else
    actor.pDrawFrame = 1;
#endif
    actor.bDrawSeq = 5;
    actor.bDrawFrame = 2;
    CHECK(rr95_draw_far_actor(&actor, far_view) && actor_draws == 2 && actor_family == 1 && actor_pose == 38);
    actor.dwArt = 0xc0;
    CHECK(rr95_draw_far_actor(&actor, far_view) && actor_draws == 2);
}

static void frame(int tiles, int fraction, bool forks)
{
    for (int i = 0; i < RING; ++i) {
        int index = (FIRST + i) % RING;
        struct RingSegment *s = &ring[index];
        g_pSegmentTable[index] = s;
        s->pNext = &ring[(index + 1) % RING];
        s->pPrev = &ring[(index + RING - 1) % RING];
        s->nPosition = (FIRST + i) * 256;
        s->bBranchCount = forks && ((i >= 2 && i < 38) || (i >= 42 && i < 55)) ? 2 : 1;
        s->nForkEvent = i == 2 || i == 42 ? 2 : i == 38 || i == 55 ? 1 : 0;
        for (int b = 0; b < 2; ++b) {
            struct RoadTile *t = &s->aTiles[b];
            t->pSegment = s;
            t->pNode = &node;
            t->nNodePosition = i * 256;
            t->bShape = 1;
            s->apTiles[b] = b < s->bBranchCount ? t : &s->aTiles[0];
        }
    }
    g_nCameraZ = FIRST * 256 + fraction;
    struct Entity entities[4] = {0};
    ObjList list = {.pHead = (ObjNode *)&entities[0]};
    for (int i = 1; i <= 3; ++i) {
        entities[i - 1].pNext = (BYTE *)&entities[i];
        entities[i].nZ = (FIRST + tiles) * 256 - (2 - i);
        entities[i].pfnDraw = sprite;
    }
    expected = tiles;
    g_pEntityList = &list;
    UpdateRenderList();
    CHECK(g_nVisibleEntityCount == 1 && rr95_visible_entities[0] == &entities[1]);
    drawn_roads = drawn_entities = skies = 0;
    UpdateLevelRender();
    CHECK(skies == 1 && drawn_roads == tiles && drawn_entities == tiles);
    CHECK(rr95_draw_slots[tiles].apViews[0]->apNext[0] == NULL);
    CHECK(rr95_draw_slots[tiles + 1].apViews[0]->nScreenY == 0);
    CHECK(rr95_draw_ramp[tiles] == rr95_draw_ramp[tiles - 1]);
    distant_actor(tiles);
}

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    check_entity_scan();
    remove(argv[1]);
    RRSettings *store = NULL;
    CHECK(rr_settings_open(argv[1], &store) == RR_OK && rr95_draw_distance_startup(store));
    CHECK(rr95_draw_distance_choice() == RR_DRAW_NORMAL);
    const int tiles[] = {32, 48, 64};
    const RRDrawDistance modes[] = {RR_DRAW_NORMAL, RR_DRAW_HIGH, RR_DRAW_VERY_HIGH, RR_DRAW_NORMAL};
    for (unsigned i = 0; i < sizeof modes / sizeof *modes; ++i) {
        RRDrawDistance mode = modes[i];
        CHECK(rr95_draw_distance_select(mode));
        CHECK(rr_settings_close(store) == RR_OK && rr_settings_open(argv[1], &store) == RR_OK);
        CHECK(rr95_draw_distance_startup(store) && rr95_draw_distance_choice() == mode);
        loads = 0;
        rr95_draw_buckets[0].pSceneryShape = &course;
#if defined(_WIN64)
        rr95_draw_buckets[0].abRootFallback[0] = 3;
#endif
        ResetRenderBuckets();
        CHECK(rr95_draw_tiles == tiles[mode] && loads == (mode == RR_DRAW_NORMAL ? 0 : 2));
#if defined(__x86_64__)
        CHECK(far_passes == loads && !rr95_draw_buckets[0].abRootFallback[0]);
        far_passes = 0;
#endif
        CHECK(!rr95_draw_buckets[0].pSceneryShape);
        int count = tiles[mode] + 1;
        for (int b = 0; b < 2; ++b) {
            CHECK(rr95_draw_bucket(-1, count, b) == &rr95_draw_buckets[b * (count + 1) + count - 1]);
            CHECK(rr95_draw_bucket(-count, count, b) == &rr95_draw_buckets[b * (count + 1)]);
        }
        frame(tiles[mode], 255, false);
        frame(tiles[mode], 0, true);
    }
#if defined(__x86_64__)
    /* A cached tile number is not enough if a bank's art generation changed. */
    struct RenderBucket *bucket = rr95_draw_slots[0].apViews[0]->pBucket;
    bucket->apRowShape[0] = &course;
    frame(32, 0, true);
    CHECK(bucket->apRowShape[0] == &course);
    ++art_epoch;
    frame(32, 0, true);
    CHECK(bucket->nKey == FIRST && bucket->qwArtEpoch == art_epoch && !bucket->apRowShape[0]);
#endif
    fail_flush = true;
    CHECK(!rr95_draw_distance_select(RR_DRAW_HIGH) && rr95_draw_distance_choice() == RR_DRAW_NORMAL);
    fail_flush = false;
    CHECK(!rr95_draw_distance_select(RR_DRAW_DISTANCE_COUNT));
    CHECK(rr95_draw_distance_select(RR_DRAW_VERY_HIGH));
    fail_art = true;
    loads = 0;
    ResetRenderBuckets();
    CHECK(rr95_draw_tiles == 32 && rr95_draw_distance_choice() == RR_DRAW_VERY_HIGH);
#if defined(__x86_64__)
    CHECK(loads == 1 && far_passes == 1);
#endif
    CHECK(rr_settings_close(store) == RR_OK);
    rr95_draw_distance_end();
    remove(argv[1]);
    return 0;
}
