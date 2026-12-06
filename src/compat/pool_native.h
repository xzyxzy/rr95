#ifndef RR95_COMPAT_POOL_NATIVE_H
#define RR95_COMPAT_POOL_NATIVE_H

#include <windows.h>
#include "../game/POOLEDALLOC.H"

#ifdef __cplusplus
extern "C" {
#endif
extern BYTE g_bPoolArenaEnabled;
extern HANDLE g_hLallocVxd;
extern BYTE *g_pPoolArenaBase, *g_pPoolArenaLimit, *g_pPoolNextAllocCursor;
extern BYTE *g_pPoolTouchNextPage, *g_pPoolOriginMark, *g_pPoolScratchStart, *g_pPoolRaceMark;
BYTE GetPoolArenaEnabled(void);
void __fastcall SetPoolArenaEnabled(BYTE enabled);
DWORD *__fastcall PoolAlloc(unsigned int bytes);
void __fastcall PoolFree(void *allocation);
DWORD GetArchiveBlockPrefixSize(void);
BYTE *__fastcall GetArchiveBlockAddress(const void *base, DWORD offset);
void *__fastcall ResizeHeapBuffer(void *allocation, unsigned int bytes);
DWORD *__fastcall ReservePoolScratch(unsigned int bytes);
void RestorePoolScratchMark(void);
void SavePoolRaceMark(void);
void RestorePoolRaceMark(void);
void CapturePoolBaseMarks(void);
void RewindPoolToBaseMark(void);
void TouchPoolPages(void);
void InitializePoolArena(void);
void ReleasePoolArena(void);
DWORD __fastcall VxdAllocBuffer(DWORD size, DWORD **buffer, DWORD *token);
void __fastcall VxdFreeBuffer(DWORD token);
void __fastcall ResetPooledAlloc(struct PooledAlloc *record);
DWORD __fastcall AllocPooledBuffer(DWORD size, BYTE flags, DWORD **buffer, struct PooledAlloc *record);
void __fastcall FreePooledBuffer(struct PooledAlloc *record);
#ifdef __cplusplus
}
#endif
#endif
