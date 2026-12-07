#ifndef RR_DISPLIST_H
#define RR_DISPLIST_H

#include <windows.h>

enum {
    COURSE_NODE_SEGMENT = 0,
    COURSE_NODE_SPLIT = 1,
    COURSE_NODE_MERGE = 2,
    COURSE_NODE_TYPE3 = 3,
    COURSE_NODE_TYPE4 = 4,
    COURSE_NODE_RELOCATED = 0x2,
    COURSE_NODE_VISITED = 0x4
};

#ifdef RR_DISPLAY_RECORDS
// Only COURSETREE.C and TILESTATE.C define RR_DISPLAY_RECORDS.
#include "TILENODE.H"

// The NOD chunk: its header, then the tree's root, an offset into the chunk until
// RelocateCourseTreeNode relocates it.
struct NodChunk {
    DWORD dwTag;             /* 0x000 */
    int nSize;               /* 0x004 */
    int nCount;              /* 0x008, nodes, the terminators included; never read */
    DWORD dwUnused0C;        /* 0x00c */
    struct TileNode *pRoot;  /* 0x010 */
};

// The SGS chunk: the header, then the segment records, which pRecords points at once relocated.
struct SegmentChunk {
    DWORD dwTag;                       /* 0x000 */
    int nSize;                         /* 0x004 */
    int nCount;                        /* 0x008 */
    struct CourseSegment *pRecords;    /* 0x00c */
    struct CourseSegment aRecords[1];  /* 0x010 */
};

extern struct SegmentChunk *g_pCourseSgsChunk;
extern struct NodChunk *g_pCourseNodChunk;
#else
extern void *g_pCourseSgsChunk;
extern void *g_pCourseNodChunk;
#endif
extern int g_nSegmentNodeVisits;
extern int g_nLastCourseSegmentIndex;

#ifdef RR_DISPLAY_RECORDS
// RelocateCourseTreeNode @ 0x00447b80 -- __fastcall(ECX = NOD base, EDX = node offset), node in EAX.
struct TileNode *__fastcall RelocateCourseTreeNode(BYTE *, DWORD);
// NormalizeSegmentStreams @ 0x00447c20 -- __fastcall(ECX = type-0 course node).
void __fastcall NormalizeSegmentStreams(struct TileNode *);
// BindCourseTreeSegments @ 0x00447db0 -- __fastcall(ECX = node, EDX = relocated SGS).
void __fastcall BindCourseTreeSegments(struct TileNode *, struct SegmentChunk *);
// RelocatePointers @ 0x00447e50 -- __fastcall(ECX = SGS chunk base).
void __fastcall RelocatePointers(struct SegmentChunk *);
// SetSegmentLaneCounts @ 0x00447ef0 -- __fastcall(ECX = node, DL = left lane count), right lane count on stack.
void __fastcall SetSegmentLaneCounts(struct TileNode *, BYTE bLeft, BYTE bRight);
BYTE __fastcall GetSegmentEndLaneCounts(struct TileNode *pNode, BYTE bStart, DWORD *pLeft, DWORD *pRight);
void __fastcall ReconcileForkLaneCounts(struct TileNode *pNode);
// FinalizeCourseTree @ 0x00448030 -- __cdecl(), relocated root node in EAX.
struct TileNode *FinalizeCourseTree(void);
#else
DWORD *__fastcall RelocateCourseTreeNode(BYTE *pBase, DWORD dwOffset);
// NormalizeSegmentStreams @ 0x00447c20 -- __fastcall(ECX = raw type-0 course node).
void __fastcall NormalizeSegmentStreams(DWORD *pNode);
void __fastcall BindCourseTreeSegments(DWORD *pNode, DWORD *pSegments);
void __fastcall RelocatePointers(DWORD *pSegments);
void __fastcall SetSegmentLaneCounts(DWORD *pNode, BYTE bLeft, BYTE bRight);
BYTE __fastcall GetSegmentEndLaneCounts(DWORD *pNode, BYTE bStart, DWORD *pLeft, DWORD *pRight);
void __fastcall ReconcileForkLaneCounts(DWORD *pNode);
DWORD *FinalizeCourseTree(void);
#endif
#ifdef RR_TRACK_RECORDS
void __fastcall ScanResidencyBankSizes(struct ResidencyChunk *pChunk, DWORD *pBankSizes, DWORD *pScratchSize);
#else
struct ResidencyChunk;
// ScanResidencyBankSizes @ 0x0044b170 -- __fastcall(ECX = RRSM, EDX = bank maxima), scratch maximum on stack.
void __fastcall ScanResidencyBankSizes(struct ResidencyChunk *, DWORD *pBankSizes, DWORD *pScratchSize);
#endif
// StoreMafStreamSizes @ 0x0044b1e0 -- __fastcall(ECX = four bank sizes, EDX = scratch size).
void __fastcall StoreMafStreamSizes(DWORD *pBankSizes, DWORD dwScratchSize);

#endif
