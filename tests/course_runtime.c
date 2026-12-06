/* Imported load/finalize/free and lane/normalization helpers, with unrelated
 * archive I/O, family headers and pool ownership controlled by the fixture. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#define RR_DISPLAY_RECORDS
#define RR_TRACK_RECORDS
#include "DISPLIST.H"
#include "TRACKREC.H"
#include "ARCHIVE.H"
#include "ASSETTAB.H"
#include "course_runtime_native.h"
#if defined(_WIN64)
#include "archive_native.h"
#endif

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
enum { NODE_COUNT = 8, SEGMENT_COUNT = 4, NOD_BYTES = 20 + NODE_COUNT * 32, SGS_OFFSET = 4096, WIRE_BYTES = 16384 };
struct Allocation { BYTE *base, *data; size_t size, extent; };
static struct Allocation allocations[64];
static size_t allocation_calls, fail_allocation, live_allocations;
static BYTE *wire;
static size_t sgs_bytes;
static DWORD offsets[SEGMENT_COUNT][8];
static union { max_align_t alignment; BYTE bytes[offsetof(struct ResourceDirectory, aEntries) + 2 * sizeof(struct ResourceEntry)]; } directory_storage;
static struct IndexedArchive archive;
static struct ResourceDirectory *directory;
static int missing_chunk, fail_open, fail_family, fatal_calls;
static unsigned archive_opens, archive_closes, family_reads;
static DWORD stored_banks[4], stored_scratch;
static void *pool_allocations[32];
static unsigned pool_count;

struct TileNode *g_pCourseTree;
extern struct ResidencyChunk *g_pMafStreamConfig;
void *g_pCourseArchive;
BYTE g_bPreferVxdAllocation;
DWORD g_nResourceOpenError;
char g_abRaceSelection[2];
char *g_CourseDataNames[5] = {"Fixture", "Fixture", "Fixture", "Fixture", "Fixture"};
int g_nSegmentNodeVisits, g_nLastCourseSegmentIndex;
AssetTableEntry g_aCourseAssetTable[3] = {
    {(void **)&g_pCourseSgsChunk, ASSET_TAG_SGS, 0, NULL, NULL},
    {(void **)&g_pCourseNodChunk, ASSET_TAG_NOD, 0, NULL, NULL},
    {NULL, 0, 0, NULL, NULL}
};
struct TileNode *LoadCourseData(void);

/* Every bridge allocation gets guards and an inaccessible following page.
 * On x64 the records, copy, work stack and scratch all live above 4 GiB. */
void *__wrap_calloc(size_t count, size_t size)
{
    size_t bytes, aligned, extent, i;
    BYTE *base = NULL, *data;
    ++allocation_calls;
    if (fail_allocation == allocation_calls) return NULL;
    REQUIRE(!size || count <= SIZE_MAX / size);
    bytes = count * size;
    REQUIRE(bytes && bytes < 16 * 1024 * 1024);
    aligned = (bytes + 15) & ~(size_t)15;
    extent = (aligned + 64 + 4095) & ~(size_t)4095;
#if defined(_WIN64)
    for (i = 0; i < 256 && !base; ++i) {
        uintptr_t hint = (uintptr_t)UINT64_C(0x6590000000) + (i << 20);
        base = VirtualAlloc((void *)hint, extent + 4096, MEM_RESERVE, PAGE_NOACCESS);
    }
    REQUIRE(base && (uintptr_t)base > UINT32_MAX);
#else
    base = VirtualAlloc(NULL, extent + 4096, MEM_RESERVE, PAGE_NOACCESS);
    REQUIRE(base);
#endif
    REQUIRE(VirtualAlloc(base, extent, MEM_COMMIT, PAGE_READWRITE) == base);
    data = base + extent - aligned - 32;
    memset(data - 32, 0xa5, aligned + 64);
    memset(data, 0, bytes);
    for (i = 0; i < 64; ++i) if (!allocations[i].base) break;
    REQUIRE(i < 64);
    allocations[i] = (struct Allocation){base, data, bytes, aligned};
    ++live_allocations;
    return data;
}

void __real_free(void *pointer);
void __wrap_free(void *pointer)
{
    size_t i, j;
    if (!pointer) return;
    for (i = 0; i < 64; ++i) if (allocations[i].data == pointer) break;
    if (i == 64) { __real_free(pointer); return; }
    for (j = 0; j < 32; ++j) REQUIRE(allocations[i].data[(ptrdiff_t)j - 32] == 0xa5);
    for (j = allocations[i].size; j < allocations[i].extent + 32; ++j)
        REQUIRE(allocations[i].data[j] == 0xa5);
    REQUIRE(VirtualFree(allocations[i].base, 0, MEM_RELEASE));
    memset(&allocations[i], 0, sizeof(allocations[i]));
    --live_allocations;
}

DWORD *__fastcall PoolAlloc(unsigned bytes)
{
    struct ShoulderChunk *shoulders;
    void *memory;
    /* The unmodified x86 normalizer asks its pool; the native view calls the
     * owned allocator directly. Both run the same normalization body. */
    if (bytes == sizeof(struct ShoulderChunk) + sizeof(struct ShoulderRecord) &&
        (shoulders = rr95_course_alloc_shoulders()) != NULL) return (DWORD *)shoulders;
    REQUIRE(pool_count < 32);
    memory = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, bytes);
    REQUIRE(memory);
    pool_allocations[pool_count++] = memory;
    return memory;
}

void __fastcall ScanResidencyBankSizes(struct ResidencyChunk *chunk, DWORD *banks, DWORD *scratch)
{
    (void)chunk; (void)banks; (void)scratch;
    REQUIRE(0 && "the native bridge must not use the unchecked residency scan");
}
void __fastcall StoreMafStreamSizes(DWORD *banks, DWORD scratch)
{
    memcpy(stored_banks, banks, sizeof(stored_banks)); stored_scratch = scratch;
}
static int family_sizes(int family, DWORD *decoded, DWORD *packed)
{
    ++family_reads;
    REQUIRE((family >= 100 && family < 104) || family == 999);
    if (family == fail_family) return ERROR_FILE_NOT_FOUND;
    *decoded = (DWORD)(family == 999 ? 5 : family - 99) * 4096;
    *packed = *decoded / 16;
    return 0;
}
#if defined(_WIN64)
int rr95_maf_image_sizes(int family, DWORD *decoded, DWORD *packed)
{
    return family_sizes(family, decoded, packed);
}
#else
DWORD *__fastcall GetFamilyChunkHeader(int family)
{
    static DWORD header[4];
    return family_sizes(family, &header[0], &header[1]) ? NULL : header;
}
#endif
char *__fastcall BuildAssetPath(const char *folder, const char *name, const char *extension)
{
    REQUIRE(!strcmp(folder, "Data/Courses/") && !strcmp(name, "Fixture") && !strcmp(extension, ".CRS"));
    return "course-fixture";
}
struct IndexedArchive *__fastcall LoadPreparedArchive(const char *path, BYTE prefer_vxd)
{
    (void)prefer_vxd; REQUIRE(!strcmp(path, "course-fixture"));
    ++archive_opens;
    if (fail_open) { g_nResourceOpenError = ERROR_FILE_NOT_FOUND; return NULL; }
    return &archive;
}
DWORD *__fastcall LoadTaggedChunk(DWORD tag, int id, DWORD flags)
{
    int i;
    REQUIRE(id == 1 && flags == ASSET_CHUNK_FLAGS);
    if ((int)tag == missing_chunk) return NULL;
    for (i = 0; i < directory->nCount; ++i)
        if ((DWORD)directory->aEntries[i].nTag == tag) return directory->aEntries[i].pPayload;
    return NULL;
}
#if defined(_WIN64)
struct RenderNode *g_pDefaultRenderTemplate;
DWORD g_adwReciprocalTable[1024];
struct ResourceEntry *rr95_archive_prepared_entry(struct IndexedArchive *owner, DWORD tag, int id)
{
    int i;
    REQUIRE(owner == &archive && id == 1);
    g_nResourceOpenError = RR95_ARCHIVE_ENTRY_MISSING;
    if ((int)tag == missing_chunk) return NULL;
    for (i = 0; i < directory->nCount; ++i) {
        if ((DWORD)directory->aEntries[i].nTag == tag) {
            g_nResourceOpenError = 0;
            return &directory->aEntries[i];
        }
    }
    return NULL;
}
#endif
DWORD __fastcall FreeAssetCache(void *owner)
{
    REQUIRE(owner == &archive && !live_allocations);
    REQUIRE(!g_pCourseTree && !g_pCourseNodChunk && !g_pCourseSgsChunk);
    ++archive_closes;
    g_nResourceOpenError = 0; /* The real archive owner clears this during release. */
    return 0;
}
int __fastcall ReleaseGameResources(int error)
{
    REQUIRE(error); ++fatal_calls; return 0;
}
struct RenderNode *__fastcall ParseDataChunks(DWORD *chunk, DWORD *palette)
{
    (void)chunk; (void)palette; REQUIRE(0 && "unexpected CEL"); return NULL;
}
struct AnimShape;
void __fastcall FixupDataPointers(struct AnimShape *shape) { (void)shape; REQUIRE(0 && "unexpected ANIM"); }

static void put32(BYTE *p, size_t offset, DWORD value) { memcpy(p + offset, &value, sizeof(value)); }
static DWORD node_offset(unsigned index) { return 20 + index * 32; }
static size_t segment_offset(unsigned index, unsigned field) { return 16 + index * 52 + 4 + field * 4; }
static BYTE *node(unsigned index) { return wire + node_offset(index); }
static BYTE *stream(unsigned segment, unsigned kind) { return wire + SGS_OFFSET + offsets[segment][kind]; }
static void set_field(unsigned segment, unsigned kind, DWORD value)
{
    put32(wire + SGS_OFFSET, segment_offset(segment, kind == 7 ? 8 : kind), value);
}
static DWORD append_stream(unsigned segment, unsigned kind, DWORD tag, int count, size_t size)
{
    BYTE *sgs = wire + SGS_OFFSET;
    DWORD offset = (DWORD)((sgs_bytes + 3) & ~(size_t)3);
    REQUIRE(SGS_OFFSET + offset + size <= WIRE_BYTES);
    put32(sgs, offset, tag); put32(sgs, offset + 4, (DWORD)size); put32(sgs, offset + 8, (DWORD)count);
    sgs_bytes = offset + size;
    offsets[segment][kind] = offset;
    set_field(segment, kind, offset);
    return offset;
}

static void make_fixture(void)
{
    static const unsigned next[NODE_COUNT] = {1, 2, 4, 4, 2, 7, 0, 0};
    static const unsigned previous[NODE_COUNT] = {6, 3, 1, 1, 3, 4, 0, 0};
    static const int types[NODE_COUNT] = {0, 1, 0, 0, 2, 0, 3, 4};
    static const unsigned segment_nodes[SEGMENT_COUNT] = {0, 2, 3, 5};
    unsigned i;
    DWORD old;
    REQUIRE(VirtualProtect(wire, WIRE_BYTES, PAGE_READWRITE, &old));
    REQUIRE(!live_allocations);
    memset(wire, 0, WIRE_BYTES);
    memset(&archive, 0, sizeof(archive)); memset(&directory_storage, 0, sizeof(directory_storage));
    directory = (struct ResourceDirectory *)directory_storage.bytes;
    directory->nCount = 2; archive.pDirectory = directory;
    directory->aEntries[0].nTag = ASSET_TAG_NOD; directory->aEntries[1].nTag = ASSET_TAG_SGS;
    for (i = 0; i < 2; ++i) directory->aEntries[i].nId = 1;
    directory->aEntries[0].pPayload = wire; directory->aEntries[0].nSize = NOD_BYTES;
    directory->aEntries[1].pPayload = wire + SGS_OFFSET;
    put32(wire, 0, ASSET_TAG_NOD); put32(wire, 4, NOD_BYTES); put32(wire, 8, NODE_COUNT); put32(wire, 16, node_offset(0));
    for (i = 0; i < NODE_COUNT; ++i) {
        put32(node(i), 0, (DWORD)types[i]); put32(node(i), 4, 0xffff);
        put32(node(i), 8, node_offset(next[i])); put32(node(i), 12, node_offset(previous[i]));
        put32(node(i), 20, types[i] ? 0x200 : 4); put32(node(i), 28, 0xdeadbeef);
    }
    put32(node(1), 16, node_offset(0)); node(1)[24] = 0; node(1)[25] = 1;
    put32(node(4), 16, node_offset(5)); node(4)[24] = 1; node(4)[25] = 0;
    put32(wire + SGS_OFFSET, 0, ASSET_TAG_SGS); put32(wire + SGS_OFFSET, 8, SEGMENT_COUNT);
    sgs_bytes = 256;
    for (i = 0; i < SEGMENT_COUNT; ++i) {
        BYTE *sgs = wire + SGS_OFFSET, *p;
        unsigned shoulder_count = i ? 2 : 1;
        put32(node(segment_nodes[i]), 16, i);
        put32(sgs, 16 + i * 52, 0x1234); /* Length is derived from RPTH, not this stale word. */
        put32(sgs, 16 + i * 52 + 32, 0xdeadbeef);
        put32(sgs, 16 + i * 52 + 40, 0x31); put32(sgs, 16 + i * 52 + 44, 0x22);
        put32(sgs, 16 + i * 52 + 48, 0xffffffff);
        append_stream(i, 0, 0x52505448, 4, 24);
        append_stream(i, 1, 0x52524f42, 1, 24);
        append_stream(i, 2, 0x5252534d, 2, 48);
        p = stream(i, 2); p[12] = 4;
        p[24 + 4] = 1; p[24 + 5] = (BYTE)i; put32(p, 24 + 8, 100 + i);
        p[36 + 4] = !i ? 2 : 0; p[36 + 5] = 3; put32(p, 36 + 8, 0x12340000u | 999);
        if (!i) {
            append_stream(i, 3, 0x5248494c, 2, 20 + 2 * 76);
            put32(stream(i, 3), 24, 4); /* The sentinel hill is dropped. */
        } else if (i == 1) append_stream(i, 3, 0x52424c44, 4, 24);
        else {
            append_stream(i, 3, i == 2 ? 0x524d544e : 0x52445744, 4, 64);
            put32(stream(i, 3), 12, 1); put32(stream(i, 3), 16, 1);
        }
        append_stream(i, 4, 0x52534c44, (int)shoulder_count, 16 + shoulder_count * 36);
        p = stream(i, 4); p[28] = 1; p[30] = 2;
        if (i) { p[64] = 3; p[66] = 4; }
        append_stream(i, 5, 0x524c414e, 2, 56);
        p = stream(i, 5);
        p[24] = p[26] = p[44] = p[46] = (BYTE)(i == 1 ? 0 : i == 2 ? 2 : 3);
        p[25] = p[27] = p[45] = p[47] = (BYTE)(i == 1 ? 1 : i == 2 ? 0 : 3);
        append_stream(i, 6, 0x52485a44, 1, 24);
        offsets[i][7] = 0;
    }
    /* Exact aliases are retained, not copied independently. */
    offsets[3][0] = offsets[0][0]; set_field(3, 0, offsets[0][0]);
    offsets[1][1] = offsets[0][1]; set_field(1, 1, offsets[0][1]);
    append_stream(0, 7, 0x52534543, 3, 20 + 5 * 12);
    {
        struct EventChunk *events = (struct EventChunk *)stream(0, 7);
        events->aRecords[0] = (struct EventRecord){0, 8, 5, 0, 0, 0};
        events->aRecords[1] = (struct EventRecord){1, 2, 0, 0, 0, 0};
        events->aRecords[2] = (struct EventRecord){2, 7, 4, 0, 0, 0};
        events->aRecords[3] = (struct EventRecord){3, 8, 6, 0, 0, 0};
        events->aRecords[4] = (struct EventRecord){4, 9, 5, 0, 0, 0};
    }
    put32(wire + SGS_OFFSET, 4, (DWORD)sgs_bytes);
    directory->aEntries[1].nSize = (int)sgs_bytes;
    missing_chunk = fail_open = fail_family = fatal_calls = 0;
    allocation_calls = fail_allocation = 0;
    family_reads = 0;
    g_nResourceOpenError = 0;
}

static struct TileNode *load(void)
{
#if defined(_WIN64)
    return LoadCourseData();
#else
    /* The shipping x86 loader remains unchanged. Exercise the new bridge with
     * the exact retained x86 normalizer and lane helpers as the reference. */
    g_pCourseArchive = &archive;
    g_pCourseNodChunk = directory->aEntries[0].pPayload;
    g_pCourseSgsChunk = directory->aEntries[1].pPayload;
    return rr95_finalize_course_runtime();
#endif
}
static void release(void)
{
#if defined(_WIN64)
    FreeCourseData();
#else
    rr95_release_course_runtime(); g_pCourseArchive = NULL;
#endif
    REQUIRE(!live_allocations && !g_pCourseTree && !g_pCourseNodChunk && !g_pCourseSgsChunk);
    REQUIRE(!stored_scratch && !stored_banks[0] && !stored_banks[1] && !stored_banks[2] && !stored_banks[3]);
}

static void success(void)
{
    BYTE before[WIRE_BYTES];
    struct TileNode *root, *split, *left, *right, *merge, *tail;
    struct CourseSegment *segment;
    size_t node_count;
    DWORD old;
    unsigned i;
    make_fixture(); memcpy(before, wire, sizeof(before));
    REQUIRE(VirtualProtect(wire, WIRE_BYTES, PAGE_READONLY, &old));
    root = load(); REQUIRE(root);
    REQUIRE(g_pCourseTree == root && g_pCourseNodChunk->pRoot == root);
    REQUIRE(g_pCourseNodChunk->nCount == NODE_COUNT && g_pCourseSgsChunk->nCount == SEGMENT_COUNT);
    REQUIRE(rr95_course_runtime_nodes(root, &node_count) == root && node_count == NODE_COUNT);
    REQUIRE(!rr95_course_runtime_nodes(root->apLink[0], &node_count) && !node_count);
    REQUIRE((void *)g_pCourseNodChunk != wire && (void *)g_pCourseSgsChunk != wire + SGS_OFFSET);
    split = root->apLink[0]; left = split->apLink[0]; right = split->apLink[1];
    merge = left->apLink[0]; tail = merge->pTrunk; segment = root->pSegment;
    REQUIRE(root->apLink[1]->nType == COURSE_NODE_TYPE3 && tail->apLink[0]->nType == COURSE_NODE_TYPE4);
    REQUIRE(split->pTrunk == root && right->apLink[0] == merge && merge->apLink[0] == left && merge->apLink[1] == right);
    REQUIRE(left->apLink[1] == split && right->apLink[1] == split && tail->apLink[1] == merge);
    REQUIRE(split->abBranch[0] == 0 && split->abBranch[1] == 1 && merge->abBranch[0] == 1 && merge->abBranch[1] == 0);
    REQUIRE(!split->pSnapshot && !merge->pSnapshot && !TILE_NODE_REJOIN_EDGE(root, 0) && !TILE_NODE_REJOIN_EDGE(root, 1));
    REQUIRE(g_nSegmentNodeVisits == 4 && g_nLastCourseSegmentIndex == 2);
    REQUIRE(g_pCourseSgsChunk->pRecords == segment && tail->pSegment == segment + 3);
    REQUIRE(segment->pPath == tail->pSegment->pPath && segment->pScenery == left->pSegment->pScenery);
    for (i = 0; i < SEGMENT_COUNT; ++i) {
        struct CourseSegment *s = &g_pCourseSgsChunk->pRecords[i];
        REQUIRE(s->nId == (int)i + 1 && s->nLength == 4 && s->nFinishDistance == 0x31 && s->nFinishOffset == 0x22 && !s->pFork);
        REQUIRE(s->pLanes->aRecords[1].nStart == 4 && s->pLanes->aRecords[1].nEnd == 4);
        REQUIRE(s->pShoulders->nCount == 2 && s->pShoulders->aRecords[1].nEnd == 4);
        if (i) REQUIRE(s->pShoulders->aRecords[1].abStartHeight[0] == s->pShoulders->aRecords[1].abEndHeight[0]);
        REQUIRE(stored_banks[i] == (i == 3 ? 5 : i + 1) * 4096);
    }
    REQUIRE(root->dwFlags == 6 && split->dwFlags == 6 && tail->dwFlags == 6);
    REQUIRE(segment->pShoulders->aRecords[1].abStartHeight[0] == 1 && segment->pShoulders->aRecords[1].abEndHeight[0] == 2);
    REQUIRE(((struct HillChunk *)segment->pTileType)->nCount == 1);
    REQUIRE(left->pSegment->pLanes->aRecords[0].abStart[0] == 2 && left->pSegment->pLanes->aRecords[0].abStart[1] == 0);
    REQUIRE(right->pSegment->pLanes->aRecords[0].abStart[0] == 0 && right->pSegment->pLanes->aRecords[0].abStart[1] == 1);
    REQUIRE(!left->pSegment->pLanes->aRecords[0].anStep[0]);
    REQUIRE(segment->pEvents->nCount == 2 && segment->pEvents->nLength == 4);
    REQUIRE(segment->pEvents->aRecords[1].bType == 0 && segment->pEvents->aRecords[2].bType == 6);
    REQUIRE(stored_scratch == 1280 && family_reads == 5);
    REQUIRE(rr95_finalize_course_runtime() == root && family_reads == 5 && g_nSegmentNodeVisits == 4);
#if defined(_WIN64)
    REQUIRE((uintptr_t)root > UINT32_MAX && (uintptr_t)segment > UINT32_MAX && (uintptr_t)segment->pPath > UINT32_MAX);
    /* Rejoin writes must leave branch selectors and snapshots intact. */
    split->pSnapshot = (struct ForkSnapshot *)(wire + 64);
    TILE_NODE_REJOIN_EDGE(split, 0) = (struct RoadTile *)(wire + 128);
    TILE_NODE_REJOIN_EDGE(split, 1) = (struct RoadTile *)(wire + 256);
    REQUIRE(split->abBranch[0] == 0 && split->abBranch[1] == 1 && split->pSnapshot == (struct ForkSnapshot *)(wire + 64));
    {
        struct CourseSegment *copy = rr95_clone_course_segment(segment);
        REQUIRE(copy && copy != segment && copy->nId == 1 && copy->nFinishDistance == 0x31 && copy->nFinishOffset == 0x22);
        REQUIRE(copy->pPath != segment->pPath && copy->pShoulders != segment->pShoulders && copy->pLanes != segment->pLanes && copy->pHazards != segment->pHazards);
        REQUIRE(copy->pScenery == segment->pScenery && copy->pResidency == segment->pResidency && copy->pTileType == segment->pTileType && copy->pEvents == segment->pEvents);
        REQUIRE(copy->pShoulders->aRecords[1].nEnd == 4);
    }
    for (i = 0; i < pool_count; ++i) REQUIRE(HeapFree(GetProcessHeap(), 0, pool_allocations[i]));
    pool_count = 0;
    /* Snapshots belong to simulation, not the bridge; this borrowed marker
     * must not be freed by course release. */
#endif
    REQUIRE(!memcmp(before, wire, sizeof(before)));
    release(); release();
}

static void expect_invalid(void)
{
    REQUIRE(!load());
    REQUIRE(g_nResourceOpenError == ERROR_INVALID_DATA);
    REQUIRE(!live_allocations && !g_pCourseTree && !g_pCourseNodChunk && !g_pCourseSgsChunk);
    release();
}

static void malformed(void)
{
    unsigned field;
    make_fixture(); directory->aEntries[0].nSize = NOD_BYTES - 1; expect_invalid();
    make_fixture(); directory->aEntries[1].nSize = (int)sgs_bytes - 1; expect_invalid();
    make_fixture(); directory->aEntries[1].pPayload = NULL; expect_invalid();
    make_fixture(); directory->aEntries[0].nId = 2; expect_invalid();
    make_fixture(); directory->aEntries[0].nTag = ASSET_TAG_SGS; expect_invalid();
    make_fixture(); archive.pDirectory = NULL; expect_invalid();
    make_fixture(); node(1)[24] = 2; expect_invalid();
    make_fixture(); node(4)[25] = 255; expect_invalid();
    make_fixture(); put32(node(0), 12, 0); expect_invalid();
    make_fixture(); put32(node(1), 16, node_offset(6)); expect_invalid();
    make_fixture(); put32(node(1), 8, node_offset(4)); expect_invalid();
    make_fixture(); put32(node(0), 20, 5); expect_invalid();
    make_fixture(); put32(node(2), 16, SEGMENT_COUNT); expect_invalid();
    make_fixture(); put32(wire, 16, node_offset(6)); expect_invalid();
    for (field = 0; field < 8; ++field) {
        make_fixture(); set_field(0, field, (DWORD)sgs_bytes - 1); expect_invalid();
        make_fixture(); put32(stream(0, field), 4, 11); expect_invalid();
    }
    make_fixture(); set_field(0, 0, 0); expect_invalid();
    make_fixture(); set_field(0, 3, 0); expect_invalid();
    make_fixture(); set_field(0, 4, 0); expect_invalid();
    make_fixture(); set_field(0, 5, 0); expect_invalid();
    make_fixture(); put32(stream(0, 4), 8, 0); expect_invalid();
    make_fixture(); put32(stream(0, 5), 8, 0); expect_invalid();
    make_fixture(); put32(stream(0, 3), 8, 0); expect_invalid();
    make_fixture(); put32(stream(2, 3), 12, UINT32_MAX); expect_invalid();
    make_fixture(); put32(stream(2, 3), 16, 1000000); expect_invalid();
    make_fixture(); put32(stream(0, 7), 8, UINT32_MAX); expect_invalid();
    make_fixture(); stream(0, 2)[12] = 5; expect_invalid();
    make_fixture(); stream(0, 2)[29] = 4; expect_invalid();
    make_fixture(); stream(0, 2)[12] = 1; expect_invalid();
    make_fixture(); fail_family = 102; expect_invalid();
    /* Its nominal three events fit, but retail's i=1 compaction reads record 3. */
    make_fixture(); put32(stream(0, 7), 4, 20 + 3 * 12); expect_invalid();
    /* The decoder accepts opaque four-byte optional chunks; the runtime cannot. */
    make_fixture(); put32(stream(0, 6), 8, 1000000); expect_invalid();
    /* Distinct typed streams may not overlap, even when both headers fit. */
    make_fixture(); put32(stream(0, 0), 4, offsets[0][2] - offsets[0][0] + 24); expect_invalid();
}

static void stream_variants(void)
{
    struct EventChunk *events;
    struct TileNode *root;
    make_fixture();
    events = (struct EventChunk *)stream(0, 7);
    events->nSize = 20 + 3 * 12;
    events->aRecords[1].bType = 5; /* No removal: nominal storage is sufficient. */
    root = load(); REQUIRE(root && root->pSegment->pEvents->nCount == 3); release();
    make_fixture();
    events = (struct EventChunk *)stream(0, 7);
    events->nSize = 20 + 3 * 12;
    events->aRecords[1].bType = 5;
    events->aRecords[2].bType = 0; events->aRecords[2].nEnd = 3;
    root = load(); REQUIRE(root && root->pSegment->pEvents->nCount == 2); release();
    make_fixture();
    set_field(1, 7, offsets[0][7]); /* Revalidate after the first normalization mutates a shared stream. */
    root = load(); REQUIRE(root && root->pSegment->pEvents == root->apLink[0]->apLink[0]->pSegment->pEvents);
    REQUIRE(root->pSegment->pEvents->nCount == 1); release();
    make_fixture();
    set_field(0, 1, 0); set_field(0, 6, 0); set_field(0, 7, 0);
    root = load(); REQUIRE(root && !root->pSegment->pScenery && !root->pSegment->pHazards && !root->pSegment->pEvents); release();
}

static void deep_graph(void)
{
    enum { COUNT = 65536 };
    size_t bytes = 20 + (size_t)COUNT * 32;
    BYTE *nod;
    unsigned i;
    DWORD old;
#if defined(_WIN64)
    nod = VirtualAlloc((void *)(uintptr_t)UINT64_C(0x789c000000), bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
    nod = VirtualAlloc(NULL, bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#endif
    REQUIRE(nod);
    make_fixture();
    put32(nod, 0, ASSET_TAG_NOD); put32(nod, 4, (DWORD)bytes); put32(nod, 8, COUNT); put32(nod, 16, 20);
    for (i = 0; i < COUNT - 2; ++i) {
        BYTE *record = nod + node_offset(i);
        put32(record, 8, node_offset(i == COUNT - 3 ? COUNT - 1 : i + 1));
        put32(record, 12, node_offset(i ? i - 1 : COUNT - 2));
        put32(record, 20, 4);
    }
    put32(nod + node_offset(COUNT - 2), 0, COURSE_NODE_TYPE3);
    put32(nod + node_offset(COUNT - 1), 0, COURSE_NODE_TYPE4);
    directory->aEntries[0].pPayload = nod; directory->aEntries[0].nSize = (int)bytes;
    REQUIRE(VirtualProtect(nod, bytes, PAGE_READONLY, &old));
    REQUIRE(load()); REQUIRE(g_nSegmentNodeVisits == COUNT - 2 && g_nLastCourseSegmentIndex == 0);
    release();
    REQUIRE(VirtualFree(nod, 0, MEM_RELEASE));
}

static void allocation_failures(void)
{
    size_t count, i;
    make_fixture(); REQUIRE(load()); count = allocation_calls; release();
    REQUIRE(count >= 9);
    for (i = 1; i <= count; ++i) {
        make_fixture(); fail_allocation = i;
        REQUIRE(!load()); REQUIRE(g_nResourceOpenError == ERROR_NOT_ENOUGH_MEMORY);
        REQUIRE(!live_allocations && !g_pCourseTree && !g_pCourseNodChunk && !g_pCourseSgsChunk);
        release();
    }
    make_fixture(); REQUIRE(load()); release();
}

#if defined(_WIN64)
static void loader_lifecycle(void)
{
    unsigned closes;
    make_fixture(); missing_chunk = ASSET_TAG_SGS; expect_invalid(); REQUIRE(fatal_calls == 1);
    make_fixture(); missing_chunk = ASSET_TAG_NOD; expect_invalid(); REQUIRE(fatal_calls == 1);
    make_fixture(); fail_open = 1; REQUIRE(!load()); REQUIRE(fatal_calls == 1 && !g_pCourseArchive); release();
    make_fixture(); REQUIRE(load()); closes = archive_closes;
    REQUIRE(load()); REQUIRE(archive_closes == closes + 1); release();
    make_fixture(); REQUIRE(load()); missing_chunk = ASSET_TAG_NOD;
    REQUIRE(!load()); REQUIRE(!g_pCourseArchive && !live_allocations); release();
    REQUIRE(!g_aCourseAssetTable[0].pResource && !g_aCourseAssetTable[0].pParsed &&
            !g_aCourseAssetTable[1].pResource && !g_aCourseAssetTable[1].pParsed);
}
#endif

int main(void)
{
#if defined(_WIN64)
    wire = VirtualAlloc((void *)(uintptr_t)UINT64_C(0x789b000000), WIRE_BYTES, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
    wire = VirtualAlloc(NULL, WIRE_BYTES, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#endif
    REQUIRE(wire);
    success(); malformed(); stream_variants(); deep_graph(); allocation_failures();
#if defined(_WIN64)
    loader_lifecycle(); REQUIRE(archive_opens > 20 && archive_closes > 20);
#endif
    REQUIRE(!live_allocations && !pool_count);
    REQUIRE(VirtualFree(wire, 0, MEM_RELEASE));
    puts("Owned native course records, archive bounds, imported normalization, fork lanes and lifecycle passed.");
    return 0;
}
