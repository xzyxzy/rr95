/* Load real synthetic RSC entries through the game asset tables, then draw
 * their native nodes. The retained x86 parser supplies the wire reference. */
#include "cel_fixture.h"
#include "render_template_check.h"
#include "archive_native.h"
#include "codec_workspace.h"
#include "ASSETTAB.H"
#include "LIGHTBUILD.H"
#include "TRAFFICVIEW.H"
#if defined(_WIN64)
#include "cel_native.h"
#include "course_assets_native.h"
#include "texture_image_native.h"
#else
#include "MIPIMAGE.H"
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

extern struct IndexedArchive *g_pIndexedArchiveList;
extern AssetTableEntry g_aCelAssetTable[15], g_aCourseAssetTable[3];
extern void *g_pCrossStreetLeadStripShape;
static char global_path[MAX_PATH], course_path[MAX_PATH];
static unsigned pool_live, biker_loads, biker_releases, draws;
static int error_code;
DWORD g_nResourceOpenError, g_aFamilyHeaderScratch[4];
DWORD g_adwReciprocalTable[1024], g_dwDecompressReadCount, g_dwDecompressReadWrapPoint;
int g_nArchivePageTouch, g_nMaxRacerCount = 8;
BYTE g_bPreferVxdAllocation, g_abHuffmanWorkspace[RR95_HUFFMAN_WORKSPACE_SIZE];
BYTE g_abFlatColorTextureChunk[48];
char g_abRaceSelection[2];
void *g_pGlobalRscArchive, *g_pCourseArchive, *g_pCourseSgsChunk, *g_pCourseNodChunk;
void *g_apRoadShapes[3], *g_apCrossStreetRoadShapes[3];
struct TileNode *g_pCourseTree;
struct RenderNode *g_pRoadsideFillCel, *g_pTerrainStripCel;
static DWORD default_source[4];
static struct RenderNode default_node = {.pSource = default_source}, slot;
struct RenderNode *g_pDefaultRenderTemplate = &default_node;
struct RenderNode *g_pRenderPoolFirstEmptySlot, *g_pRenderPoolTailSlot = &slot;
struct DynamicFrame *g_pBikerSpriteFrameSheet;

struct AnimShape;
void __fastcall DrawTrafficLight(void *, struct TileView *);
void InitializeGlobalAssets(void);
void ShutdownGlobalAssets(void);
void LoadRoadsideCelPair(void);
struct TileNode *LoadCourseData(void);
void FreeCourseData(void);
void BuildReciprocalDivideTable(void);
struct RenderNode *__fastcall ParseDataChunks(DWORD *, DWORD *);
struct RenderNode *__fastcall ReserveRenderPoolSlot(struct RenderNode *);
void __fastcall LinkRenderNode(struct RenderNode *, struct QuadQueueNode *);

#if defined(_WIN64)
static struct {
    BYTE *base, *address;
    size_t size, rounded;
} allocations[96];
static uintptr_t next_address = UINT64_C(0x7430000000);
static unsigned live, fail_at, fail_after_open;

void *__wrap_malloc(size_t size)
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
    memset(address + size, 0xb6, rounded - size);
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

void *__wrap_calloc(size_t count, size_t size) { return __wrap_malloc(count * size); }
void __wrap_free(void *pointer)
{
    if (!pointer) return;
    for (unsigned i = 0; i < sizeof(allocations) / sizeof(*allocations); ++i) {
        if (allocations[i].address != pointer) continue;
        for (size_t j = allocations[i].size; j < allocations[i].rounded; ++j)
            REQUIRE(allocations[i].address[j] == 0xb6);
        REQUIRE(VirtualFree(allocations[i].base, 0, MEM_RELEASE));
        allocations[i].base = allocations[i].address = NULL;
        --live;
        return;
    }
    REQUIRE(0);
}

struct IndexedArchive *__real_LoadPreparedArchive(const char *, BYTE);
struct IndexedArchive *__wrap_LoadPreparedArchive(const char *path, BYTE prefer_vxd)
{
    struct IndexedArchive *archive = __real_LoadPreparedArchive(path, prefer_vxd);
    DWORD old;
    if (archive) {
        REQUIRE((uintptr_t)archive->pImage > UINT32_MAX);
        REQUIRE(VirtualProtect(archive->pImage, archive->pSlots[0].dwFileSize, PAGE_READONLY, &old));
        if (fail_after_open) fail_at = fail_after_open;
    }
    return archive;
}
#endif

DWORD *__fastcall PoolAlloc(unsigned bytes)
{
    DWORD *data = calloc(1, bytes ? bytes : 1);
    if (data) ++pool_live;
    return data;
}
void __fastcall PoolFree(void *data) { if (data) { REQUIRE(pool_live); --pool_live; free(data); } }
DWORD __fastcall AllocPooledBuffer(DWORD bytes, BYTE flags, DWORD **buffer, struct PooledAlloc *record)
{
    (void)flags;
    *record = (struct PooledAlloc){.pBuffer = *buffer = PoolAlloc(bytes)};
    return *buffer ? 0 : 1;
}
void __fastcall FreePooledBuffer(struct PooledAlloc *record) { PoolFree(record->pBuffer); record->pBuffer = NULL; }
DWORD GetArchiveBlockPrefixSize(void) { return 8; }

char *__fastcall BuildAssetPath(const char *dir, const char *name, const char *ext)
{
    if (!strcmp(dir, "Data/")) {
        REQUIRE(!strcmp(name, "Global") && !strcmp(ext, ".RSC"));
        return global_path;
    }
    REQUIRE(!strcmp(dir, "Data/Courses/") && !strcmp(name, "City") && !strcmp(ext, ".CRS"));
    return course_path;
}
int LoadBikerSpriteData(void) { ++biker_loads; return 0; }
int ReleaseBikerSpriteData(void) { ++biker_releases; return 0; }
void LoadRacerAnimations(void) {}
void ClearRacerAnimChunks(void) {}
void rr95_release_course_runtime(void) { g_pCourseTree = NULL; }
struct TileNode *FinalizeCourseTree(void) { return (struct TileNode *)&default_node; }
void __fastcall FixupDataPointers(struct AnimShape *shape) { (void)shape; REQUIRE(0); }
int __fastcall ReleaseGameResources(int code) { REQUIRE(!error_code && code); error_code = code; return 0; }
void FlushRenderPool(void) { REQUIRE(0); }
void __fastcall UpdateTrafficLightPhase(struct TrafficLightSet *set) { (void)set; REQUIRE(0); }
void __fastcall RetireTrafficLightSet(struct TrafficLightSet *set) { (void)set; REQUIRE(0); }
void HandleTrafficLightDespawnNull(void) { REQUIRE(0); }
void __fastcall EmitTrackSpriteQuad(struct TileView *view, struct SpriteState *sprite, int scale,
                                    int x, int y, DWORD position, char clip)
{
    REQUIRE(view && sprite->pShape == g_pTrafficLightPoleShape && scale == SPRITE_SCALE_DEFAULT);
    REQUIRE(!x && !y && !position && clip);
    ++draws;
}

static void temp_file(char path[MAX_PATH])
{
    char temp[MAX_PATH];
    DWORD length = GetTempPathA(sizeof(temp), temp);
    REQUIRE(length && length < sizeof(temp) && GetTempFileNameA(temp, "rrc", 0, path));
}

static void write_archive(const char *path, int course, int short_palette, int omit_terrain, int bad_entry)
{
    enum { DIR = 56, DATA = 0x300, STRIDE = CEL_TEST_CAPACITY };
    static const DWORD data_tags[] = {CEL_TEST_PDAT, CEL_TEST_RPDT, CEL_TEST_RRPD};
    BYTE wire[DATA + 17 * STRIDE] = {0};
    unsigned count = 0;
    FILE *file;
    for (unsigned id = 1; id <= (course ? 1u : 17u); ++id) {
        size_t offset = DATA + (id - 1) * STRIDE, size;
        BYTE *cell = wire + offset;
        BYTE *entry = wire + DIR + 16 + count * RR95_DIRECTORY_ENTRY_BYTES;
        if (id == 15 || (id == 17 && omit_terrain)) continue;
        if (id == 4) size = cel_test_aacl(cell, 1);
        else {
            size = cel_test_make(cell, data_tags[(id - 1) % 3], short_palette && id == 11 ? 4 : 32,
                                 (BYTE)(id + (course ? 0x20 : 0)));
            if (id == 5) { /* A valid, image-only CEL uses the shared default. */
                memmove(cell, cell + CEL_TEST_CCB_BYTES, size - CEL_TEST_CCB_BYTES);
                size -= CEL_TEST_CCB_BYTES;
            }
        }
        pglc_test_put32(entry, 0, ASSET_TAG_CEL);
        pglc_test_put32(entry, 4, id);
        pglc_test_put32(entry, 8, (DWORD)offset);
        /* Bytes beyond the directory's bound still exist in the backing. */
        pglc_test_put32(entry, 12, (DWORD)(bad_entry == (int)id ? size - 1 : size));
        ++count;
    }
    size_t directory_size = 16 + count * RR95_DIRECTORY_ENTRY_BYTES;
    REQUIRE(DIR + directory_size <= DATA);
    pglc_test_put32(wire, 8, 2); pglc_test_put32(wire, 16, DIR);
    pglc_test_put32(wire, 20, (DWORD)directory_size); pglc_test_put32(wire, 48, (DWORD)directory_size);
    pglc_test_put32(wire, DIR, 0x44495220); pglc_test_put32(wire, DIR + 4, (DWORD)directory_size);
    pglc_test_put32(wire, DIR + 8, count);
    file = fopen(path, "wb");
    REQUIRE(file && fwrite(wire, 1, sizeof(wire), file) == sizeof(wire) && !fclose(file));
}

static WORD *palette(const struct RenderNode *node)
{
#if defined(_WIN64)
    return node->pPalette;
#else
    return (WORD *)node->dwPlut;
#endif
}

static void check_image(struct RenderNode *node, BYTE marker, DWORD flags, unsigned colors)
{
    struct DynamicFrame *frame;
    struct QuadQueueNode quad = {0};
    REQUIRE(node && node->nWidth == (int)g_adwReciprocalTable[16]);
    REQUIRE(node->nHeight == (int)g_adwReciprocalTable[CEL_TEST_HEIGHT_INDEX]);
    REQUIRE(node->dwPixc == 0x11ad0033 && node->nX == 0x20000 && node->dwRemapIndex == 17);
    REQUIRE(!pglc_test_template_mismatch(node, 1));
    frame = (struct DynamicFrame *)node->pSource;
    REQUIRE(frame && frame->dwMagic == DYNAMIC_FRAME_MAGIC && frame->dwFlags == flags);
    REQUIRE(*frame->pPixels == marker && frame->nFrameCount == 2 && *palette(node) == 0x2300);
#if defined(_WIN64)
    REQUIRE(!node->pNext && !node->queue.pNext && node->dwFrameIndex == 123);
    REQUIRE((uintptr_t)node > UINT32_MAX && (uintptr_t)frame > UINT32_MAX && (uintptr_t)palette(node) > UINT32_MAX);
    REQUIRE(node->dwPaletteCount == colors && *rr95_texture_level(frame, 1) == marker + 0x40);
#else
    (void)colors;
    REQUIRE(node->dwFrameOrResource == PGLC_TEST_FRAME);
    REQUIRE(*((struct MipImage *)&frame->dwMipBase)->aFrames[1].pPixels == marker + 0x40);
#endif
    LinkRenderNode(node, &quad);
    REQUIRE(quad.pTexture == frame && quad.nSrcLeft == 2 && quad.nSrcTop == 3 && quad.nSrcRight == 15 && quad.nSrcBottom == 15);
    REQUIRE(quad.bFlipX == pglc_test_template_byte(0) && quad.bFlipY == pglc_test_template_byte(1));
    g_pRenderPoolFirstEmptySlot = &slot;
    REQUIRE(ReserveRenderPoolSlot(node) == &slot && slot.pSource == node->pSource && palette(&slot) == palette(node));
#if defined(_WIN64)
    REQUIRE(slot.dwPaletteCount == colors);
#endif
}

static void check_aacl(void)
{
    for (int first = 0; first < 2; ++first) {
        BYTE data[CEL_TEST_CAPACITY];
        struct RenderNode *node;
        WORD *colors;
        size_t size = cel_test_aacl(data, first);
#if defined(_WIN64)
        struct RR95Cel *cel = rr95_cel_decode(data, size);
        DWORD count;
        node = rr95_cel_node(cel);
        colors = rr95_cel_palette(cel, &count);
        REQUIRE(count == 32);
#else
        DWORD out;
        (void)size;
        node = ParseDataChunks((DWORD *)data, &out);
        colors = (WORD *)out;
#endif
        REQUIRE(node && palette(node) == colors && colors[31] == 0x231f);
        REQUIRE(!node->pSource && node->nWidth == (int)g_adwReciprocalTable[16]);
        REQUIRE(node->nHeight == (int)g_adwReciprocalTable[CEL_TEST_HEIGHT_INDEX] && !pglc_test_template_mismatch(node, 1));
#if defined(_WIN64)
        rr95_cel_destroy(cel);
#endif
    }
}

static void check_retail_ccb(void)
{
    enum { RETAIL_CCB_BYTES = 0x50 };
    BYTE data[CEL_TEST_CAPACITY];
    size_t bytes = cel_test_make(data, CEL_TEST_PDAT, 32, 0x27);
    memmove(data + RETAIL_CCB_BYTES, data + CEL_TEST_CCB_BYTES, bytes - CEL_TEST_CCB_BYTES);
    pglc_test_put32(data, 4, RETAIL_CCB_BYTES);
#if defined(_WIN64)
    struct RR95Cel *cel = rr95_cel_decode(data, bytes - (CEL_TEST_CCB_BYTES - RETAIL_CCB_BYTES));
    struct RenderNode *node = rr95_cel_node(cel);
    REQUIRE(node && !node->aCorners[0] && !node->aCorners[7] && !node->bFlipX);
    REQUIRE(node->dwPaletteCount == 32);
    pglc_test_put32(data, 4, RETAIL_CCB_BYTES - 4);
    REQUIRE(!rr95_cel_decode(data, bytes - (CEL_TEST_CCB_BYTES - RETAIL_CCB_BYTES)));
#else
    struct RenderNode *node = ParseDataChunks((DWORD *)data, NULL);
#endif
    REQUIRE(node && node->nWidth == (int)g_adwReciprocalTable[16] && *palette(node) == 0x2300);
    REQUIRE(!pglc_test_template_mismatch(node, 0));
    const struct DynamicFrame *frame = (const struct DynamicFrame *)node->pSource;
    REQUIRE(frame && *frame->pPixels == 0x27);
#if defined(_WIN64)
    rr95_cel_destroy(cel);
#endif
}

static void check_source_binding(void)
{
    for (int bind = 0; bind < 2; ++bind) {
        BYTE data[CEL_TEST_CAPACITY];
        struct RenderNode *node;
        struct QuadQueueNode quad = {0};
        size_t size = cel_test_make(data, CEL_TEST_PDAT, 32, 1);
        size_t payload = CEL_TEST_CCB_BYTES + 12 + 64 + 8;
        pglc_test_put32(data, 12, bind ? 0x10000000 : 0);
        pglc_test_put32(data, payload, 0x12345678);
#if defined(_WIN64)
        struct RR95Cel *cel = rr95_cel_decode(data, size);
        WORD *colors = rr95_cel_palette(cel, NULL);
        node = rr95_cel_node(cel);
        REQUIRE(node && !node->dwPaletteCount);
#else
        DWORD out;
        (void)size;
        node = ParseDataChunks((DWORD *)data, &out);
        WORD *colors = (WORD *)out;
#endif
        REQUIRE(node && !palette(node) && colors && colors[0] == 0x2300);
        REQUIRE(node->pSource == (bind ? (DWORD *)(data + payload) : NULL));
        LinkRenderNode(node, &quad);
        REQUIRE(!quad.pTexture);
#if defined(_WIN64)
        rr95_cel_destroy(cel);
#endif
    }
}

static void check_global(int short_palette, int omit_terrain)
{
    struct TrafficLightSet set = {0};
    struct TrafficLight light = {.pSet = &set};
    struct TileView view = {0};
    unsigned before = draws;
    InitializeGlobalAssets();
    REQUIRE(!error_code && g_pGlobalRscArchive);
    for (unsigned i = 0; i < 14; ++i) {
        REQUIRE(g_aCelAssetTable[i].pParsed && g_aCelAssetTable[i].pResource &&
                *g_aCelAssetTable[i].ppDest == g_aCelAssetTable[i].pParsed);
    }
    for (unsigned i = 0; i < 3; ++i) check_image(g_apRoadShapes[i], (BYTE)(i + 1), 2, 32);
    REQUIRE(!((struct RenderNode *)g_apCrossStreetRoadShapes[0])->pSource && g_apCrossStreetRoadShapes[2] == &default_node);
    check_image(g_pRoadsideFillCel, 16, 0x22, 32);
    if (omit_terrain) REQUIRE(!g_pTerrainStripCel);
    else check_image(g_pTerrainStripCel, 17, 0x22, 32);
    check_image(g_pTrafficLightPoleShape, 11, 2, short_palette ? 4 : 32);
    DrawTrafficLight(&light, &view);
    REQUIRE(draws == before + 1);
    if (short_palette) REQUIRE(palette(g_pTrafficLightPoleShape)[3] == 0x2303);
    else REQUIRE(!palette(g_pTrafficLightPoleShape)[29]);
#if defined(_WIN64)
    /* The source header and traffic-light palette in the archive are read-only. */
    const BYTE *pole = g_aCelAssetTable[10].pResource;
    REQUIRE(pole[CEL_TEST_CCB_BYTES + 12 + 3 * 2] == 3);
    if (!short_palette) REQUIRE(pole[CEL_TEST_CCB_BYTES + 12 + 29 * 2] == 29);
    struct IndexedArchive *shadow = LoadPreparedArchive(course_path, 0), *owner;
    struct ResourceDirectory *directory;
    void *cached = NULL;
    AssetTableEntry alias[] = {{&cached, ASSET_TAG_CEL, 0, NULL, NULL}, {0}};
    REQUIRE(shadow && FindResourceEntry(ASSET_TAG_CEL, 1, &owner, &directory) && owner == shadow);
    REQUIRE(!rr95_load_asset_table(g_pGlobalRscArchive, alias, 1));
    REQUIRE(cached == g_apRoadShapes[0] && alias[0].pResource == g_aCelAssetTable[0].pResource);
    rr95_clear_asset_table(alias);
    struct RenderNode *roadside = g_pRoadsideFillCel;
    LoadRoadsideCelPair();
    REQUIRE(g_pRoadsideFillCel == roadside);
    REQUIRE(!FreeAssetCache(shadow));
    g_apCrossStreetRoadShapes[1] = g_apCrossStreetRoadShapes[0];
#endif
    ShutdownGlobalAssets();
    REQUIRE(!g_pIndexedArchiveList && !pool_live && !g_pRoadsideFillCel && !g_pTerrainStripCel);
#if defined(_WIN64)
    REQUIRE(!g_pGlobalRscArchive && !g_apCrossStreetRoadShapes[1]);
    for (unsigned i = 0; g_aCelAssetTable[i].ppDest; ++i) REQUIRE(!*g_aCelAssetTable[i].ppDest);
#endif
}

static void check_course(void)
{
    void *shape = NULL, *absent = NULL;
    g_aCourseAssetTable[0] = (AssetTableEntry){&shape, ASSET_TAG_CEL, 0, NULL, NULL};
    g_aCourseAssetTable[1] = (AssetTableEntry){&absent, ASSET_TAG_CEL, 14, NULL, NULL};
    REQUIRE(LoadCourseData() && g_pCourseArchive && !absent);
    check_image(shape, 0x21, 2, 32);
    FreeCourseData();
    REQUIRE(!pool_live && !g_pIndexedArchiveList);
#if defined(_WIN64)
    REQUIRE(!shape && !g_pCourseArchive && !g_pCourseTree);
    FreeCourseData();
#endif
}

#if defined(_WIN64)
static void rejected(void)
{
    BYTE wire[CEL_TEST_CAPACITY];
    const size_t image_chunk = CEL_TEST_CCB_BYTES + 12 + 64;
    const struct { size_t offset; DWORD value; } bad[] = {
        {4, 0}, {4, CEL_TEST_CCB_BYTES - 80}, {4, 0xffffffff},
        {12 + 0x3c, 0x8000001f}, {CEL_TEST_CCB_BYTES + 8, 33},
        {image_chunk, 0x54455354}, {image_chunk + 4, 8}, {image_chunk + 4, 16},
        {image_chunk + 8 + 0x44, 0xffffffff}
    };
    unsigned before = live;
    for (unsigned i = 0; i < sizeof(bad) / sizeof(*bad); ++i) {
        size_t size = cel_test_make(wire, CEL_TEST_PDAT, 32, 1);
        pglc_test_put32(wire, bad[i].offset, bad[i].value);
        REQUIRE(!rr95_cel_decode(wire, size) && live == before);
    }
    size_t size = cel_test_make(wire, CEL_TEST_PDAT, 32, 1);
    REQUIRE(!rr95_cel_decode(wire, size - 1));
    for (unsigned i = 1; i <= 2; ++i) {
        fail_at = i;
        REQUIRE(!rr95_cel_decode(wire, size) && !fail_at && live == before);
    }
    size = cel_test_aacl(wire, 0);
    pglc_test_put32(wire, 12, 0x20); /* Palette inside the node. */
    REQUIRE(!rr95_cel_decode(wire, size) && live == before);

    write_archive(global_path, 0, 0, 0, 14);
    InitializeGlobalAssets();
    REQUIRE(error_code == 14 && g_nResourceOpenError == 14 && !g_pGlobalRscArchive);
    REQUIRE(!g_pIndexedArchiveList && !pool_live && live == before);
    for (unsigned i = 0; g_aCelAssetTable[i].ppDest; ++i) REQUIRE(!*g_aCelAssetTable[i].ppDest);
    error_code = 0;
    write_archive(global_path, 0, 0, 0, 0);
    fail_after_open = 8;
    InitializeGlobalAssets();
    REQUIRE(error_code && !fail_at && !g_pGlobalRscArchive && !g_pIndexedArchiveList && !pool_live && live == before);
    fail_after_open = 0;
    error_code = 0;
}
#endif

int main(void)
{
    DWORD before_handles, after_handles;
#if defined(_WIN64)
    unsigned baseline = live;
#endif
    REQUIRE(GetProcessHandleCount(GetCurrentProcess(), &before_handles));
    BuildReciprocalDivideTable();
    check_aacl();
    check_retail_ccb();
    check_source_binding();
    temp_file(global_path); temp_file(course_path);
    write_archive(course_path, 1, 0, 0, 0);
    write_archive(global_path, 0, 0, 0, 0);
    check_global(0, 0);
    check_course();
#if defined(_WIN64)
    rejected();
    write_archive(global_path, 0, 1, 1, 0);
    check_global(1, 1);
    ShutdownGlobalAssets();
    REQUIRE(live == baseline);
#else
    REQUIRE(biker_loads == 1 && biker_releases == 1);
#endif
    REQUIRE(GetProcessHandleCount(GetCurrentProcess(), &after_handles) && before_handles == after_handles);
    REQUIRE(DeleteFileA(global_path) && DeleteFileA(course_path));
    puts("Standalone CEL decoding, prepared archive ownership, traffic-light palette and draw binding passed.");
    return 0;
}
