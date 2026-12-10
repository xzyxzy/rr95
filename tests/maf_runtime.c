/* Run the game's MAF entry points on synthetic Families.RSC data. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "archive_native.h"
#include "codec_workspace.h"
#include "far_texture_colors_bridge.h"
#include "lan_adapter_bridge.h"
#include "maf_runtime_native.h"
#include "DECODECTX.H"
#include "MAFREQ.H"
#include "MAFSTREAM.H"
#define RR_RESIDENCY_RECORDS_ONLY
#include "TRACKREC.H"
#include "cel_fixture.h"
#if defined(_WIN64)
struct HazardActor;
#include "HAZARDANIM.H"
#include "RENDERREC.H"
#include "maf_family_native.h"
#include "render_template_check.h"
#endif

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

enum { STORED = 1, COMPRESSED, TOO_LARGE, UNPORTED, BAD_CRC, BAD_TREE, SPRITES, NEXT_SPRITES,
       BAD_SPRITES, CEL_FAMILY, BAD_CEL, ROOT_FAMILY };
enum { TABLES = 5, FAMILY_BYTES = 656, SPRITE_BYTES = FAMILY_BYTES + PGLC_TEST_BYTES,
       CUE_TABLE = FAMILY_BYTES, CUE = CUE_TABLE + 20, CCB_OFFSET = CUE + 12,
       CEL_FAMILY_BYTES = CCB_OFFSET + CEL_TEST_CAPACITY,
       FAM_TAG = 0x46414d20, ANIM = 0x414e494d, PLUT = 0x504c5554,
       OFST = 0x4f465354, FORM = 0x464f524d, OFSS = 0x4f465353 };
static struct { unsigned next, tables[TABLES], chunks[TABLES][16]; } layout;
static char path[MAX_PATH];
static struct ResidencyChunk course = {.bStreamCount = 3};
static unsigned pool_live;

extern struct IndexedArchive *g_pIndexedArchiveList;
DWORD g_nResourceOpenError, g_aFamilyHeaderScratch[4];
int g_nArchivePageTouch;
BYTE g_abHuffmanWorkspace[RR95_HUFFMAN_WORKSPACE_SIZE];
DWORD g_dwDecompressReadCount, g_dwDecompressReadWrapPoint;
DWORD g_dwMafFamilyChunkCount, g_dwMafArchiveMode, g_dwMafMaxScratchSize;
DWORD g_adwMafBankSize[MAF_STREAM_BANKS], g_adwMafBankLock[MAF_STREAM_BANKS], g_dwMafLoaderLock;
BYTE g_bMapFamiliesArchive, g_bReadWholeFamiliesArchive, g_bPreferVxdAllocation, g_bMafLoaderRunning;
BYTE g_abFloorLog2[257];
DWORD g_adwReciprocalTable[1024];
void *g_pFamiliesArchive, *g_pMafStreamBank[MAF_STREAM_BANKS];
int g_anMafBankFamily[MAF_STREAM_BANKS];
struct ResidencyChunk *g_pMafStreamConfig;
struct PooledAlloc g_aMafRootFamilyBufferAlloc, g_aMafScratchAlloc, g_aMafBankAlloc[MAF_STREAM_BANKS];
struct MafRequest g_anMafPendingRequest, g_aMafRequestRingSlots[MAF_REQUEST_COUNT];
HANDLE g_hMafLoaderEvent, g_hMafLoaderThread;

void InitializeMafArchive(void);
void LoadRootMafFamily(void);
void ShutdownMafArchive(void);
void __fastcall InitializeMafStreams(struct ResidencyChunk *);
void ShutdownMafStreams(void);
void __fastcall StoreMafStreamSizes(DWORD *, DWORD);
int __fastcall LoadMafBankSync(int family, int bank);
void __fastcall PostMafBankRequest(int family, int bank, int kind);
void DrainMafBankRequestRing(void);
void *__fastcall GetRootFamilyEntry(DWORD index);
void *__fastcall GetMafEntry(DWORD entry, DWORD table);
void *__fastcall GetMafLeaf(DWORD entry, DWORD table, DWORD leaf);
void *__fastcall GetMafGroupLeaf(DWORD entry, DWORD table, DWORD group, DWORD leaf);
void *__fastcall GetMafGroupLeafItem(DWORD entry, DWORD table, DWORD group, DWORD leaf, DWORD item);
int __fastcall CompressBuffer(struct DecodeContext *, DWORD, DWORD);

DWORD *__fastcall PoolAlloc(unsigned bytes)
{
    DWORD *data = calloc(1, bytes ? bytes : 1);
    REQUIRE(data);
    ++pool_live;
    return data;
}

void __fastcall PoolFree(void *data)
{
    if (data) { REQUIRE(pool_live); --pool_live; free(data); }
}

DWORD __fastcall AllocPooledBuffer(DWORD bytes, BYTE flags, DWORD **buffer, struct PooledAlloc *record)
{
    (void)flags;
    *record = (struct PooledAlloc){.pBuffer = *buffer = PoolAlloc(bytes)};
    return 0;
}
void __fastcall FreePooledBuffer(struct PooledAlloc *record) { PoolFree(record->pBuffer); record->pBuffer = NULL; }
void __fastcall ResetPooledAlloc(struct PooledAlloc *record) { *record = (struct PooledAlloc){0}; }
DWORD GetArchiveBlockPrefixSize(void) { return 8; }

char *__fastcall BuildAssetPath(const char *dir, const char *name, const char *extension)
{
    REQUIRE(!strcmp(dir, "Data/") && !strcmp(name, "Families") && !strcmp(extension, ".RSC"));
    return path;
}
int __fastcall ReleaseGameResources(int code) { fprintf(stderr, "unexpected fatal error %d\n", code); exit(1); }
void *rr95_lan_event(void *security, int manual, int initial, const char *name)
{
    (void)name;
    return CreateEventW(security, manual, initial, NULL);
}
void rr95_far_texture_colors_begin(int family, void *image) { (void)family; (void)image; }
void rr95_far_texture_colors_family(int family) { (void)family; }
void rr95_far_texture_colors_shape(void *shape) { (void)shape; REQUIRE(0); }
unsigned rr95_far_texture_colors_image(void *frame) { (void)frame; REQUIRE(0); return 0; }
struct ShapeFrame;
struct RenderNode;
void __fastcall FixupPackedImagePointers(DWORD *pixels) { (void)pixels; REQUIRE(0); }
void __fastcall MaskTo16Bit(struct ShapeFrame *frame) { (void)frame; REQUIRE(0); }
struct RenderNode *__fastcall ParseDataChunks(DWORD *chunk, DWORD *palette)
{
    (void)chunk; (void)palette; REQUIRE(0); return NULL;
}

static void put32(BYTE *out, size_t offset, DWORD value)
{
    unsigned i;
    for (i = 0; i < 4; ++i) out[offset + i] = (BYTE)(value >> (i * 8));
}

static DWORD marker(int family, unsigned table, unsigned path) { return (DWORD)family * 1000 + table * 100 + path; }
static void link_at(BYTE *image, unsigned array, unsigned index, unsigned child)
{
    put32(image, array + 4 * (index + 1), child - array);
}

static unsigned place(unsigned bytes)
{
    unsigned offset = layout.next;
    layout.next += bytes;
    REQUIRE(layout.next <= FAMILY_BYTES);
    return offset;
}

/* Every table level has two children; each path ends in its own marked chunk. */
static unsigned make_branch(BYTE *image, int family, unsigned table, unsigned depth, unsigned path)
{
    static const DWORD tags[TABLES] = {ANIM, PLUT, OFST, FORM, FORM};
    static const unsigned bytes[TABLES] = {8, 16, 16, 8, 8};
    unsigned offset, i;
    if (!depth) {
        offset = place(bytes[table]);
        put32(image, offset, table == 3 && !path && family == UNPORTED ? OFSS : tags[table]);
        if (table == 2) put32(image, offset + 4, 12);
        put32(image, offset + bytes[table] - 4, marker(family, table, path));
        layout.chunks[table][path] = offset;
        return offset;
    }
    offset = place(12);
    put32(image, offset, 2);
    for (i = 0; i < 2; ++i) link_at(image, offset, i, make_branch(image, family, table, depth - 1, path * 2 + i));
    return offset;
}

static void make_family(BYTE *image, int family)
{
    static const unsigned depths[TABLES] = {1, 1, 2, 3, 4};
    unsigned table;
    layout.next = 0;
    place(4 + 4 * TABLES);
    put32(image, 0, TABLES);
    for (table = 0; table < TABLES; ++table) {
        layout.tables[table] = make_branch(image, family, table, depths[table], 0);
        link_at(image, 0, table, layout.tables[table]);
    }
    if (family == BAD_TREE) put32(image, 4, 0xffffffffu);
    if (family >= SPRITES && family <= BAD_SPRITES) {
        link_at(image, layout.tables[1], 0, FAMILY_BYTES);
        pglc_test_make(image + FAMILY_BYTES, PGLC_TEST_GRID, (BYTE)(10 * family));
        if (family == BAD_SPRITES) put32(image, FAMILY_BYTES + PGLC_TEST_CELL0 + 0x38, 4);
    } else if (family == CEL_FAMILY || family == BAD_CEL) {
        unsigned palette = layout.chunks[1][0];
        link_at(image, layout.tables[0], 0, CCB_OFFSET);
        put32(image, palette, OFST); put32(image, palette + 4, CCB_OFFSET - palette);
        cel_test_make(image + CCB_OFFSET, CEL_TEST_RRPD, 32, 90);
        if (family == BAD_CEL) {
            put32(image, CCB_OFFSET + CEL_TEST_CCB_BYTES + 8, 33);
#if defined(_WIN64)
            link_at(image, layout.tables[MAF_TABLE_HAZARD], 0, CUE_TABLE);
            put32(image, CUE_TABLE, 4);
            link_at(image, CUE_TABLE, HAZARD_LEAF_ANIM, CCB_OFFSET);
            link_at(image, CUE_TABLE, HAZARD_LEAF_CANS, CCB_OFFSET);
            link_at(image, CUE_TABLE, HAZARD_LEAF_FALL_CUE, CCB_OFFSET);
            link_at(image, CUE_TABLE, HAZARD_LEAF_GESTURE_CUE, CUE);
            put32(image, CUE, FORM); put32(image, CUE + 4, sizeof(struct HazardVoiceCue));
            put32(image, CUE + 8, 0x59000000);
#endif
        }
    }
}

static void make_archive(void)
{
    enum { DIRECTORY = 56, DIR_BYTES = 16 + ROOT_FAMILY * 32, DATA = 0x200, STRIDE = 0x1000 };
    BYTE wire[DATA + ROOT_FAMILY * STRIDE] = {0};
    char temp[MAX_PATH];
    DWORD length = GetTempPathA(sizeof(temp), temp);
    FILE *file;
    int family;
    REQUIRE(length && length < sizeof(temp) && GetTempFileNameA(temp, "rrm", 0, path));
    put32(wire, 8, 2); put32(wire, 16, DIRECTORY); put32(wire, 20, DIR_BYTES); put32(wire, 48, DIR_BYTES);
    put32(wire, DIRECTORY, 0x44495220); put32(wire, DIRECTORY + 4, DIR_BYTES);
    put32(wire, DIRECTORY + 8, ROOT_FAMILY);
    for (family = 1; family <= ROOT_FAMILY; ++family) {
        unsigned offset = DATA + (family - 1) * STRIDE;
        BYTE *block = wire + offset, *entry = wire + DIRECTORY + 16 + (family - 1) * 32;
        BYTE image[SPRITE_BYTES] = {0};
        DWORD size = family >= SPRITES && family <= BAD_SPRITES ? sizeof(image) :
                     family == CEL_FAMILY || family == BAD_CEL ? CEL_FAMILY_BYTES :
                     family == TOO_LARGE ? FAMILY_BYTES + 64 : FAMILY_BYTES;
        DWORD packed = size;
        make_family(image, family);
        if (family == COMPRESSED || family == BAD_CRC || family == NEXT_SPRITES) {
            struct DecodeContext context = {.pInput = image, .dwWritten = size,
                .pOutput = block + 16, .dwOutputSize = STRIDE - 16};
            REQUIRE(!CompressBuffer(&context, 1, 0x1000));
            packed = context.dwOutputOffset;
            REQUIRE(packed && packed < size);
            put32(block, 8, context.dwCrc ^ (family == BAD_CRC));
            put32(block, 12, 1);
        } else memcpy(block + 16, image, size);
        put32(block, 0, size); put32(block, 4, packed);
        put32(entry, 0, FAM_TAG); put32(entry, 4, family); put32(entry, 8, offset); put32(entry, 12, 16 + packed);
    }
    file = fopen(path, "wb");
    REQUIRE(file && fwrite(wire, 1, sizeof(wire), file) == sizeof(wire) && !fclose(file));
}

static DWORD *at(BYTE *base, unsigned table, unsigned path)
{
    return (DWORD *)(base + layout.chunks[table][path] + (table == 1 || table == 2 ? 12 : 0));
}

static DWORD *check_bank(unsigned bank, int family)
{
    DWORD packed = bank << MAF_ENTRY_BANK_SHIFT;
    DWORD *first = GetMafEntry(packed, 0);
    BYTE *base;
    unsigned entry, group, leaf, item;
    REQUIRE(first);
    base = (BYTE *)first - layout.chunks[0][0];
    for (entry = 0; entry < 2; ++entry) {
        DWORD *anim = GetMafEntry(packed | entry, 0), *palette = GetMafEntry(packed | entry, 1);
        REQUIRE(anim == at(base, 0, entry) && anim[0] == ANIM && anim[1] == marker(family, 0, entry));
        REQUIRE(palette == at(base, 1, entry) && *palette == marker(family, 1, entry));
        for (leaf = 0; leaf < 2; ++leaf) {
            DWORD *offset = GetMafLeaf(packed | entry, 2, leaf);
            REQUIRE(offset == at(base, 2, entry * 2 + leaf) && *offset == marker(family, 2, entry * 2 + leaf));
        }
        for (group = 0; group < 2; ++group) {
            for (leaf = 0; leaf < 2; ++leaf) {
                unsigned path = (entry * 2 + group) * 2 + leaf;
                DWORD *form = GetMafGroupLeaf(packed | entry, 3, group, leaf);
                REQUIRE(form == at(base, 3, path) && form[0] == FORM && form[1] == marker(family, 3, path));
                for (item = 0; item < 2; ++item) {
                    DWORD *last = GetMafGroupLeafItem(packed | entry, 4, group, leaf, item);
                    REQUIRE(last == at(base, 4, path * 2 + item) && last[0] == FORM &&
                            last[1] == marker(family, 4, path * 2 + item));
                }
            }
        }
        REQUIRE(!GetMafLeaf(packed | entry, 2, 2) && !GetMafGroupLeaf(packed | entry, 3, 2, 0));
        REQUIRE(!GetMafGroupLeaf(packed | entry, 3, 0, 2) && !GetMafGroupLeafItem(packed | entry, 4, 2, 0, 0));
        REQUIRE(!GetMafGroupLeafItem(packed | entry, 4, 0, 2, 0) && !GetMafGroupLeafItem(packed | entry, 4, 0, 0, 2));
    }
    REQUIRE(!GetMafEntry(packed | 2, 0) && !GetMafEntry(packed, TABLES));
#if defined(_WIN64)
    REQUIRE((uintptr_t)first > UINT32_MAX);
    /* The bank still stores wire offsets. */
    REQUIRE(*(DWORD *)base == TABLES && ((DWORD *)base)[1] == layout.tables[0]);
    REQUIRE(rr95_maf_resident_family(bank) == family);
#endif
    return first;
}

static DWORD *check_root(void)
{
    DWORD *root = GetRootFamilyEntry(0);
    REQUIRE(root && *root == marker(ROOT_FAMILY, 1, 0));
    REQUIRE(GetRootFamilyEntry(1) == at((BYTE *)root - layout.chunks[1][0] - 12, 1, 1));
    REQUIRE(*(DWORD *)GetRootFamilyEntry(1) == marker(ROOT_FAMILY, 1, 1) && !GetRootFamilyEntry(2));
#if defined(_WIN64)
    REQUIRE((uintptr_t)root > UINT32_MAX);
#endif
    return root;
}

static void open_mode(int mode)
{
    DWORD sizes[MAF_STREAM_BANKS] = {FAMILY_BYTES, FAMILY_BYTES};
    g_bMapFamiliesArchive = mode == 1; g_bReadWholeFamiliesArchive = mode == 2;
    InitializeMafArchive();
    REQUIRE(g_pFamiliesArchive && g_dwMafArchiveMode == (DWORD)mode && g_dwMafFamilyChunkCount == ROOT_FAMILY);
    StoreMafStreamSizes(sizes, 4096);
}

static void stop_streams(void)
{
    ShutdownMafStreams();
#if !defined(_WIN64)
    /* The x86 caller joins separately, after ShutdownMafStreams. */
    REQUIRE(WaitForSingleObject(g_hMafLoaderThread, 5000) == WAIT_OBJECT_0);
    REQUIRE(CloseHandle(g_hMafLoaderThread));
    g_hMafLoaderThread = NULL;
#endif
}

static void normal_loads(int mode)
{
    DWORD *root, *address;
    open_mode(mode);
    InitializeMafStreams(&course);
#if !defined(_WIN64)
    {
        DWORD start = GetTickCount();
        while (!*(volatile BYTE *)&g_bMafLoaderRunning && GetTickCount() - start < 5000) Sleep(1);
        REQUIRE(g_bMafLoaderRunning);
    }
#endif
    root = check_root();
    LoadMafBankSync(STORED, 0);
    address = check_bank(0, STORED);
    LoadMafBankSync(COMPRESSED, 0);
    REQUIRE(check_bank(0, COMPRESSED) == address);
    LoadMafBankSync(STORED, 1);
    REQUIRE(check_bank(1, STORED) != address);
    REQUIRE(!GetMafEntry(0x80, 0) && !GetMafEntry(0xc0, 0));
#if defined(_WIN64)
    REQUIRE(!GetMafLeaf(0, 0, 0) && !GetMafEntry(0, UINT32_MAX));
    REQUIRE(LoadMafBankSync(STORED, -1) == 2 && LoadMafBankSync(STORED, 2) == 2);
    for (int family = TOO_LARGE; family <= BAD_TREE; ++family) {
        REQUIRE(LoadMafBankSync(family, 0) == 2);
        REQUIRE(!GetMafEntry(0, 0) && rr95_maf_resident_family(0) == -1);
        REQUIRE(!LoadMafBankSync(STORED, 0) && check_bank(0, STORED) == address);
    }
    REQUIRE(LoadMafBankSync(999, 0) == 2 && !GetMafEntry(0, 0));
#endif
    stop_streams();
    if (mode) {
        REQUIRE(check_root() == root);
#if defined(_WIN64)
        InitializeMafStreams(&course);
        REQUIRE(check_root() == root && !GetMafEntry(0, 0));
        REQUIRE(!LoadMafBankSync(STORED, 0));
        check_bank(0, STORED);
        stop_streams();
#endif
    }
#if defined(_WIN64)
    else REQUIRE(!GetRootFamilyEntry(0));
    REQUIRE(!GetMafEntry(0, 0));
    stop_streams();
#endif
    ShutdownMafArchive();
    REQUIRE(!g_pFamiliesArchive && !g_pIndexedArchiveList && !pool_live);
}

#if defined(_WIN64)
enum { MAF_REQUEST_PREPARE = 1, PASS_LIMIT = 16 };
static HANDLE entered_read, continue_read, entered_shutdown, entered_prepare, continue_prepare;
static volatile LONG paused_family = -1, paused_prepare = -1, reading, record_prepares, prepare_count, fail_at;
static volatile LONG pass_count;
static struct { int family; const void *image; size_t size; void *sprite; } passes[PASS_LIMIT];

void rr95_far_texture_colors_maf_family(int family, const RR95MafFamily *bound)
{
    LONG index = InterlockedIncrement(&pass_count) - 1;
    REQUIRE(bound && bound->image);
    if (index >= PASS_LIMIT) return;
    passes[index].family = family;
    passes[index].image = bound->image;
    passes[index].size = bound->image_size;
    passes[index].sprite = rr95_maf_family_get_entry(bound, 1, 0);
}
static int prepares[MAF_REQUEST_COUNT];
static struct { BYTE *base, *data; size_t size; } guarded[8];
static unsigned guarded_live;

void *__real_malloc(size_t size);
void __real_free(void *data);
void *__wrap_malloc(size_t size)
{
    static uintptr_t next = UINT64_C(0x72a2000000);
    BYTE *base;
    unsigned i;
    if (size != FAMILY_BYTES && size != SPRITE_BYTES) return __real_malloc(size);
    if (fail_at > 0 && InterlockedDecrement(&fail_at) == 0) return NULL;
    base = VirtualAlloc((void *)next, size + 64, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    next += 0x10000;
    REQUIRE((uintptr_t)base > UINT32_MAX);
    memset(base, 0xa5, size + 64);
    for (i = 0; i < sizeof(guarded) / sizeof(*guarded); ++i) if (!guarded[i].base) break;
    REQUIRE(i < sizeof(guarded) / sizeof(*guarded));
    guarded[i].base = base; guarded[i].data = base + 32; guarded[i].size = size;
    ++guarded_live;
    return base + 32;
}

void __wrap_free(void *data)
{
    unsigned i, j;
    for (i = 0; data && i < sizeof(guarded) / sizeof(*guarded); ++i) {
        BYTE *base = guarded[i].base;
        if (guarded[i].data != data) continue;
        REQUIRE(!InterlockedCompareExchange(&reading, 0, 0));
        for (j = 0; j < 32; ++j)
            REQUIRE(base[j] == 0xa5 && base[32 + guarded[i].size + j] == 0xa5);
        REQUIRE(VirtualFree(base, 0, MEM_RELEASE));
        guarded[i].base = guarded[i].data = NULL;
        --guarded_live;
        return;
    }
    __real_free(data);
}

int __real_rr95_archive_read_family(struct IndexedArchive *, int, void *, size_t, size_t *);
int __wrap_rr95_archive_read_family(struct IndexedArchive *archive, int family,
                                   void *buffer, size_t capacity, size_t *written)
{
    int pause = InterlockedCompareExchange(&paused_family, -1, family) == family;
    int result;
    if (pause) {
        InterlockedExchange(&reading, 1);
        REQUIRE(SetEvent(entered_read));
        REQUIRE(WaitForSingleObject(continue_read, 5000) == WAIT_OBJECT_0);
    }
    result = __real_rr95_archive_read_family(archive, family, buffer, capacity, written);
    if (pause) InterlockedExchange(&reading, 0);
    return result;
}

int __real_rr95_archive_family_sizes(struct IndexedArchive *, int, DWORD *, DWORD *);
int __wrap_rr95_archive_family_sizes(struct IndexedArchive *archive, int family, DWORD *size, DWORD *packed)
{
    if (InterlockedCompareExchange(&record_prepares, 0, 0)) {
        LONG index = InterlockedCompareExchange(&prepare_count, 0, 0);
        REQUIRE(index < MAF_REQUEST_COUNT);
        prepares[index] = family;
        InterlockedIncrement(&prepare_count);
    }
    if (InterlockedCompareExchange(&paused_prepare, -1, family) == family) {
        REQUIRE(SetEvent(entered_prepare));
        REQUIRE(WaitForSingleObject(continue_prepare, 5000) == WAIT_OBJECT_0);
    }
    return __real_rr95_archive_family_sizes(archive, family, size, packed);
}

static void wait_for_paused_load(void)
{
    DWORD start = GetTickCount(), status;
    do {
        DrainMafBankRequestRing();
        status = WaitForSingleObject(entered_read, 1);
    } while (status == WAIT_TIMEOUT && GetTickCount() - start < 5000);
    REQUIRE(status == WAIT_OBJECT_0);
    REQUIRE(!GetMafEntry(0, 0) && rr95_maf_resident_family(0) == -1);
}

static void pause_next_load(int family)
{
    InterlockedExchange(&paused_family, family);
    PostMafBankRequest(family, 0, MAF_REQUEST_LOAD);
    wait_for_paused_load();
}

static BYTE *check_sprite(int family)
{
    struct PglcResource *sprite = GetMafEntry(0, 1);
    struct RenderNode *node = PrepareResourceNode(sprite, 0, 0);
    struct DynamicFrame *frame;
    REQUIRE(sprite && node && node->pResource == sprite && *node->pPalette == 0xabcd);
    REQUIRE(!pglc_test_template_mismatch(node, 1));
    REQUIRE((DWORD)node->nWidth == 0x80000004u && (DWORD)node->nHeight == 0x80000004u);
    frame = (struct DynamicFrame *)node->pSource;
    REQUIRE(frame->dwMagic == DYNAMIC_FRAME_MAGIC && (uintptr_t)frame->pPixels > UINT32_MAX);
    REQUIRE(*frame->pPixels == 10 * family + 3);
    return frame->pPixels;
}

static void check_cel_bank(void)
{
    struct RenderNode *node = GetMafEntry(0, 0);
    struct DynamicFrame *frame;
    REQUIRE(node && node == GetMafEntry(0, 1) && rr95_maf_resident_family(0) == CEL_FAMILY);
    REQUIRE(node->dwPaletteCount == 32 && node->pPalette[29] == 0x231d && !node->pNext);
    REQUIRE(node->nWidth == (int)g_adwReciprocalTable[16] && node->dwPixc == 0x11ad0033);
    REQUIRE(!pglc_test_template_mismatch(node, 1));
    frame = (struct DynamicFrame *)node->pSource;
    REQUIRE(frame && frame->dwMagic == DYNAMIC_FRAME_MAGIC && (uintptr_t)frame->pPixels > UINT32_MAX);
    REQUIRE(*frame->pPixels == 90 && *frame->ppMipPixels[1] == 154);
}

static void check_cel_fallback(void)
{
    const BYTE *image = rr95_maf_bank_family(0)->image;
    DWORD *raw = GetMafEntry(0, 0), *sibling = GetMafEntry(1, 0);
    REQUIRE(image && rr95_maf_resident_family(0) == BAD_CEL);
    REQUIRE((const BYTE *)raw == image + CCB_OFFSET && raw == GetMafEntry(0, 1));
    REQUIRE(raw[0] == CEL_TEST_CCB && raw[1] == CEL_TEST_CCB_BYTES);
    REQUIRE(sibling && sibling[0] == ANIM && sibling[1] == marker(BAD_CEL, 0, 1));
    REQUIRE(!PrepareResourceNode((struct PglcResource *)raw, 0, 0));
    REQUIRE(!SelectShapeFrameRecord((struct AnimShape *)raw, 0));
    REQUIRE(GetMafLeaf(0, MAF_TABLE_HAZARD, HAZARD_LEAF_ANIM) == raw);
    REQUIRE(!GetMafLeaf(0, MAF_TABLE_HAZARD, HAZARD_LEAF_FALL_CUE));
    const struct HazardVoiceCue *cue = GetMafLeaf(0, MAF_TABLE_HAZARD, HAZARD_LEAF_GESTURE_CUE);
    REQUIRE((const BYTE *)cue == image + CUE && cue->dwVoiceId == 0x59000000);
}

static void sprite_stream(void)
{
    DWORD sizes[MAF_STREAM_BANKS] = {SPRITE_BYTES, FAMILY_BYTES}, start;
    uint64_t old_epoch, busy_epoch, first_version;
    int status;
    BYTE *pixels;
    g_adwReciprocalTable[16] = 0x80000004u;
    open_mode(2);
    StoreMafStreamSizes(sizes, 4096);
    InitializeMafStreams(&course);
    REQUIRE(!LoadMafBankSync(SPRITES, 0) && !LoadMafBankSync(STORED, 1));
    pixels = check_sprite(SPRITES);
    rr95_maf_render_begin();
    old_epoch = rr95_maf_render_epoch();
    first_version = rr95_maf_borrow_version(0);
    REQUIRE(first_version && check_sprite(SPRITES) == pixels);
    InterlockedExchange(&paused_family, NEXT_SPRITES);
    PostMafBankRequest(NEXT_SPRITES, 0, MAF_REQUEST_LOAD);
    DrainMafBankRequestRing();
    REQUIRE(WaitForSingleObject(entered_read, 20) == WAIT_TIMEOUT);
    REQUIRE(LoadMafBankSync(BAD_SPRITES, 0) == 1 && check_sprite(SPRITES) == pixels);
    rr95_maf_render_end();

    wait_for_paused_load();
    rr95_maf_render_begin();
    busy_epoch = rr95_maf_render_epoch();
    REQUIRE(busy_epoch != old_epoch && !GetMafEntry(0, 1) && !rr95_maf_borrow_version(0));
    check_bank(1, STORED);
    rr95_maf_render_end();
    REQUIRE(SetEvent(continue_read));
    start = GetTickCount();
    while (rr95_maf_resident_family(0) != NEXT_SPRITES && GetTickCount() - start < 5000) Sleep(1);
    rr95_maf_render_begin();
    REQUIRE(rr95_maf_render_epoch() != busy_epoch && check_sprite(NEXT_SPRITES) == pixels);
    REQUIRE(rr95_maf_borrow_version(0) && rr95_maf_borrow_version(0) != first_version);
    rr95_maf_render_end();
    REQUIRE(!rr95_maf_borrow_version(0));
    rr95_maf_render_begin();
    old_epoch = rr95_maf_render_epoch();
    rr95_maf_render_end();
    start = GetTickCount();
    do {
        status = LoadMafBankSync(BAD_SPRITES, 0);
        if (status == 1) Sleep(1);
    } while (status == 1 && GetTickCount() - start < 5000);
    REQUIRE(status == 2 && !GetMafEntry(0, 1));
    REQUIRE(!LoadMafBankSync(SPRITES, 0));
    rr95_maf_render_begin();
    REQUIRE(rr95_maf_render_epoch() != old_epoch && check_sprite(SPRITES) == pixels);
    rr95_maf_render_end();
    REQUIRE(!LoadMafBankSync(CEL_FAMILY, 0));
    rr95_maf_render_begin();
    check_cel_bank();
    rr95_maf_render_end();
    REQUIRE(!LoadMafBankSync(BAD_CEL, 0));
    rr95_maf_render_begin();
    check_cel_fallback();
    rr95_maf_render_end();
    REQUIRE(!LoadMafBankSync(CEL_FAMILY, 0));
    check_cel_bank();
    ShutdownMafArchive();
    REQUIRE(!pool_live && !guarded_live && !g_pIndexedArchiveList);
}

static void prepare_keeps_bank(void)
{
    DWORD start;
    open_mode(2);
    InitializeMafStreams(&course);
    REQUIRE(!LoadMafBankSync(STORED, 0) && !LoadMafBankSync(STORED, 1));
    InterlockedExchange(&paused_prepare, COMPRESSED);
    PostMafBankRequest(COMPRESSED, 0, MAF_REQUEST_PREPARE);
    DrainMafBankRequestRing();
    REQUIRE(WaitForSingleObject(entered_prepare, 5000) == WAIT_OBJECT_0);
    rr95_maf_render_begin();
    REQUIRE(rr95_maf_borrow_version(0) && rr95_maf_borrow_version(1 << MAF_ENTRY_BANK_SHIFT));
    check_bank(0, STORED);
    rr95_maf_render_end();
    check_bank(0, STORED);
    PostMafBankRequest(COMPRESSED, 1, MAF_REQUEST_LOAD);
    DrainMafBankRequestRing();
    REQUIRE(rr95_maf_resident_family(1) == STORED);
    REQUIRE(SetEvent(continue_prepare));
    start = GetTickCount();
    while (rr95_maf_resident_family(1) != COMPRESSED && GetTickCount() - start < 5000) {
        DrainMafBankRequestRing();
        Sleep(1);
    }
    check_bank(1, COMPRESSED);
    check_bank(0, STORED);
    ShutdownMafArchive();
    REQUIRE(!pool_live && !guarded_live && !g_pIndexedArchiveList);
}

static void far_texture_passes(void)
{
    DWORD sizes[MAF_STREAM_BANKS] = {SPRITE_BYTES, FAMILY_BYTES}, start;
    int status;
    InterlockedExchange(&pass_count, 0);
    g_adwReciprocalTable[16] = 0x80000004u;
    open_mode(2);
    REQUIRE(pass_count == 1 && passes[0].family == ROOT_FAMILY && passes[0].size == FAMILY_BYTES);
    StoreMafStreamSizes(sizes, 4096);
    InitializeMafStreams(&course);
    REQUIRE(!LoadMafBankSync(SPRITES, 0) && pass_count == 2);
    REQUIRE(passes[1].family == SPRITES && passes[1].size == SPRITE_BYTES);
    REQUIRE(passes[1].sprite && passes[1].sprite == GetMafEntry(0, 1));
    PostMafBankRequest(NEXT_SPRITES, 0, MAF_REQUEST_LOAD);
    start = GetTickCount();
    while (rr95_maf_resident_family(0) != NEXT_SPRITES && GetTickCount() - start < 5000) {
        DrainMafBankRequestRing();
        Sleep(1);
    }
    REQUIRE(pass_count == 3 && passes[2].family == NEXT_SPRITES && passes[2].image == passes[1].image);
    REQUIRE(passes[2].sprite && passes[2].sprite == GetMafEntry(0, 1));
    start = GetTickCount();
    do {
        status = LoadMafBankSync(BAD_SPRITES, 0);
        if (status == 1) Sleep(1);
    } while (status == 1 && GetTickCount() - start < 5000);
    REQUIRE(status == 2 && pass_count == 3);
    ShutdownMafArchive();
    REQUIRE(!pool_live && !guarded_live && !g_pIndexedArchiveList);
}

static DWORD WINAPI close_active_archive(void *unused)
{
    (void)unused;
    REQUIRE(SetEvent(entered_shutdown));
    ShutdownMafArchive();
    return 0;
}

static void active_worker(void)
{
    HANDLE closer;
    DWORD start;
    DWORD *first;
    int i;
    open_mode(2);
    InitializeMafStreams(&course);
    REQUIRE(!LoadMafBankSync(STORED, 0) && !LoadMafBankSync(STORED, 1));
    first = check_bank(0, STORED);
    pause_next_load(COMPRESSED);
    REQUIRE(LoadMafBankSync(COMPRESSED, 1) == 1);
    check_bank(1, STORED);
    InterlockedExchange(&record_prepares, 1);
    for (i = 0; i < MAF_REQUEST_COUNT + 4; ++i) PostMafBankRequest(100 + i, 1, 1);
    PostMafBankRequest(STORED, -1, MAF_REQUEST_LOAD);
    PostMafBankRequest(STORED, 0, 17);
    DrainMafBankRequestRing();
    REQUIRE(!InterlockedCompareExchange(&prepare_count, 0, 0));
    REQUIRE(SetEvent(continue_read));
    start = GetTickCount();
    while (rr95_maf_resident_family(0) != COMPRESSED && GetTickCount() - start < 5000) Sleep(1);
    REQUIRE(check_bank(0, COMPRESSED) == first);
    start = GetTickCount();
    while (InterlockedCompareExchange(&prepare_count, 0, 0) < MAF_REQUEST_COUNT && GetTickCount() - start < 5000) {
        DrainMafBankRequestRing();
        Sleep(1);
    }
    REQUIRE(InterlockedCompareExchange(&prepare_count, 0, 0) == MAF_REQUEST_COUNT);
    InterlockedExchange(&record_prepares, 0);
    for (i = 0; i < MAF_REQUEST_COUNT; ++i) REQUIRE(prepares[i] == 104 + i);
    start = GetTickCount();
    while (rr95_maf_resident_family(1) != STORED && GetTickCount() - start < 5000) Sleep(1);
    check_bank(1, STORED);
    pause_next_load(STORED);
    closer = CreateThread(NULL, 0, close_active_archive, NULL, 0, NULL);
    REQUIRE(closer && WaitForSingleObject(entered_shutdown, 5000) == WAIT_OBJECT_0);
    REQUIRE(WaitForSingleObject(closer, 40) == WAIT_TIMEOUT);
    REQUIRE(SetEvent(continue_read));
    REQUIRE(WaitForSingleObject(closer, 5000) == WAIT_OBJECT_0 && CloseHandle(closer));
    REQUIRE(!g_pFamiliesArchive && !GetRootFamilyEntry(0) && !GetMafEntry(0, 0));
    REQUIRE(!pool_live && !guarded_live);
}

static void startup_failures(void)
{
    DWORD *root;
    open_mode(1);
    root = check_root();
    for (int allocation = 1; allocation <= 2; ++allocation) {
        InterlockedExchange(&fail_at, allocation);
        InitializeMafStreams(&course);
        REQUIRE(!fail_at && guarded_live == 1 && check_root() == root);
        REQUIRE(LoadMafBankSync(STORED, 0) == 2 && !GetMafEntry(0, 0));
    }
    g_dwMafFamilyChunkCount = UNPORTED;
    LoadRootMafFamily();
    REQUIRE(!GetRootFamilyEntry(0) && !guarded_live);
    g_dwMafFamilyChunkCount = ROOT_FAMILY;
    LoadRootMafFamily();
    check_root();
    InitializeMafStreams(&course);
    REQUIRE(!LoadMafBankSync(STORED, 0));
    check_bank(0, STORED);
    ShutdownMafArchive();
    REQUIRE(!pool_live && !guarded_live && !g_pIndexedArchiveList);
}
#endif

int main(void)
{
    DWORD before, after;
    make_archive();
    REQUIRE(GetProcessHandleCount(GetCurrentProcess(), &before));
    for (int mode = 0; mode < 3; ++mode) normal_loads(mode);
#if defined(_WIN64)
    entered_read = CreateEventW(NULL, FALSE, FALSE, NULL);
    continue_read = CreateEventW(NULL, FALSE, FALSE, NULL);
    entered_shutdown = CreateEventW(NULL, FALSE, FALSE, NULL);
    entered_prepare = CreateEventW(NULL, FALSE, FALSE, NULL);
    continue_prepare = CreateEventW(NULL, FALSE, FALSE, NULL);
    REQUIRE(entered_read && continue_read && entered_shutdown && entered_prepare && continue_prepare);
    sprite_stream();
    active_worker();
    prepare_keeps_bank();
    far_texture_passes();
    REQUIRE(CloseHandle(entered_read) && CloseHandle(continue_read) && CloseHandle(entered_shutdown));
    REQUIRE(CloseHandle(entered_prepare) && CloseHandle(continue_prepare));
    startup_failures();
    normal_loads(0);
#endif
    REQUIRE(GetProcessHandleCount(GetCurrentProcess(), &after) && before == after);
    REQUIRE(DeleteFileA(path));
    return 0;
}
