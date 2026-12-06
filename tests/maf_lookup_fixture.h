#ifndef RR95_TEST_MAF_LOOKUP_FIXTURE_H
#define RR95_TEST_MAF_LOOKUP_FIXTURE_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Table, entry, group, leaf and item each take index 0 or 1; every path ends
 * in its own FORM chunk with a distinct marker. */
enum {
    MAF_LOOKUP_ARRAYS = 31, MAF_LOOKUP_PATHS = 32, MAF_LOOKUP_CHUNKS = 384,
    MAF_LOOKUP_BYTES = MAF_LOOKUP_CHUNKS + 8 * MAF_LOOKUP_PATHS
};

static inline size_t maf_lookup_chunk(unsigned path)
{
    return MAF_LOOKUP_CHUNKS + 8 * (size_t)path;
}

static inline uint32_t maf_lookup_marker(unsigned path)
{
    return UINT32_C(0x7100) + path;
}

static inline unsigned maf_lookup_index(unsigned path, unsigned level)
{
    return path >> (4 - level) & 1;
}

static inline void maf_lookup_put(unsigned char *image, size_t offset, uint32_t value)
{
    unsigned i;
    for (i = 0; i < 4; ++i) image[offset + i] = (unsigned char)(value >> (i * 8));
}

static inline uint32_t maf_lookup_get(const unsigned char *image, size_t offset)
{
    return (uint32_t)image[offset] | (uint32_t)image[offset + 1] << 8 |
           (uint32_t)image[offset + 2] << 16 | (uint32_t)image[offset + 3] << 24;
}

static inline void maf_lookup_make(unsigned char *image)
{
    unsigned node, side;
    memset(image, 0, MAF_LOOKUP_BYTES);
    for (node = 0; node < MAF_LOOKUP_ARRAYS; ++node) {
        size_t array = 12 * (size_t)node;
        maf_lookup_put(image, array, 2);
        for (side = 0; side < 2; ++side) {
            unsigned child = 2 * node + 1 + side;
            size_t target = child < MAF_LOOKUP_ARRAYS ? 12 * (size_t)child :
                            maf_lookup_chunk(child - MAF_LOOKUP_ARRAYS);
            maf_lookup_put(image, array + 4 + 4 * side, (uint32_t)(target - array));
        }
    }
    for (node = 0; node < MAF_LOOKUP_PATHS; ++node) {
        maf_lookup_put(image, maf_lookup_chunk(node), UINT32_C(0x464f524d));
        maf_lookup_put(image, maf_lookup_chunk(node) + 4, maf_lookup_marker(node));
    }
}

#endif
