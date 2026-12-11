#include "../compat/upstream_declarations.h"
#include <windows.h>
#include <stdlib.h>
#include <string.h>
extern BYTE *g_pPoolArenaLimit;  // 0x00482318
extern BYTE *g_pPoolNextAllocCursor;      // 0x0048232c
#include "TILESTREAM.H"
extern BYTE *g_pPoolTouchNextPage;   // 0x00482320, second mark seeded from the cursor
extern BYTE *g_pPoolOriginMark; // 0x00482328
extern BYTE *g_pPoolNextAllocCursor, *g_pPoolTouchNextPage, *g_pPoolOriginMark;
// individual frees are suppressed while the arena is enabled.

// GetPoolArenaEnabled @ 0x004148f0 -- no arguments, byte result in AL.
// ShowSplashScreen is the sole caller and saves AL to BL; do not widen this
// into a zero-extended dword return or normalize it into a boolean.
// FUNCTION: ROADRASH 0x004148f0
BYTE GetPoolArenaEnabled(void)
{
    return g_bPoolArenaEnabled;
}

// SetPoolArenaEnabled @ 0x00414900 -- __fastcall(CL = raw enable byte).
// ShowSplashScreen disables arena mode temporarily then restores its saved byte.
// Preserve the byte exactly rather than normalizing it to zero or one.
// FUNCTION: ROADRASH 0x00414900
void __fastcall SetPoolArenaEnabled(BYTE bEnabled)
{
    g_bPoolArenaEnabled = bEnabled;
}

// rounded arena bump allocation or zeroed CRT allocation.

// PoolAlloc @ 0x00414910 -- __fastcall(ECX = byte count), EAX = allocation.
// Called by render templates, archive loads, object/list and pooled-buffer code.
// Arena requests round upward to four bytes; heap requests keep the input size.
// An advanced cursor equal to the limit fails, and failure does NOT rewind it.
// Zero the selected size with memset to reproduce REP STOSD / REP STOSB.
// FUNCTION: ROADRASH 0x00414910
DWORD *__fastcall PoolAlloc(unsigned int nBytes)
{
    BYTE *pAllocation;

    if (g_bPoolArenaEnabled) {
        unsigned int nRemainder = nBytes & 3;
        pAllocation = g_pPoolNextAllocCursor;
        if (nRemainder) {
            nRemainder = 4 - nRemainder;
        }
        nBytes += nRemainder;
        g_pPoolNextAllocCursor += nBytes;
        if (g_pPoolNextAllocCursor >= g_pPoolArenaLimit) {
            pAllocation = 0;
        }
    } else {
        pAllocation = (BYTE *)malloc(nBytes);
    }

    if (pAllocation) {
        memset(pAllocation, 0, nBytes);
    }
    return (DWORD *)pAllocation;
}

// PoolFree @ 0x00414980 -- __fastcall(ECX = allocation).
// Render-resource, pooled-buffer and archive/list teardown paths call this.
// Arena mode is a no-op even for nonnull pointers. Otherwise forward the pointer
// unchecked to the cdecl heap helper; the caller removes its four-byte argument.
// Keep this separate from FreePooledBuffer to preserve its explicit CALL.
// FUNCTION: ROADRASH 0x00414980
void __fastcall PoolFree(void *pAllocation)
{
    if (!g_bPoolArenaEnabled) {
        free(pAllocation);
    }
}

// GetArchiveBlockPrefixSize @ 0x004149a0 -- no arguments, constant dword in EAX.
// LoadPreparedArchive validates archive layout against this eight-byte prefix;
// GetArchiveBlockAddress uses the same size when advancing through blocks.
// FUNCTION: ROADRASH 0x004149a0
DWORD GetArchiveBlockPrefixSize(void)
{
    return 8;
}

// archive address and heap-resizing wrappers.

DWORD GetArchiveBlockPrefixSize(void); // 0x004149a0, returns 8

// GetArchiveBlockAddress @ 0x004149b0 -- __fastcall(ECX = base, EDX = offset).
// The archive preparation callers dereference the returned address. This only
// adds the constant helper result to the two arguments.
// Keep the helper out of this TU so the CALL survives optimization.
// FUNCTION: ROADRASH 0x004149b0
BYTE *__fastcall GetArchiveBlockAddress(const void *pBase, DWORD dwOffset)
{
    return (BYTE *)pBase + dwOffset + GetArchiveBlockPrefixSize();
}

// ResizeHeapBuffer @ 0x004149d0 -- __fastcall(ECX = allocation, EDX = new size).
// The caller at 0x00415766 tests EAX, so the pointer is returned. Forward to
// the original cdecl heap reallocator.
// FUNCTION: ROADRASH 0x004149d0
void *__fastcall ResizeHeapBuffer(void *pAllocation, unsigned int nBytes)
{
    return realloc(pAllocation, nBytes);
}

// base cursor marks for the pool arena.
// Kept separate from POOL.C so MSVC does not inline these helpers into
// its lifecycle wrappers; the retail wrappers reach them by CALL or tail JMP.

extern BYTE *g_pPoolScratchStart;
extern BYTE *g_pPoolRaceMark;

// ReservePoolScratch @ 0x004149e0 -- __fastcall(ECX = byte count).
// InitializeScreenScratchBuffers @ 0x0041e1c0 consumes EAX at 0x0041e1d4, so this
// tail-call wrapper returns the allocation.
// Save the old cursor even when the subsequent allocation fails.
// FUNCTION: ROADRASH 0x004149e0
DWORD *__fastcall ReservePoolScratch(unsigned int nBytes)
{
    g_pPoolScratchStart = g_pPoolNextAllocCursor;
    return PoolAlloc(nBytes);
}

// RestorePoolScratchMark @ 0x004149f0 -- no arguments, declared __cdecl.
// ShutdownSubsystems is the sole caller; restore the saved pointer verbatim.
// FUNCTION: ROADRASH 0x004149f0
void RestorePoolScratchMark(void)
{
    g_pPoolNextAllocCursor = g_pPoolScratchStart;
}

// SavePoolRaceMark @ 0x00414a00 -- no arguments, declared __cdecl.
// Called at 0x004429ae in LoadRace; capture the current arena cursor.
// FUNCTION: ROADRASH 0x00414a00
void SavePoolRaceMark(void)
{
    g_pPoolRaceMark = g_pPoolNextAllocCursor;
}

// RestorePoolRaceMark @ 0x00414a10 -- no arguments, declared __cdecl.
// The teardown call at 0x00442db8 restores the saved race cursor unconditionally.
// FUNCTION: ROADRASH 0x00414a10
void RestorePoolRaceMark(void)
{
    g_pPoolNextAllocCursor = g_pPoolRaceMark;
}

// CapturePoolBaseMarks @ 0x00414a20 -- no arguments; declared __cdecl.
// InitializePoolArena is the sole caller. One cursor load seeds both marks: the
// base mark and TouchPoolPages' cursor.
// FUNCTION: ROADRASH 0x00414a20
void CapturePoolBaseMarks(void)
{
    g_pPoolOriginMark = g_pPoolNextAllocCursor;
    g_pPoolTouchNextPage = g_pPoolNextAllocCursor;
}

// RewindPoolToBaseMark @ 0x00414a30 -- no arguments; declared __cdecl.
// ReleasePoolArena is the sole caller. Restore the cursor verbatim, including
// the original teardown path's rewind to a mark in the just-freed allocation.
// FUNCTION: ROADRASH 0x00414a30
void RewindPoolToBaseMark(void)
{
    g_pPoolNextAllocCursor = g_pPoolOriginMark;
}

// Declaration order keeps retail's compare operand order in VC4 C mode.

// TouchPoolPages @ 0x00414a40 -- __cdecl; reads an arena word before each 4 KB step.
// Retail keeps the otherwise-unused checksum and page reads; volatile preserves
// them, and the sole caller consumes no return value.
// The cursor is allowed to equal the allocation end and wraps only after passing it.
// FUNCTION: ROADRASH 0x00414a40
void TouchPoolPages(void)
{
    int nSteps;
    DWORD dwSum;

    dwSum = 0;
    nSteps = 125;
    do {
        dwSum += *(volatile DWORD *)g_pPoolTouchNextPage;
        g_pPoolTouchNextPage += 0x1000;
        if (g_pPoolNextAllocCursor < g_pPoolTouchNextPage) g_pPoolTouchNextPage = g_pPoolOriginMark;
    } while (--nSteps);
}

// fixed-size arena and legacy VxD lifetime.

// The VxD handle and the arena flag are defined at the end of this file.
extern HANDLE g_hLallocVxd;

extern BYTE *g_pPoolArenaLimit;

extern BYTE *g_pPoolArenaBase;

extern BYTE *g_pPoolTouchNextPage;

extern BYTE *g_pPoolOriginMark;

extern BYTE *g_pPoolNextAllocCursor;

enum { POOL_ARENA_SIZE = 0x600000 };

void CapturePoolBaseMarks(void); // 0x00414a20, no arguments
void RewindPoolToBaseMark(void); // 0x00414a30, no arguments

// InitializePoolArena @ 0x00414a80 -- no arguments; retain the caller's __cdecl
// declaration (zero-argument RET does not distinguish __cdecl from __stdcall).
// WinMain is the sole caller. Allocate the enabled arena, open the legacy VxD
// if needed, then tail-call CapturePoolBaseMarks. The original neither checks
// GlobalAlloc failure nor substitutes another allocator or VxD API.
// FUNCTION: ROADRASH 0x00414a80
void InitializePoolArena(void)
{
    if (g_bPoolArenaEnabled) {
        g_pPoolArenaBase = (BYTE *)GlobalAlloc(GMEM_FIXED, POOL_ARENA_SIZE);
        g_pPoolNextAllocCursor = g_pPoolArenaBase;
        g_pPoolArenaLimit = g_pPoolArenaBase + POOL_ARENA_SIZE;
    }

    if (g_hLallocVxd == INVALID_HANDLE_VALUE) {
        g_hLallocVxd = CreateFile("\\\\.\\Lalloc.VXD", 0, 0, 0,
                                  CREATE_NEW, FILE_FLAG_DELETE_ON_CLOSE, 0);
    }

    CapturePoolBaseMarks();
}

// ReleasePoolArena @ 0x00414ae0 -- no arguments; caller declares __cdecl.
// WinMain is the sole caller. Free the enabled arena and close the VxD, then
// call RewindPoolToBaseMark. Preserve that final rewind even though it restores
// the cursor to the old allocation after the three pointers were cleared.
// The retail body saves/restores EBX and uses CALL, not a tail JMP, at the end.
// FUNCTION: ROADRASH 0x00414ae0
void ReleasePoolArena(void)
{
    if (g_bPoolArenaEnabled) {
        GlobalFree(g_pPoolArenaBase);
        g_pPoolArenaLimit = 0;
        g_pPoolNextAllocCursor = 0;
        g_pPoolArenaBase = 0;
    }

    if (g_hLallocVxd != INVALID_HANDLE_VALUE) {
        CloseHandle(g_hLallocVxd);
        g_hLallocVxd = INVALID_HANDLE_VALUE;
    }

    RewindPoolToBaseMark();
}

// POOL's own block, ahead of the VxD path literal, as in retail: the legacy VxD handle starts
// invalid and arena allocation is on by default.
// GLOBAL: ROADRASH 0x00467834
HANDLE g_hLallocVxd = INVALID_HANDLE_VALUE;
// GLOBAL: ROADRASH 0x00467838
BYTE g_bPoolArenaEnabled = 1;

// Pooled allocation backends and records, 0x00414b40..0x00414c70.
// The allocation core retains native order and all 21 bodies. RSRC.C stays
// separate: its declaration context and archive-list placement are independent.

extern HANDLE g_hLallocVxd; // 0x00467834, VxD handle owned by this file

enum { VXD_ALLOC_BUFFER = 0x52534841, VXD_FREE_BUFFER = 0x52534846 };

// VxdAllocBuffer @ 0x00414b40 -- __fastcall(ECX = size, EDX = output slot,
// stack = token slot), RET 4. AllocPooledBuffer consumes the full EAX status.
// Invalid handle leaves both outputs untouched. API failure clears only the
// buffer after reading GetLastError; success copies the buffer value as token.
// Keep one source-level return and an explicit if/else: an early success return
// changes register assignment and inserts a NOP in the MSVC 4.0 output.
// FUNCTION: ROADRASH 0x00414b40
DWORD __fastcall VxdAllocBuffer(DWORD dwSize, DWORD **ppBuffer, DWORD *pdwToken)
{
    DWORD dwStatus = 0xffffffff;

    if (g_hLallocVxd != INVALID_HANDLE_VALUE) {
        DWORD dwReturned = 0;
        if (DeviceIoControl(g_hLallocVxd, VXD_ALLOC_BUFFER, &dwSize, 4,
                            ppBuffer, 4, &dwReturned, 0)) {
            dwStatus = 0;
            *pdwToken = (DWORD)*ppBuffer;
        } else {
            dwStatus = GetLastError();
            *ppBuffer = 0;
        }
    }
    return dwStatus;
}

// VxdFreeBuffer @ 0x00414bb0 -- __fastcall(ECX = allocation token).
// FreePooledBuffer passes the record's dwToken (+0x08), not its buffer. The binary
// spills ECX for DeviceIoControl's four-byte input and ignores the API result.
// An invalid device handle is a no-op; dwReturned starts zero inside the branch.
// FUNCTION: ROADRASH 0x00414bb0
void __fastcall VxdFreeBuffer(DWORD dwToken)
{
    if (g_hLallocVxd != INVALID_HANDLE_VALUE) {
        DWORD dwReturned = 0;
        DeviceIoControl(g_hLallocVxd, VXD_FREE_BUFFER, &dwToken, 4,
                        0, 0, &dwReturned, 0);
    }
}

#include "POOLEDALLOC.H"

// ResetPooledAlloc @ 0x00414bf0 -- __fastcall(ECX = 12-byte record).
// Called by OpenAndLinkArchive and AllocMafScratchBuffer's zero-flag arm.
// Clear pointer, flag byte and token, but preserve the three padding bytes.
// FUNCTION: ROADRASH 0x00414bf0
void __fastcall ResetPooledAlloc(struct PooledAlloc *pRecord)
{
    pRecord->pBuffer = 0;
    pRecord->bVxd = 0;
    pRecord->dwToken = 0;
}

// release a pooled allocation through its recorded backend.

void __fastcall PoolFree(void *pAllocation); // 0x00414980, ECX = pointer
void __fastcall VxdFreeBuffer(DWORD dwToken); // 0x00414bb0, ECX = VxD token

DWORD __fastcall VxdAllocBuffer(DWORD dwSize, DWORD **ppBuffer, DWORD *pdwToken); // 0x00414b40

// AllocPooledBuffer @ 0x00414c00 -- __fastcall(ECX = size, DL = backend flag,
// stack = output-pointer address, 12-byte allocation record); RET 8.
// MAF, sprite and archive allocation callers consume the output pointer. VxD
// failure falls back to PoolAlloc without clearing the original error status.
// Only the pointer and bVxd are always written; leave the padding untouched.
// FUNCTION: ROADRASH 0x00414c00
DWORD __fastcall AllocPooledBuffer(DWORD dwSize, BYTE bFlags,
                                  DWORD **ppBuffer, struct PooledAlloc *pRecord)
{
    DWORD dwStatus = 0;

    if (bFlags) {
        dwStatus = VxdAllocBuffer(dwSize, ppBuffer, &pRecord->dwToken);
        pRecord->bVxd = (dwStatus == 0);
        if (!pRecord->bVxd) {
            *ppBuffer = PoolAlloc(dwSize);
        }
    } else {
        pRecord->bVxd = 0;
        *ppBuffer = PoolAlloc(dwSize);
    }

    pRecord->pBuffer = *ppBuffer;
    if (!pRecord->pBuffer && !dwStatus) {
        dwStatus = 0xffffffff;
    }
    return dwStatus;
}

// FreePooledBuffer @ 0x00414c70 -- __fastcall(ECX = 12-byte allocation record).
// Called by root/stream/sprite and asset-cache release paths. The opaque record
// has the allocation pointer, the backend flag byte and the VxD token. Inspect only
// that flag byte, not the rest of its dword. A null allocation is a no-op; a live
// one is released through its backend and only the pointer field is cleared.
// The separate return in the VxD arm preserves the retail pair of epilogues.
// FUNCTION: ROADRASH 0x00414c70
void __fastcall FreePooledBuffer(struct PooledAlloc *pRecord)
{
    if (pRecord->pBuffer) {
        if (pRecord->bVxd) {
            VxdFreeBuffer(pRecord->dwToken);
            pRecord->pBuffer = 0;
            return;
        }

        PoolFree(pRecord->pBuffer);
        pRecord->pBuffer = 0;
    }
}
