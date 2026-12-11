#ifndef RR_OBJPOOL_H
#define RR_OBJPOOL_H

#include <windows.h>

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

typedef struct ObjNode {
    struct ObjNode *pNext;    // 0x00
    struct ObjNode *pPrev;    // 0x04
    struct ObjList *pOwner;   // 0x08, free list the node returns to
} ObjNode;

typedef struct ObjList {
    ObjNode *pHead;           // 0x00, points at headSentinel
    ObjNode *pTail;           // 0x04, points at tailSentinel
    ObjNode headSentinel;     // 0x08
    ObjNode tailSentinel;     // 0x14
    void *pBlock;             // 0x20, pooled node storage
} ObjList;

#if defined(_WIN64)
STATIC_ASSERT(sizeof(ObjNode) == 0x18, ObjNodeSize);
STATIC_ASSERT(sizeof(ObjList) == 0x48, ObjListSize);
#else
STATIC_ASSERT(sizeof(ObjNode) == 0x0c, ObjNodeSize);
STATIC_ASSERT(sizeof(ObjList) == 0x24, ObjListSize);
#endif

#ifdef RR_RECORDS_H
// Without either of the next two, SendHazardSnapshot moves.
void __fastcall LinkListNodeBefore(ObjNode *pAt, ObjNode *pNode);   // 0x00438a20
void __fastcall AppendListNode(ObjList *pList, ObjNode *pNode);       // 0x00438a60
void __fastcall UnlinkListNode(ObjNode *pNode);                   // 0x00438a70
// Without InsertSortedListNode, SendHazardSnapshot moves.
void __fastcall InsertSortedListNode(ObjList *pList, ObjNode *pNode, int nKeyOffset, char bAscending); // 0x00438aa0
void __fastcall FreeListIfEmpty(ObjList *pList);                     // 0x00438b00
#else
#include "RECORDS.H"
// LinkListNodeBefore @ 0x00438a20 -- __fastcall(ECX = anchor, EDX = node).
void __fastcall LinkListNodeBefore(ObjNode *, ObjNode *);
// AppendListNode @ 0x00438a60 -- __fastcall(ECX = list, EDX = node).
void __fastcall AppendListNode(ObjList *, ObjNode *);
// UnlinkListNode @ 0x00438a70 -- __fastcall(ECX = node).
void __fastcall UnlinkListNode(ObjNode *);
// InsertSortedListNode @ 0x00438aa0 -- __fastcall(ECX = list, EDX = node), key offset and order on stack.
void __fastcall InsertSortedListNode(ObjList *, ObjNode *, int, char);
// FreeListIfEmpty @ 0x00438b00 -- __fastcall(ECX = list).
void __fastcall FreeListIfEmpty(ObjList *);
#endif
ObjList *__fastcall InitializeList(ObjList *pList);                     // 0x00438b20
ObjList *__fastcall CreateObjectPool(int nNodeSize, int nCount, ObjList *pList); // 0x00438b70
void __fastcall DestroyObjectPool(ObjList *pPool);                   // 0x00438bd0
void __fastcall ResetObjectPool(ObjList *pPool);           // 0x00438bf0
ObjNode *__fastcall AcquirePoolNode(ObjList *pPool);                    // 0x00438c10
void __fastcall ReturnNodeToPool(ObjNode *pNode);                    // 0x00438c20
void __fastcall ReturnAllNodesToPool(ObjList *pList);                // 0x00438c40

#endif
