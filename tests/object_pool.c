/* Exercise the imported list/pool implementation on both native pointer widths. */
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/game/OBJPOOL.H"
#include "../src/game/TILECORE.H"

#define REQUIRE(condition) do { \
    if (!(condition)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); exit(1); } \
} while (0)

ObjNode *__fastcall PopListTail(ObjList *list);

struct TestNode {
    ObjNode link;
    int key;
    unsigned sequence;
    uint64_t marker;
};

static struct Allocation { void *address; size_t bytes; } allocations[32];
static unsigned live_allocations, allocation_serial;
static int fail_next;

DWORD *__fastcall PoolAlloc(unsigned int bytes)
{
    unsigned slot;
    void *address = NULL;
    if (fail_next) { fail_next = 0; return NULL; }
    REQUIRE(bytes > 0);
#if defined(__x86_64__)
    {
        unsigned attempt;
        for (attempt = 0; attempt < 32 && !address; ++attempt) {
            uintptr_t requested = (uintptr_t)UINT64_C(0x4567000000) + ((uintptr_t)allocation_serial++ << 16);
            address = VirtualAlloc((void *)requested, bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        }
        REQUIRE(address && (uintptr_t)address > UINT32_MAX);
    }
#else
    ++allocation_serial;
    address = calloc(1, bytes);
    REQUIRE(address);
#endif
    for (slot = 0; slot < 32 && allocations[slot].address; ++slot) {}
    REQUIRE(slot < 32);
    allocations[slot].address = address;
    allocations[slot].bytes = bytes;
    ++live_allocations;
    return address;
}

void __fastcall PoolFree(void *address)
{
    unsigned slot;
    if (!address) return;
    for (slot = 0; slot < 32 && allocations[slot].address != address; ++slot) {}
    REQUIRE(slot < 32);
#if defined(__x86_64__)
    REQUIRE(VirtualFree(address, 0, MEM_RELEASE));
#else
    free(address);
#endif
    allocations[slot].address = NULL;
    --live_allocations;
}

static size_t allocation_size(void *address)
{
    unsigned slot;
    for (slot = 0; slot < 32; ++slot) {
        if (allocations[slot].address == address) return allocations[slot].bytes;
    }
    REQUIRE(0 && "unknown pool allocation");
    return 0;
}

static unsigned count_list(const ObjList *list)
{
    const ObjNode *previous, *node;
    unsigned count = 0;
    REQUIRE(list->pHead == &list->headSentinel && list->pTail == &list->tailSentinel);
    REQUIRE(!list->pHead->pPrev && !list->pTail->pNext);
    previous = list->pHead;
    for (node = previous->pNext; node != list->pTail; node = node->pNext) {
        REQUIRE(node && node->pPrev == previous && ++count <= 128);
        previous = node;
    }
    REQUIRE(list->pTail->pPrev == previous);
    return count;
}

static void basic_lists(void)
{
    ObjList list = {0};
    struct TestNode nodes[4] = {0};
    unsigned i;
    list.pBlock = &list;
    REQUIRE(InitializeList(&list) == &list && list.pBlock == &list);
    REQUIRE(count_list(&list) == 0 && !PopListTail(&list));
    AppendListNode(&list, &nodes[1].link);
    PrependListNode(&list, &nodes[0].link);
    LinkListNodeAfter(&nodes[1].link, &nodes[3].link);
    LinkListNodeBefore(&nodes[3].link, &nodes[2].link);
    REQUIRE(count_list(&list) == 4);
    for (i = 4; i > 0; --i) REQUIRE(PopListTail(&list) == &nodes[i - 1].link);
    REQUIRE(count_list(&list) == 0);
    fail_next = 1;
    REQUIRE(!InitializeList(NULL) && !live_allocations);
    fail_next = 1;
    REQUIRE(!CreateObjectPool(sizeof(struct TestNode), 8, NULL) && !live_allocations);
    {
        ObjList *allocated = InitializeList(NULL);
        REQUIRE(allocated && allocation_size(allocated) == sizeof(ObjList));
        AppendListNode(allocated, &nodes[0].link);
        FreeListIfEmpty(allocated);
        REQUIRE(live_allocations == 1);
        UnlinkListNode(&nodes[0].link);
        FreeListIfEmpty(allocated);
        REQUIRE(!live_allocations);
    }
}

static void pool_round(char ascending, int supplied_header)
{
    static const int keys[] = {INT_MIN, 0, INT_MAX, -1, 7, 0, -7, INT_MIN};
    ObjList stack_header = {0}, live = {0};
    ObjList *pool = CreateObjectPool(sizeof(struct TestNode), 64, supplied_header ? &stack_header : NULL);
    struct TestNode *block;
    ObjNode *node;
    int previous_key = 0, first = 1;
    unsigned previous_sequence = 0, i;
    REQUIRE(pool && count_list(pool) == 64);
    REQUIRE(allocation_size(pool->pBlock) == 64 * sizeof(struct TestNode));
    if (!supplied_header) REQUIRE(allocation_size(pool) == sizeof(ObjList));
    block = pool->pBlock;
    for (i = 0; i < 64; ++i) block[i].marker = UINT64_C(0x123456789abcdef0) ^ i;
    InitializeList(&live);
    for (i = 0; i < 64; ++i) {
        struct TestNode *entry = (struct TestNode *)AcquirePoolNode(pool);
        REQUIRE(entry == &block[63 - i] && entry->link.pOwner == pool);
        entry->key = keys[i % 8];
        entry->sequence = i;
        InsertSortedListNode(&live, &entry->link, offsetof(struct TestNode, key), ascending);
        REQUIRE(count_list(pool) == 63 - i && count_list(&live) == i + 1);
    }
    REQUIRE(!AcquirePoolNode(pool));
    for (node = live.pHead->pNext; node != live.pTail; node = node->pNext) {
        struct TestNode *entry = (struct TestNode *)node;
        if (!first) {
            REQUIRE(ascending ? previous_key <= entry->key : previous_key >= entry->key);
            if (previous_key == entry->key) REQUIRE(previous_sequence < entry->sequence);
        }
        first = 0;
        previous_key = entry->key;
        previous_sequence = entry->sequence;
    }
    node = live.pHead->pNext;
    ReturnNodeToPool(node);
    REQUIRE(count_list(pool) == 1 && count_list(&live) == 63);
    REQUIRE(AcquirePoolNode(pool) == node);
    PrependListNode(&live, node);
    ReturnAllNodesToPool(&live);
    REQUIRE(count_list(pool) == 64 && count_list(&live) == 0);
    for (i = 0; i < 64; ++i) {
        REQUIRE(block[i].marker == (UINT64_C(0x123456789abcdef0) ^ i));
        REQUIRE(block[i].link.pOwner == pool);
    }
    ResetObjectPool(pool);
    REQUIRE(!pool->pBlock && count_list(pool) == 0);
    if (!supplied_header) DestroyObjectPool(pool);
    REQUIRE(!live_allocations);
}

int main(void)
{
    REQUIRE(sizeof(ObjNode) == 3 * sizeof(void *));
    REQUIRE(sizeof(ObjList) == 9 * sizeof(void *));
    REQUIRE(sizeof(RejoinEdgeNode) == sizeof(ObjNode) + 2 * sizeof(int) + sizeof(void *));
    basic_lists();
    pool_round(0, 0);
    pool_round(1, 0);
    pool_round(0, 1);
    pool_round(1, 1);
    puts("Object-pool allocation, stable sorting, links, recycling and native pointer traversal passed.");
    return 0;
}
