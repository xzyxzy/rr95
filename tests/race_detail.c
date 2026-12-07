#include "../src/features/race_detail.h"
#include "../src/compat/race_resolution_bridge.h"
#include "upstream_declarations.h"
#include "RACERFLOW.H"
#include "RACERCONTROL.H"
#include "NEARBYNET.H"
#include "TRAFFICCONTROL.H"
#include "ANIMCHAN.H"
#include "CAMERAFRAME.H"
#include "RENDERNODE.H"
#include "DYNFRAME.H"
#include "SPRITEQUAD.H"

#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
static int failures;
BYTE g_bEntityReleasePending;
static struct TrafficVehicle pooled;
static struct RoadTile tile;
static struct RingSegment segment;
static struct Racer player;
DWORD g_dwFrameCounter, g_aTrafficLightKindFlags[4], g_adwReciprocalTable[1024];
BYTE g_bIsNetworkHost, g_bPlayerFinishPlace, g_abFloorLog2[257];
signed char g_bTrafficSpeed = 25;
int g_anCameraFrame[10], g_nRenderFarClip, g_nTrackScrollBase, g_nTrackPosition, g_nFullDetailCutoffSegment;
int g_anRenderCameraSnapshot[10], g_anPerspectiveScale[0x1100], g_nViewWidth = 320;
DWORD g_dwRenderNodeCoordShift, g_dwRenderNodeCoordSnapMask;
extern DWORD *g_pBikerSheetSentinel;
struct RenderNode *g_pRenderPoolBase, *g_pRenderPoolFirstEmptySlot, *g_pRenderPoolTailSlot, *g_pDefaultRenderTemplate;
POINT g_aHillBandsCorners[8];
static struct RenderNode hill_art;
static int far_bands, near_band_size, strips;

void __fastcall CopyRenderNodeData(struct QuadQueueNode *, struct RenderNode *);
void __fastcall LinkRenderNode(struct RenderNode *art, struct QuadQueueNode *quad) { (void)art; (void)quad; }
DWORD __fastcall BuildSceneRenderList(struct RenderNode *first) { (void)first; CHECK(0); return 0; }
int rr95_distance_haze_active(void) { return 0; }
unsigned rr95_distance_haze_node(const void *node, unsigned long pixc) { (void)node; (void)pixc; return 0; }
void rr95_distance_haze_ramp(const void *node, unsigned long pixc, const void *queue, const int corners[8])
{ (void)node; (void)pixc; (void)queue; (void)corners; }
void rr95_distance_haze_flushed(const void *base) { (void)base; }
void __fastcall RotateNodeQuadByAngle(struct RenderNode *node, int *span, POINT *anchor, int angle)
{ (void)node; (void)span; (void)anchor; (void)angle; }
void __fastcall ComputeNodeStepsByReciprocal(struct RenderNode *node, int *span) { (void)node; (void)span; }
struct RenderNode *__fastcall AppendMappedQuadNode(struct RenderNode *node, POINT *points)
{ (void)points; ++strips; return node; }
struct RenderNode *__fastcall ResolveHillBandShape(struct TileView *view, int side, POINT *points, int band)
{ (void)view; (void)side; (void)points; (void)band; ++far_bands; return &hill_art; }
struct RenderNode *__fastcall FindHillBandLodClamped(struct TileView *view, int side, POINT *points, int band, int min_size)
{ (void)view; (void)side; (void)points; (void)band; near_band_size = min_size; return &hill_art; }

ObjNode *__fastcall AcquirePoolNode(ObjList *pool) { (void)pool; return (ObjNode *)&pooled; }
void __fastcall InsertSortedListNode(ObjList *list, ObjNode *node, int key, char ascending)
{ (void)list; (void)node; (void)key; (void)ascending; }
int __fastcall GetSurfaceHeightAtOffset(struct RoadTile *road, int lane, int z) { (void)road; (void)lane; (void)z; return 0; }
struct Racer *__fastcall FindCopInBustRange(struct Racer *bike) { (void)bike; return NULL; }
void ResetCopAfterBust(void) {}
void __fastcall EndRaceWithOutcome(int state, int delay) { (void)state; (void)delay; }
struct RoadTile *__fastcall StepTileByDistance(struct RoadTile *road, int distance) { (void)distance; return road; }
void __fastcall SpawnCopRacer(BYTE *road, DWORD announcement) { (void)road; (void)announcement; }
int rr95_opponents_place(int place) { return place; }
int GetRandomInt(void) { return 0; }
struct Entity *__fastcall FindEntityOfKindToward(struct Entity *e, DWORD mask, DWORD dir, int range)
{ (void)e; (void)mask; (void)dir; (void)range; return NULL; }
struct Entity *__fastcall FindEntityOfKindInLane(struct Entity *e, char lane, DWORD dir, DWORD mask, int range)
{ (void)e; (void)lane; (void)dir; (void)mask; (void)range; return NULL; }
int __fastcall GetDistanceToward(const int *a, const int *b, DWORD dir) { (void)a; (void)b; (void)dir; return 0; }
int __fastcall CalculateFollowSpeed(const int *a, int cur, int max, int min, const int *b, int speed, int step, int range, int offset, DWORD dir)
{ (void)a; (void)cur; (void)min; (void)b; (void)speed; (void)step; (void)range; (void)offset; (void)dir; return max; }
void __fastcall ApplyTrafficHeadingFromOffset(struct Entity *e, const int *offset, int max, int acceleration)
{ (void)e; (void)offset; (void)max; (void)acceleration; }

static void __fastcall move(struct Entity *entity) { entity->nZ += entity->nElapsed; }

static void check_schedule(bool full)
{
    /* The third word of an entity template seeds the first elapsed time. */
    const unsigned kinds[] = {ENTITY_KIND_BIKE, ENTITY_KIND_RIDER, NEARBY_TRAFFIC, NEARBY_HAZARD, 0x40};
    const int initial[] = {4, 4, 10, 60, 12};
    g_pPlayerRacer = &player;
    g_nTrackPosition = 0x5000;
    g_nRenderFarClip = 0x10000;
    for (unsigned i = 0; i < sizeof kinds / sizeof *kinds; ++i) {
        DWORD spec[26] = {0, kinds[i], initial[i], 0, 0, (DWORD)move};
        g_dwFrameCounter = 100;
        memset(&pooled, 0, sizeof pooled);
        struct Entity *e = AllocateEntity(NULL, (struct EntityTemplate *)spec, 0, 0, &tile);
        CHECK(e == (struct Entity *)&pooled);
        int interval = full && kinds[i] != 0x40 ? 1 : initial[i];
        CHECK(e->nInterval == interval && e->nLastFrame == 100 - interval && e->nWakeFrame == 100);
        for (int side = -1; side <= 1; side += 2) {
            e->nZ = g_nTrackPosition + side * 0x1800;
            int start = e->nZ;
            for (int tick = 0; tick < 4; ++tick) {
                int frame = (int)g_dwFrameCounter++;
                if (e->nWakeFrame <= frame) UpdateEntity(e, frame, 1);
                if (full && kinds[i] != 0x40) {
                    CHECK(e->nZ == start + tick + 1 && e->nElapsed == 1);
                    CHECK(e->nInterval == 1 && e->nWakeFrame == frame + 1);
                } else CHECK(e->nInterval > 1);
            }
        }
    }
    struct Entity hidden = {.dwKind = ENTITY_KIND_BIKE, .pfnMove = move};
    UpdateEntity(&hidden, 1, 0);
    CHECK(hidden.nInterval == (full ? 1 : 30));
    CHECK(!g_bEntityReleasePending);
    hidden.pTile = (BYTE *)&tile;
    hidden.nZ = g_nRenderFarClip;
    UpdateEntity(&hidden, 2, 1);
    CHECK(g_bEntityReleasePending && (hidden.bFlags & 8));
    CHECK(hidden.nWakeFrame == (int)g_dwFrameCounter + 100);
    g_bEntityReleasePending = 0;
}

static void check_art(bool full)
{
    static DWORD flags[] = {1, 0};
    AnimFrame frames[52];
    AnimFrame *sequences[52];
    for (int i = 0; i < 52; ++i) {
        frames[i] = (AnimFrame){.nGroup = i, .pFlagList = flags, .bTicks = 3, .bTransition = 1};
        sequences[i] = &frames[i];
    }
    struct Rider rider = {0};
    struct Racer bike = {.nRacerKind = RACER_KIND_OPPONENT, .nSpeed = 4000, .pRider = &rider};
    struct TrafficVehicle car = {.pTile = (BYTE *)&tile, .pStepToTile = (BYTE *)&tile, .nElapsed = 1};
    AnimChannel *pose = (AnimChannel *)&rider.dwAnimCans, *art = (AnimChannel *)&car.dwAnimCans;
    pose->ppSequences = art->ppSequences = sequences;
    const int distance[] = {0x500, 0x501, 0xa00, 0xa01, 0x1d00, 0x400};
    const int rider_lod[] = {2, 0, 0, 1, 1, 2}, car_lod[] = {0, 1, 1, 2, 2, 0};
    SetRiderAnimSequence(pose, RIDER_ANIM_IDLE);
    for (int i = 0; i < 6; ++i) {
        car.nZ = bike.nZ = g_nCameraZ + distance[i];
        UpdateRiderPoseAnimation(&bike);
        UpdateTrafficVehicle(&car);
        CHECK(pose->pFrame == sequences[full ? RIDER_ANIM_IDLE : rider_lod[i]]);
        CHECK(art->pFrame == sequences[full ? 0 : car_lod[i]]);
    }
    bike.nZ = car.nZ = g_nCameraZ + 0x1800;
    SetRiderAnimSequence(pose, 22); /* A punch is not a riding pose. */
    UpdateRiderPoseAnimation(&bike);
    CHECK(pose->pFrame == sequences[22]);
    if (full) {
        SetRiderAnimSequence(pose, 2);
        bike.nSpeed = 12000;
        UpdateRiderPoseAnimation(&bike);
        CHECK(pose->pFrame == sequences[3]); /* tuck */
        frames[0].nGroup = -1;
        UpdateTrafficVehicle(&car);
        CHECK(art->pFrame == sequences[1]);
        frames[1].pFlagList = NULL;
        UpdateTrafficVehicle(&car);
        CHECK(art->pFrame == sequences[2]);
        frames[2].nGroup = -1;
        UpdateTrafficVehicle(&car);
        CHECK(!art->pFrame);
    }
}

static void check_hills(void)
{
    struct RoadTile hill = {.bShape = 4};
    struct RenderSlot slot = {.nClipY = 300 << 16};
    struct TileView view = {.pTile = &hill, .pOwner = &slot}, next = {.pTile = &hill};
    view.apNext[1] = &next;
    next.aptOuterEdge[1] = (POINT){100 << 16, 100 << 16};
    next.aptProfile[1] = (POINT){150 << 16, 90 << 16};
    view.aptOuterEdge[1] = (POINT){90 << 16, 140 << 16};
    view.aptProfile[1] = (POINT){160 << 16, 110 << 16};
    hill_art.nHeight = 32;
    const int depth[] = {0x1200, 0x400, 0x280, 0xa0};
    const int count[] = {1, 2, 4, 8};
    const int visible[] = {1, 2, 4, 6}; /* Two of the nearest tile's strips are behind the near clip. */
    for (unsigned i = 0; i < sizeof depth / sizeof *depth; ++i) {
        view.nDepth = depth[i];
        next.nDepth = depth[i] + 256;
        far_bands = near_band_size = strips = 0;
        EmitHillBands(&view, 1, 1);
        CHECK(far_bands == (i == 0));
        CHECK(near_band_size == (i == 0 ? 0 : count[i] << 16));
        CHECK(strips == visible[i] && hill_art.nHeight == 32);
    }
}

static void check_vehicle_quads(bool full)
{
    DWORD grass = 0;
    struct RenderNode pool = {0}, art = {.nWidth = 16, .nHeight = 16};
    struct SpriteState sprite = {.pShape = &art};
    struct RenderSlot slot = {.nClipY = 300 << 16};
    struct TileView view = {.pTile = &tile, .pOwner = &slot, .nDepth = 1024};
    view.apNext[0] = &view;
    g_anPerspectiveScale[view.nDepth / 2] = 1024;
    g_pRenderPoolTailSlot = &pool;
    g_dwRenderNodeCoordShift = 15;
    g_dwRenderNodeCoordSnapMask = 0xfffffffeu;
    /* Reuse the same slot for a rider, scenery, a car and an unmarked road quad. */
    for (int kind = 0; kind < 4; ++kind) {
        g_pRenderPoolFirstEmptySlot = &pool;
        art.pSource = kind == 0 ? g_pBikerSheetSentinel : &grass;
        if (kind == 3) ReserveRenderPoolSlot(&art);
        else EmitTrackSpriteQuad(&view, &sprite, kind == 2 ? SPRITE_SCALE_TRAFFIC : SPRITE_SCALE_DEFAULT, 0, 0, 0, 1);
        CHECK(g_pRenderPoolFirstEmptySlot == &pool + 1);
        bool detailed = full && (kind == 0 || kind == 2);
        CHECK(!!(pool.dwFlags & RR95_VEHICLE_ART_NODE) == detailed);
        for (int i = 0; i < 8; ++i) pool.aCorners[i] = (2 * i + 1) << 15;
        CopyRenderNodeData(&pool.queue, &pool);
        for (int i = 0; i < 8; ++i) CHECK(pool.queue.aPoints[i] == 2 * i + detailed);
        CHECK(rr95_race_detail_vehicle_mip(&pool.queue, 256, 3, 2) == (detailed ? 0 : 2));
        CHECK(rr95_race_detail_vehicle_mip(&pool.queue, 512, 3, 2) == (detailed ? 1 : 2));
        if (detailed) CHECK(rr95_race_detail_vehicle_mip(&pool.queue, 512, 1, 0) == -1);
    }
    const int corners[] = {-1, 0, 160 << 16, 90 << 16, 320 << 16, 240 << 16, INT32_MIN, INT32_MAX};
    memcpy(pool.aCorners, corners, sizeof corners);
    for (int scale = 9; scale <= 12; scale += 3) {
        rr95_race_scale8 = scale;
        CopyRenderNodeData(&pool.queue, &pool);
        CHECK(pool.queue.aPoints[0] == -1 && pool.queue.aPoints[1] == 0);
        CHECK(pool.queue.aPoints[2] == 40 * scale && pool.queue.aPoints[3] == 90 * scale / 4);
        CHECK(pool.queue.aPoints[4] == 80 * scale && pool.queue.aPoints[5] == 60 * scale);
        CHECK(pool.queue.aPoints[6] == INT16_MIN && pool.queue.aPoints[7] == INT16_MAX);
    }
    rr95_race_scale8 = RR_RACE_SCALE_ONE;
    g_pRenderPoolFirstEmptySlot = g_pRenderPoolTailSlot = NULL;
}

static struct { DWORD x, y; RECT src; } hud_blits[2];
static int hud_count;

static HRESULT WINAPI hud_blt(IDirectDrawSurface *dest, DWORD x, DWORD y, IDirectDrawSurface *meter, RECT *src, DWORD flags)
{
    CHECK(dest != meter && flags == DDBLTFAST_WAIT && hud_count < 2);
    if (hud_count < 2) {
        hud_blits[hud_count].x = x;
        hud_blits[hud_count].y = y;
        hud_blits[hud_count++].src = *src;
    }
    return DD_OK;
}

static void check_minidash_health(void)
{
    IDirectDrawSurfaceVtbl vtable = {.BltFast = hud_blt};
    IDirectDrawSurface dest = {.lpVtbl = &vtable}, meter = {.lpVtbl = &vtable};
    const RECT background = {62, 16, 126, 34};
    const int scales[] = {9, 12}, positions[] = {94, 286, 478, 201, 393, 585};
    for (unsigned i = 0; i < sizeof scales / sizeof *scales; ++i) {
        rr95_race_scale8 = scales[i];
        const int full_w = i ? 93 : 70, full_h = i ? 24 : 18;
        for (unsigned p = 0; p < sizeof positions / sizeof *positions; ++p) {
            int x = positions[p];
            for (int value = 0; value <= 31; ++value) {
                RECT fill = {62, 0, 62 + 2 * value, 16};
                hud_count = 0;
                rr95_race_minidash_health(&dest, x, 440, &meter, &background, &fill);
                CHECK(hud_count == (value ? 2 : 1));
                RECT frame = hud_blits[0].src;
                CHECK(hud_blits[0].x == (DWORD)rr95_race_px(x) && hud_blits[0].y == (DWORD)rr95_race_px(440));
                CHECK(frame.right - frame.left == full_w + 2 && frame.bottom - frame.top == full_h + 2);
                if (!value) continue;
                CHECK(hud_blits[1].x == hud_blits[0].x + 1 && hud_blits[1].y == hud_blits[0].y + 1);
                RECT bar = hud_blits[1].src;
                CHECK(bar.left == rr95_race_px(62) && bar.right == rr95_race_px(fill.right));
                CHECK(bar.top == 0 && bar.bottom == full_h && bar.right - bar.left <= full_w);
                if (value == 31) CHECK(bar.right - bar.left == full_w);
            }
        }
    }
    rr95_race_scale8 = RR_RACE_SCALE_ONE;
}

static void check_scenery(void)
{
    struct RenderSlot slot = {.nTile = 12};
    struct TileView view = {.pTile = &tile, .pOwner = &slot};
    g_nFullDetailCutoffSegment = 4;
    CHECK(GetSideStripCount(&view) == 8);
    slot.nTile = 4;
    CHECK(GetSideStripCount(&view) == 16);

    struct { struct PglcResource resource; BYTE size[4]; DWORD *cell[2]; } mip = {0};
    struct RenderNode node = {0};
    DWORD pixels[2] = {0};
    mip.resource.dwNode = (DWORD)&node;
    mip.resource.layout = (struct PglcLayout){.bSizeIndex = sizeof mip.resource / 4,
        .bCellTableIndex = (sizeof mip.resource + sizeof mip.size) / 4, .bLastColumn = 1};
    mip.size[0] = mip.size[1] = 8;
    mip.size[2] = mip.size[3] = 64;
    mip.cell[0] = &pixels[0]; mip.cell[1] = &pixels[1];
    CHECK(SelectSpriteMipLevel(&mip.resource, 8 << 16, 8 << 16)->pSource == mip.cell[0]);
    CHECK(SelectSpriteMipLevel(&mip.resource, 64 << 16, 64 << 16)->pSource == mip.cell[1]);
}

void __fastcall FixupMipImagePointers(struct PglcResource *resource);
unsigned rr95_far_texture_colors_image(void *image) { (void)image; return 0; }

static void check_sierra_mip(void)
{
    /* Family 171 has one 128x32 level with a height threshold and no width exponent. */
    struct {
        struct PglcResource resource;
        DWORD cell;
        BYTE dims[4];
        struct RenderNode node;
        struct DynamicFrame image;
    } mip = {0};
    struct PglcResource *r = &mip.resource;
    r->layout = (struct PglcLayout){.bFlags = RESOURCE_MIPMAP | RESOURCE_HEIGHT_LOD | RESOURCE_LOG_DIMENSIONS,
        .bCellTableIndex = sizeof *r / 4, .bSizeIndex = sizeof *r / 4 + 1};
    r->dwNode = (BYTE *)&mip.node - (BYTE *)&r->dwPlut;
    mip.cell = (BYTE *)&mip.image - (BYTE *)&r->dwNode;
    mip.dims[0] = 0xff;
    mip.dims[1] = 5;
    mip.image = (struct DynamicFrame){.dwMagic = DYNAMIC_FRAME_MAGIC, .nRight = 127, .nBottom = 31,
                                       .nWidth = 128, .nHeight = 32};
    g_adwReciprocalTable[128] = 0x80000007u;
    g_adwReciprocalTable[32] = 0x80000005u;
    FixupMipImagePointers(r);
    CHECK(mip.node.pSource == (DWORD *)&mip.image);
    CHECK((DWORD)mip.node.nWidth == g_adwReciprocalTable[128] && (DWORD)mip.node.nHeight == g_adwReciprocalTable[32]);
    CHECK(mip.dims[0] == 0xff && mip.dims[1] == 5);
    mip.node.nWidth = mip.node.nHeight = 0;
    CHECK(SelectSpriteMipLevel(r, 1 << 16, 32 << 16) == &mip.node);
    CHECK((DWORD)mip.node.nWidth == g_adwReciprocalTable[128] && (DWORD)mip.node.nHeight == g_adwReciprocalTable[32]);
    mip.dims[0] = 7;
    mip.dims[1] = 0xff;
    mip.node.nHeight = 0;
    CHECK(SelectSpriteMipLevel(r, 0, -(1 << 16)) == &mip.node && (DWORD)mip.node.nHeight == g_adwReciprocalTable[32]);
}

int main(int argc, char **argv)
{
    check_sierra_mip();
    check_minidash_health();
    const char *path = argc > 1 ? argv[1] : "race-detail-test.ini";
    remove(path);
    tile.pSegment = &segment;
    tile.nRightWidth = 256;
    RRSettings *settings = NULL;
    if (rr_settings_open(path, &settings) != RR_OK) return 1;
    CHECK(rr95_race_detail_startup(settings) && rr95_race_detail_enabled());
    for (int pass = 0; pass < 2; ++pass) {
        check_schedule(!pass);
        check_art(!pass);
        check_hills();
        check_vehicle_quads(!pass);
        check_scenery();
        bool next = pass != 0;
        CHECK(rr95_race_detail_select(next) && rr95_race_detail_enabled() == next);
        CHECK(rr_settings_close(settings) == RR_OK);
        if (rr_settings_open(path, &settings) != RR_OK) return 1;
        CHECK(rr95_race_detail_startup(settings) && rr95_race_detail_enabled() == next);
    }
    CHECK(rr_settings_close(settings) == RR_OK);
    remove(path);
    if (!failures) puts("Full and original race detail checked at spawn, at both sprite cutoffs and on distant road tiles.");
    return failures != 0;
}
