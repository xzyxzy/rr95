#include "pglc_fixture.h"
#include "render_template_check.h"
#include "RENDERVIEW.H"
#include "RENDERPOOL.H"
#include "TEXTURE.H"
#include "POOLEDALLOC.H"
#include "distance_haze_bridge.h"
#include "race_texture_rows.h"
#include "texture_span_bounds.h"
#if defined(_WIN64)
#include "maf_family_native.h"
#include "texture_image_native.h"
#else
#include "MIPIMAGE.H"
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
enum { PREFIX = 0x80, ART_BYTES = PREFIX + 4 * PGLC_TEST_BYTES };

DWORD g_adwReciprocalTable[1024], g_dwRenderNodeCoordShift = 16, g_dwRenderNodeCoordSnapMask = ~0u;
BYTE g_abFloorLog2[257], g_abFlatColorTextureChunk[48];
struct RenderNode *g_pDefaultRenderTemplate, *g_pFlatColorTemplate;
struct RenderNode *g_pRenderPoolBase, *g_pRenderPoolTailSlot, *g_pRenderPoolFirstEmptySlot;
struct QuadQueueNode *g_pSceneRenderListHead, *g_pQuadQueueNextNode;
struct DynamicFrame *g_pBikerSpriteFrameSheet;
int g_nRenderPoolCount, g_nMaxRacerCount = 8, rr95_race_scale8 = RR_RACE_SCALE_ONE;
TextureVertex g_aTextureQuadVertices[4];
TextureRow rr95_left_edge[RR_RACE_MAX_HEIGHT], rr95_right_edge[RR_RACE_MAX_HEIGHT];
TextureSpanFn g_pfnTextureSpan;
BYTE *g_pTextureLineSource;
DWORD g_dwRenderTop, g_dwRenderBottom = 100;
int g_nClipLowX, g_nClipLowY, g_nClipHighX, g_nClipHighY;
extern DWORD *g_pBikerSheetSentinel;

void __fastcall DispatchImageFixup(struct PglcResource *resource);
void __fastcall RebindFirstSpriteCell(struct RenderNode *node, int pixc);
struct RenderNode *CreateRenderTemplate(void);
void BuildReciprocalDivideTable(void);
char __fastcall AllocateRenderPool(int count);
struct RenderNode *__fastcall ReserveRenderPoolSlot(struct RenderNode *node);
void FlushRenderPool(void);
struct DynamicFrame *__fastcall LoadSpriteSheetMip(const char *path, BYTE flags, struct PooledAlloc *record);
void __fastcall FreeBikerSheetBuffer(struct PooledAlloc *record);

#if defined(_WIN64)
static struct { BYTE *base, *address; size_t size, rounded; } allocations[128];
static uintptr_t next_address = UINT64_C(0x7350000000);
static unsigned live, fail_at;

static void *guarded(size_t size)
{
    const size_t page = 0x1000;
    size_t rounded = ((size ? size : 1) + 15) & ~(size_t)15;
    size_t bytes = (rounded + page - 1) & ~(page - 1);
    BYTE *base, *address;
    unsigned i;
    if (fail_at && !--fail_at) return NULL;
    base = VirtualAlloc((void *)next_address, bytes + 2 * page, MEM_RESERVE, PAGE_NOACCESS);
    next_address += (bytes + 2 * page + 0xffff) & ~(size_t)0xffff;
    REQUIRE((uintptr_t)base > UINT32_MAX);
    REQUIRE(VirtualAlloc(base + page, bytes, MEM_COMMIT, PAGE_READWRITE) == base + page);
    address = base + page + bytes - rounded;
    memset(address + size, 0xa6, rounded - size);
    for (i = 0; i < sizeof(allocations) / sizeof(*allocations); ++i) {
        if (allocations[i].base) continue;
        allocations[i].base = base;
        allocations[i].address = address;
        allocations[i].size = size;
        allocations[i].rounded = rounded;
        ++live;
        return address;
    }
    REQUIRE(0);
    return NULL;
}

void *__wrap_malloc(size_t size) { return guarded(size); }
void *__wrap_calloc(size_t count, size_t size) { return guarded(count * size); }
void __wrap_free(void *ptr)
{
    unsigned i;
    if (!ptr) return;
    for (i = 0; i < sizeof(allocations) / sizeof(*allocations); ++i) {
        if (allocations[i].address != ptr) continue;
        for (size_t j = allocations[i].size; j < allocations[i].rounded; ++j)
            REQUIRE(allocations[i].address[j] == 0xa6);
        REQUIRE(VirtualFree(allocations[i].base, 0, MEM_RELEASE));
        allocations[i].base = allocations[i].address = NULL;
        --live;
        return;
    }
    REQUIRE(0);
}
#endif

DWORD *__fastcall PoolAlloc(unsigned bytes) { return calloc(1, bytes); }
DWORD __fastcall AllocPooledBuffer(DWORD bytes, BYTE flags, DWORD **buffer, struct PooledAlloc *record)
{
    (void)flags;
    *buffer = PoolAlloc(bytes);
    *record = (struct PooledAlloc){.pBuffer = *buffer};
    return *buffer ? 0 : 1;
}
void __fastcall FreePooledBuffer(struct PooledAlloc *record) { free(record->pBuffer); record->pBuffer = NULL; }
HANDLE __fastcall OpenAssetFile(const char *path)
{
    return CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
}

static struct PglcResource *art[4];
static DWORD non_sprite = 0x414e494d;
static unsigned random_calls, fallback_calls, fallback_index;
static int random_value;
static uint64_t art_epoch = 1;
static int building_resident;
struct RenderBucket g_RenderBucketTemplate;
int g_nFullDetailCutoffSegment, g_nViewWidth = 320, g_anRenderCameraSnapshot[10];
uint64_t rr95_maf_render_epoch(void) { return art_epoch; }
int __fastcall ComputeVectorAngle(int x, int y) { (void)x; (void)y; return 0; }
int __fastcall ProjectHillProfile(struct TileView *view) { (void)view; REQUIRE(0); return 0; }
void __fastcall BindRoadsideWallShapes(struct TileView *view) { (void)view; REQUIRE(0); }
static struct PglcResource *replacement_root;
int GetRandomInt(void) { ++random_calls; return random_value++; }
void *__fastcall GetRootFamilyEntry(DWORD i)
{
    ++fallback_calls;
    fallback_index = i;
    if (i) return NULL;
    return replacement_root ? replacement_root : art[0];
}
void *rr95_draw_art(const struct RoadTile *tile, unsigned sprite, unsigned table, int group, int leaf)
{
    REQUIRE(tile);
    if (table == BANK_TABLE_SIDE_SPRITES) {
#if defined(_WIN64)
        if (sprite == 2) return &non_sprite;
#endif
        if (!sprite) return art[0];
        return sprite == 1 && building_resident ? art[1] : NULL;
    }
    REQUIRE(table == BANK_TABLE_EVENT_ART && (unsigned)group < 2 && (unsigned)leaf < ARCH_SHAPE_COLUMNS);
    if (!group) return art[0];
    if (!leaf) return art[1]; /* Has the same prefix marker the x86 binder tests. */
    return leaf == 1 ? art[2] : NULL;
}
unsigned rr95_far_texture_colors_image(void *data) { (void)data; return 0; }
int rr95_distance_haze_active(void) { return 0; }
unsigned rr95_distance_haze_node(const void *node, unsigned long pixc) { (void)node; (void)pixc; return 0; }
void rr95_distance_haze_ramp(const void *n, unsigned long p, const void *q, const int c[8])
{ (void)n; (void)p; (void)q; (void)c; }
void rr95_distance_haze_flushed(const void *base) { (void)base; }
void rr95_distance_haze_end(void) {}
void rr95_race_project(int points[8], const int corners[8]) { (void)points; (void)corners; REQUIRE(0); }

static unsigned submitted, drawn, expected_mip;
static BYTE expected_texel;

DWORD RasterizeQuadQueue(void)
{
    struct QuadQueueNode *quad = g_pSceneRenderListHead;
    unsigned n;
    for (n = 0; quad; ++n, quad = quad->pNext) {
        REQUIRE(n < 3 && quad == &g_pRenderPoolBase[n].queue);
        if (n == 0) {
            REQUIRE(quad->pTexture == g_pRenderPoolBase[0].pSource);
            REQUIRE(quad->nSrcLeft == 0 && quad->nSrcTop == 0 && quad->nSrcRight == 15 && quad->nSrcBottom == 15);
        } else if (n == 1) {
            REQUIRE(quad->pTexture == g_pBikerSpriteFrameSheet && quad->bIndex == 17 && quad->nFrame == 7);
            REQUIRE(quad->nSrcLeft == 0 && quad->nSrcTop == 0 && quad->nSrcRight == 16 && quad->nSrcBottom == 8);
        } else REQUIRE(quad->pTexture == g_abFlatColorTextureChunk && quad->bIndex == 27);
    }
    submitted = n;
    return 1;
}

#define SPAN_STUB(name) \
    void __fastcall name(int n, DWORD v, DWORD u, DWORD du, DWORD dv) \
    { (void)n; (void)v; (void)u; (void)du; (void)dv; REQUIRE(0); }
#define SPAN_PAIR(pitch) SPAN_STUB(BlitOpaqueTextureSpanPitch##pitch) SPAN_STUB(BlitTransparentTextureSpanPitch##pitch)
SPAN_PAIR(1) SPAN_PAIR(2) SPAN_PAIR(4) SPAN_PAIR(8) SPAN_PAIR(16)
SPAN_PAIR(32) SPAN_PAIR(64) SPAN_PAIR(128) SPAN_PAIR(256)

int rr95_race_detail_vehicle_mip(const struct QuadQueueNode *quad, int width, int levels, int original)
{
    REQUIRE(quad && width == 16 && levels == 2 && (unsigned)original == expected_mip);
    return original;
}
TextureSpanFn rr95_mip_span(const TextureSpanFn spans[9], int width, int height, int level)
{
    REQUIRE(width == 16 && height == 16 && (unsigned)level == expected_mip);
    return spans[4 - level];
}
void __fastcall InterpolateTextureEdge(TextureRow *rows, int first, int last, int y0, int y1)
{
    REQUIRE((rows == rr95_left_edge || rows == rr95_right_edge) && first != last && y0 < y1);
}
void __fastcall DrawTextureSpans(int first, int last)
{
    REQUIRE(first == 2 && last == 6 && *g_pTextureLineSource == expected_texel);
    REQUIRE(g_pfnTextureSpan == (expected_mip ? BlitTransparentTextureSpanPitch8 : BlitTransparentTextureSpanPitch16));
    ++drawn;
}

static BYTE *pixels(const struct RenderNode *node, unsigned level)
{
    const struct DynamicFrame *frame = (const struct DynamicFrame *)node->pSource;
    REQUIRE(frame->dwMagic == DYNAMIC_FRAME_MAGIC && frame->nFrameCount == 2);
#if defined(_WIN64)
    REQUIRE((uintptr_t)frame > UINT32_MAX);
    return rr95_texture_level(frame, level);
#else
    const struct MipImage *mip = (const struct MipImage *)&frame->dwMipBase;
    return mip->aFrames[level].pPixels;
#endif
}

static void selection(BYTE *wire)
{
    struct RenderNode *node = PrepareResourceNode(art[0], 0, 0);
    REQUIRE(node && node == SelectSpriteGridCell(art[0], -1, -1));
    REQUIRE(CEL_SIZE(node->nWidth) == 16 && CEL_SIZE(node->nHeight) == 16);
    REQUIRE(*pixels(node, 0) == 3 && *pixels(node, 1) == 0x43 && !IsFirstPixelZero(node));
    REQUIRE(node->dwPixc == 0x11ad0033 && node->dwRemapIndex == 17 && node->nX == 0x20000);
    REQUIRE(!pglc_test_template_mismatch(node, 1));
#if defined(_WIN64)
    REQUIRE((uintptr_t)node > UINT32_MAX && node->pResource == art[0] && node->dwFrameIndex == 123);
    REQUIRE(node->pPalette == (WORD *)(wire + PREFIX + PGLC_TEST_PALETTE) && *node->pPalette == 0xabcd);
    REQUIRE(!node->pNext && !node->queue.pNext && !node->queue.pTexture);
#else
    REQUIRE((struct PglcResource *)node->dwFrameOrResource == art[0]);
    REQUIRE(node->dwPlut == (DWORD)(wire + PREFIX + PGLC_TEST_PALETTE));
#endif
    RebindFirstSpriteCell(node, 0x1f);
    REQUIRE(*pixels(node, 0) == 3);
    RebindFirstSpriteCell(node, 8);
    REQUIRE(CEL_SIZE(node->nWidth) == 8 && CEL_SIZE(node->nHeight) == 8 && IsFirstPixelZero(node));
    REQUIRE(BindFirstSpriteCell(art[0]) == node && IsFirstPixelZero(NULL));
    REQUIRE(!PrepareResourceNode(NULL, 0, 0) && !PrepareResourceNode((struct PglcResource *)&non_sprite, 0, 0));
    for (unsigned i = 1; i < 4; ++i) {
        int height_axis = i == PGLC_TEST_LOG_HEIGHT;
        int w = height_axis ? 200 : 15, h = height_axis ? 15 : 200;
        struct RenderNode *level = PrepareResourceNode(art[i], w << 16, h << 16);
        REQUIRE(level && *pixels(level, 0) == i * 10 && CEL_SIZE(level->nWidth) == 8 && CEL_SIZE(level->nHeight) == 8);
        level = SelectSpriteMipLevel(art[i], (w + 1) << 16, (h + 1) << 16);
        REQUIRE(level && *pixels(level, 0) == i * 10 + 1 && CEL_SIZE(level->nWidth) == 16 && CEL_SIZE(level->nHeight) == 16);
        REQUIRE(*pixels(PrepareResourceNode(art[i], -65536, -65536), 0) == i * 10);
        REQUIRE(*pixels(PrepareResourceNode(art[i], 300 << 16, 300 << 16), 0) == i * 10 + 1);
    }
    struct RoadTile tile = {.abSideSprite = {0, 1}};
    struct RenderBucket bucket = {0};
    struct TileView view = {.pTile = &tile, .pBucket = &bucket};
    BindRoadsideSprites(&tile, &view);
    REQUIRE(random_calls == 1 && fallback_calls == 1 && fallback_index == 0);
    REQUIRE(bucket.apRowShape[0] == art[0] && bucket.apRowShape[1] == art[0]);
    REQUIRE(tile.aptProfile[0].y == PGLC_TEST_DIMS * 4 && tile.aptProfile[1].y == tile.aptProfile[0].y);
#if defined(_WIN64)
    tile.abSideSprite[0] = 2;
    tile.abSideSprite[1] = 0xff;
    tile.aptProfile[2].y = 1;
    BindRoadsideSprites(&tile, &view);
    REQUIRE(random_calls == 1 && fallback_calls == 1 && !bucket.apRowShape[0]);
    REQUIRE(tile.abSideSprite[0] == 2 && tile.aptProfile[0].y == 1204 && tile.aptProfile[2].y == 1);
#endif
    tile.abSideSprite[0] = 1;
    tile.abSideSprite[1] = 0xff;
    tile.aptProfile[2].y = 1;
    random_value = 5;
    BindRoadsideSprites(&tile, &view);
    REQUIRE(random_calls == 2 && fallback_calls == 2 && fallback_index == 1);
    REQUIRE(tile.aptProfile[0].y == 1204 && tile.aptProfile[2].y == 1);
    BindTunnelArchShapes(&view);
    REQUIRE(bucket.apArchShape[3] == art[1] && bucket.apArchShape[4] == art[0] && bucket.apArchShape[5] == art[0]);
}

static void project_building(struct TileView *view)
{
    struct RenderContext context = {.nDepth = 256};
    SetupTileView(view->pTile, view, &context);
}

static void check_building_cache(void)
{
    struct RoadTile tile = {.abSideSprite = {1, 1}};
    struct RenderBucket bucket = {0};
    struct RenderSlot slot = {.nTile = 27};
    struct TileView view = {.pTile = &tile, .pBucket = &bucket, .pOwner = &slot};
    random_value = 0;
    random_calls = fallback_calls = 0;
    project_building(&view);
    REQUIRE(random_calls == 2 && fallback_calls == 2 && fallback_index == 1);
    REQUIRE(bucket.apRowShape[0] == art[0] && !bucket.apRowShape[1]);
    project_building(&view);
    REQUIRE(random_calls == 2 && fallback_calls == 2);

    ++art_epoch;
    replacement_root = art[2];
    project_building(&view);
#if defined(_WIN64)
    REQUIRE(random_calls == 2 && fallback_calls == 4 && fallback_index == 1);
    REQUIRE(bucket.apRowShape[0] == art[2] && !bucket.apRowShape[1]);
    building_resident = 1;
    ++art_epoch;
    project_building(&view);
    REQUIRE(random_calls == 2 && fallback_calls == 4);
    REQUIRE(bucket.apRowShape[0] == art[1] && bucket.apRowShape[1] == art[1]);
    building_resident = 0;
    ++art_epoch;
    project_building(&view);
    REQUIRE(random_calls == 2 && fallback_calls == 6 && fallback_index == 1);
    REQUIRE(bucket.apRowShape[0] == art[2] && !bucket.apRowShape[1]);
#else
    REQUIRE(random_calls == 2 && fallback_calls == 2 && bucket.apRowShape[0] == art[0]);
#endif
    ++slot.nTile;
    project_building(&view);
    REQUIRE(random_calls == 4 && fallback_index == 3);
    REQUIRE(!bucket.apRowShape[0] && !bucket.apRowShape[1]);
    replacement_root = NULL;
}

static void render(void)
{
    struct DynamicFrame sheet = {.dwMagic = DYNAMIC_FRAME_MAGIC, .nWidth = 16, .nHeight = 8};
    struct RenderNode biker = {.pSource = g_pBikerSheetSentinel, .dwRemapIndex = 17};
    struct RenderNode *node = SelectSpriteGridCell(art[0], 0, 0), *copy;
    POINT corners[4] = {{2 << 16, 2 << 16}, {6 << 16, 2 << 16}, {6 << 16, 6 << 16}, {2 << 16, 6 << 16}};
    REQUIRE(AllocateRenderPool(3));
    g_pBikerSpriteFrameSheet = &sheet;
    g_pDefaultRenderTemplate = CreateRenderTemplate();
    g_pFlatColorTemplate = CreateRenderTemplate();
    REQUIRE(g_pDefaultRenderTemplate && g_pFlatColorTemplate);
#if defined(_WIN64)
    biker.dwFrameIndex = 7;
    REQUIRE((uintptr_t)g_pRenderPoolBase > UINT32_MAX);
#else
    biker.dwFrameOrResource = 7;
#endif
    copy = ReserveRenderPoolSlot(node);
    REQUIRE(copy->pSource == node->pSource && copy->dwPixc == node->dwPixc && copy->nWidth == node->nWidth);
#if defined(_WIN64)
    REQUIRE(copy->pPalette == node->pPalette && copy->pResource == art[0] && copy->dwFrameIndex == 123);
#else
    REQUIRE(copy->dwPlut == node->dwPlut && copy->dwFrameOrResource == node->dwFrameOrResource);
#endif
    REQUIRE(PushRenderNode(&biker) == g_pRenderPoolBase + 1);
    REQUIRE(EmitFlatColorQuad(corners, 27) == g_pRenderPoolTailSlot && !submitted);
    FlushRenderPool();
    REQUIRE(submitted == 3 && g_pRenderPoolFirstEmptySlot == g_pRenderPoolBase && !g_pRenderPoolTailSlot->queue.pNext);
    g_pQuadQueueNextNode = &copy->queue;
    for (expected_mip = 0; expected_mip < 2; ++expected_mip) {
        const TextureVertex vertices[4] = {{2, 2, 0, 0}, {6, 2, 15, 0}, {6, 6, 15, 15}, {2, 6, 0, 15}};
        memcpy(g_aTextureQuadVertices, vertices, sizeof(vertices));
        g_nClipHighX = g_nClipHighY = expected_mip ? 1 : 15;
        expected_texel = expected_mip ? 0x43 : 3;
        DrawTexturedQuad();
        REQUIRE(drawn == expected_mip + 1 && g_pTextureLineSource == pixels(node, expected_mip));
    }
    free(g_pRenderPoolBase);
    free(g_pFlatColorTemplate);
    free(g_pDefaultRenderTemplate);
}

static void sprite_sheet(void)
{
    BYTE frame[0x100] = {0};
    const DWORD mip_bytes = sizeof(frame) - 0x1c;
    char path[MAX_PATH], temp[MAX_PATH];
    struct PooledAlloc record = {0};
    DWORD length = GetTempPathA(sizeof(temp), temp), written;
    REQUIRE(length && length < sizeof(temp) && GetTempFileNameA(temp, "rrp", 0, path));
    HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, NULL, TRUNCATE_EXISTING, 0, NULL);
    REQUIRE(file != INVALID_HANDLE_VALUE);
    pglc_test_frame(frame, 16, 8, 0x21);
    REQUIRE(WriteFile(file, &mip_bytes, sizeof(mip_bytes), &written, NULL) && written == sizeof(mip_bytes));
    REQUIRE(WriteFile(file, frame + 0x1c, mip_bytes, &written, NULL) && written == mip_bytes && CloseHandle(file));
    struct DynamicFrame *sheet = LoadSpriteSheetMip(path, 0, &record);
    REQUIRE(sheet && sheet->nWidth == 16 && sheet->nHeight == 8 && *sheet->pPixels == 0x21);
    struct RenderNode node = {.pSource = (DWORD *)sheet};
    REQUIRE(*pixels(&node, 1) == 0x61);
#if defined(_WIN64)
    REQUIRE(sheet->nRight == 15 && sheet->nBottom == 7);
#endif
    FreeBikerSheetBuffer(&record);
    REQUIRE(!record.pBuffer);
#if defined(_WIN64)
    file = CreateFileA(path, GENERIC_WRITE, 0, NULL, TRUNCATE_EXISTING, 0, NULL);
    REQUIRE(file != INVALID_HANDLE_VALUE);
    REQUIRE(WriteFile(file, &mip_bytes, sizeof(mip_bytes), &written, NULL) && written == sizeof(mip_bytes));
    REQUIRE(CloseHandle(file) && !LoadSpriteSheetMip(path, 0, &record) && !record.pBuffer);
#endif
    REQUIRE(DeleteFileA(path));
}

static void make_art(BYTE *wire)
{
    pglc_test_put32(wire, 0, 1); pglc_test_put32(wire, 4, 8);
    pglc_test_put32(wire, 8, 6);
    for (unsigned i = 0; i < 4; ++i) {
        size_t start = PREFIX + i * PGLC_TEST_BYTES;
        pglc_test_put32(wire, 12 + 4 * i, (DWORD)start - 8);
        pglc_test_make(wire + start, i, (BYTE)(i * 10));
    }
    pglc_test_put32(wire, 28, PREFIX - 8);
    pglc_test_put32(wire, 32, 0x40 - 8);
    pglc_test_put32(wire, 0x40, 0x4f465354); pglc_test_put32(wire, 0x44, PREFIX - 0x40);
    pglc_test_put32(wire, PREFIX + PGLC_TEST_BYTES - 8, RESOURCE_MAGIC);
}

#if defined(_WIN64)
static void rejected(const BYTE *image, RR95MafFamily *family)
{
    BYTE wire[ART_BYTES];
    const struct { size_t offset; DWORD value; } invalid[] = {
        {4, 0xffffffff}, {8, 0xffffffff}, {12, 0xffffffff}, {16, 0xffffffff},
        {PGLC_TEST_HEAD + 4, 0x20}, {0x14, 3}, {0x15, 0xff},
        {PGLC_TEST_CELL_TABLE, 0x100}, {PGLC_TEST_FIRST_ROW, 0xfffffff0},
        {PGLC_TEST_CELL0 + 0x28, 32}, {PGLC_TEST_CELL0 + 0x38, 4},
        {PGLC_TEST_CELL0 + 0x44, ART_BYTES - PREFIX - PGLC_TEST_CELL0 - 0x1c - 4},
        {PGLC_TEST_BYTES + 0x16, 0xff}
    };
    unsigned before = live, attempts;
    for (unsigned i = 0; i < sizeof(invalid) / sizeof(*invalid); ++i) {
        memcpy(wire, image, sizeof wire);
        pglc_test_put32(wire, PREFIX + invalid[i].offset, invalid[i].value);
        REQUIRE(rr95_maf_family_bind(family, wire, sizeof wire) != RR95_MAF_DECODE_OK);
        REQUIRE(live == before && rr95_maf_family_get_entry(family, 0, 0) == art[0]);
    }
    for (attempts = 1; attempts < 128; ++attempts) {
        RR95MafFamily candidate = {0};
        fail_at = attempts;
        RR95MafDecodeStatus status = rr95_maf_family_bind(&candidate, image, ART_BYTES);
        if (status == RR95_MAF_DECODE_OK) {
            REQUIRE(fail_at && attempts > 20);
            fail_at = 0;
            rr95_maf_family_destroy(&candidate);
            REQUIRE(live == before);
            break;
        }
        REQUIRE(!fail_at && live == before && !candidate.image && !candidate.sprites);
    }
    REQUIRE(attempts < 128);
}
#endif

int main(void)
{
#if defined(_WIN64)
    unsigned baseline = live;
#endif
    BYTE *wire = calloc(1, ART_BYTES);
    REQUIRE(wire);
    make_art(wire);
    for (unsigned i = 2; i <= 256; ++i) g_abFloorLog2[i] = 1 + g_abFloorLog2[i / 2];
    BuildReciprocalDivideTable();
#if defined(_WIN64)
    DWORD protection;
    RR95MafFamily family = {0};
    REQUIRE(VirtualProtect(wire, ART_BYTES, PAGE_READONLY, &protection));
    REQUIRE(rr95_maf_family_bind(&family, wire, ART_BYTES) == RR95_MAF_DECODE_OK);
    for (unsigned i = 0; i < 4; ++i) art[i] = rr95_maf_family_get_entry(&family, 0, i);
    REQUIRE(art[0] == rr95_maf_family_get_entry(&family, 0, 4) && art[0] == rr95_maf_family_get_entry(&family, 0, 5));
#else
    for (unsigned i = 0; i < 4; ++i) {
        art[i] = (struct PglcResource *)(wire + PREFIX + i * PGLC_TEST_BYTES);
        DispatchImageFixup(art[i]);
    }
#endif
    selection(wire);
    check_building_cache();
    render();
    sprite_sheet();
#if defined(_WIN64)
    rejected(wire, &family);
    rr95_maf_family_destroy(&family);
#endif
    free(wire);
#if defined(_WIN64)
    REQUIRE(live == baseline);
#endif
    puts("PGLC sprite selection, queue submission and mip pixels match the x86 reference.");
    return 0;
}
