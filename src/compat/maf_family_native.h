#ifndef RR95_COMPAT_MAF_FAMILY_NATIVE_H
#define RR95_COMPAT_MAF_FAMILY_NATIVE_H

#include "maf_tree_native.h"

struct RR95SpriteAssets;

/* A family keeps its fixed-width source image intact and owns native
 * pointer arrays and sprite records. Other in-place fixups are rejected. */
typedef struct RR95MafFamily {
    RR95MafTree tree;
    const void *image;
    size_t image_size;
#if defined(_WIN64)
    struct RR95SpriteAssets *sprites;
#endif
} RR95MafFamily;

/* Initialize family to {0}; image must outlive the bound sidecar view. */
RR95MafDecodeStatus rr95_maf_family_bind(RR95MafFamily *family,
                                         const void *image, size_t image_size);
void rr95_maf_family_destroy(RR95MafFamily *family);
void *rr95_maf_family_get_entry(const RR95MafFamily *family, size_t table, size_t entry);
void *rr95_maf_family_get_leaf(const RR95MafFamily *family, size_t table,
                               size_t entry, size_t leaf);
void *rr95_maf_family_get_group_leaf(const RR95MafFamily *family, size_t table,
                                     size_t entry, size_t group, size_t leaf);
void *rr95_maf_family_get_group_leaf_item(const RR95MafFamily *family, size_t table,
                                          size_t entry, size_t group,
                                          size_t leaf, size_t item);

/* Native root/bank slots for x64 loader integrations. Caller owns each image. */
enum { RR95_MAF_FAMILY_BANKS = 4 };
int rr95_maf_bind_root(const void *image, size_t image_size);
void rr95_maf_drop_root(void);
void *rr95_maf_root_entry(size_t entry);
int rr95_maf_bind_bank(unsigned bank, const void *image, size_t image_size);
void rr95_maf_drop_bank(unsigned bank);
void *rr95_maf_bank_entry(unsigned bank, size_t table, size_t entry);
void *rr95_maf_bank_leaf(unsigned bank, size_t table, size_t entry, size_t leaf);
void *rr95_maf_bank_group_leaf(unsigned bank, size_t table, size_t entry,
                               size_t group, size_t leaf);
void *rr95_maf_bank_group_leaf_item(unsigned bank, size_t table, size_t entry,
                                    size_t group, size_t leaf, size_t item);
const RR95MafFamily *rr95_maf_root_family(void);
const RR95MafFamily *rr95_maf_bank_family(unsigned bank);

#endif
