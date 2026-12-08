/* Synthetic RSC files exercise the native loader without proprietary assets. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/compat/archive_native.h"
#include "../src/compat/codec_workspace.h"
#include "../src/game/DECODECTX.H"

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
#define CEL_TAG 0x43454c20u
#define FAMILY_TAG 0x46414d20u
#define NODE_TAG 0x4e4f4420u

extern struct IndexedArchive *g_pIndexedArchiveList;
DWORD g_nResourceOpenError;
int g_nArchivePageTouch;
DWORD g_aFamilyHeaderScratch[4];
BYTE g_abHuffmanWorkspace[RR95_HUFFMAN_WORKSPACE_SIZE];
DWORD g_dwDecompressReadCount, g_dwDecompressReadWrapPoint;
int __fastcall CompressBuffer(struct DecodeContext *, DWORD, DWORD);

static struct Allocation { BYTE *base, *data; unsigned size; int no_access_tail; } allocations[256];
static unsigned live_allocations, allocation_calls, fail_at, allocation_serial;
static int pooled_no_access_tail;

static BYTE *before_no_access(size_t bytes, BYTE **reservation)
{
    size_t span = (bytes + 4095) & ~(size_t)4095;
    BYTE *base = (BYTE *)VirtualAlloc(NULL, span + 4096, MEM_RESERVE, PAGE_NOACCESS);
    REQUIRE(base && VirtualAlloc(base, span, MEM_COMMIT, PAGE_READWRITE) == base);
    *reservation = base;
    return base + span - bytes;
}

DWORD *__fastcall PoolAlloc(unsigned size)
{
    unsigned i;
    BYTE *base = NULL;
    ++allocation_calls;
    if (allocation_calls == fail_at) return NULL;
    REQUIRE(size && size < 1024 * 1024);
#if defined(__x86_64__)
    for (i = 0; i < 64 && !base; ++i) {
        uintptr_t hint = (uintptr_t)UINT64_C(0x6789000000) + ((uintptr_t)allocation_serial++ << 16);
        base = VirtualAlloc((void *)hint, (SIZE_T)size + 64, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    }
    REQUIRE(base && (uintptr_t)base > UINT32_MAX);
#else
    ++allocation_serial;
    base = malloc((size_t)size + 64);
    REQUIRE(base);
#endif
    for (i = 0; i < 256 && allocations[i].base; ++i) {}
    REQUIRE(i < 256);
    allocations[i] = (struct Allocation){base, base + 32, size, 0};
    ++live_allocations;
    memset(base, 0xa5, (size_t)size + 64);
    memset(base + 32, 0, size);
    return (DWORD *)(base + 32);
}

void __fastcall PoolFree(void *data)
{
    unsigned i, j;
    if (!data) return;
    for (i = 0; i < 256 && allocations[i].data != data; ++i) {}
    REQUIRE(i < 256 && allocations[i].base);
    if (allocations[i].no_access_tail) {
        REQUIRE(VirtualFree(allocations[i].base, 0, MEM_RELEASE));
        memset(&allocations[i], 0, sizeof(allocations[i]));
        --live_allocations;
        return;
    }
    for (j = 0; j < 32; ++j) {
        REQUIRE(allocations[i].base[j] == 0xa5);
        REQUIRE(allocations[i].data[allocations[i].size + j] == 0xa5);
    }
#if defined(__x86_64__)
    REQUIRE(VirtualFree(allocations[i].base, 0, MEM_RELEASE));
#else
    free(allocations[i].base);
#endif
    memset(&allocations[i], 0, sizeof(allocations[i]));
    --live_allocations;
}

DWORD __fastcall AllocPooledBuffer(DWORD size, BYTE flags, DWORD **buffer, struct PooledAlloc *record)
{
    (void)flags;
    memset(record, 0, sizeof(*record));
    if (pooled_no_access_tail) {
        unsigned i;
        BYTE *base;
        ++allocation_calls;
        for (i = 0; i < 256 && allocations[i].base; ++i) {}
        REQUIRE(i < 256 && size);
        allocations[i].data = before_no_access(size, &base);
        allocations[i].base = base;
        allocations[i].size = size;
        allocations[i].no_access_tail = 1;
        ++live_allocations;
        record->pBuffer = *buffer = (DWORD *)allocations[i].data;
        return 0;
    }
    record->pBuffer = *buffer = PoolAlloc(size);
    return *buffer ? 0 : 1;
}

void __fastcall FreePooledBuffer(struct PooledAlloc *record)
{
    PoolFree(record->pBuffer); record->pBuffer = NULL;
}

DWORD GetArchiveBlockPrefixSize(void) { return 8; }

static BYTE fixture[4096], compressed_source[512];
static size_t fixture_size = sizeof(fixture);
static DWORD compressed_size, compressed_crc;

static void put_u32(BYTE *to, DWORD value)
{
    unsigned i;
    for (i = 0; i < 4; ++i) to[i] = (BYTE)(value >> (i * 8));
}

static void entry_at(unsigned index, DWORD tag, DWORD id, DWORD offset, DWORD size, DWORD flags)
{
    BYTE *entry = fixture + 56 + 16 + index * 32;
    put_u32(entry, tag); put_u32(entry + 4, id);
    put_u32(entry + 8, offset); put_u32(entry + 12, size); put_u32(entry + 16, flags);
    put_u32(entry + 20, 0xfedcba98u); /* Never interpret disk cache/link values as native pointers. */
    put_u32(entry + 24, index + 100); put_u32(entry + 28, index + 200);
}

static void make_fixture(void)
{
    struct DecodeContext context = {0};
    unsigned i;
    memset(fixture, 0, sizeof(fixture));
    put_u32(fixture + 8, 2);
    put_u32(fixture + 16, 56); put_u32(fixture + 20, 16 + 4 * 32);
    put_u32(fixture + 48, 16 + 4 * 32);
    put_u32(fixture + 56, 0x44495220); put_u32(fixture + 60, 144);
    put_u32(fixture + 64, 4); put_u32(fixture + 68, 0xdeadbeef);
    memcpy(fixture + 0x300, "native CEL data!", 16);
    memcpy(fixture + 0x200, "preloaded NOD!!", 16);
    for (i = 0; i < sizeof(compressed_source); ++i) compressed_source[i] = (BYTE)("Road Rash archive\n"[i % 18]);
    context.pInput = compressed_source; context.dwWritten = sizeof(compressed_source);
    context.pOutput = fixture + 0x410; context.dwOutputSize = 0x1f0;
    REQUIRE(!CompressBuffer(&context, 1, 0x1000));
    compressed_size = context.dwOutputOffset; compressed_crc = context.dwCrc;
    REQUIRE(compressed_size < sizeof(compressed_source));
    put_u32(fixture + 0x400, sizeof(compressed_source)); put_u32(fixture + 0x404, compressed_size);
    put_u32(fixture + 0x408, compressed_crc); put_u32(fixture + 0x40c, 1);
    put_u32(fixture + 0x600, 64); put_u32(fixture + 0x604, 64);
    for (i = 0; i < 64; ++i) fixture[0x610 + i] = (BYTE)(i ^ 0x5a);
    entry_at(0, CEL_TAG, 1, 0x300, 16, 3);
    entry_at(1, FAMILY_TAG, 1, 0x400, 16 + compressed_size, 0);
    entry_at(2, FAMILY_TAG, 2, 0x600, 80, 0);
    entry_at(3, NODE_TAG, 9, 0x200, 16, 0x100);
}

static void write_fixture(const char *path)
{
    FILE *file = fopen(path, "wb");
    REQUIRE(file && fwrite(fixture, 1, fixture_size, file) == fixture_size && !fclose(file));
}

static void directory_tests(void)
{
    struct ResourceDirectory *directory;
    BYTE copy[144];
    unsigned i;
    memcpy(copy, fixture + 56, sizeof(copy));
    directory = rr95_decode_archive_directory(fixture + 56, sizeof(copy), fixture_size);
    REQUIRE(directory && directory->nCount == 4 && !directory->pNext);
    REQUIRE(directory->adwHead[0] == 0x44495220);
    REQUIRE(!memcmp(copy, fixture + 56, sizeof(copy)));
    for (i = 0; i < 4; ++i) {
        REQUIRE(!directory->aEntries[i].pPayload && !(directory->aEntries[i].dwFlags & 3));
        REQUIRE(directory->aEntries[i].adwTail[0] == 100 + i);
    }
    REQUIRE(FindEntryInDirectory(directory, CEL_TAG, 1) == &directory->aEntries[0]);
    REQUIRE(FindEntryInDirectory(directory, NODE_TAG, 9) == &directory->aEntries[3]);
    REQUIRE(!FindEntryInDirectory(directory, NODE_TAG, 10));
    REQUIRE(!FindEntryInDirectory(directory, CEL_TAG - 1, 1));
    {
        struct ResourceEntry *sorted[4] = {directory->aEntries, directory->aEntries + 1,
                                          directory->aEntries + 2, directory->aEntries + 3};
        SortEntriesByOffset(sorted, 4);
        for (i = 1; i < 4; ++i) REQUIRE(sorted[i - 1]->nOffset <= sorted[i]->nOffset);
        SortEntriesByOffset(NULL, 0);
    }
    PoolFree(directory);
    for (i = 0; i < sizeof(copy); ++i) REQUIRE(!rr95_decode_archive_directory(copy, i, fixture_size));
    REQUIRE(!rr95_decode_archive_directory(NULL, sizeof(copy), fixture_size));
    put_u32(copy + 8, 0xffffffff);
    REQUIRE(!rr95_decode_archive_directory(copy, sizeof(copy), fixture_size));
    memcpy(copy, fixture + 56, sizeof(copy)); put_u32(copy + 16 + 8, 0xfffffff0);
    REQUIRE(!rr95_decode_archive_directory(copy, sizeof(copy), fixture_size));
    memcpy(copy, fixture + 56, sizeof(copy)); put_u32(copy + 16 + 12, sizeof(fixture));
    REQUIRE(!rr95_decode_archive_directory(copy, sizeof(copy), fixture_size));
    memcpy(copy, fixture + 56, sizeof(copy)); put_u32(copy + 16 + 32, CEL_TAG - 1);
    REQUIRE(!rr95_decode_archive_directory(copy, sizeof(copy), fixture_size));
    memcpy(copy, fixture + 56, sizeof(copy)); put_u32(copy + 16 + 64 + 4, 1);
    REQUIRE(!rr95_decode_archive_directory(copy, sizeof(copy), fixture_size));
    put_u32(copy + 8, 0);
    directory = rr95_decode_archive_directory(copy, sizeof(copy), fixture_size);
    REQUIRE(directory && !directory->nCount && !FindEntryInDirectory(directory, 0, 0));
    PoolFree(directory);
    fail_at = allocation_calls + 1;
    REQUIRE(!rr95_decode_archive_directory(fixture + 56, 144, fixture_size) && g_nResourceOpenError == 1);
    fail_at = 0;
    REQUIRE(!live_allocations);
}

static void load_mode(const char *path, int mode)
{
    DWORD count = 99, *buffer, *header;
    struct IndexedArchive *archive, *owner;
    struct ResourceDirectory *directory;
    struct ResourceEntry *entry;
    struct ArchiveSlot *slot;
    archive = LoadIndexedArchive(path, mode, 1, &count);
    REQUIRE(archive && count == 4 && archive == g_pIndexedArchiveList && !archive->pPrev);
    entry = FindResourceEntry(NODE_TAG, 9, &owner, &directory);
    REQUIRE(entry && owner == archive && directory == archive->pDirectory);
    REQUIRE(entry->pPayload && (entry->dwFlags & 1) && !memcmp(entry->pPayload, fixture + 0x200, 16));
    REQUIRE(!LoadTaggedChunk(CEL_TAG, 1, 0x10) && g_nResourceOpenError == 5);
    buffer = LoadTaggedChunk(CEL_TAG, 1, 0);
    REQUIRE(buffer && !memcmp(buffer, fixture + 0x300, 16));
    REQUIRE(LoadTaggedChunk(CEL_TAG, 1, 0x10) == buffer);
    REQUIRE(!SeekResource(FAMILY_TAG, 1));
    header = GetFamilyChunkHeader(1);
    REQUIRE(header && header[0] == sizeof(compressed_source) && header[1] == compressed_size);
    {
        DWORD decoded, packed;
        size_t written;
        BYTE *bounded = (BYTE *)PoolAlloc(sizeof(compressed_source) + 16);
        REQUIRE(bounded);
        memset(bounded, 0xa5, sizeof(compressed_source) + 16);
        REQUIRE(!rr95_archive_family_sizes(archive, 1, &decoded, &packed));
        REQUIRE(decoded == sizeof(compressed_source) && packed == compressed_size);
        REQUIRE(rr95_archive_read_family(archive, 1, bounded, decoded - 1, &written) == ERROR_INSUFFICIENT_BUFFER);
        REQUIRE(!written && bounded[0] == 0xa5 && bounded[decoded - 1] == 0xa5);
        REQUIRE(!rr95_archive_read_family(archive, 1, bounded, decoded + 16, &written));
        REQUIRE(written == decoded && !memcmp(bounded, compressed_source, written) && bounded[written] == 0xa5);
        REQUIRE(!rr95_archive_family_sizes(archive, 2, &decoded, &packed) && decoded == 64 && packed == 64);
        REQUIRE(rr95_archive_read_family(archive, 2, bounded, 63, &written) == ERROR_INSUFFICIENT_BUFFER && !written);
        REQUIRE(!rr95_archive_read_family(archive, 2, bounded, 64, &written));
        REQUIRE(written == 64 && !memcmp(bounded, fixture + 0x610, written));
        REQUIRE(rr95_archive_read_family(archive, 999, bounded, 64, &written) && !written);
        PoolFree(bounded);
    }
    buffer = NULL;
    {
        DWORD *result = LoadTaggedChunkIntoBuffer(FAMILY_TAG, 1, &buffer);
        REQUIRE(result && result == buffer);
    }
    REQUIRE(!memcmp(buffer, compressed_source, sizeof(compressed_source)));
    PoolFree(buffer);
    buffer = PoolAlloc(sizeof(compressed_source));
    {
        DWORD *provided = buffer;
        unsigned calls = allocation_calls, repeat;
        for (repeat = 0; repeat < 64; ++repeat) {
            DWORD *result = LoadTaggedChunkIntoBuffer(FAMILY_TAG, 1, &buffer);
            REQUIRE(result == provided && buffer == provided);
            REQUIRE(!memcmp(buffer, compressed_source, sizeof(compressed_source)));
        }
        REQUIRE(allocation_calls == calls);
    }
    PoolFree(buffer);
    buffer = NULL;
    {
        DWORD *result = LoadTaggedChunkIntoBuffer(FAMILY_TAG, 2, &buffer);
        REQUIRE(result && result == buffer);
    }
    REQUIRE(!memcmp(buffer, fixture + 0x610, 64)); PoolFree(buffer);
    REQUIRE(!FindResourceEntry(NODE_TAG, 100, &owner, &directory) && !owner && !directory);
    archive->pSlots[0].dwState = 0;
    {
        struct ArchiveSlot *result = AcquireArchiveIoSlot(archive, &slot);
        REQUIRE(result && result == slot && archive->nSlots == 2);
    }
    REQUIRE(slot == &archive->pSlots[1]);
    REQUIRE(!SeekResource(FAMILY_TAG, 2) && GetFamilyChunkHeader(2)[0] == 64);
    REQUIRE(!ReleaseIndexedArchive(archive) && !g_pIndexedArchiveList && !live_allocations);
}

static void prepared_and_links(const char *path)
{
    DWORD count;
    struct IndexedArchive *first = LoadIndexedArchive(path, 0, 0, &count);
    struct IndexedArchive *second = LoadPreparedArchive(path, 0);
    struct ResourceEntry *entry;
    REQUIRE(first && second && second->pNext == first && first->pPrev == second);
    entry = FindEntryInDirectory(second->pDirectory, CEL_TAG, 1);
    REQUIRE(entry && entry->pPayload == (BYTE *)second->pImage + 0x300 && entry->dwFlags == 2);
#if defined(__x86_64__)
    REQUIRE((uintptr_t)entry->pPayload > UINT32_MAX);
#endif
    REQUIRE(LoadTaggedChunk(CEL_TAG, 1, 0x10) == entry->pPayload);
    {
        DWORD decoded, packed;
        /* An identically tagged entry in a later archive must not shadow FAM reads. */
        entry = FindEntryInDirectory(second->pDirectory, FAMILY_TAG, 1);
        REQUIRE(entry);
        entry->nSize = 8;
        REQUIRE(rr95_archive_family_sizes(second, 1, &decoded, &packed) && !decoded && !packed);
        REQUIRE(!rr95_archive_family_sizes(first, 1, &decoded, &packed));
        REQUIRE(decoded == sizeof(compressed_source) && packed == compressed_size);
    }
    REQUIRE(!FreeAssetCache(first) && g_pIndexedArchiveList == second && !second->pNext);
    REQUIRE(!FreeAssetCache(second) && !g_pIndexedArchiveList && !live_allocations);
}

static void corrupt_block_tests(const char *path)
{
    unsigned corruption;
    int mode;
    for (corruption = 0; corruption < 5; ++corruption) {
        for (mode = 0; mode < 3; ++mode) {
            struct IndexedArchive *archive;
            DWORD count, *buffer = NULL;
            put_u32(fixture + 0x400, sizeof(compressed_source));
            put_u32(fixture + 0x404, compressed_size);
            put_u32(fixture + 0x408, compressed_crc);
            switch (corruption) {
            case 0: put_u32(fixture + 0x400, 1); break; /* Decoded bytes exceed the advertised size. */
            case 1: put_u32(fixture + 0x400, sizeof(compressed_source) + 1); break;
            case 2: put_u32(fixture + 0x404, compressed_size + 100); break;
            case 3: put_u32(fixture + 0x408, compressed_crc ^ 1); break;
            default: put_u32(fixture + 0x404, 4); break;
            }
            write_fixture(path);
            archive = LoadIndexedArchive(path, mode, 0, &count);
            REQUIRE(archive);
            {
                BYTE bounded[sizeof(compressed_source) + 1];
                size_t written = 99;
                bounded[sizeof(compressed_source)] = 0xa5;
                REQUIRE(rr95_archive_read_family(archive, 1, bounded, sizeof(compressed_source), &written));
                REQUIRE(!written && bounded[sizeof(compressed_source)] == 0xa5);
            }
            REQUIRE(!LoadTaggedChunkIntoBuffer(FAMILY_TAG, 1, &buffer) && !buffer && g_nResourceOpenError);
            REQUIRE(!ReleaseIndexedArchive(archive) && !live_allocations);
        }
    }
    put_u32(fixture + 0x400, sizeof(compressed_source));
    put_u32(fixture + 0x404, compressed_size);
    put_u32(fixture + 0x408, compressed_crc);
    write_fixture(path);
}

static void stored_size_tests(const char *path)
{
    static const DWORD sizes[2][2] = {{32, 64}, {64, 32}};
    unsigned i;
    int mode;
    for (i = 0; i < 2; ++i) {
        put_u32(fixture + 0x600, sizes[i][0]); put_u32(fixture + 0x604, sizes[i][1]);
        write_fixture(path);
        for (mode = 0; mode < 3; ++mode) {
            DWORD count, decoded = 99, packed = 99, *buffer = NULL;
            size_t written = 99;
            BYTE *reservation, *bounded = before_no_access(sizes[i][0], &reservation);
            struct IndexedArchive *archive = LoadIndexedArchive(path, mode, 0, &count);
            REQUIRE(archive);
            REQUIRE(rr95_archive_family_sizes(archive, 2, &decoded, &packed) == 2 && !decoded && !packed);
            REQUIRE(rr95_archive_read_family(archive, 2, bounded, sizes[i][0], &written) == 2 && !written);
            REQUIRE(!LoadTaggedChunkIntoBuffer(FAMILY_TAG, 2, &buffer) && !buffer && g_nResourceOpenError == 2);
            REQUIRE(!ReleaseIndexedArchive(archive) && !live_allocations);
            REQUIRE(VirtualFree(reservation, 0, MEM_RELEASE));
        }
    }
    put_u32(fixture + 0x600, 64); put_u32(fixture + 0x604, 64);
    write_fixture(path);
}

static void short_file_tests(const char *path)
{
    struct ArchiveImage image;
    DWORD count = 99, before_handles, after_handles;
    HANDLE file, mapping;
    void *view;
    REQUIRE(GetProcessHandleCount(GetCurrentProcess(), &before_handles));
    fixture_size = 20;
    write_fixture(path);
    view = OpenMappedFile(path, &file, &mapping);
    REQUIRE(view && file != INVALID_HANDLE_VALUE && mapping && !memcmp(view, fixture, fixture_size));
    CloseMappedFile(view, file, mapping);
    REQUIRE(!OpenAndLinkArchive(path, 1, 0) && g_nResourceOpenError == 2);
    pooled_no_access_tail = 1;
    REQUIRE(!LoadIndexedArchive(path, 2, 0, &count) && !count && g_nResourceOpenError == 2);
    REQUIRE(!ReadArchiveFile(path, &image, 0) && !image.pImage && g_nResourceOpenError == 2);
    pooled_no_access_tail = 0;

    fixture_size = 0;
    write_fixture(path);
    REQUIRE(!OpenMappedFile(path, &file, &mapping) && file == INVALID_HANDLE_VALUE && !mapping);
    REQUIRE(GetProcessHandleCount(GetCurrentProcess(), &after_handles) && before_handles == after_handles);
    REQUIRE(!live_allocations && !g_pIndexedArchiveList);
    fixture_size = sizeof(fixture);
    write_fixture(path);
}

static void failure_tests(const char *path)
{
    DWORD count, before_handles, after_handles;
    unsigned failure;
    int mode;
    unsigned needed;
    struct IndexedArchive *archive;
    REQUIRE(GetProcessHandleCount(GetCurrentProcess(), &before_handles));
    /* Every allocation a successful load makes, the preloaded chunk included, is required. */
    for (mode = 0; mode < 3; ++mode) {
        needed = allocation_calls;
        archive = LoadIndexedArchive(path, mode, 0, &count);
        needed = allocation_calls - needed;
        REQUIRE(archive && needed >= 4 && !ReleaseIndexedArchive(archive));
        for (failure = 1; failure <= needed + 1; ++failure) {
            fail_at = allocation_calls + failure;
            count = 99;
            archive = LoadIndexedArchive(path, mode, 0, &count);
            fail_at = 0;
            if (failure > needed) REQUIRE(archive && count == 4 && !ReleaseIndexedArchive(archive));
            else REQUIRE(!archive && !count && g_nResourceOpenError);
            REQUIRE(!live_allocations && !g_pIndexedArchiveList);
        }
    }
    needed = allocation_calls;
    archive = LoadPreparedArchive(path, 0);
    needed = allocation_calls - needed;
    REQUIRE(archive && needed >= 4 && !ReleaseIndexedArchive(archive));
    for (failure = 1; failure <= needed + 1; ++failure) {
        fail_at = allocation_calls + failure;
        archive = LoadPreparedArchive(path, 0);
        fail_at = 0;
        if (failure > needed) REQUIRE(archive && !ReleaseIndexedArchive(archive));
        else REQUIRE(!archive && g_nResourceOpenError);
        REQUIRE(!live_allocations && !g_pIndexedArchiveList);
    }
    REQUIRE(!OpenAndLinkArchive(path, 4, 0));
    REQUIRE(!LoadIndexedArchive(path, 0, 0, NULL));
    REQUIRE(!LoadIndexedArchive("rr95-does-not-exist.rsc", 0, 0, &count));
    REQUIRE(ReleaseIndexedArchive(NULL) == 2);
    REQUIRE(GetProcessHandleCount(GetCurrentProcess(), &after_handles));
    REQUIRE(before_handles == after_handles);

    put_u32(fixture + 16, UINT32_MAX); write_fixture(path);
    for (mode = 0; mode < 3; ++mode) REQUIRE(!LoadIndexedArchive(path, mode, 0, &count));
    REQUIRE(!LoadPreparedArchive(path, 0));
    put_u32(fixture + 16, 56); put_u32(fixture + 8, 1); write_fixture(path);
    REQUIRE(!LoadPreparedArchive(path, 0));
    put_u32(fixture + 8, 3); write_fixture(path);
    for (mode = 0; mode < 3; ++mode) REQUIRE(!LoadIndexedArchive(path, mode, 0, &count));
    put_u32(fixture + 8, 2);
    entry_at(1, FAMILY_TAG, 1, sizeof(fixture) - 1, 16 + compressed_size, 0); write_fixture(path);
    for (mode = 0; mode < 3; ++mode) REQUIRE(!LoadIndexedArchive(path, mode, 0, &count));
    REQUIRE(!LoadPreparedArchive(path, 0));
    REQUIRE(!live_allocations && !g_pIndexedArchiveList);
    entry_at(1, FAMILY_TAG, 1, 0x400, 16 + compressed_size, 0);
    fixture_size = 47; write_fixture(path);
    for (mode = 0; mode < 3; ++mode) REQUIRE(!LoadIndexedArchive(path, mode, 0, &count));
    fixture_size = sizeof(fixture); write_fixture(path);
}

int main(int argc, char **argv)
{
    int mode;
    const char *path = argc > 1 ? argv[1] : "archive-test.rsc";
    make_fixture(); directory_tests(); write_fixture(path);
    for (mode = 0; mode < 3; ++mode) load_mode(path, mode);
    prepared_and_links(path); corrupt_block_tests(path); stored_size_tests(path); short_file_tests(path);
    failure_tests(path);
    REQUIRE(!live_allocations && !g_pIndexedArchiveList && !remove(path));
    puts("Native archive directories, three backing modes, caches, codec, high pointers, guards and cleanup passed.");
    return 0;
}
