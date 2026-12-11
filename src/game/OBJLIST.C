#include "OBJPOOL.H"
#include "TILECORE.H"

void __fastcall PoolFree(void *pAllocation);        // 0x00414980
DWORD *__fastcall PoolAlloc(unsigned int nBytes);   // 0x00414910
// TILECORE.H declares the two list functions OBJPOOL.H leaves out.

// LinkListNodeBefore @ 0x00438a20 -- __fastcall(ECX = anchor node, EDX = node).
// The node is linked between the anchor's
// predecessor and the anchor itself, so appending passes the tail sentinel.
// FUNCTION: ROADRASH 0x00438a20
void __fastcall LinkListNodeBefore(ObjNode *pAt, ObjNode *pNode)
{
    pAt->pPrev->pNext = pNode;
    pNode->pPrev = pAt->pPrev;
    pAt->pPrev = pNode;
    pNode->pNext = pAt;
}

// LinkListNodeAfter @ 0x00438a40 -- __fastcall(ECX = anchor, EDX = node).
// Links the node after the anchor, the mirror of LinkListNodeBefore.
// FUNCTION: ROADRASH 0x00438a40
void __fastcall LinkListNodeAfter(ObjNode *pAt, ObjNode *pNode)
{
    pAt->pNext->pPrev = pNode;
    pNode->pNext = pAt->pNext;
    pAt->pNext = pNode;
    pNode->pPrev = pAt;
}

// PrependListNode @ 0x00438a50 -- __fastcall(ECX = list, EDX = node).
// FUNCTION: ROADRASH 0x00438a50
void __fastcall PrependListNode(ObjList *pList, ObjNode *pNode)
{
    LinkListNodeAfter(pList->pHead, pNode);
}

// AppendListNode @ 0x00438a60 -- __fastcall(ECX = list, EDX = node).
// Tail-jumps into LinkListNodeBefore with the list's tail sentinel.
// FUNCTION: ROADRASH 0x00438a60
void __fastcall AppendListNode(ObjList *pList, ObjNode *pNode)
{
    LinkListNodeBefore(pList->pTail, pNode);
}

// UnlinkListNode @ 0x00438a70 -- __fastcall(ECX = node).
// Unlinks the node from whichever list holds it; its own links are left stale.
// FUNCTION: ROADRASH 0x00438a70
void __fastcall UnlinkListNode(ObjNode *pNode)
{
    pNode->pPrev->pNext = pNode->pNext;
    pNode->pNext->pPrev = pNode->pPrev;
}

// PopListTail @ 0x00438a80 -- __fastcall(ECX = list), node in EAX.
// Unlinks and returns the last node before the tail sentinel, or null when
// nothing sits between the two sentinels.
// FUNCTION: ROADRASH 0x00438a80
ObjNode *__fastcall PopListTail(ObjList *pList)
{
    ObjNode *pNode;

    if (pList->pHead->pNext == pList->pTail) {
        return 0;
    }
    pNode = pList->pTail->pPrev;
    UnlinkListNode(pNode);
    return pNode;
}

// InsertSortedListNode @ 0x00438aa0 -- __fastcall(ECX = list, EDX = node,
// stack = key byte offset, ascending flag), RET 8.
// Links the node in front of the first node whose int key at the offset is
// greater (ascending) or smaller (descending) than its own, else appends it.
// FUNCTION: ROADRASH 0x00438aa0
void __fastcall InsertSortedListNode(ObjList *pList, ObjNode *pNode, int nKeyOffset, char bAscending)
{
    ObjNode *pAt;
    int nKey;
    int nAt;

    pAt = pList->pHead->pNext;
    nKey = *(int *)((BYTE *)pNode + nKeyOffset);
    while (pAt->pNext) {
        nAt = *(int *)((BYTE *)pAt + nKeyOffset);
        if (bAscending) {
            if (nAt > nKey) {
                LinkListNodeBefore(pAt, pNode);
                return;
            }
        } else if (nAt < nKey) {
            LinkListNodeBefore(pAt, pNode);
            return;
        }
        pAt = pAt->pNext;
    }
    AppendListNode(pList, pNode);
}

// FreeListIfEmpty @ 0x00438b00 -- __fastcall(ECX = list).
// Frees the list header only when nothing sits between its two sentinels.
// FUNCTION: ROADRASH 0x00438b00
void __fastcall FreeListIfEmpty(ObjList *pList)
{
    if (pList->pTail == pList->pHead->pNext) {
        PoolFree(pList);
    }
}

// InitializeList @ 0x00438b20 -- __fastcall(ECX = list or null), list in EAX.
// A null list allocates a fresh 0x24-byte header from the pool; allocation
// failure returns null. Only a fresh header has its block cleared; an existing
// list keeps pBlock, which is why ResetObjectPool clears it after the call.
// FUNCTION: ROADRASH 0x00438b20
ObjList *__fastcall InitializeList(ObjList *pList)
{
    if (!pList) {
        pList = (ObjList *)PoolAlloc(sizeof(ObjList));
        if (!pList) {
            return 0;
        }
        pList->pBlock = 0;
    }
    pList->pHead = &pList->headSentinel;
    pList->pTail = &pList->tailSentinel;
    pList->pHead->pNext = pList->pTail;
    pList->pTail->pPrev = pList->pHead;
    pList->pHead->pPrev = 0;
    pList->pTail->pNext = 0;
    return pList;
}

// CreateObjectPool @ 0x00438b70 -- __fastcall(ECX = node size, EDX = node count,
// stack = list or null), RET 4; EAX = the list, or null when either allocation fails.
// Carves one pooled block into nodes and appends each to the list it returns to.
// FUNCTION: ROADRASH 0x00438b70
ObjList *__fastcall CreateObjectPool(int nNodeSize, int nCount, ObjList *pList)
{
    BYTE *pBlock;

    pBlock = (BYTE *)PoolAlloc(nCount * nNodeSize);
    if (!pBlock) {
        return 0;
    }
    pList = InitializeList(pList);
    if (!pList) {
        PoolFree(pBlock); return 0;
    }
    pList->pBlock = pBlock;
    for (; nCount > 0; nCount--) {
        AppendListNode(pList, (ObjNode *)pBlock);
        ((ObjNode *)pBlock)->pOwner = pList;
        pBlock += nNodeSize;
    }
    return pList;
}

// DestroyObjectPool @ 0x00438bd0 -- __fastcall(ECX = pool list).
// Releases the node block, then the pool header itself.
// FUNCTION: ROADRASH 0x00438bd0
void __fastcall DestroyObjectPool(ObjList *pPool)
{
    ResetObjectPool(pPool);
    PoolFree(pPool);
}

// ResetObjectPool @ 0x00438bf0 -- __fastcall(ECX = pool list).
// Frees the node block, re-links the empty sentinels and clears the block.
// FUNCTION: ROADRASH 0x00438bf0
void __fastcall ResetObjectPool(ObjList *pPool)
{
    PoolFree(pPool->pBlock);
    InitializeList(pPool);
    pPool->pBlock = 0;
}

// AcquirePoolNode @ 0x00438c10 -- __fastcall(ECX = pool list), node in EAX.
// A single jump to PopListTail; the entity allocator takes its nodes here.
// FUNCTION: ROADRASH 0x00438c10
ObjNode *__fastcall AcquirePoolNode(ObjList *pPool)
{
    return PopListTail(pPool);
}

// ReturnNodeToPool @ 0x00438c20 -- __fastcall(ECX = node).
// Unlinks the node and appends it back onto its owning free list.
// FUNCTION: ROADRASH 0x00438c20
void __fastcall ReturnNodeToPool(ObjNode *pNode)
{
    UnlinkListNode(pNode);
    AppendListNode(pNode->pOwner, pNode);
}

// ReturnAllNodesToPool @ 0x00438c40 -- __fastcall(ECX = list).
// Returns every live node to its owner, reading the successor before the move.
// FUNCTION: ROADRASH 0x00438c40
void __fastcall ReturnAllNodesToPool(ObjList *pList)
{
    ObjNode *pNode = pList->pHead->pNext;
    ObjNode *pNext;

    while (pNode->pNext) {
        pNext = pNode->pNext;
        UnlinkListNode(pNode);
        AppendListNode(pNode->pOwner, pNode);
        pNode = pNext;
    }
}
