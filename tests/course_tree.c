#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "../src/compat/course_tree_native.h"

#define REQUIRE(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(1); \
    } \
} while (0)

enum { NOD_BYTES = 20 + 7 * 32, SGS_BYTES = 512, FIXTURE_BYTES = 1024 };
static int fail_calloc;
void *__real_calloc(size_t count, size_t size);
void *__wrap_calloc(size_t count, size_t size)
{
    if (fail_calloc) {
        fail_calloc = 0;
        return NULL;
    }
    return __real_calloc(count, size);
}

static void put_u32(unsigned char *image, size_t offset, uint32_t value)
{
    image[offset] = (unsigned char)value;
    image[offset + 1] = (unsigned char)(value >> 8);
    image[offset + 2] = (unsigned char)(value >> 16);
    image[offset + 3] = (unsigned char)(value >> 24);
}

static unsigned char *high_memory(size_t size)
{
#if defined(__x86_64__)
    unsigned i;
    for (i = 0; i < 64; ++i) {
        uintptr_t hint = (uintptr_t)UINT64_C(0x6789000000) + ((uintptr_t)i << 16);
        unsigned char *memory = (unsigned char *)VirtualAlloc((void *)hint, size,
            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (memory) {
            REQUIRE((uintptr_t)memory > UINT32_MAX);
            return memory;
        }
    }
    REQUIRE(0 && "unable to allocate high-address course fixture");
    return NULL;
#else
    unsigned char *memory = (unsigned char *)malloc(size);
    REQUIRE(memory);
    return memory;
#endif
}

static void free_high_memory(void *memory)
{
#if defined(__x86_64__)
    REQUIRE(VirtualFree(memory, 0, MEM_RELEASE));
#else
    free(memory);
#endif
}

static void make_fixture(unsigned char *memory)
{
    unsigned char *nod = memory;
    unsigned char *sgs = memory + 512;
    size_t i;
    memset(memory, 0, FIXTURE_BYTES);

    /* NOD has seven fixed 32-byte records: segment, split, two roads, merge,
     * and the two terminator types. The road/fork links deliberately share
     * nodes and form back-edges like the runtime course graph. */
    put_u32(nod, 0, UINT32_C(0x4e4f4420));
    put_u32(nod, 4, NOD_BYTES);
    put_u32(nod, 8, 7);
    put_u32(nod, 16, 20);
    put_u32(nod, 20, RR95_COURSE_NODE_SEGMENT);
    put_u32(nod, 24, UINT32_C(0xffff));
    put_u32(nod, 28, 52);
    put_u32(nod, 36, 0);
    put_u32(nod, 40, 0x100);
    put_u32(nod, 44, 0);

    put_u32(nod, 52, RR95_COURSE_NODE_SPLIT);
    put_u32(nod, 56, UINT32_C(0xffff));
    put_u32(nod, 60, 84);
    put_u32(nod, 64, 116);
    put_u32(nod, 68, 20);
    put_u32(nod, 72, 0x200);
    nod[52 + 0x18] = 0;
    nod[52 + 0x19] = 1;

    put_u32(nod, 84, RR95_COURSE_NODE_SEGMENT);
    put_u32(nod, 92, 148);
    put_u32(nod, 96, 52);
    put_u32(nod, 100, 1);
    put_u32(nod, 104, 0x140);

    put_u32(nod, 116, RR95_COURSE_NODE_SEGMENT);
    put_u32(nod, 124, 148);
    put_u32(nod, 128, 52);
    put_u32(nod, 132, 0);
    put_u32(nod, 136, 0x140);

    put_u32(nod, 148, RR95_COURSE_NODE_MERGE);
    put_u32(nod, 156, 84);
    put_u32(nod, 160, 180);
    put_u32(nod, 164, 116);
    put_u32(nod, 168, 0x180);
    nod[148 + 0x18] = 1;
    nod[148 + 0x19] = 0;

    put_u32(nod, 180, RR95_COURSE_NODE_START);
    put_u32(nod, 212, RR95_COURSE_NODE_END);

    put_u32(sgs, 0, UINT32_C(0x53475320));
    put_u32(sgs, 4, SGS_BYTES);
    put_u32(sgs, 8, 2);
    for (i = 0; i < 2; ++i) {
        size_t record = 16 + i * 52;
        size_t path_offset = i ? 192 : 128;
        size_t field;
        put_u32(sgs, record, i ? 4 : 3);
        put_u32(sgs, record + 4, (uint32_t)path_offset);
        for (field = 1; field < 7; ++field)
            put_u32(sgs, record + (field + 1) * 4, (uint32_t)(280 + field * 4));
        put_u32(sgs, record + 32, 0); /* pFork is bound to the native graph later. */
        put_u32(sgs, record + 36, 316); /* RSEC */
        put_u32(sgs, record + 40, 0x31);
        put_u32(sgs, record + 44, 0x22);
        put_u32(sgs, record + 48, 0xdeadbeef); /* Runtime ID is reassigned. */
        put_u32(sgs, path_offset, UINT32_C(0x52505448));
        put_u32(sgs, path_offset + 4, (uint32_t)(16 + (i ? 4 : 3) * 2));
        put_u32(sgs, path_offset + 8, (uint32_t)(i ? 4 : 3));
    }
}

static void success_tests(unsigned char *memory)
{
    unsigned char before[FIXTURE_BYTES];
    RR95CourseTree tree = {0};
    RR95CourseNode *root, *split, *left, *right, *merge, *start, *end;
    memcpy(before, memory, sizeof(before));

    REQUIRE(rr95_course_tree_decode(memory, NOD_BYTES, memory + 512, SGS_BYTES, &tree) ==
            RR95_COURSE_DECODE_OK);
    REQUIRE(tree.node_count == 7 && tree.segment_count == 2);
    root = rr95_course_tree_root(&tree);
    split = rr95_course_tree_node(&tree, 1);
    left = rr95_course_tree_node(&tree, 2);
    right = rr95_course_tree_node(&tree, 3);
    merge = rr95_course_tree_node(&tree, 4);
    start = rr95_course_tree_node(&tree, 5);
    end = rr95_course_tree_node(&tree, 6);
    REQUIRE(root == rr95_course_tree_node(&tree, 0));
    REQUIRE(root->type == RR95_COURSE_NODE_SEGMENT && root->segment == rr95_course_tree_segment(&tree, 0));
    REQUIRE(root->links[0] == split && !root->links[1] && root->length == 0x100);
    REQUIRE(split->type == RR95_COURSE_NODE_SPLIT && split->trunk == root);
    REQUIRE(split->links[0] == left && split->links[1] == right);
    REQUIRE(split->branches[0] == 0 && split->branches[1] == 1 && split->snapshot == NULL);
    REQUIRE(left->links[0] == merge && left->links[1] == split);
    REQUIRE(right->links[0] == merge && right->links[1] == split);
    REQUIRE(merge->type == RR95_COURSE_NODE_MERGE && merge->trunk == right);
    REQUIRE(merge->links[0] == left && merge->links[1] == start);
    REQUIRE(start->type == RR95_COURSE_NODE_START && end->type == RR95_COURSE_NODE_END);
    REQUIRE((root->flags & 0x16u) == 0);
    REQUIRE(left->segment == rr95_course_tree_segment(&tree, 1));
    REQUIRE(left->segment->id == 2 && left->segment->length == 4);
    REQUIRE(left->segment->chunks[0] == (const void *)(memory + 512 + 192));
    REQUIRE(left->segment->chunk_offsets[0] == 192);
    REQUIRE(left->segment->chunks[1] == (const void *)(memory + 512 + 284));
    REQUIRE(left->segment->chunks[6] == (const void *)(memory + 512 + 304));
    REQUIRE(left->segment->chunks[7] == (const void *)(memory + 512 + 316));
    REQUIRE(left->segment->finish_distance == 0x31 && left->segment->finish_offset == 0x22);
    REQUIRE(left->segment->id == 2 && left->segment->fork_runtime == NULL);
    REQUIRE(!rr95_course_tree_node(&tree, tree.node_count));
    REQUIRE(!rr95_course_tree_segment(&tree, tree.segment_count));
    REQUIRE(!memcmp(before, memory, sizeof(before)));
    rr95_course_tree_destroy(&tree);
    rr95_course_tree_destroy(&tree);
    REQUIRE(!tree.root && !tree.nodes && !tree.segments && !tree.node_count && !tree.segment_count);
}

static RR95CourseDecodeStatus decode(unsigned char *memory)
{
    RR95CourseTree tree = {0};
    RR95CourseDecodeStatus status = rr95_course_tree_decode(memory, NOD_BYTES,
        memory + 512, SGS_BYTES, &tree);
    if (status != RR95_COURSE_DECODE_OK)
        REQUIRE(!tree.root && !tree.nodes && !tree.segments);
    rr95_course_tree_destroy(&tree);
    return status;
}

static void malformed_tests(unsigned char *memory)
{
    unsigned char before[FIXTURE_BYTES];
    size_t i;
    memcpy(before, memory, sizeof(before));

    REQUIRE(rr95_course_tree_decode(NULL, NOD_BYTES, memory + 512, SGS_BYTES, &(RR95CourseTree){0}) ==
            RR95_COURSE_DECODE_INVALID_ARGUMENT);
    REQUIRE(rr95_course_tree_decode(memory, NOD_BYTES, memory + 512, SGS_BYTES, NULL) ==
            RR95_COURSE_DECODE_INVALID_ARGUMENT);

    put_u32(memory, 0, 0);
    REQUIRE(decode(memory) == RR95_COURSE_DECODE_INVALID_HEADER);
    memcpy(memory, before, sizeof(before));
    put_u32(memory, 4, 19);
    REQUIRE(decode(memory) == RR95_COURSE_DECODE_INVALID_HEADER);
    memcpy(memory, before, sizeof(before));
    put_u32(memory, 4, NOD_BYTES - 1);
    REQUIRE(decode(memory) == RR95_COURSE_DECODE_MALFORMED_RECORD);
    memcpy(memory, before, sizeof(before));
    put_u32(memory, 16, 21);
    REQUIRE(decode(memory) == RR95_COURSE_DECODE_OUT_OF_RANGE);
    memcpy(memory, before, sizeof(before));
    put_u32(memory, 20, 9);
    REQUIRE(decode(memory) == RR95_COURSE_DECODE_INVALID_NODE);
    memcpy(memory, before, sizeof(before));
    put_u32(memory, 28, UINT32_MAX);
    REQUIRE(decode(memory) == RR95_COURSE_DECODE_OUT_OF_RANGE);
    memcpy(memory, before, sizeof(before));
    put_u32(memory, 100, 2);
    REQUIRE(decode(memory) == RR95_COURSE_DECODE_INVALID_SEGMENT);
    memcpy(memory, before, sizeof(before));

    put_u32(memory + 512, 0, 0);
    REQUIRE(decode(memory) == RR95_COURSE_DECODE_INVALID_HEADER);
    memcpy(memory, before, sizeof(before));
    put_u32(memory + 512, 4, SGS_BYTES + 1);
    REQUIRE(decode(memory) == RR95_COURSE_DECODE_INVALID_HEADER);
    memcpy(memory, before, sizeof(before));
    put_u32(memory + 512, 8, UINT32_MAX);
    REQUIRE(decode(memory) == RR95_COURSE_DECODE_LIMIT);
    memcpy(memory, before, sizeof(before));
    for (i = 0; i < RR95_COURSE_CHUNK_POINTER_COUNT; ++i) {
        size_t wire_field = i < 7 ? i : 8;
        put_u32(memory + 512, 20 + wire_field * 4, UINT32_MAX);
        REQUIRE(decode(memory) == RR95_COURSE_DECODE_OUT_OF_RANGE);
        memcpy(memory, before, sizeof(before));
    }
    put_u32(memory + 512, 20, 128);
    put_u32(memory + 512 + 128, 0, 0);
    REQUIRE(decode(memory) == RR95_COURSE_DECODE_MALFORMED_RECORD);
    memcpy(memory, before, sizeof(before));
    put_u32(memory + 512 + 128, 4, 15);
    REQUIRE(decode(memory) == RR95_COURSE_DECODE_MALFORMED_RECORD);
    memcpy(memory, before, sizeof(before));
    put_u32(memory + 512 + 128, 8, UINT32_MAX);
    REQUIRE(decode(memory) == RR95_COURSE_DECODE_LIMIT ||
            decode(memory) == RR95_COURSE_DECODE_MALFORMED_RECORD);
    memcpy(memory, before, sizeof(before));

    fail_calloc = 1;
    REQUIRE(decode(memory) == RR95_COURSE_DECODE_ALLOCATION_FAILED);
    REQUIRE(!memcmp(before, memory, sizeof(before)));
}

static void retail_headers_and_terminals(unsigned char *memory)
{
    enum { COMPACT_BYTES = 20 + 5 * 32 + 2 * 8 };
    RR95CourseTree tree = {0};
    make_fixture(memory);
    memmove(memory + 60, memory + 52, 4 * 32);
    put_u32(memory, 0, UINT32_C(0x524e4f44)); /* RNOD inside the NOD archive entry. */
    put_u32(memory + 512, 0, UINT32_C(0x52534753)); /* RSGS inside SGS. */
    put_u32(memory, 4, COMPACT_BYTES);
    put_u32(memory, 28, 60);
    put_u32(memory, 32, 52);
    put_u32(memory, 52, RR95_COURSE_NODE_START);
    put_u32(memory, 56, 0);
    put_u32(memory, 68, 92);
    put_u32(memory, 72, 124);
    put_u32(memory, 100, 156);
    put_u32(memory, 104, 60);
    put_u32(memory, 132, 156);
    put_u32(memory, 136, 60);
    put_u32(memory, 164, 92);
    put_u32(memory, 168, 188);
    put_u32(memory, 172, 124);
    put_u32(memory, 188, RR95_COURSE_NODE_END);
    put_u32(memory, 192, 0);
    REQUIRE(rr95_course_tree_decode(memory, COMPACT_BYTES, memory + 512, SGS_BYTES, &tree) == RR95_COURSE_DECODE_OK);
    REQUIRE(tree.root->links[0]->source_offset == 60 && tree.root->links[1]->type == RR95_COURSE_NODE_START);
    RR95CourseNode *merge = tree.root->links[0]->links[1]->links[0];
    REQUIRE(merge->trunk->source_offset == 124 && merge->links[1]->type == RR95_COURSE_NODE_END);
    rr95_course_tree_destroy(&tree);
    put_u32(memory, 32, 56); /* A link into the flags of the short start marker. */
    REQUIRE(decode(memory) == RR95_COURSE_DECODE_OUT_OF_RANGE);
    put_u32(memory, 32, 52);
    put_u32(memory, 4, COMPACT_BYTES - 1);
    REQUIRE(decode(memory) == RR95_COURSE_DECODE_MALFORMED_RECORD);
}

static unsigned char *before_no_access(size_t bytes, void **reservation)
{
    size_t span = (bytes + 4095) & ~(size_t)4095;
    unsigned char *base = (unsigned char *)VirtualAlloc(NULL, span + 4096, MEM_RESERVE, PAGE_NOACCESS);
    REQUIRE(base && VirtualAlloc(base, span, MEM_COMMIT, PAGE_READWRITE) == base);
    *reservation = base;
    memset(base, 0, span);
    return base + span - bytes;
}

static void bound_tests(unsigned char *memory)
{
    enum { SHORT_SGS = 16 + 40 };
    void *reservation;
    unsigned char *sgs = before_no_access(SHORT_SGS, &reservation);
    make_fixture(memory);
    put_u32(sgs, 0, UINT32_C(0x53475320));
    put_u32(sgs, 4, SHORT_SGS);
    put_u32(sgs, 8, 1);
    REQUIRE(rr95_course_tree_decode(memory, NOD_BYTES, sgs, SHORT_SGS, &(RR95CourseTree){0}) ==
            RR95_COURSE_DECODE_MALFORMED_RECORD);
    REQUIRE(VirtualFree(reservation, 0, MEM_RELEASE));
    put_u32(memory + 512 + 128, 4, 16 + 3 * 2 - 1);
    REQUIRE(decode(memory) == RR95_COURSE_DECODE_MALFORMED_RECORD);
    put_u32(memory + 512 + 128, 4, 16 + 3 * 2);
    REQUIRE(decode(memory) == RR95_COURSE_DECODE_OK);
}

int main(void)
{
    unsigned char *memory = high_memory(FIXTURE_BYTES);
    make_fixture(memory);
#if defined(__x86_64__)
    REQUIRE((uintptr_t)memory > UINT32_MAX);
#endif
    success_tests(memory);
    malformed_tests(memory);
    REQUIRE(memory[0] == (unsigned char)UINT32_C(0x4e4f4420));
    bound_tests(memory);
    retail_headers_and_terminals(memory);
    free_high_memory(memory);
    puts("Native course graph sidecars preserve serialized NOD/SGS images and links.");
    return 0;
}
