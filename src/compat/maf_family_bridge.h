#ifndef RR95_COMPAT_MAF_FAMILY_BRIDGE_H
#define RR95_COMPAT_MAF_FAMILY_BRIDGE_H

#if defined(__x86_64__)
#include "maf_family_native.h"
#include "maf_runtime_native.h"
#define RR95_MAF_ROOT_ENTRY(index) rr95_maf_root_entry(index)
#define RR95_MAF_ENTRY_LOOKUP(packed, table) rr95_maf_lookup((packed), (table), RR95_MAF_ENTRY, 0, 0, 0)
#define RR95_MAF_LEAF_LOOKUP(packed, table, leaf) rr95_maf_lookup((packed), (table), RR95_MAF_LEAF, 0, (leaf), 0)
#define RR95_MAF_GROUP_LOOKUP(packed, table, group, leaf) \
    rr95_maf_lookup((packed), (table), RR95_MAF_GROUP_LEAF, (group), (leaf), 0)
#define RR95_MAF_ITEM_LOOKUP(packed, table, group, leaf, item) \
    rr95_maf_lookup((packed), (table), RR95_MAF_GROUP_ITEM, (group), (leaf), (item))
#else
/* The lookup adapters' constant x64 branch compiles away on x86. */
#define RR95_MAF_ROOT_ENTRY(index) ((void)(index), (void *)0)
#define RR95_MAF_ENTRY_LOOKUP(packed, table) ((void)(packed), (void)(table), (void *)0)
#define RR95_MAF_LEAF_LOOKUP(packed, table, leaf) ((void)(packed), (void)(table), (void)(leaf), (void *)0)
#define RR95_MAF_GROUP_LOOKUP(packed, table, group, leaf) \
    ((void)(packed), (void)(table), (void)(group), (void)(leaf), (void *)0)
#define RR95_MAF_ITEM_LOOKUP(packed, table, group, leaf, item) \
    ((void)(packed), (void)(table), (void)(group), (void)(leaf), (void)(item), (void *)0)
#endif

#endif
