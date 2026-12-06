/* Decode MAF's fixed-width offset arrays into owned native pointer tables.
 * Resource chunks stay in their original loaded image until the bank is released. */
#include "maf_tree_native.h"
#include <stdlib.h>
#include <string.h>

struct RR95MafOwnedArray {
    struct RR95MafOwnedArray *next_owned;
    struct RR95MafOwnedArray *next_bucket;
    struct RR95MafOwnedArray *next_view_bucket;
    uint32_t source_offset;
    unsigned state; /* 1 while walking children, 2 when the array is complete. */
    RR95MafArray view;
    void *items[];
};

struct RR95MafDecodeContext {
    const unsigned char *image;
    size_t image_size;
    RR95MafChunkResolver resolve_chunk;
    void *user_context;
    struct RR95MafOwnedArray *owned;
    struct RR95MafOwnedArray **buckets;
    struct RR95MafOwnedArray **view_buckets;
    size_t bucket_count;
    size_t array_count;
};

static uint32_t read_u32le(const unsigned char *bytes)
{
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 |
           (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static size_t bucket_for(const struct RR95MafDecodeContext *context, uint32_t offset)
{
    return ((size_t)(offset * UINT32_C(2654435761))) & (context->bucket_count - 1);
}

static size_t view_bucket_for(const void *view, size_t bucket_count)
{
    uintptr_t value = (uintptr_t)view;
    value ^= value >> 4;
    value *= (uintptr_t)UINT64_C(0x9e3779b97f4a7c15);
    value ^= value >> 17;
    return (size_t)value & (bucket_count - 1);
}

static struct RR95MafOwnedArray *find_array(const struct RR95MafDecodeContext *context,
                                             uint32_t offset)
{
    struct RR95MafOwnedArray *array;
    for (array = context->buckets[bucket_for(context, offset)]; array;
         array = array->next_bucket) {
        if (array->source_offset == offset) return array;
    }
    return NULL;
}

static RR95MafDecodeStatus decode_node(struct RR95MafDecodeContext *context,
                                       uint32_t offset, unsigned depth,
                                       void **result, int *is_array)
{
    const unsigned char *disk;
    uint32_t first_word;
    struct RR95MafOwnedArray *array;
    size_t count, i, allocation_size;

    if (offset > context->image_size || context->image_size - offset < sizeof(uint32_t))
        return RR95_MAF_DECODE_OUT_OF_RANGE;
    disk = context->image + offset;
    first_word = read_u32le(disk);

    /* RelocateResourceChunkTree treats a nonzero upper nibble as an opaque,
     * tagged chunk. Keep that rule: those words are not counts or pointers. */
    if (first_word & UINT32_C(0xf000)) {
        *result = context->resolve_chunk(context->user_context, context->image,
                                         context->image_size, offset, first_word);
        if (!*result) return RR95_MAF_DECODE_CHUNK_REJECTED;
        *is_array = 0;
        return RR95_MAF_DECODE_OK;
    }
    if (depth > RR95_MAF_MAX_DEPTH) return RR95_MAF_DECODE_LIMIT;

    array = find_array(context, offset);
    if (array) {
        if (array->state == 1) return RR95_MAF_DECODE_CYCLE;
        *result = &array->view;
        *is_array = 1;
        return RR95_MAF_DECODE_OK;
    }

    count = first_word;
    if (count > (context->image_size - offset - sizeof(uint32_t)) / sizeof(uint32_t))
        return RR95_MAF_DECODE_MALFORMED_ARRAY;
    if (context->array_count >= RR95_MAF_MAX_ARRAYS ||
        count > (SIZE_MAX - sizeof(*array)) / sizeof(array->items[0]))
        return RR95_MAF_DECODE_LIMIT;
    allocation_size = sizeof(*array) + count * sizeof(array->items[0]);
    array = (struct RR95MafOwnedArray *)calloc(1, allocation_size);
    if (!array) return RR95_MAF_DECODE_ALLOCATION_FAILED;

    array->source_offset = offset;
    array->state = 1;
    array->view.count = count;
    array->view.items = array->items;
    array->next_owned = context->owned;
    context->owned = array;
    i = bucket_for(context, offset);
    array->next_bucket = context->buckets[i];
    context->buckets[i] = array;
    i = view_bucket_for(&array->view, context->bucket_count);
    array->next_view_bucket = context->view_buckets[i];
    context->view_buckets[i] = array;
    ++context->array_count;

    for (i = 0; i < count; ++i) {
        uint32_t child_relative = read_u32le(disk + sizeof(uint32_t) + i * sizeof(uint32_t));
        uint32_t child_offset;
        int child_is_array;
        RR95MafDecodeStatus status;
        if (child_relative > UINT32_MAX - offset) return RR95_MAF_DECODE_OUT_OF_RANGE;
        child_offset = offset + child_relative;
        status = decode_node(context, child_offset, depth + 1,
                             &array->items[i], &child_is_array);
        (void)child_is_array;
        if (status != RR95_MAF_DECODE_OK) return status;
    }

    array->state = 2;
    *result = &array->view;
    *is_array = 1;
    return RR95_MAF_DECODE_OK;
}

void rr95_maf_destroy_tree(RR95MafTree *tree)
{
    struct RR95MafOwnedArray *array;
    if (!tree) return;
    array = (struct RR95MafOwnedArray *)tree->owned_arrays;
    while (array) {
        struct RR95MafOwnedArray *next = array->next_owned;
        free(array);
        array = next;
    }
    free(tree->view_buckets);
    tree->root = NULL;
    tree->owned_arrays = NULL;
    tree->view_buckets = NULL;
    tree->view_bucket_count = 0;
}

RR95MafDecodeStatus rr95_maf_decode_tree(const void *image, size_t image_size,
                                         uint32_t root_offset,
                                         RR95MafChunkResolver resolve_chunk,
                                         void *user_context, RR95MafTree *tree)
{
    struct RR95MafDecodeContext context;
    struct RR95MafOwnedArray *root;
    size_t max_arrays, capacity = 16;
    void *root_node = NULL;
    int root_is_array = 0;
    RR95MafDecodeStatus status;

    if (!tree) return RR95_MAF_DECODE_INVALID_ARGUMENT;
    memset(tree, 0, sizeof(*tree));
    if (!image || !image_size || !resolve_chunk) return RR95_MAF_DECODE_INVALID_ARGUMENT;

    max_arrays = image_size / sizeof(uint32_t) + 1;
    if (max_arrays > RR95_MAF_MAX_ARRAYS) max_arrays = RR95_MAF_MAX_ARRAYS;
    while (capacity < max_arrays * 2) capacity *= 2;

    memset(&context, 0, sizeof(context));
    context.image = (const unsigned char *)image;
    context.image_size = image_size;
    context.resolve_chunk = resolve_chunk;
    context.user_context = user_context;
    context.bucket_count = capacity;
    context.buckets = (struct RR95MafOwnedArray **)calloc(capacity, sizeof(context.buckets[0]));
    context.view_buckets = (struct RR95MafOwnedArray **)calloc(capacity, sizeof(context.view_buckets[0]));
    if (!context.buckets || !context.view_buckets) {
        free(context.buckets);
        free(context.view_buckets);
        return RR95_MAF_DECODE_ALLOCATION_FAILED;
    }

    status = decode_node(&context, root_offset, 0, &root_node, &root_is_array);
    if (status == RR95_MAF_DECODE_OK && !root_is_array) status = RR95_MAF_DECODE_INVALID_ROOT;
    if (status == RR95_MAF_DECODE_OK) {
        root = find_array(&context, root_offset);
        if (!root || root->state != 2 || root_node != &root->view) {
            status = RR95_MAF_DECODE_INVALID_ROOT;
        } else {
            tree->root = &root->view;
            tree->owned_arrays = context.owned;
            tree->view_buckets = context.view_buckets;
            tree->view_bucket_count = context.bucket_count;
            context.owned = NULL;
            context.view_buckets = NULL;
        }
    }

    while (context.owned) {
        struct RR95MafOwnedArray *next = context.owned->next_owned;
        free(context.owned);
        context.owned = next;
    }
    free(context.buckets);
    free(context.view_buckets);
    return status;
}

void *rr95_maf_array_get(const RR95MafArray *array, size_t index)
{
    return array && index < array->count ? array->items[index] : NULL;
}

static const RR95MafArray *owned_array_view(const RR95MafTree *tree, const void *candidate)
{
    const struct RR95MafOwnedArray **buckets;
    const struct RR95MafOwnedArray *array;
    size_t bucket;
    if (!tree || !candidate || !tree->view_buckets || !tree->view_bucket_count) return NULL;
    buckets = (const struct RR95MafOwnedArray **)tree->view_buckets;
    bucket = view_bucket_for(candidate, tree->view_bucket_count);
    for (array = buckets[bucket]; array; array = array->next_view_bucket) {
        if (&array->view == candidate) return &array->view;
    }
    return NULL;
}

void *rr95_maf_get_entry(const RR95MafTree *tree, size_t table, size_t entry)
{
    const RR95MafArray *root = owned_array_view(tree, tree ? tree->root : NULL);
    const RR95MafArray *entries = owned_array_view(tree, rr95_maf_array_get(root, table));
    return rr95_maf_array_get(entries, entry);
}

void *rr95_maf_get_leaf(const RR95MafTree *tree, size_t table, size_t entry, size_t leaf)
{
    const RR95MafArray *leaves = owned_array_view(tree, rr95_maf_get_entry(tree, table, entry));
    return rr95_maf_array_get(leaves, leaf);
}

void *rr95_maf_get_group_leaf(const RR95MafTree *tree, size_t table, size_t entry,
                              size_t group, size_t leaf)
{
    const RR95MafArray *groups = owned_array_view(tree, rr95_maf_get_entry(tree, table, entry));
    const RR95MafArray *leaves = owned_array_view(tree, rr95_maf_array_get(groups, group));
    return rr95_maf_array_get(leaves, leaf);
}

void *rr95_maf_get_group_leaf_item(const RR95MafTree *tree, size_t table, size_t entry,
                                   size_t group, size_t leaf, size_t item)
{
    const RR95MafArray *groups = owned_array_view(tree, rr95_maf_get_entry(tree, table, entry));
    const RR95MafArray *leaves = owned_array_view(tree, rr95_maf_array_get(groups, group));
    const RR95MafArray *items = owned_array_view(tree, rr95_maf_array_get(leaves, leaf));
    return rr95_maf_array_get(items, item);
}
