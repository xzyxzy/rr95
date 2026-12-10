/* Windows native allocator. The game keeps 32-bit byte counts; pointers and
 * alignment are native. VxD allocation belongs to the retained Win32 build. */
#include "pool_native.h"
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

BYTE g_bPoolArenaEnabled = 1;
HANDLE g_hLallocVxd = INVALID_HANDLE_VALUE;
enum { POOL_ARENA_SIZE = 0x600000 };

static int in_arena(const void *pointer)
{
    uintptr_t value = (uintptr_t)pointer, base = (uintptr_t)g_pPoolArenaBase;
    return base && value >= base && value < (uintptr_t)g_pPoolArenaLimit;
}

BYTE GetPoolArenaEnabled(void) { return g_bPoolArenaEnabled; }
void __fastcall SetPoolArenaEnabled(BYTE enabled) { g_bPoolArenaEnabled = enabled; }

DWORD *__fastcall PoolAlloc(unsigned int requested)
{
    size_t bytes = requested, alignment = _Alignof(max_align_t), rounded;
    uintptr_t cursor, start, limit;
    if (!g_bPoolArenaEnabled) return calloc(1, bytes ? bytes : 1);
    cursor = (uintptr_t)g_pPoolNextAllocCursor;
    limit = (uintptr_t)g_pPoolArenaLimit;
    if (!g_pPoolArenaBase || cursor < (uintptr_t)g_pPoolArenaBase || cursor >= limit ||
        cursor > UINTPTR_MAX - (alignment - 1) || bytes > SIZE_MAX - (alignment - 1)) return NULL;
    start = (cursor + alignment - 1) & ~(uintptr_t)(alignment - 1);
    rounded = (bytes + alignment - 1) & ~(alignment - 1);
    /* Retain the exclusive limit, but publish the cursor only after all checks. */
    if (start >= limit || rounded >= limit - start) return NULL;
    g_pPoolNextAllocCursor = (BYTE *)(start + rounded);
    if (rounded) memset((void *)start, 0, rounded);
    return (DWORD *)start;
}

void __fastcall PoolFree(void *allocation)
{
    if (!g_bPoolArenaEnabled && !in_arena(allocation)) free(allocation);
}

DWORD GetArchiveBlockPrefixSize(void) { return 8; }
BYTE *__fastcall GetArchiveBlockAddress(const void *base, DWORD offset)
{
    return (BYTE *)base + (size_t)offset + GetArchiveBlockPrefixSize();
}

void *__fastcall ResizeHeapBuffer(void *allocation, unsigned int bytes)
{
    /* Arena storage has no independently known size and cannot be CRT-reallocated. */
    return in_arena(allocation) ? NULL : realloc(allocation, bytes);
}

DWORD *__fastcall ReservePoolScratch(unsigned int bytes)
{
    g_pPoolScratchStart = g_pPoolNextAllocCursor;
    return PoolAlloc(bytes);
}

static void restore_mark(BYTE *mark)
{
    uintptr_t value = (uintptr_t)mark;
    if (!g_pPoolArenaBase) g_pPoolNextAllocCursor = NULL;
    else if (value >= (uintptr_t)g_pPoolArenaBase && value < (uintptr_t)g_pPoolArenaLimit)
        g_pPoolNextAllocCursor = mark;
}

void RestorePoolScratchMark(void) { restore_mark(g_pPoolScratchStart); }
void SavePoolRaceMark(void) { g_pPoolRaceMark = g_pPoolNextAllocCursor; }
void RestorePoolRaceMark(void) { restore_mark(g_pPoolRaceMark); }
void CapturePoolBaseMarks(void)
{
    g_pPoolOriginMark = g_pPoolTouchNextPage = g_pPoolNextAllocCursor;
}
void RewindPoolToBaseMark(void) { restore_mark(g_pPoolOriginMark); }

void TouchPoolPages(void)
{
    uintptr_t begin = (uintptr_t)g_pPoolOriginMark, end = (uintptr_t)g_pPoolNextAllocCursor;
    uintptr_t touch = (uintptr_t)g_pPoolTouchNextPage;
    volatile DWORD checksum = 0;
    unsigned step;
    if (!g_pPoolArenaBase || begin < (uintptr_t)g_pPoolArenaBase ||
        end > (uintptr_t)g_pPoolArenaLimit || end < begin || end - begin < sizeof(DWORD)) return;
    for (step = 0; step < 125; ++step) {
        if (touch < begin || touch > end - sizeof(DWORD)) touch = begin;
        checksum += *(volatile DWORD *)touch;
        touch = end - touch <= 0x1000 ? begin : touch + 0x1000;
    }
    (void)checksum;
    g_pPoolTouchNextPage = (BYTE *)touch;
}

void InitializePoolArena(void)
{
    if (g_bPoolArenaEnabled && !g_pPoolArenaBase) {
        g_pPoolArenaBase = (BYTE *)GlobalAlloc(GMEM_FIXED, POOL_ARENA_SIZE);
        g_pPoolArenaLimit = g_pPoolArenaBase ? g_pPoolArenaBase + POOL_ARENA_SIZE : NULL;
        g_pPoolNextAllocCursor = g_pPoolArenaBase;
    }
    g_hLallocVxd = INVALID_HANDLE_VALUE;
    CapturePoolBaseMarks();
}

void ReleasePoolArena(void)
{
    if (g_pPoolArenaBase) GlobalFree(g_pPoolArenaBase);
    g_pPoolArenaBase = g_pPoolArenaLimit = g_pPoolNextAllocCursor = NULL;
    g_pPoolTouchNextPage = g_pPoolOriginMark = g_pPoolScratchStart = g_pPoolRaceMark = NULL;
    g_hLallocVxd = INVALID_HANDLE_VALUE;
}

DWORD __fastcall VxdAllocBuffer(DWORD size, DWORD **buffer, DWORD *token)
{
    (void)size; (void)buffer; (void)token;
    return 0xffffffffu;
}
void __fastcall VxdFreeBuffer(DWORD token) { (void)token; }

void __fastcall ResetPooledAlloc(struct PooledAlloc *record)
{
    record->pBuffer = NULL;
    record->bVxd = 0;
    record->dwToken = 0;
}

DWORD __fastcall AllocPooledBuffer(DWORD size, BYTE flags, DWORD **buffer, struct PooledAlloc *record)
{
    (void)flags;
    ResetPooledAlloc(record);
    record->pBuffer = *buffer = PoolAlloc(size);
    return *buffer ? 0 : 0xffffffffu;
}

void __fastcall FreePooledBuffer(struct PooledAlloc *record)
{
    if (record->pBuffer) PoolFree(record->pBuffer);
    record->pBuffer = NULL;
}
