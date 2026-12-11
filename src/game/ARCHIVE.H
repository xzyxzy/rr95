#ifndef RR_ARCHIVE_H
#define RR_ARCHIVE_H

#include <windows.h>
#include "POOLEDALLOC.H"

// A directory entry, 0x20 bytes. FindEntryInDirectory finds one by tag, then ID.
struct ResourceEntry {
    int nTag;              /* 0x00 */
    int nId;               /* 0x04 */
    int nOffset;           /* 0x08, payload offset from the archive start */
    int nSize;             /* 0x0c */
    DWORD dwFlags;         /* 0x10, 1: the payload is pooled and owned; 2: resident in the image; 0x100: preload */
    void *pPayload;        /* 0x14 */
    DWORD adwTail[2];      /* 0x18 */
#if defined(_WIN64)
    void *pDerived; void (*pReleaseDerived)(void *);      /* 0x18 */
#endif
};

// A directory of entries; an archive chains them through pNext.
struct ResourceDirectory {
    DWORD adwHead[2];                  /* 0x00 */
    int nCount;                        /* 0x08 */
    struct ResourceDirectory *pNext;   /* 0x0c */
    struct ResourceEntry aEntries[1];  /* 0x10 */
};

// The whole archive in memory, for an I/O slot's backings 1 and 2.
struct ArchiveImage {
    HANDLE hFile;           /* 0x00, backing 1 */
    HANDLE hMapping;        /* 0x04, backing 1 */
    BYTE *pImage;           /* 0x08, the archive's first byte */
    BYTE *pCursor;          /* 0x0c, pImage plus nViewOffset */
    int nViewOffset;        /* 0x10 */
    struct PooledAlloc pool; /* 0x14, backing 2: the pooled buffer's allocation record */
};

// How a slot reaches its archive: an open file, a mapped view, or a copy read into memory.
#define ARCHIVE_BACKING_FILE 0
#define ARCHIVE_BACKING_MAPPED 1
#define ARCHIVE_BACKING_MEMORY 2
// dwState of a slot that can be used.
#define ARCHIVE_SLOT_READY 1

// One I/O slot of an indexed archive, 0x3c bytes. OpenAndLinkArchive opens the archive in one of three
// backings: 0 reads it through a file handle, 1 maps it, 2 reads it whole into a pooled buffer.
struct ArchiveSlot {
    DWORD dwBacking;       /* 0x00 */
    struct ArchiveImage image; /* 0x04 */
    int nHandle;           /* 0x24, backing 0: the _open handle */
    DWORD dw28;            /* 0x28, 0x800 when opened by handle */
    DWORD dwFileSize;      /* 0x2c */
    int nFileOffset;       /* 0x30, backing 0: where the handle's file pointer is */
    DWORD dw34;            /* 0x34 */
    DWORD dwState;         /* 0x38, 1 when the slot can be used */
};

// An archive list node, 0x28 bytes, linked on g_pIndexedArchiveList.
struct IndexedArchive {
    int nSlots;                    /* 0x00 */
    struct ArchiveSlot *pSlots;    /* 0x04 */
    struct IndexedArchive *pPrev;  /* 0x08 */
    struct IndexedArchive *pNext;  /* 0x0c */
    struct ResourceDirectory *pDirectory; /* 0x10 */
    DWORD *pImage;                 /* 0x14, LoadPreparedArchive's pooled copy of the file */
    struct PooledAlloc pool;       /* 0x18, that copy's allocation record */
    DWORD dwFlags;                 /* 0x24, bit 0: the directories were allocated apart and are freed with the node */
};

#endif
