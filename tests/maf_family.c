#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/compat/maf_family_native.h"
#include "maf_lookup_fixture.h"

#if defined(_WIN64)
#include <windows.h>
#include "cel_fixture.h"
#include "pglc_native.h"
DWORD g_adwReciprocalTable[1024];
BYTE g_abFloorLog2[257];
#endif

#define REQUIRE(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(1); \
    } \
} while (0)

static void put_u32(unsigned char *image, size_t offset, uint32_t value)
{
    image[offset] = (unsigned char)value;
    image[offset + 1] = (unsigned char)(value >> 8);
    image[offset + 2] = (unsigned char)(value >> 16);
    image[offset + 3] = (unsigned char)(value >> 24);
}

static void make_family(unsigned char image[128])
{
    memset(image, 0, 128);
    put_u32(image, 0, 2); put_u32(image, 4, 16); put_u32(image, 8, 32);
    put_u32(image, 16, 2); put_u32(image, 20, 32); put_u32(image, 24, 48);
    put_u32(image, 32, 1); put_u32(image, 36, 48);
    put_u32(image, 48, UINT32_C(0x4f465354)); put_u32(image, 52, 12);
    put_u32(image, 60, UINT32_C(0x12345678));
    put_u32(image, 64, UINT32_C(0x504c5554));
    put_u32(image, 76, UINT32_C(0xabcdef01));
    put_u32(image, 80, UINT32_C(0x464f524d));
}

static void make_nested_family(unsigned char image[96])
{
    memset(image, 0, 96);
    put_u32(image, 0, 2); put_u32(image, 4, 12); put_u32(image, 8, 20);
    put_u32(image, 12, 1); put_u32(image, 16, 16);
    put_u32(image, 20, 1); put_u32(image, 24, 48);
    put_u32(image, 28, 1); put_u32(image, 32, 16);
    put_u32(image, 44, 1); put_u32(image, 48, 8);
    put_u32(image, 52, 1); put_u32(image, 56, 16);
    put_u32(image, 68, UINT32_C(0x464f524d));
}

static void family_view_tests(void)
{
    unsigned char image[128], unsupported[16] = {0};
    RR95MafFamily family = {0};
    void *first, *second;

    make_family(image);
    REQUIRE(rr95_maf_family_bind(&family, image, sizeof image) == RR95_MAF_DECODE_OK);
    first = rr95_maf_family_get_entry(&family, 0, 0);
    second = rr95_maf_family_get_entry(&family, 0, 1);
    REQUIRE(first == image + 60 && *(uint32_t *)first == UINT32_C(0x12345678));
    REQUIRE(second == image + 76 && *(uint32_t *)second == UINT32_C(0xabcdef01));
    REQUIRE(rr95_maf_family_get_entry(&family, 1, 0) == image + 80);
    REQUIRE(!rr95_maf_family_get_entry(&family, 1, 1));
    REQUIRE(!rr95_maf_family_get_leaf(&family, 0, 0, 0));

    /* Unsupported mutating formats are rejected without changing a live view. */
    put_u32(unsupported, 0, 1); put_u32(unsupported, 4, 8);
    put_u32(unsupported, 8, UINT32_C(0x434c4750));
    REQUIRE(rr95_maf_family_bind(&family, unsupported, sizeof unsupported) ==
            RR95_MAF_DECODE_CHUNK_REJECTED);
    REQUIRE(rr95_maf_family_get_entry(&family, 0, 0) == image + 60);
    REQUIRE(!memcmp(image + 48, (unsigned char[]){0x54,0x53,0x46,0x4f,12,0,0,0}, 8));
    rr95_maf_family_destroy(&family);
    REQUIRE(!family.tree.root && !family.image && !family.image_size);
}

static void bound_slot_tests(void)
{
    void *item;
    unsigned char image[96], unsupported[16] = {0};
    make_nested_family(image);
    REQUIRE(rr95_maf_bind_root(image, sizeof image));
    REQUIRE(rr95_maf_root_entry(0) == image + 68);
    REQUIRE(!rr95_maf_root_entry(1));
    REQUIRE(rr95_maf_bind_bank(2, image, sizeof image));
    REQUIRE(rr95_maf_bank_entry(2, 0, 0) != NULL);
    REQUIRE(rr95_maf_bank_leaf(2, 0, 0, 0) != NULL);
    REQUIRE(rr95_maf_bank_group_leaf(2, 0, 0, 0, 0) != NULL);
    item = rr95_maf_bank_group_leaf_item(2, 0, 0, 0, 0, 0);
    REQUIRE(item == image + 68);
    REQUIRE(!rr95_maf_bank_entry(4, 0, 0));

    put_u32(unsupported, 0, 1); put_u32(unsupported, 4, 8);
    put_u32(unsupported, 8, UINT32_C(0x434c4750));
    REQUIRE(!rr95_maf_bind_root(unsupported, sizeof unsupported));
    REQUIRE(rr95_maf_root_entry(0) == image + 68);
    rr95_maf_drop_bank(2);
    rr95_maf_drop_root();
    REQUIRE(!rr95_maf_bank_entry(2, 0, 0));
    REQUIRE(!rr95_maf_root_entry(0));
}

static void *nested(void *array, unsigned path, unsigned first, unsigned last)
{
    unsigned level;
    for (level = first; level <= last; ++level)
        array = rr95_maf_array_get((const RR95MafArray *)array, maf_lookup_index(path, level));
    return array;
}

static void group_leaf_tests(void)
{
    static unsigned char image[MAF_LOOKUP_BYTES];
    RR95MafFamily family = {0};
    unsigned path;

    maf_lookup_make(image);
    REQUIRE(rr95_maf_family_bind(&family, image, sizeof image) == RR95_MAF_DECODE_OK);
    REQUIRE(rr95_maf_bind_bank(1, image, sizeof image));
    for (path = 0; path < MAF_LOOKUP_PATHS; ++path) {
        unsigned t = maf_lookup_index(path, 0), e = maf_lookup_index(path, 1), g = maf_lookup_index(path, 2);
        unsigned l = maf_lookup_index(path, 3), i = maf_lookup_index(path, 4);
        unsigned char *chunk = image + maf_lookup_chunk(path);
        void *entry = rr95_maf_family_get_entry(&family, t, e);
        REQUIRE(entry && entry == nested(family.tree.root, path, 0, 1));
        REQUIRE(nested(entry, path, 2, 4) == chunk && maf_lookup_get(chunk, 4) == maf_lookup_marker(path));
        REQUIRE(nested(rr95_maf_family_get_leaf(&family, t, e, g), path, 3, 4) == chunk);
        REQUIRE(nested(rr95_maf_family_get_group_leaf(&family, t, e, g, l), path, 4, 4) == chunk);
        REQUIRE(rr95_maf_family_get_group_leaf_item(&family, t, e, g, l, i) == chunk);
        REQUIRE(nested(rr95_maf_bank_entry(1, t, e), path, 2, 4) == chunk);
        REQUIRE(nested(rr95_maf_bank_leaf(1, t, e, g), path, 3, 4) == chunk);
        REQUIRE(nested(rr95_maf_bank_group_leaf(1, t, e, g, l), path, 4, 4) == chunk);
        REQUIRE(rr95_maf_bank_group_leaf_item(1, t, e, g, l, i) == chunk);
    }
    REQUIRE(rr95_maf_family_get_group_leaf(&family, 1, 1, 0, 1) != rr95_maf_family_get_group_leaf(&family, 1, 1, 1, 0));
    REQUIRE(rr95_maf_bank_group_leaf(1, 0, 1, 0, 1) != rr95_maf_bank_group_leaf(1, 0, 1, 1, 0));
    REQUIRE(!rr95_maf_family_get_group_leaf(&family, 0, 1, 2, 0) && !rr95_maf_family_get_group_leaf(&family, 0, 1, 0, 2));
    REQUIRE(!rr95_maf_bank_group_leaf(1, 1, 0, 2, 0) && !rr95_maf_bank_group_leaf(1, 1, 0, 0, 2));
    REQUIRE(!rr95_maf_bank_group_leaf_item(1, 1, 0, 1, 1, 2) && !rr95_maf_bank_entry(1, 2, 0));
    rr95_maf_drop_bank(1);
    REQUIRE(!rr95_maf_bank_group_leaf(1, 0, 0, 0, 0));
    rr95_maf_family_destroy(&family);
}

#if defined(_WIN64)
static void raw_ccb_tests(void)
{
    enum { TABLE = 8, ALIAS = 24, CCB = 32, SPRITE = 48 };
    unsigned char image[SPRITE + PGLC_TEST_BYTES] = {0}, invalid[sizeof image];
    RR95MafFamily family = {0};
    put_u32(image, 0, 1); put_u32(image, 4, TABLE);
    put_u32(image, TABLE, 3);
    put_u32(image, TABLE + 4, ALIAS - TABLE);
    put_u32(image, TABLE + 8, CCB - TABLE);
    put_u32(image, TABLE + 12, SPRITE - TABLE);
    put_u32(image, ALIAS, UINT32_C(0x4f465354)); put_u32(image, ALIAS + 4, CCB - ALIAS);
    put_u32(image, CCB, CEL_TEST_CCB); put_u32(image, CCB + 4, 12);
    pglc_test_make(image + SPRITE, PGLC_TEST_GRID, 0x30);

    REQUIRE(rr95_maf_family_bind(&family, image, sizeof image) == RR95_MAF_DECODE_OK);
    REQUIRE(rr95_maf_family_get_entry(&family, 0, 0) == image + CCB);
    REQUIRE(rr95_maf_family_get_entry(&family, 0, 1) == image + CCB);
    struct PglcResource *sprite = rr95_maf_family_get_entry(&family, 0, 2);
    REQUIRE(sprite && rr95_pglc_prepare(sprite, 0, 0));
    REQUIRE(rr95_maf_family_bind(&family, image, CCB + 8) == RR95_MAF_DECODE_CHUNK_REJECTED);
    memcpy(invalid, image, sizeof invalid);
    put_u32(invalid, CCB + 4, UINT32_MAX);
    REQUIRE(rr95_maf_family_bind(&family, invalid, sizeof invalid) == RR95_MAF_DECODE_CHUNK_REJECTED);
    put_u32(invalid, CCB + 4, 12);
    put_u32(invalid, ALIAS + 4, UINT32_MAX);
    REQUIRE(rr95_maf_family_bind(&family, invalid, sizeof invalid) == RR95_MAF_DECODE_CHUNK_REJECTED);
    REQUIRE(rr95_maf_family_get_entry(&family, 0, 2) == sprite);
    rr95_maf_family_destroy(&family);
}
#endif

int main(void)
{
    family_view_tests();
    bound_slot_tests();
    group_leaf_tests();
#if defined(_WIN64)
    raw_ccb_tests();
#endif
    puts("MAF family bindings preserve serialized offsets and reject unsafe fixups.");
    return 0;
}
