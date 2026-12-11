#include "../compat/upstream_declarations.h"
// Archive directory, slot I/O and mapping helpers, 0x00414ca0..0x00415ad0, and the
// archive list they link. Keep -Zd: -Zi folds LoadIndexedArchive's separate
// load/OR/store. The joined code preserves all 24 functions' bytes and relocation
// targets; this grouping is not a claim about the original source filename.
#include <windows.h>
#include <io.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>

// The indexed-archive list pointer follows POOL's VxD path literal, as in retail.
// GLOBAL: ROADRASH 0x0046784c
struct IndexedArchive *g_pIndexedArchiveList = 0;
extern DWORD g_nResourceOpenError;

#include "ARCHIVE.H"

// An archive file's 48-byte head; the directory block normally follows it.
struct ArchiveHeader {
    DWORD adwUnused00[2];     /* 0x00 */
    DWORD dwVersion;          /* 0x08, 1 for a 16-byte block prefix, 2 for an 8-byte one */
    DWORD dwUnused0C;         /* 0x0c */
    DWORD dwDirectoryOffset;  /* 0x10 */
    DWORD dwDirectorySize;    /* 0x14 */
    DWORD adwUnused18[6];     /* 0x18 */
};

// A stored asset block's head: the file data follows it.
struct AssetBlock {
    DWORD dwSize;        /* 0x00, unpacked */
    DWORD dwPackedSize;  /* 0x04, the bytes that follow */
    DWORD dwMode;        /* 0x08, DecompressAssetBlock's mode */
    DWORD dwPacked;      /* 0x0c, nonzero when the data is compressed */
};

#define RESOURCE_ENTRY_RESIDENT 2

DWORD GetArchiveBlockPrefixSize(void);                                      // 0x004149a0

// SortEntriesByOffset matches only with exactly ten named prototype parameters ahead of it.
void *__fastcall LoadIndexedArchive(const char *pszPath, int nMode,
                                    char bPreferVxd, DWORD *pdwCount);      // 0x00414ca0
struct IndexedArchive *__fastcall OpenAndLinkArchive(const char *pszPath, int nMode, char bPreferVxd); // 0x00414db0
int __fastcall CloseAndUnlinkArchive(struct IndexedArchive *pArchiveNode);        // 0x00414f10
void __fastcall SortEntriesByOffset(struct ResourceEntry **ppList, int nCount); // 0x004151d0

// LoadIndexedArchive @ 0x00414ca0 -- __fastcall(ECX = path, EDX = mode), RET 8.
// The 48-byte disk header supplies directory offset+0x10 and length+0x14.
// FUNCTION: ROADRASH 0x00414ca0
void *__fastcall LoadIndexedArchive(const char *pszPath, int nMode,
                                    char bPreferVxd, DWORD *pdwCount)
{
    struct ResourceDirectory *pDirectory;
    struct ArchiveHeader header;
    struct IndexedArchive *pNode = OpenAndLinkArchive(pszPath, nMode, bPreferVxd);
    struct ArchiveSlot *pSlot;
    if (!pNode) {
        return 0;
    }
    pSlot = pNode->pSlots;
    if (!nMode) {
        _read(pSlot->nHandle, &header, sizeof(header));
        pDirectory = (struct ResourceDirectory *)PoolAlloc(header.dwDirectorySize);
        if (!pDirectory) {
            CloseAndUnlinkArchive(pNode);
            PoolFree(pNode);
            return 0;
        }
        _lseek(pSlot->nHandle, header.dwDirectoryOffset, SEEK_SET);
        _read(pSlot->nHandle, pDirectory, header.dwDirectorySize);
    } else {
        struct ArchiveHeader *pHeader = (struct ArchiveHeader *)pSlot->image.pImage;
        pSlot->image.pCursor = (BYTE *)pHeader;
        pSlot->image.pCursor = (BYTE *)pHeader + pHeader->dwDirectoryOffset;
        pDirectory = (struct ResourceDirectory *)PoolAlloc(pHeader->dwDirectorySize);
        if (!pDirectory) {
            CloseAndUnlinkArchive(pNode);
            PoolFree(pNode);
            return 0;
        }
        memcpy(pDirectory, pSlot->image.pCursor, pHeader->dwDirectorySize);
    }
    PreloadRequestTableChunks(pDirectory);
    *pdwCount = pDirectory->nCount;
    pNode->pDirectory = pDirectory;
    pNode->dwFlags |= 1;
    return pNode;
}

// OpenAndLinkArchive @ 0x00414db0 -- __fastcall(ECX = path, EDX = mode), RET 4.
// A 40-byte list node owns a 60-byte slot; only successful opens join the list.
// FUNCTION: ROADRASH 0x00414db0
struct IndexedArchive *__fastcall OpenAndLinkArchive(const char *pszPath, int nMode, char bPreferVxd)
{
    struct IndexedArchive *pNode = (struct IndexedArchive *)PoolAlloc(sizeof(struct IndexedArchive));
    struct ArchiveSlot *pSlot;
    char bOpened;
    if (!pNode) {
        return 0;
    }
    pNode->nSlots = 1;
    pNode->pSlots = (struct ArchiveSlot *)PoolAlloc(sizeof(struct ArchiveSlot));
    if (!pNode->pSlots) {
        PoolFree(pNode);
        return 0;
    }
    pNode->pPrev = 0;
    pNode->pDirectory = 0;
    pNode->pImage = 0;
    pNode->dwFlags = 0;
    ResetPooledAlloc(&pNode->pool);
    pSlot = pNode->pSlots;
    pSlot->dwState = ARCHIVE_SLOT_READY;
    if (nMode == ARCHIVE_BACKING_MAPPED) {
        pSlot->dwBacking = ARCHIVE_BACKING_MAPPED;
        pSlot->image.pImage = OpenMappedFile(pszPath, &pSlot->image.hFile, &pSlot->image.hMapping);
        pSlot->image.pCursor = pSlot->image.pImage;
        pSlot->image.nViewOffset = 0;
        bOpened = pSlot->image.pImage != 0;
    } else if (nMode == ARCHIVE_BACKING_MEMORY) {
        pSlot->dwBacking = ARCHIVE_BACKING_MEMORY;
        pSlot->image.pImage = (BYTE *)ReadArchiveFile(pszPath, (DWORD)&pSlot->image, bPreferVxd);
        bOpened = pSlot->image.pImage != 0;
    } else {
        pSlot->dwBacking = ARCHIVE_BACKING_FILE;
        pSlot->nHandle = open(pszPath, _O_BINARY);
        pSlot->nFileOffset = 0;
        pSlot->dwFileSize = filelength(pSlot->nHandle);
        pSlot->dw28 = 0x800;
        bOpened = pSlot->nHandle != -1;
    }
    if (bOpened) {
        if ((pNode->pNext = g_pIndexedArchiveList) != 0) {
            g_pIndexedArchiveList->pPrev = pNode;
        }
        g_pIndexedArchiveList = pNode;
    } else {
        PoolFree(pNode->pSlots);
        PoolFree(pNode);
        pNode = 0;
    }
    return pNode;
}

// OpenIndexedArchive @ 0x00414ef0 -- __fastcall(ECX = path, EDX = mode), RET 4; discards the entry count.
// FUNCTION: ROADRASH 0x00414ef0
void *__fastcall OpenIndexedArchive(const char *pszPath, int nMode, char bPreferVxd)
{
    DWORD dwCount;

    return LoadIndexedArchive(pszPath, nMode, bPreferVxd, &dwCount);
}

// CloseAndUnlinkArchive @ 0x00414f10 -- __fastcall(ECX = archive list node).
// Release the selected backing store, then unlink without freeing the node itself.
// FUNCTION: ROADRASH 0x00414f10
int __fastcall CloseAndUnlinkArchive(struct IndexedArchive *pArchiveNode)
{
    struct ArchiveSlot *pSlot = pArchiveNode->pSlots;
    g_nResourceOpenError = 0;
    if (pSlot->dwState == ARCHIVE_SLOT_READY) {
        if (pSlot->dwBacking == ARCHIVE_BACKING_FILE) {
            _close(pSlot->nHandle);
        } else if (pSlot->dwBacking == ARCHIVE_BACKING_MAPPED) {
            CloseMappedFile(pSlot->image.pImage, pSlot->image.hFile, pSlot->image.hMapping);
        } else {
            ReleaseArchiveFile(&pSlot->image);
        }
    }
    PoolFree(pArchiveNode->pSlots);

    if (pArchiveNode->pPrev) {
        pArchiveNode->pPrev->pNext = pArchiveNode->pNext;
    } else {
        g_pIndexedArchiveList = pArchiveNode->pNext;
    }
    if (pArchiveNode->pNext) {
        pArchiveNode->pNext->pPrev = pArchiveNode->pPrev;
    }
    return g_nResourceOpenError;
}

// LoadPreparedArchive @ 0x00414f90 -- __fastcall(ECX = archive path, DL = backend flag);
// EAX = the archive node, or null on any failure.
// Opens the archive by handle, reads it whole into a pooled buffer, checks the
// version against the block prefix size, sorts the directory by offset and
// marks every entry resident at its block address.
// FUNCTION: ROADRASH 0x00414f90
struct IndexedArchive *__fastcall LoadPreparedArchive(const char *pszPath, BYTE bPreferVxd)
{
    struct IndexedArchive *pNode;
    int nFileSize;
    DWORD *pBuffer;
    struct ArchiveHeader *pHeader;
    DWORD *pVersion;
    struct ResourceEntry **ppList;
    struct ResourceDirectory *pDirectory;
    BYTE *pBlock;
    BYTE *pOld;
    DWORD nDelta;
    int nPrefix;
    struct ArchiveSlot *pSlot;
    struct ResourceEntry *pEntry;
    struct PooledAlloc record;
    int i;

    pNode = OpenAndLinkArchive(pszPath, 0, bPreferVxd);
    if (!pNode) {
        return 0;
    }
    pSlot = pNode->pSlots;
    nFileSize = pSlot->dwFileSize;
    AllocPooledBuffer(nFileSize, bPreferVxd, &pBuffer, &record);
    if (!pBuffer) {
        CloseAndUnlinkArchive(pNode);
        PoolFree(pNode);
        return 0;
    }
    _read(pSlot->nHandle, pBuffer, nFileSize);
    pHeader = (struct ArchiveHeader *)pBuffer;
    pVersion = &pHeader->dwVersion;
    if (!*pVersion) {
        CloseAndUnlinkArchive(pNode);
        PoolFree(pNode);
        return 0;
    }
    nPrefix = GetArchiveBlockPrefixSize();
    if ((*pVersion == 1 && nPrefix == 16) || (*pVersion == 2 && nPrefix == 8)) {
        pDirectory = (struct ResourceDirectory *)GetArchiveBlockAddress(pHeader, sizeof(*pHeader));
        ppList = (struct ResourceEntry **)PoolAlloc(pDirectory->nCount * 4);
        if (!ppList) {
            CloseAndUnlinkArchive(pNode);
            PoolFree(pNode);
            return 0;
        }
        pEntry = pDirectory->aEntries;
        for (i = 0; i < pDirectory->nCount; i++) {
            ppList[i] = &pEntry[i];
        }
        SortEntriesByOffset(ppList, pDirectory->nCount);
        pBlock = GetArchiveBlockAddress(pDirectory, pDirectory->nCount * sizeof(struct ResourceEntry) + FIELD_OFFSET(struct ResourceDirectory, aEntries));
        i = 0;
        nDelta = pBlock - (BYTE *)pBuffer;
        while (pBlock && i < pDirectory->nCount) {
            pEntry = ppList[i];
            if (nDelta != (DWORD)pEntry->nOffset) {
                if ((int)(pEntry->nOffset - nDelta) > nPrefix) {
                    pOld = pBlock;
                    pBlock = GetArchiveBlockAddress(pBlock, pEntry->nOffset - nPrefix - nDelta);
                    PoolFree(pOld);
                } else {
                    nDelta = pEntry->nOffset;
                }
            }
            pEntry->pPayload = pBlock;
            pEntry->dwFlags = RESOURCE_ENTRY_RESIDENT;
            if (pDirectory->nCount - 1 > i) {
                pBlock = GetArchiveBlockAddress(pBlock, pEntry->nSize);
                nDelta += pEntry->nSize + nPrefix;
            } else {
                pBlock = 0;
            }
            i++;
        }
        pNode->pDirectory = pDirectory;
        pNode->pImage = pBuffer;
        pNode->pool = record;
        PoolFree(ppList);
        return pNode;
    }
    CloseAndUnlinkArchive(pNode);
    PoolFree(pNode);
    return 0;
}

// SortEntriesByOffset @ 0x004151d0 -- __fastcall(ECX = entry pointer list, EDX = count).
// Shell sort with the 3h+1 gap sequence, ascending by payload offset.
// FUNCTION: ROADRASH 0x004151d0
void __fastcall SortEntriesByOffset(struct ResourceEntry **ppList, int nCount)
{
    int i;
    struct ResourceEntry *pEntry;
    int nGap;
    int j;

    for (nGap = 1; nCount >= nGap; nGap = nGap * 3 + 1) {
    }
    do {
        nGap /= 3;
        for (i = nGap; nCount > i; i++) {
            pEntry = ppList[i];
            j = i;
            while (ppList[j - nGap]->nOffset > pEntry->nOffset) {
                ppList[j] = ppList[j - nGap];
                j -= nGap;
                if (j < nGap) {
                    break;
                }
            }
            ppList[j] = pEntry;
        }
    } while (nGap != 1);
}

DWORD __fastcall ReleaseIndexedArchive(struct IndexedArchive *pNode);

// FreeAssetCache @ 0x004152a0 -- __fastcall(ECX = archive cache node).
// ReleaseFamiliesArchive and archive teardown callers reach this tail JMP.
// FUNCTION: ROADRASH 0x004152a0
DWORD __fastcall FreeAssetCache(void *pArchiveNode)
{
    return ReleaseIndexedArchive(pArchiveNode);
}

void __fastcall FreePooledBuffer(struct PooledAlloc *pRecord); // 0x00414c70

enum { RESOURCE_INVALID_CACHE = 2, CACHE_OWNS_ALLOCATION = 1 };

// ReleaseIndexedArchive @ 0x004152b0 -- __fastcall(ECX = archive cache node).
// The FreeAssetCache thunk at 0x004152a0 jumps here.
// Walk directory chains, free owned entry data and directories, then the pooled
// backing record and node. A failed CloseAndUnlinkArchive preserves the global error.
// FUNCTION: ROADRASH 0x004152b0
DWORD __fastcall ReleaseIndexedArchive(struct IndexedArchive *pNode)
{
    struct ResourceDirectory *pDirectory;
    int nIndex;
    struct ResourceEntry *pEntry;
    struct ResourceDirectory *pReleasedDirectory;

    if (!pNode) {
        g_nResourceOpenError = RESOURCE_INVALID_CACHE;
        return RESOURCE_INVALID_CACHE;
    }
    if (CloseAndUnlinkArchive(pNode)) {
        return g_nResourceOpenError;
    }

    pDirectory = pNode->pDirectory;
    while (pDirectory) {
        pEntry = pDirectory->aEntries;
        nIndex = 0;
        pReleasedDirectory = pDirectory;

        while (nIndex < pDirectory->nCount) {
            if (pEntry->pPayload) {
                if (pEntry->dwFlags & CACHE_OWNS_ALLOCATION) {
                    PoolFree(pEntry->pPayload);
                }
                pEntry->pPayload = 0;
            }
            ++pEntry;
            ++nIndex;
        }
        pDirectory = pDirectory->pNext;
        if (pNode->dwFlags & CACHE_OWNS_ALLOCATION) {
            PoolFree(pReleasedDirectory);
        }
    }

    FreePooledBuffer(&pNode->pool);
    PoolFree(pNode);
    return g_nResourceOpenError;
}

struct ResourceEntry *__fastcall FindResourceEntry(DWORD, int, struct IndexedArchive **, struct ResourceDirectory **);
DWORD *__fastcall GetChunkCachedPayload(struct ResourceEntry *);
int __fastcall ReadChunkPayloadBytes(struct IndexedArchive *, struct ResourceEntry *, DWORD **, char);

DWORD *__fastcall LoadTaggedChunk(DWORD, int, DWORD);

// PreloadRequestTableChunks @ 0x00415360 -- __fastcall(ECX = directory).
// Only the 0x100 entries are loaded; the directory's pNext is cleared first, so it ends its chain.
// Lives here rather than alone: compiled by itself the entry pointer, the
// directory and the index land in different registers; after this
// unit's declarations they take the retail ones.
// FUNCTION: ROADRASH 0x00415360
void __fastcall PreloadRequestTableChunks(struct ResourceDirectory *pDirectory)
{
    int nIndex;
    struct ResourceEntry *pEntry = pDirectory->aEntries;
    pDirectory->pNext = 0;
    for (nIndex = 0; nIndex < pDirectory->nCount; ++nIndex) {
        if (pEntry->dwFlags & 0x100) {
            pEntry->pPayload = LoadTaggedChunk(pEntry->nTag, pEntry->nId, 0);
        }
        ++pEntry;
    }
}

// LoadTaggedChunk @ 0x004153a0 -- __fastcall(ECX = tag, EDX = ID), RET 4.
// Cached-only flag 0x10 forbids allocation; success publishes payload ownership.
// FUNCTION: ROADRASH 0x004153a0
DWORD *__fastcall LoadTaggedChunk(DWORD dwTag, int nId, DWORD dwFlags)
{
    DWORD *pBuffer;
    struct IndexedArchive *pArchive;
    struct ResourceDirectory *pDirectory;
    struct ResourceEntry *pEntry = FindResourceEntry(dwTag, nId, &pArchive, &pDirectory);
    if (!pEntry) {
        g_nResourceOpenError = 3;
        return 0;
    }
    pBuffer = GetChunkCachedPayload(pEntry);
    if (!pBuffer) {
        if (dwFlags & 0x10) {
            g_nResourceOpenError = 5;
            return 0;
        }
        pBuffer = PoolAlloc(pEntry->nSize);
        if (!pBuffer) {
            g_nResourceOpenError = 1;
            return 0;
        }
        if (ReadChunkPayloadBytes(pArchive, pEntry, &pBuffer, 1)) {
            PoolFree(pBuffer);
            return 0;
        }
        pEntry->pPayload = pBuffer;
        pEntry->dwFlags |= 1;
    }
    return pBuffer;
}

// GetChunkCachedPayload @ 0x00415460 -- __fastcall(ECX = directory entry).
// FUNCTION: ROADRASH 0x00415460
DWORD *__fastcall GetChunkCachedPayload(struct ResourceEntry *pEntry)
{
    return pEntry->pPayload;
}

struct ResourceEntry *__fastcall FindEntryInDirectory(struct ResourceDirectory *, int, int);
// Ahead of FindResourceEntry on purpose: declared after it, FindEntryInDirectory moves.
enum { RESOURCE_ALLOC_FAILED = 1, RESOURCE_ENTRY_MISSING = 3 };

// FindResourceEntry @ 0x00415470 -- __fastcall(ECX = tag, EDX = ID), RET 8.
// Both ownership outputs are written on failure as well as success.
// FUNCTION: ROADRASH 0x00415470
struct ResourceEntry *__fastcall FindResourceEntry(DWORD dwTag, int nId,
                                                   struct IndexedArchive **ppArchive,
                                                   struct ResourceDirectory **ppDirectory)
{
    struct IndexedArchive *pArchive = g_pIndexedArchiveList;
    struct ResourceDirectory *pDirectory = 0;
    struct ResourceEntry *pEntry = 0;
    while (pArchive && !pEntry) {
        pDirectory = pArchive->pDirectory;
        while (pDirectory && !pEntry) {
            pEntry = FindEntryInDirectory(pDirectory, dwTag, nId);
            if (!pEntry) {
                pDirectory = pDirectory->pNext;
            }
        }
        if (!pEntry) {
            pArchive = pArchive->pNext;
        }
    }
    *ppArchive = pArchive;
    *ppDirectory = pDirectory;
    return pEntry;
}

// FindEntryInDirectory @ 0x004154d0 -- __fastcall(ECX = directory, EDX = tag).
// The directory's count serves as the inclusive upper bound.
// FUNCTION: ROADRASH 0x004154d0
struct ResourceEntry *__fastcall FindEntryInDirectory(struct ResourceDirectory *pDirectory, int nTag, int nId)
{
    int nLow = 0;
    struct ResourceEntry *pResult = 0;
    int nHigh = pDirectory->nCount;
    struct ResourceEntry *pEntries = pDirectory->aEntries;
    while (nLow <= nHigh && !pResult) {
        int nMiddle = (nLow + nHigh) >> 1;
        struct ResourceEntry *pEntry = &pEntries[nMiddle];
        if (nTag == pEntry->nTag && nId == pEntry->nId) {
            pResult = pEntry;
        } else if (nTag < pEntry->nTag) {
            nHigh = nMiddle - 1;
        } else if (nTag <= pEntry->nTag && nId < pEntry->nId) {
            nHigh = nMiddle - 1;
        } else {
            nLow = nMiddle + 1;
        }
    }
    return pResult;
}

int __fastcall ExplodeAssetBlockIntoBuffer(struct IndexedArchive *pArchive, struct ResourceEntry *pEntry,
                                           DWORD **ppBuffer, char bNewBuffer); // 0x004157b0


// LoadTaggedChunkIntoBuffer @ 0x00415550 -- __fastcall(ECX = tag, EDX = ID),
// stack = output-buffer slot; RET 4. LoadMafFamilyChunk consumes the pointer.
// Cached payload uses memcpy. Uncached payload goes through ExplodeAssetBlockIntoBuffer;
// on failure free only a newly allocated buffer and do not clear its output slot.
// FUNCTION: ROADRASH 0x00415550
DWORD *__fastcall LoadTaggedChunkIntoBuffer(DWORD dwTag, int nId, DWORD **ppBuffer)
{
    struct IndexedArchive *pArchive;
    struct ResourceDirectory *pDirectory;
    char bNewBuffer = 0;
    struct ResourceEntry *pEntry = FindResourceEntry(dwTag, nId, &pArchive, &pDirectory);

    if (!pEntry) {
        g_nResourceOpenError = RESOURCE_ENTRY_MISSING;
        return 0;
    }
    if (!*ppBuffer) {
        *ppBuffer = PoolAlloc(pEntry->nSize);
        if (!*ppBuffer) {
            g_nResourceOpenError = RESOURCE_ALLOC_FAILED;
            return 0;
        }
        bNewBuffer = 1;
    }

    if (!pEntry->pPayload) {
        if (ExplodeAssetBlockIntoBuffer(pArchive, pEntry, ppBuffer, bNewBuffer)) {
            if (bNewBuffer) {
                PoolFree(*ppBuffer);
            }
            return 0;
        }
    } else {
        memcpy(*ppBuffer, pEntry->pPayload, pEntry->nSize);
    }
    return *ppBuffer;
}

extern int g_nArchivePageTouch;
struct ArchiveSlot *__fastcall AcquireArchiveIoSlot(struct IndexedArchive *, struct ArchiveSlot **);

// ReadChunkPayloadBytes @ 0x00415610 -- __fastcall(ECX = archive, EDX = entry), RET 8.
// The fourth argument, a byte, is unused; resident mode advances the view but does not copy.
// FUNCTION: ROADRASH 0x00415610
int __fastcall ReadChunkPayloadBytes(struct IndexedArchive *pArchive, struct ResourceEntry *pEntry,
                                    DWORD **ppBuffer, char bNewBuffer)
{
    struct ArchiveSlot *pSlot;
    // Declared here, rather than in the resident branch: anywhere else the file-offset and
    // view-offset pointers leave retail's registers.
    int *pPosition;
    struct ArchiveSlot *pFileSlot;
    DWORD *pBuffer = *ppBuffer;

    pFileSlot = AcquireArchiveIoSlot(pArchive, &pSlot);
    if (!pFileSlot) {
        return g_nResourceOpenError;
    }
    if (!pSlot->dwBacking) {
        int nRead;
        if (pSlot->nFileOffset != pEntry->nOffset) {
            pSlot->nFileOffset = pEntry->nOffset;
            _lseek(pFileSlot->nHandle, pEntry->nOffset, SEEK_SET);
        }
        nRead = _read(pFileSlot->nHandle, pBuffer, pEntry->nSize);
        pSlot->nFileOffset += nRead;
        if (nRead < pEntry->nSize) {
            return 4;
        }
    } else {
        pPosition = &pSlot->image.nViewOffset;
        if (*pPosition != pEntry->nOffset) {
            *pPosition = pEntry->nOffset;
            pSlot->image.pCursor = pSlot->image.pImage + pEntry->nOffset;
            g_nArchivePageTouch = *(char *)pSlot->image.pCursor;
        }
    }
    (void)bNewBuffer;
    return 0;
}

int __fastcall GrowArchiveSlotArray(struct IndexedArchive *);

// AcquireArchiveIoSlot @ 0x004156d0 -- __fastcall(ECX = archive, EDX = slot output).
// Search the slots for state 1, grow once, then repeat the search.
// FUNCTION: ROADRASH 0x004156d0
struct ArchiveSlot *__fastcall AcquireArchiveIoSlot(struct IndexedArchive *pArchive, struct ArchiveSlot **ppSlot)
{
    struct ArchiveSlot *pSlots = pArchive->pSlots;
    int nIndex;
    for (nIndex = 0; nIndex < pArchive->nSlots; ++nIndex) {
        if (pSlots[nIndex].dwState == ARCHIVE_SLOT_READY) {
            break;
        }
    }
    if (nIndex == pArchive->nSlots) {
        if (GrowArchiveSlotArray(pArchive)) {
            return 0;
        }
        pSlots = pArchive->pSlots;
        for (nIndex = 0; nIndex < pArchive->nSlots; ++nIndex) {
            if (pSlots[nIndex].dwState == ARCHIVE_SLOT_READY) {
                break;
            }
        }
        if (nIndex == pArchive->nSlots) {
            g_nResourceOpenError = 6;
            return 0;
        }
    }
    return *ppSlot = &pSlots[nIndex];
}

void *__fastcall ResizeHeapBuffer(void *, unsigned int);

// GrowArchiveSlotArray @ 0x00415750 -- __fastcall(ECX = archive).
// Retail tests the realloc result but deliberately does not publish the new pointer.
// FUNCTION: ROADRASH 0x00415750
int __fastcall GrowArchiveSlotArray(struct IndexedArchive *pArchive)
{
    if (!ResizeHeapBuffer(pArchive->pSlots, (pArchive->nSlots + 1) * sizeof(struct ArchiveSlot))) {
        return -1;
    }
    g_nResourceOpenError = 0;
    pArchive->pSlots[pArchive->nSlots].dwState = ARCHIVE_SLOT_READY;
    ++pArchive->nSlots;
    return g_nResourceOpenError;
}

DWORD *GetMafScratchBuffer(void);
int __fastcall DecompressAssetBlock(void *, DWORD, DWORD, void *, DWORD);

// ExplodeAssetBlockIntoBuffer @ 0x004157b0 -- __fastcall(ECX = archive, EDX = entry), RET 8.
// Stored blocks copy; compressed ones go through DecompressAssetBlock, which runs explode.
// FUNCTION: ROADRASH 0x004157b0
int __fastcall ExplodeAssetBlockIntoBuffer(struct IndexedArchive *pArchive, struct ResourceEntry *pEntry,
                                           DWORD **ppBuffer, char bNewBuffer)
{
    struct AssetBlock *pBlock;
    struct ArchiveSlot *pSlot;
    int nResult = 0;
    struct ArchiveSlot *pFileSlot;
    if ((pFileSlot = AcquireArchiveIoSlot(pArchive, &pSlot)) == NULL) {
        return g_nResourceOpenError;
    }
    if (pSlot->dwBacking == ARCHIVE_BACKING_FILE) {
        int nRead;
        pBlock = (struct AssetBlock *)GetMafScratchBuffer();
        if (pSlot->nFileOffset != pEntry->nOffset) {
            pSlot->nFileOffset = pEntry->nOffset;
            _lseek(pFileSlot->nHandle, pEntry->nOffset, SEEK_SET);
        }
        nRead = _read(pFileSlot->nHandle, pBlock, pEntry->nSize);
        pSlot->nFileOffset += nRead;
        if (nRead < pEntry->nSize) {
            return 4;
        }
    } else {
        int *pPosition = &pSlot->image.nViewOffset;
        if (pSlot->image.nViewOffset != pEntry->nOffset) {
            *pPosition = pEntry->nOffset;
            pSlot->image.pCursor = pSlot->image.pImage + pEntry->nOffset;
            g_nArchivePageTouch = *(char *)pSlot->image.pCursor;
        }
        pBlock = (struct AssetBlock *)pSlot->image.pCursor;
    }
    if (pBlock->dwPacked) {
        if (bNewBuffer) {
            *ppBuffer = (DWORD *)realloc(*ppBuffer, pBlock->dwSize);
            if (!*ppBuffer) {
                return 1;
            }
        }
        nResult = DecompressAssetBlock(pBlock + 1, pBlock->dwPackedSize, pBlock->dwMode, *ppBuffer, pBlock->dwSize);
    } else {
        memcpy(*ppBuffer, pBlock + 1, pBlock->dwPackedSize);
    }
    return nResult;
}

// SeekResource @ 0x004158f0 -- __fastcall(ECX = tag, EDX = ID); EAX = 0 or the error.
// Positions the owning archive at the entry without reading it: a file slot
// seeks only when its cursor differs, a resident slot moves its view.
// FUNCTION: ROADRASH 0x004158f0
int __fastcall SeekResource(DWORD dwTag, int nId)
{
    struct ArchiveSlot *pSlot;
    struct IndexedArchive *pArchive;
    struct ResourceDirectory *pDirectory;
    struct ResourceEntry *pEntry;
    struct ArchiveSlot *pFileSlot;

    pEntry = FindResourceEntry(dwTag, nId, &pArchive, &pDirectory);
    if (pEntry) {
        pFileSlot = AcquireArchiveIoSlot(pArchive, &pSlot);
        if (!pFileSlot) {
            return g_nResourceOpenError;
        }
        if (pSlot->dwBacking == ARCHIVE_BACKING_FILE) {
            if (pFileSlot->nFileOffset != pEntry->nOffset) {
                pFileSlot->nFileOffset = pEntry->nOffset;
                _lseek(pFileSlot->nHandle, pEntry->nOffset, SEEK_SET);
                return 0;
            }
        } else if (pSlot->image.nViewOffset != pEntry->nOffset) {
            pSlot->image.nViewOffset = pEntry->nOffset;
            pSlot->image.pCursor = pSlot->image.nViewOffset + pSlot->image.pImage;
            g_nArchivePageTouch = *(char *)pSlot->image.pCursor;
        }
        return 0;
    }
    return g_nResourceOpenError;
}

// OpenMappedFile @ 0x004159a0 -- __fastcall(ECX = path, EDX = file output), RET 4.
// Read-only random-access mapping; failure closes handles without clearing outputs.
// FUNCTION: ROADRASH 0x004159a0
void *__fastcall OpenMappedFile(const char *pszPath, HANDLE *phFile, HANDLE *phMapping)
{
    *phFile = CreateFile(pszPath, GENERIC_READ, FILE_SHARE_READ, 0,
                         OPEN_EXISTING, FILE_FLAG_RANDOM_ACCESS, 0);
    if (*phFile != INVALID_HANDLE_VALUE) {
        DWORD nSize = GetFileSize(*phFile, 0);
        *phMapping = CreateFileMapping(*phFile, 0, PAGE_READONLY, 0, nSize, 0);
        if (*phMapping) {
            void *pView = MapViewOfFile(*phMapping, FILE_MAP_READ, 0, 0, nSize);
            if (pView) {
                return pView;
            }
            CloseHandle(*phMapping);
        }
        CloseHandle(*phFile);
    }
    return 0;
}

// CloseMappedFile @ 0x00415a20 -- __fastcall(ECX = view, EDX = file), stack = map.
// A null view suppresses both handle closes, matching the original guard.
// FUNCTION: ROADRASH 0x00415a20
void __fastcall CloseMappedFile(const void *pView, HANDLE hFile, HANDLE hMapping)
{
    if (pView) {
        UnmapViewOfFile(pView);
        CloseHandle(hMapping);
        CloseHandle(hFile);
    }
}

// ReadArchiveFile @ 0x00415a50 -- __fastcall(ECX = path, EDX = the slot's image), RET 4.
// Whole-file allocation uses the slot's pooled record; short reads are not checked.
// The image arrives as a DWORD: taken as a pointer, this function moves off retail's registers.
// FUNCTION: ROADRASH 0x00415a50
DWORD *__fastcall ReadArchiveFile(const char *pszPath, DWORD dwImage, char bPreferVxd)
{
    int nFile;
    DWORD **ppBuffer;
    struct ArchiveImage *pImage = (struct ArchiveImage *)dwImage;
    int nSize;
    nFile = open(pszPath, _O_BINARY);
    ppBuffer = (DWORD **)&pImage->pImage;
    *ppBuffer = 0;
    if (nFile != -1) {
        nSize = filelength(nFile);
        AllocPooledBuffer(nSize, bPreferVxd, ppBuffer, &pImage->pool);
        if (*ppBuffer) {
            DWORD *pBuffer;
            _read(nFile, *ppBuffer, nSize);
            pBuffer = *ppBuffer;
            pImage->nViewOffset = 0;
            pImage->pCursor = (BYTE *)pBuffer;
        }
        _close(nFile);
    }
    return *ppBuffer;
}

// ReleaseArchiveFile @ 0x00415ac0 -- __fastcall(ECX = an archive slot's image).
// FUNCTION: ROADRASH 0x00415ac0
void __fastcall ReleaseArchiveFile(struct ArchiveImage *pImage)
{
    FreePooledBuffer(&pImage->pool);
}

// Keep the family-header declarations here rather than ahead of the archive code.
#include <stddef.h>

extern DWORD g_aFamilyHeaderScratch[4];

// GetFamilyChunkHeader @ 0x00415ad0 -- __fastcall(ECX = family ID).
// File-backed headers use shared scratch; resident archives return a direct view.
// FUNCTION: ROADRASH 0x00415ad0
DWORD *__fastcall GetFamilyChunkHeader(int nFamily)
{
    // Directory-before-slot declarations preserve VC4 C register allocation.
    struct ResourceDirectory *pDirectory;
    struct IndexedArchive *pArchive;
    struct ArchiveSlot *pSlot;
    struct ResourceEntry *pEntry = FindResourceEntry(0x46414d20, nFamily, &pArchive, &pDirectory);
    struct ArchiveSlot *pFileSlot;
    DWORD *pHeader;
    if (!pEntry) {
        return 0;
    }
    pFileSlot = AcquireArchiveIoSlot(pArchive, &pSlot);
    if (!pFileSlot) {
        return 0;
    }

    if (!pSlot->dwBacking) {
        unsigned int nRead;
        pHeader = g_aFamilyHeaderScratch;
        if (pSlot->nFileOffset != pEntry->nOffset) {
            pSlot->nFileOffset = pEntry->nOffset;
            _lseek(pFileSlot->nHandle, pEntry->nOffset, SEEK_SET);
        }
        nRead = _read(pFileSlot->nHandle, g_aFamilyHeaderScratch, 16);
        pSlot->nFileOffset += nRead;
        if (nRead < 16) {
            return 0;
        }
    } else {
        if (pSlot->image.nViewOffset != pEntry->nOffset) {
            pSlot->image.nViewOffset = pEntry->nOffset;
            pSlot->image.pCursor = pSlot->image.pImage + pEntry->nOffset;
        }
        pHeader = (DWORD *)pSlot->image.pCursor;
    }
    return pHeader;
}

// Keep assertion names after the body so they do not perturb its declaration count.
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
STATIC_ASSERT(sizeof(struct ResourceEntry) == 0x20, FamilyResourceEntrySize);
STATIC_ASSERT(sizeof(struct ArchiveSlot) == 0x3c, FamilyArchiveSlotSize);
STATIC_ASSERT(offsetof(struct ResourceEntry, nOffset) == 0x08, FamilyEntryOffset);
STATIC_ASSERT(offsetof(struct ArchiveSlot, nFileOffset) == 0x30, FamilyFileOffset);
