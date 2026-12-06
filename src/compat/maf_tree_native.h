#ifndef RR95_COMPAT_MAF_TREE_NATIVE_H
#define RR95_COMPAT_MAF_TREE_NATIVE_H

#include <stddef.h>
#include <stdint.h>

/* MAF count/offset arrays use 32-bit little-endian words on disk. Runtime
 * arrays use native pointers and are owned separately from the resource bytes. */
typedef struct RR95MafArray {
    size_t count;
    void **items;
} RR95MafArray;

typedef struct RR95MafTree {
    RR95MafArray *root;
    void *owned_arrays; /* Private allocation list; release with rr95_maf_destroy_tree. */
    void *view_buckets; /* Private pointer-membership index. */
    size_t view_bucket_count;
} RR95MafTree;

typedef enum RR95MafDecodeStatus {
    RR95_MAF_DECODE_OK = 0,
    RR95_MAF_DECODE_INVALID_ARGUMENT,
    RR95_MAF_DECODE_INVALID_ROOT,
    RR95_MAF_DECODE_OUT_OF_RANGE,
    RR95_MAF_DECODE_MALFORMED_ARRAY,
    RR95_MAF_DECODE_CYCLE,
    RR95_MAF_DECODE_LIMIT,
    RR95_MAF_DECODE_ALLOCATION_FAILED,
    RR95_MAF_DECODE_CHUNK_REJECTED
} RR95MafDecodeStatus;

/* The resolver validates and converts a tagged/opaque chunk. The returned
 * object is borrowed by the tree; only native array sidecars are freed here. */
typedef void *(*RR95MafChunkResolver)(void *context, const void *image,
                                      size_t image_size, uint32_t offset,
                                      uint32_t first_word);

enum { RR95_MAF_MAX_ARRAYS = 65536, RR95_MAF_MAX_DEPTH = 64 };

RR95MafDecodeStatus rr95_maf_decode_tree(const void *image, size_t image_size,
                                         uint32_t root_offset,
                                         RR95MafChunkResolver resolve_chunk,
                                         void *context, RR95MafTree *tree);
void rr95_maf_destroy_tree(RR95MafTree *tree);
void *rr95_maf_array_get(const RR95MafArray *array, size_t index);
void *rr95_maf_get_entry(const RR95MafTree *tree, size_t table, size_t entry);
void *rr95_maf_get_leaf(const RR95MafTree *tree, size_t table, size_t entry, size_t leaf);
void *rr95_maf_get_group_leaf(const RR95MafTree *tree, size_t table, size_t entry,
                              size_t group, size_t leaf);
void *rr95_maf_get_group_leaf_item(const RR95MafTree *tree, size_t table, size_t entry,
                                   size_t group, size_t leaf, size_t item);

#endif
