/* Exercise the native allocator, including guarded arena pages and addresses
 * above 4 GiB. The x86 game still selects its retained POOL.C implementation. */
#include "../src/compat/pool_native.h"
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

BYTE *g_pPoolArenaBase, *g_pPoolArenaLimit, *g_pPoolNextAllocCursor;
BYTE *g_pPoolTouchNextPage, *g_pPoolOriginMark, *g_pPoolScratchStart, *g_pPoolRaceMark;
static BYTE *reservation;

static void clear_globals(void)
{
    g_pPoolArenaBase = g_pPoolArenaLimit = g_pPoolNextAllocCursor = NULL;
    g_pPoolTouchNextPage = g_pPoolOriginMark = g_pPoolScratchStart = g_pPoolRaceMark = NULL;
}

static void guarded_arena(void)
{
    static const unsigned sizes[] = {0, 1, 2, 3, 4, 5, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63,
                                     64, 65, 127, 128, 129, 255, 256, 257, 511, 512, 513, 1023};
    BYTE *blocks[sizeof(sizes) / sizeof(sizes[0])], *previous, *cursor;
    size_t alignment = _Alignof(max_align_t), i, j;
    unsigned attempt;
    for (attempt = 0; attempt < 64 && !reservation; ++attempt) {
#if defined(__x86_64__)
        uintptr_t hint = (uintptr_t)UINT64_C(0x89ab000000) + ((uintptr_t)attempt << 20);
#else
        uintptr_t hint = 0;
#endif
        reservation = VirtualAlloc((void *)hint, 0x6000, MEM_RESERVE, PAGE_NOACCESS);
    }
    REQUIRE(reservation);
#if defined(__x86_64__)
    REQUIRE((uintptr_t)reservation > UINT32_MAX);
#endif
    g_pPoolArenaBase = VirtualAlloc(reservation + 0x1000, 0x4000, MEM_COMMIT, PAGE_READWRITE);
    REQUIRE(g_pPoolArenaBase == reservation + 0x1000);
    g_pPoolArenaLimit = g_pPoolArenaBase + 0x4000;
    g_pPoolNextAllocCursor = g_pPoolArenaBase;
    SetPoolArenaEnabled(0x80);
    REQUIRE(GetPoolArenaEnabled() == 0x80);
    memset(g_pPoolArenaBase, 0xa5, 0x4000);
    CapturePoolBaseMarks();
    TouchPoolPages(); /* Empty arenas and both guard pages must stay unread. */
    previous = g_pPoolArenaBase;
    for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i) {
        size_t rounded = ((size_t)sizes[i] + alignment - 1) & ~(alignment - 1);
        blocks[i] = (BYTE *)PoolAlloc(sizes[i]);
        REQUIRE(blocks[i] && (uintptr_t)blocks[i] % alignment == 0 && blocks[i] >= previous);
        REQUIRE(g_pPoolNextAllocCursor == blocks[i] + rounded);
        for (j = 0; j < rounded; ++j) REQUIRE(!blocks[i][j]);
        memset(blocks[i], (int)(i + 1), sizes[i]);
        previous = g_pPoolNextAllocCursor;
    }
    for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i)
        for (j = 0; j < sizes[i]; ++j) REQUIRE(blocks[i][j] == (BYTE)(i + 1));
    cursor = g_pPoolNextAllocCursor;
    REQUIRE(!PoolAlloc(UINT_MAX) && g_pPoolNextAllocCursor == cursor);
    PoolFree(blocks[1]);
    REQUIRE(g_pPoolNextAllocCursor == cursor && blocks[1][0] == 2);
    SetPoolArenaEnabled(0);
    PoolFree(blocks[1]); /* Arena memory must never reach CRT free/realloc. */
    REQUIRE(!ResizeHeapBuffer(blocks[1], 128) && blocks[1][0] == 2);
    SetPoolArenaEnabled(1);
    g_pPoolNextAllocCursor = g_pPoolArenaBase;
    REQUIRE(!PoolAlloc(0x4000) && g_pPoolNextAllocCursor == g_pPoolArenaBase);
    g_pPoolNextAllocCursor = g_pPoolArenaLimit - alignment;
    cursor = g_pPoolNextAllocCursor;
    REQUIRE(!PoolAlloc(1) && g_pPoolNextAllocCursor == cursor);
    g_pPoolNextAllocCursor = (BYTE *)UINTPTR_MAX;
    REQUIRE(!PoolAlloc(1) && g_pPoolNextAllocCursor == (BYTE *)UINTPTR_MAX);

    memset(g_pPoolArenaBase, 0xa5, 0x4000);
    g_pPoolNextAllocCursor = g_pPoolArenaBase + 1;
    REQUIRE((BYTE *)PoolAlloc(1) == g_pPoolArenaBase + alignment);
    for (i = 0; i < alignment; ++i) REQUIRE(g_pPoolArenaBase[i] == 0xa5);
    g_pPoolNextAllocCursor = g_pPoolArenaBase;
    REQUIRE((BYTE *)PoolAlloc(3) == g_pPoolArenaBase);
    CapturePoolBaseMarks();
    cursor = g_pPoolNextAllocCursor;
    previous = (BYTE *)ReservePoolScratch(32);
    REQUIRE(previous == cursor && g_pPoolScratchStart == cursor);
    memset(previous, 0xff, 32);
    RestorePoolScratchMark();
    REQUIRE(g_pPoolNextAllocCursor == cursor && (BYTE *)ReservePoolScratch(32) == previous);
    for (i = 0; i < 32; ++i) REQUIRE(!previous[i]);
    SavePoolRaceMark(); cursor = g_pPoolNextAllocCursor;
    REQUIRE(PoolAlloc(64)); RestorePoolRaceMark();
    REQUIRE(g_pPoolNextAllocCursor == cursor);
    g_pPoolRaceMark = (BYTE *)UINTPTR_MAX; RestorePoolRaceMark();
    REQUIRE(g_pPoolNextAllocCursor == cursor);
    RewindPoolToBaseMark(); REQUIRE(g_pPoolNextAllocCursor == g_pPoolOriginMark);

    g_pPoolOriginMark = g_pPoolArenaBase;
    g_pPoolNextAllocCursor = g_pPoolArenaLimit;
    g_pPoolTouchNextPage = g_pPoolArenaLimit; /* One-past-end points into a NOACCESS page. */
    TouchPoolPages();
    REQUIRE(g_pPoolTouchNextPage >= g_pPoolArenaBase && g_pPoolTouchNextPage < g_pPoolArenaLimit);
    g_pPoolNextAllocCursor = g_pPoolArenaBase + 1; TouchPoolPages();
    {
        struct PooledAlloc record;
        DWORD *buffer = (DWORD *)cursor;
        memset(&record, 0xcc, sizeof(record));
        g_pPoolNextAllocCursor = g_pPoolArenaBase;
        REQUIRE(AllocPooledBuffer(UINT_MAX, 1, &buffer, &record));
        REQUIRE(!buffer && !record.pBuffer && !record.bVxd && !record.dwToken);
        REQUIRE(g_pPoolNextAllocCursor == g_pPoolArenaBase);
    }
    clear_globals();
    REQUIRE(VirtualFree(reservation, 0, MEM_RELEASE));
    reservation = NULL;
}

static void heap_and_records(void)
{
    BYTE *buffer, *resized;
    struct { uint64_t before; struct PooledAlloc record; uint64_t after; } guarded;
    unsigned flags, i;
    SetPoolArenaEnabled(0);
    buffer = (BYTE *)PoolAlloc(32);
    REQUIRE(buffer && (uintptr_t)buffer % _Alignof(void *) == 0);
    for (i = 0; i < 32; ++i) REQUIRE(!buffer[i]);
    memset(buffer, 0x5a, 32);
    resized = ResizeHeapBuffer(buffer, 128); REQUIRE(resized);
    for (i = 0; i < 32; ++i) REQUIRE(resized[i] == 0x5a);
    PoolFree(resized);
    buffer = (BYTE *)PoolAlloc(0); REQUIRE(buffer); PoolFree(buffer);
    for (flags = 0; flags < 3; ++flags) {
        DWORD *published;
        memset(&guarded, 0xcc, sizeof(guarded));
        REQUIRE(!AllocPooledBuffer(128, flags ? 0xff : 0, &published, &guarded.record));
        REQUIRE(published && guarded.record.pBuffer == published && !guarded.record.bVxd && !guarded.record.dwToken);
        for (i = 0; i < 128; ++i) REQUIRE(!((BYTE *)published)[i]);
        for (i = 0; i < 3; ++i) REQUIRE(guarded.record.abPad05[i] == 0xcc);
        FreePooledBuffer(&guarded.record); REQUIRE(!guarded.record.pBuffer);
        FreePooledBuffer(&guarded.record);
        REQUIRE(guarded.before == UINT64_C(0xcccccccccccccccc) && guarded.after == UINT64_C(0xcccccccccccccccc));
    }
    memset(&guarded.record, 0xcc, sizeof(guarded.record)); ResetPooledAlloc(&guarded.record);
    REQUIRE(!guarded.record.pBuffer && !guarded.record.bVxd && !guarded.record.dwToken);
    for (i = 0; i < 3; ++i) REQUIRE(guarded.record.abPad05[i] == 0xcc);
    {
        DWORD *published = (DWORD *)&guarded;
        DWORD token = 0x12345678;
        REQUIRE(VxdAllocBuffer(128, &published, &token) == 0xffffffffu);
        REQUIRE(published == (DWORD *)&guarded && token == 0x12345678);
        VxdFreeBuffer(token);
    }
    REQUIRE(GetArchiveBlockPrefixSize() == 8);
    REQUIRE(GetArchiveBlockAddress(&guarded, 9) == (BYTE *)&guarded + 17);
}

static void lifecycle(void)
{
    DWORD before, after;
    unsigned repeat;
    REQUIRE(GetProcessHandleCount(GetCurrentProcess(), &before));
    for (repeat = 0; repeat < 8; ++repeat) {
        MEMORY_BASIC_INFORMATION region;
        BYTE *base;
        SetPoolArenaEnabled(1); InitializePoolArena();
        base = g_pPoolArenaBase;
        REQUIRE(base && g_pPoolArenaLimit == base + 0x600000 && g_pPoolNextAllocCursor == base);
        REQUIRE(g_hLallocVxd == INVALID_HANDLE_VALUE);
        REQUIRE(PoolAlloc(13));
        InitializePoolArena(); REQUIRE(g_pPoolArenaBase == base);
        REQUIRE(VirtualQuery(base, &region, sizeof(region)) == sizeof(region) && region.State == MEM_COMMIT);
        SetPoolArenaEnabled(0); ReleasePoolArena(); /* Ownership outlives the allocation-mode flag. */
        /* The arena is a large heap block, so freeing it returns its pages to the system. */
        REQUIRE(VirtualQuery(base, &region, sizeof(region)) == sizeof(region) && region.State != MEM_COMMIT);
        REQUIRE(!g_pPoolArenaBase && !g_pPoolArenaLimit && !g_pPoolNextAllocCursor);
        REQUIRE(!g_pPoolScratchStart && !g_pPoolRaceMark && !g_pPoolOriginMark && !g_pPoolTouchNextPage);
        SetPoolArenaEnabled(1); REQUIRE(!PoolAlloc(1)); TouchPoolPages();
        RestorePoolScratchMark(); RestorePoolRaceMark(); RewindPoolToBaseMark(); ReleasePoolArena();
    }
    SetPoolArenaEnabled(0); InitializePoolArena(); REQUIRE(!g_pPoolArenaBase); ReleasePoolArena();
    REQUIRE(GetProcessHandleCount(GetCurrentProcess(), &after) && before == after);
}

int main(void)
{
    guarded_arena(); heap_and_records(); lifecycle();
    puts("Native arena alignment, high pointers, guards, overflow, marks, heap records and lifetime checks passed.");
    return 0;
}
