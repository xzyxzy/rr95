/* Synthetic MAF trees verify fixed-width offsets become native pointers safely. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "../src/compat/maf_tree_native.h"
#include "maf_lookup_fixture.h"

#define REQUIRE(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(1); \
    } \
} while (0)

enum { FIXTURE_SIZE = 256 };
static const uint32_t TAG_ANIM = 0x414e494d, TAG_FORM = 0x464f524d;
static const uint32_t TAG_RRAN = 0x5252414e, TAG_OFSS = 0x4f465353;
static const uint32_t TAG_CANS = 0x43414e53;

struct ResolverState {
    uint32_t reject_offset;
    unsigned calls;
};

static void put_u32(unsigned char *image, size_t offset, uint32_t value)
{
    unsigned i;
    for (i = 0; i < 4; ++i) image[offset + i] = (unsigned char)(value >> (i * 8));
}

static uint32_t read_u32(const unsigned char *image, size_t offset)
{
    return (uint32_t)image[offset] | (uint32_t)image[offset + 1] << 8 |
           (uint32_t)image[offset + 2] << 16 | (uint32_t)image[offset + 3] << 24;
}

static void *resolve_chunk(void *opaque, const void *image, size_t image_size,
                           uint32_t offset, uint32_t first_word)
{
    struct ResolverState *state = (struct ResolverState *)opaque;
    ++state->calls;
    if (offset == state->reject_offset || offset > image_size || image_size - offset < 4 ||
        read_u32((const unsigned char *)image, offset) != first_word) return NULL;
    return (void *)((const unsigned char *)image + offset);
}

static void make_fixture(unsigned char *image)
{
    memset(image, 0, FIXTURE_SIZE);
    /* Each table's child offsets are relative to that table, not the image. */
    put_u32(image, 0, 2); put_u32(image, 4, 16); put_u32(image, 8, 32);
    put_u32(image, 16, 3); put_u32(image, 20, 32); put_u32(image, 24, 48); put_u32(image, 28, 64);
    put_u32(image, 32, 1); put_u32(image, 36, 64);
    put_u32(image, 48, TAG_ANIM);
    put_u32(image, 64, 2); put_u32(image, 68, 48); put_u32(image, 72, 64);
    put_u32(image, 80, TAG_FORM); put_u32(image, 96, TAG_RRAN);
    put_u32(image, 112, TAG_OFSS); put_u32(image, 128, TAG_CANS);
}

static void *high_memory(size_t bytes)
{
#if defined(__x86_64__)
    unsigned i;
    for (i = 0; i < 64; ++i) {
        uintptr_t hint = (uintptr_t)UINT64_C(0x5678000000) + ((uintptr_t)i << 16);
        void *memory = VirtualAlloc((void *)hint, bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (memory) {
            REQUIRE((uintptr_t)memory > UINT32_MAX);
            return memory;
        }
    }
    REQUIRE(0);
    return NULL;
#else
    void *memory = malloc(bytes);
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

static void decode_fixture_tests(void)
{
    unsigned char *image = (unsigned char *)high_memory(FIXTURE_SIZE);
    unsigned char before[FIXTURE_SIZE];
    struct ResolverState resolver = {UINT32_MAX, 0};
    RR95MafTree tree = {0};
    RR95MafDecodeStatus status;
    RR95MafArray *table, *nested;

    make_fixture(image);
    memcpy(before, image, sizeof(before));
    status = rr95_maf_decode_tree(image, FIXTURE_SIZE, 0, resolve_chunk, &resolver, &tree);
    REQUIRE(status == RR95_MAF_DECODE_OK && tree.root);
    REQUIRE(tree.root->count == 2 && resolver.calls == 5);
    table = (RR95MafArray *)rr95_maf_array_get(tree.root, 0);
    REQUIRE(table && table->count == 3);
    REQUIRE(rr95_maf_array_get(table, 0) == image + 48);
    nested = (RR95MafArray *)rr95_maf_array_get(table, 1);
    REQUIRE(nested && nested->count == 2);
    REQUIRE(rr95_maf_array_get(nested, 0) == image + 112);
    REQUIRE(rr95_maf_array_get(nested, 1) == image + 128);
    REQUIRE(rr95_maf_array_get(table, 2) == image + 80);
    table = (RR95MafArray *)rr95_maf_array_get(tree.root, 1);
    REQUIRE(table && table->count == 1 && rr95_maf_array_get(table, 0) == image + 96);
    REQUIRE(!rr95_maf_array_get(table, 1));
#if defined(__x86_64__)
    REQUIRE((uintptr_t)image > UINT32_MAX);
    REQUIRE((uintptr_t)rr95_maf_array_get(table, 0) > UINT32_MAX);
#endif
    REQUIRE(!memcmp(image, before, sizeof(before)));
    rr95_maf_destroy_tree(&tree);
    REQUIRE(!tree.root && !tree.owned_arrays && !tree.view_buckets && !tree.view_bucket_count);
    free_high_memory(image);
}

static void shared_array_tests(void)
{
    unsigned char image[32] = {0};
    struct ResolverState resolver = {UINT32_MAX, 0};
    RR95MafTree tree = {0};
    put_u32(image, 0, 2); put_u32(image, 4, 16); put_u32(image, 8, 16);
    put_u32(image, 16, 0);
    REQUIRE(rr95_maf_decode_tree(image, sizeof(image), 0, resolve_chunk, &resolver, &tree) == RR95_MAF_DECODE_OK);
    REQUIRE(tree.root->count == 2 && tree.root->items[0] == tree.root->items[1]);
    REQUIRE(((RR95MafArray *)tree.root->items[0])->count == 0);
    REQUIRE(!resolver.calls);
    rr95_maf_destroy_tree(&tree);
}

static void sparse_image_tests(void)
{
    enum { TABLES = 21, FIRST_TABLE = 128, IMAGE_BYTES = 2 * 1024 * 1024, CHUNK = IMAGE_BYTES - 4 };
    unsigned char *image = (unsigned char *)high_memory(IMAGE_BYTES);
    struct ResolverState resolver = {UINT32_MAX, 0};
    RR95MafTree tree = {0};
    unsigned i;

    put_u32(image, 0, TABLES + 1);
    for (i = 0; i < TABLES; ++i) {
        uint32_t table = FIRST_TABLE + i * 8;
        put_u32(image, 4 + i * 4, table);
        put_u32(image, table, 1);
        put_u32(image, table + 4, CHUNK - table);
    }
    put_u32(image, 4 + TABLES * 4, FIRST_TABLE);
    put_u32(image, CHUNK, TAG_FORM);

    REQUIRE(rr95_maf_decode_tree(image, IMAGE_BYTES, 0, resolve_chunk, &resolver, &tree) == RR95_MAF_DECODE_OK);
    REQUIRE(tree.view_bucket_count <= 4 * (TABLES + 1));
    REQUIRE(resolver.calls == TABLES && tree.root->items[0] == tree.root->items[TABLES]);
    for (i = 0; i <= TABLES; ++i) REQUIRE(rr95_maf_get_entry(&tree, i, 0) == image + CHUNK);
    rr95_maf_destroy_tree(&tree);
    free_high_memory(image);
}

static void invalid_tree_tests(void)
{
    unsigned char image[32] = {0};
    struct ResolverState resolver = {UINT32_MAX, 0};
    RR95MafTree tree = {0};

    put_u32(image, 0, 1); put_u32(image, 4, UINT32_MAX);
    REQUIRE(rr95_maf_decode_tree(image, sizeof(image), 0, resolve_chunk, &resolver, &tree) == RR95_MAF_DECODE_OUT_OF_RANGE);
    REQUIRE(!tree.root && !tree.owned_arrays && !tree.view_buckets && !tree.view_bucket_count);

    put_u32(image, 16, 1); put_u32(image, 20, UINT32_C(0xfffffff0));
    REQUIRE(rr95_maf_decode_tree(image, sizeof(image), 16, resolve_chunk, &resolver, &tree) == RR95_MAF_DECODE_OUT_OF_RANGE);
    REQUIRE(!tree.root && !tree.owned_arrays && !tree.view_buckets && !tree.view_bucket_count);

    put_u32(image, 0, 2); put_u32(image, 4, 16); put_u32(image, 8, 0);
    REQUIRE(rr95_maf_decode_tree(image, 8, 0, resolve_chunk, &resolver, &tree) == RR95_MAF_DECODE_MALFORMED_ARRAY);

    put_u32(image, 0, 1); put_u32(image, 4, 0);
    REQUIRE(rr95_maf_decode_tree(image, sizeof(image), 0, resolve_chunk, &resolver, &tree) == RR95_MAF_DECODE_CYCLE);

    put_u32(image, 0, TAG_ANIM);
    REQUIRE(rr95_maf_decode_tree(image, sizeof(image), 0, resolve_chunk, &resolver, &tree) == RR95_MAF_DECODE_INVALID_ROOT);

    put_u32(image, 0, 1); put_u32(image, 4, 16); put_u32(image, 16, TAG_FORM);
    resolver.reject_offset = 16;
    REQUIRE(rr95_maf_decode_tree(image, sizeof(image), 0, resolve_chunk, &resolver, &tree) == RR95_MAF_DECODE_CHUNK_REJECTED);

    REQUIRE(rr95_maf_decode_tree(NULL, sizeof(image), 0, resolve_chunk, &resolver, &tree) == RR95_MAF_DECODE_INVALID_ARGUMENT);
    REQUIRE(rr95_maf_decode_tree(image, sizeof(image), 0, NULL, &resolver, &tree) == RR95_MAF_DECODE_INVALID_ARGUMENT);
    REQUIRE(rr95_maf_decode_tree(image, sizeof(image), 0, resolve_chunk, &resolver, NULL) == RR95_MAF_DECODE_INVALID_ARGUMENT);
}

static void lookup_tests(void)
{
    unsigned char image[192] = {0};
    struct ResolverState resolver = {UINT32_MAX, 0};
    RR95MafTree tree = {0};

    put_u32(image, 0, 1); put_u32(image, 4, 16);
    put_u32(image, 16, 2); put_u32(image, 20, 64); put_u32(image, 24, 48);
    put_u32(image, 64, 1); put_u32(image, 68, 32);
    put_u32(image, 96, 1); put_u32(image, 100, 32);
    put_u32(image, 128, 2); put_u32(image, 132, 32); put_u32(image, 136, 48);
    put_u32(image, 80, TAG_FORM);
    put_u32(image, 160, TAG_CANS);
    put_u32(image, 176, TAG_RRAN);

    REQUIRE(rr95_maf_decode_tree(image, sizeof(image), 0, resolve_chunk, &resolver, &tree) == RR95_MAF_DECODE_OK);
    REQUIRE(rr95_maf_get_entry(&tree, 0, 0) == image + 80);
    REQUIRE(rr95_maf_get_entry(&tree, 0, 1) != NULL);
    REQUIRE(rr95_maf_get_leaf(&tree, 0, 1, 0) ==
            rr95_maf_array_get((const RR95MafArray *)rr95_maf_get_entry(&tree, 0, 1), 0));
    REQUIRE(rr95_maf_get_group_leaf(&tree, 0, 1, 0, 0) ==
            rr95_maf_array_get((const RR95MafArray *)rr95_maf_get_leaf(&tree, 0, 1, 0), 0));
    REQUIRE(rr95_maf_get_group_leaf_item(&tree, 0, 1, 0, 0, 1) == image + 176);
    REQUIRE(!rr95_maf_get_leaf(&tree, 0, 0, 0));
    REQUIRE(!rr95_maf_get_entry(&tree, 1, 0));
    REQUIRE(!rr95_maf_get_group_leaf(&tree, 0, 1, 1, 0));
    REQUIRE(!rr95_maf_get_group_leaf_item(&tree, 0, 1, 0, 0, 2));
    REQUIRE(!rr95_maf_get_entry(NULL, 0, 0));
    rr95_maf_destroy_tree(&tree);
}

static void *path_item(const RR95MafArray *root, unsigned path, unsigned depth)
{
    const RR95MafArray *array = root;
    void *item = NULL;
    unsigned level;
    for (level = 0; level < depth; ++level) {
        REQUIRE(array && array->count == 2);
        item = array->items[maf_lookup_index(path, level)];
        array = (const RR95MafArray *)item;
    }
    return item;
}

static void group_leaf_tests(void)
{
    unsigned char *image = (unsigned char *)high_memory(MAF_LOOKUP_BYTES);
    struct ResolverState resolver = {UINT32_MAX, 0};
    RR95MafTree tree = {0};
    unsigned path;

    maf_lookup_make(image);
    REQUIRE(rr95_maf_decode_tree(image, MAF_LOOKUP_BYTES, 0, resolve_chunk, &resolver, &tree) == RR95_MAF_DECODE_OK);
    REQUIRE(resolver.calls == MAF_LOOKUP_PATHS);
    for (path = 0; path < MAF_LOOKUP_PATHS; ++path) {
        unsigned t = maf_lookup_index(path, 0), e = maf_lookup_index(path, 1), g = maf_lookup_index(path, 2);
        unsigned l = maf_lookup_index(path, 3), i = maf_lookup_index(path, 4);
        unsigned char *chunk = image + maf_lookup_chunk(path);
        const RR95MafArray *leaves = (const RR95MafArray *)rr95_maf_get_group_leaf(&tree, t, e, g, l);
        REQUIRE(path_item(tree.root, path, 5) == chunk && read_u32(chunk, 4) == maf_lookup_marker(path));
        REQUIRE(rr95_maf_get_group_leaf_item(&tree, t, e, g, l, i) == chunk);
        REQUIRE(leaves && leaves == path_item(tree.root, path, 4) && rr95_maf_array_get(leaves, i) == chunk);
        REQUIRE(rr95_maf_get_leaf(&tree, t, e, g) == path_item(tree.root, path, 3));
        REQUIRE(rr95_maf_get_entry(&tree, t, e) == path_item(tree.root, path, 2));
    }
    REQUIRE(rr95_maf_get_group_leaf(&tree, 1, 0, 0, 1) != rr95_maf_get_group_leaf(&tree, 1, 0, 1, 0));
    REQUIRE(rr95_maf_get_group_leaf(&tree, 0, 1, 1, 0) != rr95_maf_get_group_leaf(&tree, 1, 0, 1, 0));
    REQUIRE(!rr95_maf_get_entry(&tree, 2, 0) && !rr95_maf_get_entry(&tree, 0, 2));
    REQUIRE(!rr95_maf_get_leaf(&tree, 1, 1, 2) && !rr95_maf_get_group_leaf(&tree, 1, 1, 2, 0));
    REQUIRE(!rr95_maf_get_group_leaf(&tree, 1, 1, 0, 2) && !rr95_maf_get_group_leaf_item(&tree, 1, 1, 1, 1, 2));
    rr95_maf_destroy_tree(&tree);
    free_high_memory(image);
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

static void boundary_tests(void)
{
    struct ResolverState resolver = {UINT32_MAX, 0};
    RR95MafTree tree = {0};
    void *reservation;
    unsigned char *image = before_no_access(16, &reservation);
    unsigned arrays;

    put_u32(image, 0, 1); put_u32(image, 4, 14);
    REQUIRE(rr95_maf_decode_tree(image, 16, 0, resolve_chunk, &resolver, &tree) == RR95_MAF_DECODE_OUT_OF_RANGE);
    put_u32(image, 4, 12); put_u32(image, 12, TAG_FORM);
    REQUIRE(rr95_maf_decode_tree(image, 16, 0, resolve_chunk, &resolver, &tree) == RR95_MAF_DECODE_OK);
    REQUIRE(tree.root->count == 1 && rr95_maf_array_get(tree.root, 0) == image + 12);
    rr95_maf_destroy_tree(&tree);
    REQUIRE(VirtualFree(reservation, 0, MEM_RELEASE));

    for (arrays = RR95_MAF_MAX_DEPTH + 1; arrays <= RR95_MAF_MAX_DEPTH + 2; ++arrays) {
        size_t bytes = 8 * (size_t)arrays + 4;
        const RR95MafArray *array;
        unsigned level;
        RR95MafDecodeStatus status;
        image = before_no_access(bytes, &reservation);
        for (level = 0; level < arrays; ++level) {
            put_u32(image, 8 * level, 1);
            put_u32(image, 8 * level + 4, 8);
        }
        put_u32(image, 8 * arrays, TAG_FORM);
        status = rr95_maf_decode_tree(image, bytes, 0, resolve_chunk, &resolver, &tree);
        if (arrays == RR95_MAF_MAX_DEPTH + 1) {
            REQUIRE(status == RR95_MAF_DECODE_OK);
            for (array = tree.root, level = 1; level < arrays; ++level)
                array = (const RR95MafArray *)rr95_maf_array_get(array, 0);
            REQUIRE(rr95_maf_array_get(array, 0) == image + 8 * arrays);
        } else {
            REQUIRE(status == RR95_MAF_DECODE_LIMIT);
            REQUIRE(!tree.root && !tree.owned_arrays && !tree.view_buckets);
        }
        rr95_maf_destroy_tree(&tree);
        REQUIRE(VirtualFree(reservation, 0, MEM_RELEASE));
    }
}

int main(void)
{
    decode_fixture_tests();
    shared_array_tests();
    sparse_image_tests();
    invalid_tree_tests();
    lookup_tests();
    group_leaf_tests();
    boundary_tests();
    puts("MAF fixed-width offset trees decode into native pointer arrays safely.");
    return 0;
}
