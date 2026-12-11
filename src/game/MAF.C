#if defined(_WIN64)
#include "../compat/maf_runtime_native.h"
#include "../compat/pglc_native.h"
#endif
#include "../compat/maf_family_bridge.h"
#include "../compat/lan_adapter_bridge.h"
#include "../compat/far_texture_colors_bridge.h"
#include "../compat/mip_dimensions.h"
#include "../compat/upstream_declarations.h"
#include <windows.h>

// MAF's lock helpers @ 0x0044a1a0..0x0044a1c0, formerly at OBJQUERY's tail.
// All seven acquire and nineteen release call sites in retail belong to MAF.
// These are the original bodies, not wrappers; the native link places them
// immediately before the rest of the module.
// The compare/store operations are not atomic. Preserve their zero-value return
// behavior as well as the bank/loader callers' usual lock value 1.

// TryAcquireMafLock @ 0x0044a1a0 -- __fastcall(ECX = dword address, EDX = desired value).
// FUNCTION: ROADRASH 0x0044a1a0
DWORD __fastcall TryAcquireMafLock(DWORD *pValue, DWORD dwValue)
{
    int nValue = dwValue;
    if (*pValue == dwValue) return dwValue == 0;
    *pValue = nValue;
    return nValue;
}

// ReleaseMafLock @ 0x0044a1c0 -- __fastcall(ECX = dword address); EAX = 0.
// FUNCTION: ROADRASH 0x0044a1c0
int __fastcall ReleaseMafLock(DWORD *pValue)
{
    *pValue = 0;
    return 0;
}

// the family resource archive: chunk relocation and image fixups, the archive and its streams,
// cel selection, the loader thread, bank lookups and requests.
#include <process.h>
#include "MAFSTREAM.H"
#include "DYNFRAME.H"
#include "POOLEDALLOC.H"

#include "ANIMREC.H"

// The RRFD chunk inside an RRAN shape, at AnimShape's adwFramesHead: its head, then the frames.
struct RrfdChunk {
    DWORD dwTag;                   // 0x000
    int nSize;                     // 0x004
    struct ShapeFrame aFrames[1];  // 0x008
};

extern DWORD g_adwReciprocalTable[1024];

// Only RENDERNODE.H's two PGLC records: its enum and prototypes would add declarations ahead of the fixups.
#include "RENDERNODE.H"
#include "RENDERREC.H"

// The layout flags RENDERNODE.H's enum names, with the grid type it leaves unnamed. In a header of their
// own they move FixupMipImagePointers.
#define RESOURCE_TYPE_MASK 0x03
#define RESOURCE_GRID 0
#define RESOURCE_MIPMAP 1
#define RESOURCE_HEIGHT_LOD 0x20
#define RESOURCE_LOG_DIMENSIONS 0x40

// Until relocated, dwNode and dwPlut are offsets from dwPlut's own place, and dwPreamble and the image
// offsets from dwNode's; a grid's cell table holds its row tables' offsets from the chunk's start.
#define PGLC_NODE_BASE FIELD_OFFSET(struct PglcResource, dwPlut)
#define PGLC_DATA_BASE FIELD_OFFSET(struct PglcResource, dwNode)

void __fastcall FixupPackedImagePointers(DWORD *pData);  // 0x0040b7b0
void __fastcall MaskTo16Bit(struct ShapeFrame *pFrame); // 0x0040b7e0

// FixupRelativePointers @ 0x0044a1d0 -- __fastcall(ECX = chunk base).
// The first high-byte-tagged dword terminates the offset list.
// FUNCTION: ROADRASH 0x0044a1d0
#if !defined(_WIN64)
int __fastcall FixupRelativePointers(DWORD *pChunk)
{
    DWORD *pOffset = pChunk + 1;
    while (!(*pOffset & 0xff000000)) {
        *pOffset += (DWORD)pChunk;
        ++pOffset;
    }
    return 0;
}

// FixupDataPointers @ 0x0044a200 -- __fastcall(ECX = RRAN chunk).
// The nested pixel fixup is FixupPackedImagePointers @ 0x0040b7b0.
// FUNCTION: ROADRASH 0x0044a200
void __fastcall FixupDataPointers(struct AnimShape *pChunk)
{
    DWORD *pOffset;
    struct ShapeFrame *pFrame;
    struct RrfdChunk *pFrameChunk;
    int nCount;
    int nRemaining;
    DWORD *pData;
    pOffset = (DWORD *)&pChunk->pFrameInfo;
    // The palette becomes the dwPlut of the cel chunk's render node template: the template is 12 bytes
    // in and its dwPlut 12 more. Each path sets up the records and the palette: one copy after
    // the join moves pFrameInfo's address from ECX to EDX.
    if (!(*pOffset & 0xff000000)) {
        do {
            *pOffset += (DWORD)pChunk;
            ++pOffset;
        } while (!(*pOffset & 0xff000000));
        pFrame = pChunk->aFrames;
        pFrameChunk = (struct RrfdChunk *)pChunk->adwFramesHead;
        *(DWORD *)(pChunk->pCelChunk + 24) = (DWORD)(pChunk->pPlutChunk + 12);
    } else {
        pFrame = pChunk->aFrames;
        pFrameChunk = (struct RrfdChunk *)pChunk->adwFramesHead;
        *(DWORD *)(pChunk->pCelChunk + 24) = (DWORD)(pChunk->pPlutChunk + 12);
    }
    pData = (DWORD *)pChunk->pFrameInfo;
    nCount = pData[SHAPE_INFO_FRAME_COUNT];
    if (nCount) {
        // Not copied from nCount: pData has to outlive the count's load to take ECX. The cast
        // keeps the two loads apart.
        nRemaining = ((int *)pData)[SHAPE_INFO_FRAME_COUNT];
        do {
            DWORD *pNext;
            if (pFrame->pNode) {
                *(DWORD *)&pFrame->pNode += (DWORD)pChunk;
            }
            if (pFrame->pSource) {
                *(DWORD *)&pFrame->pSource += (DWORD)pChunk;
                pFrame->pSource += 2;
            }
            pNext = (DWORD *)&pFrame->pAnchor;
            if (*pNext) {
                *pNext += (DWORD)pChunk;
            }
            ++pNext;
            if (*pNext) {
                *pNext += (DWORD)pChunk;
            }
            FixupPackedImagePointers(pFrame->pSource);
            MaskTo16Bit(pFrame);
            ++pFrame;
        } while (--nRemaining);
    }
    pData = pFrameChunk->aFrames[0].pSource;
    if (nCount == 3) {
        if (*pData != DYNAMIC_FRAME_MAGIC) {
            pFrameChunk->aFrames[0].pSource = pFrameChunk->aFrames[1].pSource = pFrameChunk->aFrames[2].pSource;
            return;
        }
        if (((struct DynamicFrame *)pData)->dwFlags & 1) {
            pFrameChunk->aFrames[1].pSource = pData;
            pFrameChunk->aFrames[2].pSource = pData;
            return;
        }
    } else if (*pData == DYNAMIC_FRAME_MAGIC) {
        pData = &((struct DynamicFrame *)pData)->dwFlags;
        if (*pData & 1) {
            *pData |= 1;
            pFrameChunk->aFrames[2].pSource = pFrameChunk->aFrames[1].pSource = pFrameChunk->aFrames[0].pSource;
            ((struct DynamicFrame *)pFrameChunk->aFrames[3].pSource)->dwFlags |= 1;
            pFrameChunk->aFrames[5].pSource = pFrameChunk->aFrames[4].pSource = pFrameChunk->aFrames[3].pSource;
            ((struct DynamicFrame *)pFrameChunk->aFrames[6].pSource)->dwFlags |= 1;
            pFrameChunk->aFrames[8].pSource = pFrameChunk->aFrames[7].pSource = pFrameChunk->aFrames[6].pSource;
            ((struct DynamicFrame *)pFrameChunk->aFrames[9].pSource)->dwFlags |= 1;
            pFrameChunk->aFrames[11].pSource = pFrameChunk->aFrames[10].pSource = pFrameChunk->aFrames[9].pSource;
        }
    }
}
#endif

// Scratch-buffer pointer, size and record; all zero in the retail image.
extern DWORD *g_pMafScratchBuffer;
extern DWORD g_dwMafMaxScratchSize;
extern struct PooledAlloc g_aMafScratchAlloc;
extern DWORD g_dwMafArchiveMode;
// Image byte 1 prefers VxD allocation with PoolAlloc fallback. The definition
// now follows game state in GAMEFREE.C at its retail address.
extern BYTE g_bPreferVxdAllocation;
extern DWORD g_dwMafFamilyChunkCount;
extern struct MafBank *g_pMafRootFamily;
extern struct PooledAlloc g_aMafRootFamilyBufferAlloc;
extern void *g_pFamiliesArchive;
extern struct ResidencyChunk *g_pMafStreamConfig;
extern unsigned g_dwMafLoaderThreadId;
extern DWORD g_dwMafRequestWrite;
extern DWORD g_dwMafRequestRead;
extern DWORD g_adwMafBankSize[MAF_STREAM_BANKS];
extern DWORD g_adwMafBankLock[MAF_STREAM_BANKS];
extern DWORD g_dwMafLoaderLock;
extern int g_anMafBankFamily[MAF_STREAM_BANKS];
extern void *g_pMafStreamBank[MAF_STREAM_BANKS];
extern struct PooledAlloc g_aMafBankAlloc[MAF_STREAM_BANKS];
extern HANDLE g_hMafLoaderEvent;
extern BYTE g_bMafLoaderRunning;
extern int g_nMafStreamCount;
// Loader thread; ShutdownRace waits on it after the run flag drops.
extern HANDLE g_hMafLoaderThread;

#include "MAFREQ.H"
void LoadRootMafFamily(void);                                        // 0x0044a380
void ReleaseRootMafFamily(void);                                     // 0x0044a490
void ReleaseFamiliesArchive(void);                                   // 0x0044a4b0
void ReleaseMafScratchBuffer(void);                                  // 0x0044a640
DWORD LoadFamiliesArchive(void);                             // 0x0044a3d0, mode in EAX
DWORD *__fastcall GetFamilyChunkHeader(int nFamily);         // 0x00415ad0
DWORD *__fastcall RelocateResourceChunkTree(DWORD *pChunk);  // 0x0044aa80

// GetMafScratchBuffer @ 0x0044a350 -- no arguments; EAX = scratch pointer.
// ExplodeAssetBlockIntoBuffer uses this for archive-block staging before
// copying or decompressing the payload.
// FUNCTION: ROADRASH 0x0044a350
DWORD *GetMafScratchBuffer(void)
{
    return g_pMafScratchBuffer;
}

// InitializeMafArchive @ 0x0044a360 -- no arguments; declared __cdecl.
// SetupRaceEnvironment is the sole caller. Store the loader's mode and
// tail-jump to LoadRootMafFamily only for a nonzero mode; zero returns directly.
// FUNCTION: ROADRASH 0x0044a360
void InitializeMafArchive(void)
{
    g_dwMafArchiveMode = LoadFamiliesArchive();
    if (g_dwMafArchiveMode) {
        LoadRootMafFamily();
    }
}

// LoadRootMafFamily @ 0x0044a380 -- no arguments, declared __cdecl.
// Called by InitializeMafArchive and InitializeMafStreams. Header dereference
// is unchecked. Test the published buffer, ignore loader status and reload the
// global after loading; relocation is a tail call and its return is NOT stored.
// FUNCTION: ROADRASH 0x0044a380
void LoadRootMafFamily(void)
{
#if defined(_WIN64)
    rr95_maf_load_root(); return;
#endif
    DWORD *pHeader = GetFamilyChunkHeader(g_dwMafFamilyChunkCount);

    AllocPooledBuffer(*pHeader, g_bPreferVxdAllocation, (DWORD **)&g_pMafRootFamily, &g_aMafRootFamilyBufferAlloc);
    if (g_pMafRootFamily) {
        LoadMafFamilyChunk(g_dwMafFamilyChunkCount, (DWORD **)&g_pMafRootFamily);
        rr95_far_texture_colors_begin(g_dwMafFamilyChunkCount, g_pMafRootFamily); RelocateResourceChunkTree((DWORD *)g_pMafRootFamily); rr95_far_texture_colors_family(g_dwMafFamilyChunkCount);
    }
}

// LoadFamiliesArchive @ 0x0044a3d0 reads these byte switches from GAMEFREE.C.
extern BYTE g_bMapFamiliesArchive, g_bReadWholeFamiliesArchive;

// LoadFamiliesArchive passes the Families literal pooled in GAMEFREE.C.
char *__fastcall BuildAssetPath(const char *pszDirectory, const char *pszName,
                                const char *pszExtension); // 0x00443380
void *__fastcall LoadIndexedArchive(const char *pszPath, int nMode,
                                    char bPreferVxd, DWORD *pdwCount); // 0x00414ca0
int __fastcall ReleaseGameResources(int nCode); // 0x00448080

// LoadFamiliesArchive @ 0x0044a3d0 -- no arguments, EAX = selected mode (0..2).
// InitializeMafArchive is the caller. Failure in a nonzero mode retries mode 0;
// publish the resulting archive node and entry count separately from the mode.
// Calls to ReleaseGameResources are retained as ordinary calls, not noreturn.
// FUNCTION: ROADRASH 0x0044a3d0
DWORD LoadFamiliesArchive(void)
{
    const char *pszPath = BuildAssetPath("Data/", "Families", ".RSC");
    DWORD dwMode;

    if (g_bMapFamiliesArchive) {
        dwMode = 1;
    } else {
        dwMode = g_bReadWholeFamiliesArchive ? 2 : 0;
    }
    if (!pszPath) {
        ReleaseGameResources(-1);
    }

    g_pFamiliesArchive = LoadIndexedArchive(pszPath, dwMode,
                                           g_bPreferVxdAllocation, &g_dwMafFamilyChunkCount);
    if (!g_pFamiliesArchive && dwMode) {
        dwMode = 0;
        g_pFamiliesArchive = LoadIndexedArchive(pszPath, 0,
                                               g_bPreferVxdAllocation, &g_dwMafFamilyChunkCount);
    }
    if (!g_pFamiliesArchive) {
        ReleaseGameResources(-1);
    }
    return dwMode;
}

// ShutdownMafArchive @ 0x0044a470 -- no arguments, declared __cdecl.
// ShutdownRaceState is the sole caller. Nonzero archive mode releases the root
// family, then every path tail-calls release of the Families archive node.
// FUNCTION: ROADRASH 0x0044a470
void ShutdownMafArchive(void)
{
#if defined(_WIN64)
    rr95_maf_shutdown_streams(); rr95_maf_release_root(); ReleaseFamiliesArchive(); return;
#endif
    if (g_dwMafArchiveMode) {
        ReleaseRootMafFamily();
    }
    ReleaseFamiliesArchive();
}

// ReleaseRootMafFamily @ 0x0044a490 -- no arguments, declared __cdecl.
// Reached by ShutdownMafArchive and ShutdownMafStreams with different mode
// guards. Always free the pooled record, then clear the published root pointer.
// FUNCTION: ROADRASH 0x0044a490
void ReleaseRootMafFamily(void)
{
#if defined(_WIN64)
    rr95_maf_release_root(); return;
#endif
    FreePooledBuffer(&g_aMafRootFamilyBufferAlloc);
    g_pMafRootFamily = 0;
}

// ReleaseFamiliesArchive @ 0x0044a4b0 -- no arguments, declared __cdecl.
// ShutdownMafArchive is the sole caller. A nonnull cache is released through
// the original FreeAssetCache thunk; clear the pointer regardless of its status.
// FUNCTION: ROADRASH 0x0044a4b0
void ReleaseFamiliesArchive(void)
{
    if (g_pFamiliesArchive) {
        FreeAssetCache(g_pFamiliesArchive);
        g_pFamiliesArchive = 0;
    }
}

#include "TRACKREC.H"

// InitializeMafStreams @ 0x0044a4d0 -- __fastcall(ECX = the root node's RRSM chunk).
// Takes the stream count, capped at four, allocates one bank
// per stream (stopping silently at the first failure), loads the root family
// outside archive mode and starts the loader thread.
// FUNCTION: ROADRASH 0x0044a4d0
void __fastcall InitializeMafStreams(struct ResidencyChunk *pCourse)
{
#if defined(_WIN64)
    rr95_maf_init_streams(pCourse); return;
#endif
    int i;

    g_dwMafRequestWrite = 0;
    g_dwMafRequestRead = 0;
    g_pMafStreamConfig = pCourse;
    g_nMafStreamCount = pCourse->bStreamCount;
    if (g_nMafStreamCount > MAF_STREAM_BANKS) {
        g_nMafStreamCount = MAF_STREAM_BANKS;
    }
    ReleaseMafLock(&g_dwMafLoaderLock);
    for (i = 0; i < g_nMafStreamCount; i++) {
        g_anMafBankFamily[i] = -1;
        ReleaseMafLock(&g_adwMafBankLock[i]);
        AllocPooledBuffer(g_adwMafBankSize[i], g_bPreferVxdAllocation,
                          (DWORD **)&g_pMafStreamBank[i], &g_aMafBankAlloc[i]);
        if (!g_pMafStreamBank[i]) {
            return;
        }
        *(BYTE *)g_pMafStreamBank[i] = 0;
    }
    if (!g_dwMafArchiveMode) {
        // Retail recomputes the mode test for the argument, which is always 1 here.
        AllocMafScratchBuffer((char)(g_dwMafArchiveMode == 0));
        LoadRootMafFamily();
    }
    g_hMafLoaderThread = (HANDLE)_beginthreadex(0, 0, MafStreamThread, 0, 0, &g_dwMafLoaderThreadId);
}

// AllocMafScratchBuffer @ 0x0044a5a0 -- __fastcall(CL = allocate flag).
// InitializeMafStreams is the sole caller. Its nonzero flag selects allocation;
// zero tail-calls record reset without clearing the separately published pointer.
// FUNCTION: ROADRASH 0x0044a5a0
void __fastcall AllocMafScratchBuffer(char bAllocate)
{
    if (bAllocate) {
        AllocPooledBuffer(g_dwMafMaxScratchSize, g_bPreferVxdAllocation,
                          &g_pMafScratchBuffer, &g_aMafScratchAlloc);
    } else {
        ResetPooledAlloc(&g_aMafScratchAlloc);
    }
}

// ShutdownMafStreams @ 0x0044a5d0 -- no arguments, declared __cdecl.
// Drops the loader's run flag and wakes it, frees every bank record and clears
// its published pointer; only in archive mode zero are the root family and
// the scratch buffer released, both inside the one guard.
// FUNCTION: ROADRASH 0x0044a5d0
void ShutdownMafStreams(void)
{
#if defined(_WIN64)
    rr95_maf_shutdown_streams(); return;
#endif
    int i;

    g_bMafLoaderRunning = 0;
    SetEvent(g_hMafLoaderEvent);
    for (i = 0; i < g_nMafStreamCount; i++) {
        FreePooledBuffer(&g_aMafBankAlloc[i]);
        g_pMafStreamBank[i] = 0;
    }
    if (!g_dwMafArchiveMode) {
        ReleaseRootMafFamily();
        ReleaseMafScratchBuffer();
    }
}

// ReleaseMafScratchBuffer @ 0x0044a640 -- no arguments, declared __cdecl.
// ShutdownMafStreams is the sole caller. Free the record even when empty, then
// clear the published scratch pointer regardless of the release helper result.
// FUNCTION: ROADRASH 0x0044a640
void ReleaseMafScratchBuffer(void)
{
    FreePooledBuffer(&g_aMafScratchAlloc);
    g_pMafScratchBuffer = 0;
}

extern BYTE g_abFloorLog2[257];

// FixupGridImagePointers @ 0x0044a660 -- __fastcall(ECX = PGLC resource), a grid of cells.
// Inclusive byte bounds enumerate rows and columns; all offsets are byte offsets.
// FUNCTION: ROADRASH 0x0044a660
void __fastcall FixupGridImagePointers(struct PglcResource *pChunk)
{
#if defined(_WIN64)
    (void)pChunk;
#else
    int nColumnOffset;
    int nWidth;
    unsigned int nColumn;
    DWORD dwPayload;
    unsigned int nRow;
    struct RenderNode *pNode;
    int nHeight;
    struct PglcLayout *pLayout;
    DWORD dwBase = (DWORD)pChunk;
    unsigned int nIndex;
    DWORD *pOffset;
    pNode = (struct RenderNode *)(pChunk->dwNode + dwBase + PGLC_NODE_BASE);
    pLayout = &pChunk->layout;
    pChunk->dwPlut = (DWORD)((BYTE *)pChunk + pChunk->dwPlut + PGLC_NODE_BASE);
    pChunk->dwNode = (DWORD)pNode;
    // PGLC_DATA_BASE, spelled as the end of dwSize: as pChunk + PGLC_DATA_BASE it moves
    // FixupGridImagePointers off retail's code.
    dwPayload = (DWORD)&pChunk->dwSize + 4;
    pChunk->dwPreamble += dwPayload;
    pOffset = (DWORD *)pChunk + pLayout->bCellTableIndex;
    nIndex = 0;
    do {
        *pOffset += dwBase;
        ++pOffset;
        ++nIndex;
    } while (nIndex <= pLayout->bLastRow);
    pNode->dwPlut = pChunk->dwPlut;
    nWidth = 1 << pLayout->bLogWidth;
    nColumn = 0;
    nColumnOffset = 0;
    do {
        nHeight = 1 << pLayout->bLogHeight;
        for (nRow = 0; nRow <= pLayout->bLastRow; ++nRow) {
            DWORD dwTable = ((DWORD *)pChunk)[pLayout->bCellTableIndex + nRow];
            DWORD *pData;
            pData = (DWORD *)(*(DWORD *)(nColumnOffset + dwTable) + dwPayload);
            *(DWORD *)(nColumnOffset + dwTable) = (DWORD)pData;
            pNode->pSource = pData;
            FixupPackedImagePointers(pData); rr95_far_texture_colors_image(pData);
            pNode->nWidth = g_adwReciprocalTable[nWidth];
            pNode->nHeight = g_adwReciprocalTable[nHeight];
            nHeight *= 2;
        }
        nWidth *= 2;
        nColumnOffset += 4;
        ++nColumn;
    } while (nColumn <= pLayout->bLastColumn);
#endif
}

// FixupMipImagePointers @ 0x0044a760 -- __fastcall(ECX = PGLC resource), a mipmap.
// RESOURCE_LOG_DIMENSIONS selects exponents instead of literal dimensions in the byte pairs.
// FUNCTION: ROADRASH 0x0044a760
void __fastcall FixupMipImagePointers(struct PglcResource *pChunk)
{
#if defined(_WIN64)
    (void)pChunk;
#else
    struct RenderNode *pNode;
    DWORD dwPlutOffset;
    struct PglcLayout *pLayout;
    BYTE *pDimensions;
    unsigned int nLevel;
    DWORD dwBase;
    pLayout = &pChunk->layout;
    pNode = (struct RenderNode *)((BYTE *)pChunk + pChunk->dwNode + PGLC_NODE_BASE);
    pChunk->dwNode = (DWORD)pNode;
    dwPlutOffset = pChunk->dwPlut;
    pChunk->dwPlut = (DWORD)((BYTE *)pChunk + dwPlutOffset + PGLC_NODE_BASE);
    dwBase = (DWORD)pChunk + PGLC_DATA_BASE;
    pChunk->dwPreamble += dwBase;
    // Computed again from the saved offset: read back from pChunk->dwPlut, the plut lea swaps its operands.
    pNode->dwPlut = (DWORD)((BYTE *)pChunk + dwPlutOffset + PGLC_NODE_BASE);
    pDimensions = (BYTE *)((DWORD *)pChunk + pLayout->bSizeIndex);
    for (nLevel = 0; nLevel <= pLayout->bLastColumn; ++nLevel) {
        // nWidth ahead of nHeight: the other order moves this loop off retail's registers.
        unsigned int nWidth;
        unsigned int nHeight;
        DWORD *pTable = (DWORD *)pChunk + pLayout->bCellTableIndex;
        DWORD *pData = (DWORD *)(pTable[nLevel] + dwBase);
        if (pLayout->bFlags & RESOURCE_LOG_DIMENSIONS) {
            nHeight = rr95_mip_extent(pDimensions[1], pData, 1);
            nWidth = rr95_mip_extent(pDimensions[0], pData, 0);
        } else {
            nHeight = pDimensions[1];
            nWidth = pDimensions[0];
        }
        pTable[nLevel] = (DWORD)pData;
        pNode->pSource = pData;
        FixupPackedImagePointers(pData); rr95_far_texture_colors_image(pData);
        pNode->nWidth = g_adwReciprocalTable[nWidth];
        pNode->nHeight = g_adwReciprocalTable[nHeight];
        pDimensions += 2;
    }
#endif
}

// DispatchImageFixup @ 0x0044a840 -- __fastcall(ECX = PGLC resource).
// FUNCTION: ROADRASH 0x0044a840
void __fastcall DispatchImageFixup(struct PglcResource *pChunk)
{
    switch (pChunk->layout.bFlags & RESOURCE_TYPE_MASK) {
    case RESOURCE_GRID: FixupGridImagePointers(pChunk); return;
    case RESOURCE_MIPMAP: FixupMipImagePointers(pChunk); return;
    }
}

// LoadTaggedChunkIntoBuffer @ 0x00415550 -- __fastcall(ECX = tag, EDX = family,
// stack = output-pointer address), RET 4. Returns the published buffer or null.
DWORD *__fastcall LoadTaggedChunkIntoBuffer(DWORD dwTag, int nFamily, DWORD **ppBuffer);

enum { CHUNK_TAG_FAM = 0x46414d20 }; // Binary tag order: "FAM ".

// LoadMafFamilyChunk @ 0x0044a860 -- __fastcall(ECX = family, EDX = output slot).
// Called by LoadRootMafFamily and MafStreamLoad @ 0x0044aba0, which consumes EAX at
// 0x0044abc4: the loader returns the buffer at 0x004155f9 and this passes it on.
// FUNCTION: ROADRASH 0x0044a860
DWORD *__fastcall LoadMafFamilyChunk(int nFamily, DWORD **ppBuffer)
{
    return LoadTaggedChunkIntoBuffer(CHUNK_TAG_FAM, nFamily, ppBuffer);
}

struct RenderNode *__fastcall SelectSpriteMipLevel(struct PglcResource *pResource, int nWidth, int nHeight);
struct RenderNode *__fastcall SelectSpriteGridCell(struct PglcResource *pResource, int nWidth, int nHeight);

// PrepareResourceNode @ 0x0044a870 -- __fastcall(ECX = PGLC resource, EDX = width), height on stack.
// Type zero selects a row/column; type one selects a mip. Other types are rejected.
// FUNCTION: ROADRASH 0x0044a870
struct RenderNode *__fastcall PrepareResourceNode(struct PglcResource *pResource, int nWidth, int nHeight)
{
#if defined(_WIN64)
    return rr95_pglc_prepare(pResource, nWidth, nHeight);
#else
    struct PglcLayout *pLayout;

    if (!pResource) return 0;
    pLayout = &pResource->layout;
    if (pResource->dwMagic != RESOURCE_MAGIC) return 0;
    switch (pLayout->bFlags & RESOURCE_TYPE_MASK) {
    case 0: return SelectSpriteGridCell(pResource, nWidth, nHeight);
    case RESOURCE_MIPMAP: return SelectSpriteMipLevel(pResource, nWidth, nHeight);
    default: return 0;
    }
#endif
}

// SelectSpriteMipLevel @ 0x0044a8c0 -- __fastcall(ECX = resource, EDX = 16.16 width), height on stack.
// The table's alternating width/height bytes are thresholds and the selected dimensions.
// FUNCTION: ROADRASH 0x0044a8c0
struct RenderNode *__fastcall SelectSpriteMipLevel(struct PglcResource *pResource, int nWidth, int nHeight)
{
#if defined(_WIN64)
    return rr95_pglc_select_mip(pResource, nWidth, nHeight);
#else
    struct PglcLayout *pLayout;
    BYTE *pDimensions;
    BYTE bLog;
    int bHeight, nMetric, nLevel;
    struct RenderNode *pNode;

    if (!pResource) return 0;
    pLayout = &pResource->layout;
    pDimensions = (BYTE *)pResource + pLayout->bSizeIndex * 4;
    *(BYTE *)&bHeight = pLayout->bFlags & RESOURCE_HEIGHT_LOD;
    if (*(BYTE *)&bHeight) {
        nMetric = nHeight >> 16;
        ++pDimensions;
    } else nMetric = nWidth >> 16;
    bLog = pLayout->bFlags & RESOURCE_LOG_DIMENSIONS;
    if (bLog) nMetric = nMetric <= 0 ? 0 : nMetric < 256 ? g_abFloorLog2[nMetric] : 8;
    nLevel = pLayout->bLastColumn;
    pDimensions += nLevel * 2;
    while (nLevel > 0 && pDimensions[0] > nMetric) { pDimensions -= 2; --nLevel; }
    if (*(BYTE *)&bHeight) --pDimensions;
    pNode = (struct RenderNode *)pResource->dwNode; pNode->pSource = ((DWORD **)pResource)[pLayout->bCellTableIndex + nLevel];
    if (bLog) {
        pNode->nWidth = g_adwReciprocalTable[rr95_mip_extent(pDimensions[0], pNode->pSource, 0)];
        pNode->nHeight = g_adwReciprocalTable[rr95_mip_extent(pDimensions[1], pNode->pSource, 1)];
    } else {
        pNode->nWidth = g_adwReciprocalTable[pDimensions[0]];
        pNode->nHeight = g_adwReciprocalTable[pDimensions[1]];
    }
    pNode->dwPlut = pResource->dwPlut;
    return pNode;
#endif
}

// BindFirstSpriteCell @ 0x0044a9b0 -- __fastcall(ECX = optional resource).
// Binds the resource's first sprite cell and its dimension encodings.
// FUNCTION: ROADRASH 0x0044a9b0
struct RenderNode *__fastcall BindFirstSpriteCell(struct PglcResource *pResource)
{
#if defined(_WIN64)
    return rr95_pglc_first_cell(pResource);
#else
    struct RenderNode *pNode;
    struct PglcLayout *pLayout;

    if (!pResource) return 0;
    pLayout = &pResource->layout;
    pNode = (struct RenderNode *)pResource->dwNode;
    pNode->pSource = *((DWORD ***)pResource)[pLayout->bCellTableIndex];
    pNode->dwPlut = pResource->dwPlut;
    pNode->nWidth = g_adwReciprocalTable[1U << pLayout->bLogWidth];
    pNode->nHeight = g_adwReciprocalTable[1U << pLayout->bLogHeight];
    return pNode;
#endif
}

// SelectSpriteGridCell @ 0x0044aa10 -- __fastcall(ECX = resource, EDX = unused width), unused height on stack, RET 4.
// The selected row/column also offset the dimension exponents; dwFrameOrResource retains its resource owner.
// FUNCTION: ROADRASH 0x0044aa10
struct RenderNode *__fastcall SelectSpriteGridCell(struct PglcResource *pResource, int nWidth, int nHeight)
{
#if defined(_WIN64)
    (void)nWidth; (void)nHeight; return rr95_pglc_last_cell(pResource);
#else
    struct RenderNode *pNode;
    struct PglcLayout *pLayout;
    unsigned int nColumn, nRow;

    if (!pResource) return 0;
    pLayout = &pResource->layout;
    nColumn = pLayout->bLastColumn;
    nRow = pLayout->bLastRow;
    pNode = (struct RenderNode *)pResource->dwNode;
    pNode->pSource = ((DWORD ***)pResource)[pLayout->bCellTableIndex + nRow][nColumn];
    pNode->dwPlut = pResource->dwPlut;
    pNode->nWidth = g_adwReciprocalTable[1U << (pLayout->bLogWidth + nColumn)];
    pNode->nHeight = g_adwReciprocalTable[1U << (pLayout->bLogHeight + nRow)];
    pNode->dwFrameOrResource = (DWORD)pResource;
    return pNode;
#endif
}

struct RenderNode *__fastcall ParseDataChunks(DWORD *pChunk, DWORD *pPaletteOut);
// A CLGP chunk is RENDERNODE.H's PGLC resource head.
#define CHUNK_CLGP 0x434c4750
// A PLUT chunk's palette follows its 12-byte header.
#define PLUT_HEADER_DWORDS 3

enum {
    CHUNK_ANIM = 0x414e494d, CHUNK_CANS = 0x43414e53,
    CHUNK_CCB = 0x43434220,
    CHUNK_FORM = 0x464f524d, CHUNK_OFSS = 0x4f465353,
    CHUNK_OFST = 0x4f465354, CHUNK_PLUT = 0x504c5554,
    CHUNK_RRAN = 0x5252414e
};

// RelocateResourceChunkTree @ 0x0044aa80 -- __fastcall(ECX = chunk).
// Untagged count tables become absolute pointers; OFST and PLUT return interiors.
// FUNCTION: ROADRASH 0x0044aa80
DWORD *__fastcall RelocateResourceChunkTree(DWORD *pChunk)
{
#if defined(_WIN64)
    (void)pChunk; return 0;
#else
    DWORD dwTagOrCount;
    if (!pChunk) {
        return 0;
    }
    dwTagOrCount = *pChunk;
    switch (dwTagOrCount) {
    case CHUNK_ANIM: return pChunk;
    case CHUNK_CANS: return pChunk;
    case CHUNK_CCB: {
        DWORD *pResult = (DWORD *)ParseDataChunks(pChunk, 0);
        if (!pResult) {
            pResult = pChunk;
        }
        return pResult;
    }
    case CHUNK_CLGP: DispatchImageFixup((struct PglcResource *)pChunk); return pChunk;
    case CHUNK_FORM: return pChunk;
    case CHUNK_OFSS: FixupRelativePointers(pChunk); return pChunk;
    case CHUNK_OFST: return (DWORD *)((BYTE *)pChunk + pChunk[1]);
    case CHUNK_PLUT: return pChunk + PLUT_HEADER_DWORDS;
    case CHUNK_RRAN: FixupDataPointers((struct AnimShape *)pChunk); rr95_far_texture_colors_shape(pChunk); return pChunk;
    }
    if (dwTagOrCount & 0xf000) {
        return pChunk;
    }
    if (dwTagOrCount >= 1) {
        DWORD *pOffset = pChunk + 1;
        do {
            *pOffset = (DWORD)RelocateResourceChunkTree((DWORD *)((BYTE *)pChunk + *pOffset));
            ++pOffset;
        } while (--dwTagOrCount);
    }
    return pChunk + 1;
#endif
}

// MAFTHREAD.C keeps the loader's seek status, event name and pending request, where LINK places them.
extern int g_nMafSeekError;
extern struct MafRequest g_anMafPendingRequest;
extern char g_szMafLoaderEventName[];

// MafStreamSeek @ 0x0044ab80 -- __fastcall(ECX = request); records the seek status.
// FUNCTION: ROADRASH 0x0044ab80
void __fastcall MafStreamSeek(struct MafRequest *pRequest)
{
    g_nMafSeekError = SeekResource(CHUNK_TAG_FAM, pRequest->nFamily);
}

// MafStreamLoad @ 0x0044aba0 -- __fastcall(ECX = request); EAX = the loaded chunk or null.
// Marks the bank as loading (negated family), loads and relocates the family,
// publishes it on success and clears the loader and bank busy flags.
// FUNCTION: ROADRASH 0x0044aba0
DWORD *__fastcall MafStreamLoad(struct MafRequest *pRequest)
{
    int nBank = pRequest->nBank;
    int nFamily = pRequest->nFamily;
    DWORD *pChunk;

    g_anMafBankFamily[nBank] = -nFamily;
    pChunk = LoadMafFamilyChunk(nFamily, (DWORD **)&g_pMafStreamBank[nBank]);
    ReleaseMafLock(&g_dwMafLoaderLock);
    if (pChunk) {
        rr95_far_texture_colors_begin(nFamily, g_pMafStreamBank[nBank]); RelocateResourceChunkTree(g_pMafStreamBank[nBank]); rr95_far_texture_colors_family(nFamily);
        g_anMafBankFamily[nBank] = nFamily;
    }
    ReleaseMafLock(&g_adwMafBankLock[nBank]);
    return pChunk;
}

// GetMafEntry @ 0x0044ac00 -- __fastcall(ECX = packed bank/entry, EDX = table).
// A bank lock covers both pointer-array levels and is released before returning a borrowed pointer.
// Compute the bank mask first so VC4 copies ECX to both locals before masking ESI.
// FUNCTION: ROADRASH 0x0044ac00
void *__fastcall GetMafEntry(DWORD dwEntry, DWORD dwTable)
{
    if (sizeof(void *) == 8) return RR95_MAF_ENTRY_LOOKUP(dwEntry, dwTable); int nEntry = dwEntry;
    int nBank = dwEntry;
    DWORD *pLock, *pEntries;
    struct MafBank *pBank;
    DWORD dwResult;

    nBank = (nBank & MAF_ENTRY_BANK_MASK) >> MAF_ENTRY_BANK_SHIFT;
    nEntry &= MAF_ENTRY_INDEX_MASK;

    if (nBank >= 0 && nBank < g_nMafStreamCount) {
        pLock = &g_adwMafBankLock[nBank];
        if (TryAcquireMafLock(pLock, MAF_LOCK_HELD) != 1) return 0;
        pBank = (struct MafBank *)g_pMafStreamBank[nBank];
        if (pBank->dwTableCount && (int)dwTable >= 0 && dwTable < pBank->dwTableCount) {
            pEntries = pBank->apTables[dwTable];
            if (nEntry >= 0 && (DWORD)nEntry < pEntries[-1]) {
                dwResult = pEntries[nEntry];
                ReleaseMafLock(pLock);
                return (void *)dwResult;
            }
            ReleaseMafLock(pLock);
            return 0;
        }
        ReleaseMafLock(pLock);
        return 0;
    }
    return 0;
}

// GetRootFamilyEntry @ 0x0044aca0 -- __fastcall(ECX = entry index).
// Reads table 1 of the root family. The root pointer must exist; only the table count and the
// entry index are checked.
// FUNCTION: ROADRASH 0x0044aca0
void *__fastcall GetRootFamilyEntry(DWORD dwIndex)
{
    if (sizeof(void *) == 8) return RR95_MAF_ROOT_ENTRY(dwIndex); DWORD *pEntries;

    if (!g_pMafRootFamily->dwTableCount || g_pMafRootFamily->dwTableCount <= 1) return 0;
    pEntries = g_pMafRootFamily->apTables[1];
    if ((int)dwIndex >= 0 && dwIndex < pEntries[-1]) return (void *)pEntries[dwIndex];
    return 0;
}

// GetMafLeaf @ 0x0044acd0 -- __fastcall(ECX = packed bank/entry, EDX = table), leaf on stack; EAX = lump.
// Nested arrays store their counts one dword before the pointer; only an acquired bank lock is cleared.
// FUNCTION: ROADRASH 0x0044acd0
void *__fastcall GetMafLeaf(DWORD dwEntry, DWORD dwTable, DWORD dwLeaf)
{
    if (sizeof(void *) == 8) return RR95_MAF_LEAF_LOOKUP(dwEntry, dwTable, dwLeaf); int nBank = (dwEntry & MAF_ENTRY_BANK_MASK) >> MAF_ENTRY_BANK_SHIFT;
    int nEntry = dwEntry & MAF_ENTRY_INDEX_MASK;
    DWORD *pLock;
    struct MafBank *pBank;
    DWORD *pTable, *pLeaves;
    DWORD dwResult;

    if (nBank < 0 || nBank >= g_nMafStreamCount) return 0;
    pLock = &g_adwMafBankLock[nBank];
    if (TryAcquireMafLock(pLock, MAF_LOCK_HELD) != 1) return 0;
    pBank = (struct MafBank *)g_pMafStreamBank[nBank];
    if (!pBank->dwTableCount || (int)dwTable < 0 || pBank->dwTableCount <= dwTable) {
        ReleaseMafLock(pLock);
        return 0;
    }
    pTable = pBank->apTables[dwTable];
    if (nEntry < 0 || pTable[-1] <= (DWORD)nEntry) {
        ReleaseMafLock(pLock);
        return 0;
    }
    pLeaves = (DWORD *)pTable[nEntry];
    if ((int)dwLeaf < 0 || pLeaves[-1] <= dwLeaf) {
        ReleaseMafLock(pLock);
        return 0;
    }
    dwResult = pLeaves[dwLeaf];
    ReleaseMafLock(pLock);
    return (void *)dwResult;
}

// GetMafGroupLeaf @ 0x0044ada0 -- __fastcall(ECX = packed bank/entry, EDX = table), group and leaf on stack, RET 8.
// Every nested array carries its count at [-1]. Failed lock acquisition returns
// without clearing the lock; all acquired-lock exits release it exactly once.
// FUNCTION: ROADRASH 0x0044ada0
void *__fastcall GetMafGroupLeaf(DWORD dwEntry, DWORD dwTable, DWORD dwGroup, DWORD dwLeaf)
{
    if (sizeof(void *) == 8) return RR95_MAF_GROUP_LOOKUP(dwEntry, dwTable, dwGroup, dwLeaf); int nEntry = dwEntry;
    int nBank = dwEntry;
    DWORD *pLock;
    struct MafBank *pBank;
    DWORD *pEntries;
    DWORD dwResult;

    nBank = (nBank & MAF_ENTRY_BANK_MASK) >> MAF_ENTRY_BANK_SHIFT;
    nEntry &= MAF_ENTRY_INDEX_MASK;
    if (nBank >= 0 && g_nMafStreamCount > nBank) {
        pLock = &g_adwMafBankLock[nBank];
        if (TryAcquireMafLock(pLock, MAF_LOCK_HELD) != 1) return 0;
        pBank = (struct MafBank *)g_pMafStreamBank[nBank];
        if (pBank->dwTableCount && (int)dwTable >= 0 && pBank->dwTableCount > dwTable) {
            pEntries = pBank->apTables[dwTable];
            if (nEntry >= 0 && (DWORD)nEntry < pEntries[-1]) {
                pEntries = (DWORD *)pEntries[nEntry];
                if ((int)dwGroup >= 0 && dwGroup < pEntries[-1]) {
                    pEntries = (DWORD *)pEntries[dwGroup];
                    if ((int)dwLeaf >= 0 && dwLeaf < pEntries[-1]) {
                        dwResult = pEntries[dwLeaf];
                        ReleaseMafLock(pLock);
                        return (void *)dwResult;
                    }
                    ReleaseMafLock(pLock);
                    return 0;
                }
                ReleaseMafLock(pLock);
                return 0;
            }
            ReleaseMafLock(pLock);
            return 0;
        }
        ReleaseMafLock(pLock);
        return 0;
    }
    return 0;
}

// MafStreamThread @ 0x0044ae90 -- __stdcall thread procedure started by InitializeMafStreams.
// Waits on the "eFido" event for each request; a family neither resident nor
// loading is seeked and, for load requests, loaded; a failed seek marks the
// bank with the negated family and empties it.
// FUNCTION: ROADRASH 0x0044ae90
unsigned __stdcall MafStreamThread(void *pParam)
{
    int nBank;

    g_hMafLoaderEvent = rr95_lan_event(0, FALSE, FALSE, g_szMafLoaderEventName);
    if (!g_hMafLoaderEvent) {
        return 0;
    }
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    g_bMafLoaderRunning = 1;
    do {
        WaitForSingleObject(g_hMafLoaderEvent, INFINITE);
        if (!g_bMafLoaderRunning) {
            break;
        }
        nBank = g_anMafPendingRequest.nBank;
        if (g_anMafPendingRequest.nFamily != g_anMafBankFamily[nBank] && g_anMafPendingRequest.nFamily + g_anMafBankFamily[nBank]) {
            MafStreamSeek(&g_anMafPendingRequest);
            if (!g_nMafSeekError) {
                if (g_anMafPendingRequest.nKind != MAF_REQUEST_LOAD) {
                    continue;
                }
                MafStreamLoad(&g_anMafPendingRequest);
                if (!g_nMafSeekError) {
                    continue;
                }
            }
            g_anMafBankFamily[nBank] = -g_anMafPendingRequest.nFamily;
            *(BYTE *)g_pMafStreamBank[nBank] = 0;
        }
    } while (g_bMafLoaderRunning);
    CloseHandle(g_hMafLoaderEvent);
    g_hMafLoaderEvent = 0;
    return 0;
}

// MAFREQUEST.C keeps the request ring, where LINK places it.
extern struct MafRequest g_aMafRequestRingSlots[MAF_REQUEST_COUNT];

// DispatchMafBankRequest @ 0x0044af80 -- __fastcall(ECX = three-word request).
// A negative resident family is already loading. Seek-only requests release the
// loader lock before probing the bank lock; loads retain both until the worker.
// FUNCTION: ROADRASH 0x0044af80
int __fastcall DispatchMafBankRequest(struct MafRequest *pRequest)
{
    DWORD dwAcquired;

    if (g_anMafBankFamily[pRequest->nBank] == pRequest->nFamily || !(pRequest->nFamily + g_anMafBankFamily[pRequest->nBank])) return 0;
    if (!TryAcquireMafLock(&g_dwMafLoaderLock, MAF_LOCK_HELD)) return 1;
    if (pRequest->nKind == MAF_REQUEST_LOAD) {
        dwAcquired = TryAcquireMafLock(&g_adwMafBankLock[pRequest->nBank], MAF_LOCK_HELD);
    } else {
        ReleaseMafLock(&g_dwMafLoaderLock);
        dwAcquired = TryAcquireMafLock(&g_adwMafBankLock[pRequest->nBank], MAF_LOCK_HELD);
        if (dwAcquired) {
            ReleaseMafLock(&g_adwMafBankLock[pRequest->nBank]);
            dwAcquired = 1;
        }
    }
    if (dwAcquired != 1) {
        ReleaseMafLock(&g_dwMafLoaderLock);
        return 1;
    }
    g_anMafPendingRequest.nFamily = pRequest->nFamily;
    g_anMafPendingRequest.nBank = pRequest->nBank;
    g_anMafPendingRequest.nKind = pRequest->nKind;
    SetEvent(g_hMafLoaderEvent);
    return 0;
}

// LoadMafBankSync @ 0x0044b060 -- __fastcall(ECX = family, EDX = bank).
// A seek failure leaves the bank lock set; success returns MafStreamLoad's pointer, not a status code.
// FUNCTION: ROADRASH 0x0044b060
int __fastcall LoadMafBankSync(int nFamily, int nBank)
{
#if defined(_WIN64)
    return rr95_maf_load_bank_sync(nFamily, nBank);
#endif
    struct MafRequest request;

    if (g_anMafBankFamily[nBank] == nFamily) return 0;
    if (TryAcquireMafLock(&g_adwMafBankLock[nBank], MAF_LOCK_HELD) != 1) return 1;
    request.nFamily = nFamily;
    request.nKind = MAF_REQUEST_LOAD;
    request.nBank = nBank;
    MafStreamSeek(&request);
#if defined(_WIN64)
    if (!g_nMafSeekError) return MafStreamLoad(&request) ? 0 : 2;
#else
    if (!g_nMafSeekError) return (int)MafStreamLoad(&request);
#endif
    return 2;
}

// DrainMafBankRequestRing @ 0x0044b0e0 -- __cdecl, one queued request per tick.
// A busy dispatcher leaves the consumer in place for retry.
// FUNCTION: ROADRASH 0x0044b0e0
void DrainMafBankRequestRing(void)
{
#if defined(_WIN64)
    rr95_maf_drain_requests(); return;
#endif
    if (g_dwMafRequestRead != g_dwMafRequestWrite) {
        if (!DispatchMafBankRequest(&g_aMafRequestRingSlots[g_dwMafRequestRead])) {
            ++g_dwMafRequestRead;
            if ((int)g_dwMafRequestRead >= MAF_REQUEST_COUNT) g_dwMafRequestRead = 0;
        }
    }
}

// PostMafBankRequest @ 0x0044b120 -- __fastcall(ECX = family, EDX = bank), stack = request kind.
// The producer overwrites a circular eight-entry queue without checking its consumer cursor.
// FUNCTION: ROADRASH 0x0044b120
void __fastcall PostMafBankRequest(int nFamily, int nBank, int nKind)
{
#if defined(_WIN64)
    rr95_maf_post_request(nFamily, nBank, nKind); return;
#endif
    int nNext, nIndex;

    if (g_anMafBankFamily[nBank] != nFamily) {
        nNext = g_dwMafRequestWrite + 1;
        nIndex = nNext - 1;
        g_dwMafRequestWrite = nNext;
        g_aMafRequestRingSlots[nIndex].nFamily = nFamily;
        g_aMafRequestRingSlots[nIndex].nBank = nBank;
        g_aMafRequestRingSlots[nIndex].nKind = nKind;
        if (nNext >= MAF_REQUEST_COUNT) g_dwMafRequestWrite = 0;
    }
}

void __fastcall ScanResidencyBankSizes(struct ResidencyChunk *pChunk, DWORD *pBankSizes, DWORD *pScratchSize);
void __fastcall StoreMafStreamSizes(DWORD *pBankSizes, DWORD dwScratchSize);

// ScanResidencyBankSizes @ 0x0044b170 -- __fastcall(ECX = RRSM chunk, EDX = four bank maxima).
// Only forward triggers (bState 1, TRIGGER_FORWARD) count: each raises its bank's maximum to its
// family's size, and the stack argument to the family's scratch size. Reverse triggers (bState 2) also
// load but are skipped.
// FUNCTION: ROADRASH 0x0044b170
void __fastcall ScanResidencyBankSizes(struct ResidencyChunk *pChunk, DWORD *pBankSizes, DWORD *pScratchSize)
{
    int i;
    DWORD nBank;
    DWORD *pHeader;
    struct ResidencyRecord *pRecord;

    if (pChunk) {
        i = 0;
        if (pChunk->nCount > 0) {
            pRecord = pChunk->aRecords;
            do {
                nBank = pRecord->bBank;
                if (pRecord->bState == 1) {
                    pHeader = GetFamilyChunkHeader(pRecord->dwFamily);
                    if (pBankSizes[nBank] < pHeader[0]) pBankSizes[nBank] = pHeader[0];
                    if (*pScratchSize < pHeader[1]) *pScratchSize = pHeader[1];
                }
                ++pRecord;
                i++;
            } while (i < pChunk->nCount);
        }
    }
}

// StoreMafStreamSizes @ 0x0044b1e0 -- __fastcall(ECX = four bank sizes, EDX = scratch size).
// These are the MAF render-stream allocation limits.
// FUNCTION: ROADRASH 0x0044b1e0
void __fastcall StoreMafStreamSizes(DWORD *pBankSizes, DWORD dwScratchSize)
{
    DWORD *pDestination = g_adwMafBankSize;

    memcpy(pDestination, pBankSizes, sizeof(g_adwMafBankSize));
    g_dwMafMaxScratchSize = dwScratchSize;
}

// InitializeMafStreams @ 0x0044a4d0 -- __fastcall(ECX = stream config).
// Its _beginthreadex call at 0x0044a579 passes this full DWORD output slot.
// It follows CDPATH's four-byte drive-root template and precedes the
// request-ring words below, matching 0x004755e8..0x0047561b.
// GLOBAL: ROADRASH 0x004755ec
unsigned g_dwMafLoaderThreadId = 0;

// MAF's request-ring and stream words retain their order and native image
// at 0x004755f0..0x0047560f, immediately after the loader thread-id DWORD.
// Ghidra confirms the queue reset and capped stream count in
// InitializeMafStreams @ 0x0044a4d0, plus "eFido" in .data.
// GLOBAL: ROADRASH 0x004755f0
DWORD g_dwMafRequestWrite = 0;
// GLOBAL: ROADRASH 0x004755f4
DWORD g_dwMafRequestRead = 0;
// GLOBAL: ROADRASH 0x004755f8
int g_nMafStreamCount = MAF_STREAM_BANKS;
// GLOBAL: ROADRASH 0x004755fc
int g_nMafSeekError = 0;
// GLOBAL: ROADRASH 0x00475600
struct MafBank *g_pMafRootFamily = 0;
// GLOBAL: ROADRASH 0x00475604
DWORD *g_pMafScratchBuffer = 0;
// GLOBAL: ROADRASH 0x00475608
char g_szMafLoaderEventName[] = "eFido";
// Existing storage is defined in HUDDRAW.C.
extern BYTE g_bBackBufferDDLocked;
extern signed char g_abTopEdgeStartCorner[16];

// Two procedures EA's anniversary image keeps among MAF.C's and retail does not: a five-level lookup
// after the four-level one and a bank size accessor. Its incremental link prunes nothing; retail's
// reference pass drops every procedure nothing calls. Addresses below belong to the anniversary image;
// see tools/filecheck/maflookups/README.md for verification and limits.

// GetMafGroupLeafItem @ 0x004659c0 (anniversary) -- __fastcall(ECX = packed bank/entry, EDX = table), group, leaf and item on stack, RET 0xc.
// GetMafGroupLeaf with one more nested array: the same counts at [-1], the same lock handling.
void *__fastcall GetMafGroupLeafItem(DWORD dwEntry, DWORD dwTable, DWORD dwGroup, DWORD dwLeaf, DWORD dwItem)
{
    if (sizeof(void *) == 8) return RR95_MAF_ITEM_LOOKUP(dwEntry, dwTable, dwGroup, dwLeaf, dwItem); int nEntry = dwEntry;
    int nBank = dwEntry;
    DWORD *pLock;
    struct MafBank *pBank;
    DWORD *pEntries;
    DWORD dwResult;

    nBank = (nBank & MAF_ENTRY_BANK_MASK) >> MAF_ENTRY_BANK_SHIFT;
    nEntry &= MAF_ENTRY_INDEX_MASK;
    if (nBank >= 0 && g_nMafStreamCount > nBank) {
        pLock = &g_adwMafBankLock[nBank];
        if (TryAcquireMafLock(pLock, MAF_LOCK_HELD) != 1) return 0;
        pBank = (struct MafBank *)g_pMafStreamBank[nBank];
        if (pBank->dwTableCount && (int)dwTable >= 0 && pBank->dwTableCount > dwTable) {
            pEntries = pBank->apTables[dwTable];
            if (nEntry >= 0 && (DWORD)nEntry < pEntries[-1]) {
                pEntries = (DWORD *)pEntries[nEntry];
                if ((int)dwGroup >= 0 && dwGroup < pEntries[-1]) {
                    pEntries = (DWORD *)pEntries[dwGroup];
                    if ((int)dwLeaf >= 0 && dwLeaf < pEntries[-1]) {
                        pEntries = (DWORD *)pEntries[dwLeaf];
                        if ((int)dwItem >= 0 && dwItem < pEntries[-1]) {
                            dwResult = pEntries[dwItem];
                            ReleaseMafLock(pLock);
                            return (void *)dwResult;
                        }
                        ReleaseMafLock(pLock);
                        return 0;
                    }
                    ReleaseMafLock(pLock);
                    return 0;
                }
                ReleaseMafLock(pLock);
                return 0;
            }
            ReleaseMafLock(pLock);
            return 0;
        }
        ReleaseMafLock(pLock);
        return 0;
    }
    return 0;
}

// GetMafBankSize @ 0x00466090 (anniversary) -- __fastcall(ECX = bank); EAX = the size StoreMafStreamSizes kept for it.
DWORD __fastcall GetMafBankSize(int nBank)
{
#if defined(_WIN64)
    return (unsigned)nBank < MAF_STREAM_BANKS ? g_adwMafBankSize[nBank] : 0;
#else
    return g_adwMafBankSize[nBank];
#endif
}
