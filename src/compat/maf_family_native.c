#include "maf_family_native.h"
#if defined(_WIN64)
#include "cans_native.h"
#include "cel_native.h"
#include "pglc_native.h"
#include "render_template_native.h"
#include "rran_native.h"
#include "sprite_assets_native.h"
#include "RENDERREC.H"
#include <stdlib.h>
#endif

#define CHUNK_CANS UINT32_C(0x43414e53)
#define CHUNK_CCB  UINT32_C(0x43434220)
#define CHUNK_CLGP UINT32_C(0x434c4750)
#define CHUNK_OFSS UINT32_C(0x4f465353)
#define CHUNK_OFST UINT32_C(0x4f465354)
#define CHUNK_PLUT UINT32_C(0x504c5554)
#define CHUNK_RRAN UINT32_C(0x5252414e)

static RR95MafFamily root_family;
static RR95MafFamily bank_families[RR95_MAF_FAMILY_BANKS];

static uint32_t read_u32le(const unsigned char *bytes)
{
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 |
           (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

#if defined(_WIN64)
static void *resolve_cel(RR95MafFamily *family, const unsigned char *image,
                         size_t size, size_t offset)
{
    const unsigned char *chunk = image + offset;
    struct RR95Cel *cel;
    struct RenderNode *node;
    size_t length;
    if (size - offset < RR95_CCB_HEAD) return NULL;
    length = read_u32le(chunk + sizeof(uint32_t));
    if (length < RR95_CCB_HEAD || length > size - offset) return NULL;
    cel = rr95_sprite_asset_find(family->sprites, offset, RR95_SPRITE_CEL);
    if (cel) return rr95_cel_node(cel);
    cel = rr95_cel_decode(chunk, size - offset);
    node = rr95_cel_node(cel);
    /* A generic art lookup must not mistake these node flags for a CLGP tag. */
    if (node && node->dwFlags != CHUNK_CLGP) {
        if (rr95_sprite_asset_add(&family->sprites, offset, RR95_SPRITE_CEL, cel, rr95_cel_destroy)) return node;
        rr95_cel_destroy(cel);
        return NULL;
    }
    /* Like Win32 relocation, keep the bounded CCB when conversion fails. */
    rr95_cel_destroy(cel);
    return (void *)chunk;
}

static void *resolve_animation(RR95MafFamily *family, const unsigned char *image,
                               size_t size, size_t offset, uint32_t tag)
{
    const int shape = tag == CHUNK_RRAN;
    enum RR95SpriteAssetKind kind = shape ? RR95_SPRITE_RRAN : RR95_SPRITE_CANS;
    void (*release)(void *) = shape ? rr95_rran_destroy : free;
    void *object = rr95_sprite_asset_find(family->sprites, offset, kind);
    if (object) return object;
    if (shape) object = rr95_rran_decode(image + offset, size - offset);
    else object = rr95_cans_decode(image + offset, size - offset);
    if (object && rr95_sprite_asset_add(&family->sprites, offset, kind, object, release)) return object;
    release(object);
    return NULL;
}
#endif

static void *resolve_resource_chunk(void *context, const void *image, size_t image_size,
                                    uint32_t offset, uint32_t tag)
{
    const unsigned char *bytes = (const unsigned char *)image;
    uint32_t relative;
    size_t target;
    if (!image || offset > image_size || image_size - offset < sizeof(uint32_t) ||
        read_u32le(bytes + offset) != tag) return NULL;

#if defined(_WIN64)
    RR95MafFamily *family = context;
    if (tag == CHUNK_CLGP) return rr95_pglc_decode(&family->sprites, image, image_size, offset);
    if (tag == CHUNK_CCB) return resolve_cel(family, bytes, image_size, offset);
    if (tag == CHUNK_RRAN || tag == CHUNK_CANS) return resolve_animation(family, bytes, image_size, offset, tag);
#else
    (void)context;
    if (tag == CHUNK_CLGP || tag == CHUNK_CCB || tag == CHUNK_RRAN) return NULL;
#endif

    if (tag == CHUNK_OFSS) return NULL; /* No native OFSS reader. */

    if (tag == CHUNK_OFST) {
        if (image_size - offset < 2 * sizeof(uint32_t)) return NULL;
        relative = read_u32le(bytes + offset + sizeof(uint32_t));
        if (relative > UINT32_MAX - offset) return NULL;
        target = (size_t)offset + relative;
        if (target >= image_size) return NULL;
#if defined(_WIN64)
        if (image_size - target < sizeof(uint32_t)) return NULL;
        tag = read_u32le(bytes + target);
        if (tag == CHUNK_CLGP) return rr95_pglc_decode(&family->sprites, image, image_size, target);
        if (tag == CHUNK_CCB) return resolve_cel(family, bytes, image_size, target);
        if (tag == CHUNK_RRAN || tag == CHUNK_CANS) return resolve_animation(family, bytes, image_size, target, tag);
        if (tag == CHUNK_OFSS) return NULL;
#endif
        return (void *)(bytes + target);
    }
    if (tag == CHUNK_PLUT) {
        if (image_size - offset <= 3 * sizeof(uint32_t)) return NULL;
        target = offset + 3 * sizeof(uint32_t);
#if defined(_WIN64)
        /* Generic lookup results must have a readable tag-sized prefix. A
         * palette word must not impersonate a native CLGP view. */
        if (image_size - target < sizeof(uint32_t) || read_u32le(bytes + target) == CHUNK_CLGP) return NULL;
#endif
        return (void *)(bytes + target);
    }

    /* Untouched tagged chunks keep their address in the caller-owned image. */
    return (void *)(bytes + offset);
}

RR95MafDecodeStatus rr95_maf_family_bind(RR95MafFamily *family,
                                         const void *image, size_t image_size)
{
    RR95MafFamily decoded = {.image = image, .image_size = image_size};
    RR95MafDecodeStatus status;
    if (!family) return RR95_MAF_DECODE_INVALID_ARGUMENT;
    status = rr95_maf_decode_tree(image, image_size, 0, resolve_resource_chunk, &decoded, &decoded.tree);
    if (status != RR95_MAF_DECODE_OK) {
        rr95_maf_family_destroy(&decoded);
        return status;
    }

    rr95_maf_family_destroy(family);
    *family = decoded;
    return RR95_MAF_DECODE_OK;
}

void rr95_maf_family_destroy(RR95MafFamily *family)
{
    if (!family) return;
    rr95_maf_destroy_tree(&family->tree);
#if defined(_WIN64)
    rr95_sprite_assets_destroy(family->sprites);
    family->sprites = NULL;
#endif
    family->image = NULL;
    family->image_size = 0;
}

void *rr95_maf_family_get_entry(const RR95MafFamily *family, size_t table, size_t entry)
{
    return family ? rr95_maf_get_entry(&family->tree, table, entry) : NULL;
}

void *rr95_maf_family_get_leaf(const RR95MafFamily *family, size_t table,
                               size_t entry, size_t leaf)
{
    return family ? rr95_maf_get_leaf(&family->tree, table, entry, leaf) : NULL;
}

void *rr95_maf_family_get_group_leaf(const RR95MafFamily *family, size_t table,
                                     size_t entry, size_t group, size_t leaf)
{
    return family ? rr95_maf_get_group_leaf(&family->tree, table, entry, group, leaf) : NULL;
}

void *rr95_maf_family_get_group_leaf_item(const RR95MafFamily *family, size_t table,
                                          size_t entry, size_t group,
                                          size_t leaf, size_t item)
{
    return family ? rr95_maf_get_group_leaf_item(&family->tree, table, entry,
                                                  group, leaf, item) : NULL;
}

int rr95_maf_bind_root(const void *image, size_t image_size)
{
    return rr95_maf_family_bind(&root_family, image, image_size) == RR95_MAF_DECODE_OK;
}

void rr95_maf_drop_root(void)
{
    rr95_maf_family_destroy(&root_family);
}

void *rr95_maf_root_entry(size_t entry)
{
    return rr95_maf_family_get_entry(&root_family, 1, entry);
}

int rr95_maf_bind_bank(unsigned bank, const void *image, size_t image_size)
{
    if (bank >= RR95_MAF_FAMILY_BANKS) return 0;
    return rr95_maf_family_bind(&bank_families[bank], image, image_size) == RR95_MAF_DECODE_OK;
}

void rr95_maf_drop_bank(unsigned bank)
{
    if (bank < RR95_MAF_FAMILY_BANKS) rr95_maf_family_destroy(&bank_families[bank]);
}

void *rr95_maf_bank_entry(unsigned bank, size_t table, size_t entry)
{
    return bank < RR95_MAF_FAMILY_BANKS ?
        rr95_maf_family_get_entry(&bank_families[bank], table, entry) : NULL;
}

void *rr95_maf_bank_leaf(unsigned bank, size_t table, size_t entry, size_t leaf)
{
    return bank < RR95_MAF_FAMILY_BANKS ?
        rr95_maf_family_get_leaf(&bank_families[bank], table, entry, leaf) : NULL;
}

void *rr95_maf_bank_group_leaf(unsigned bank, size_t table, size_t entry,
                               size_t group, size_t leaf)
{
    return bank < RR95_MAF_FAMILY_BANKS ?
        rr95_maf_family_get_group_leaf(&bank_families[bank], table, entry, group, leaf) : NULL;
}

void *rr95_maf_bank_group_leaf_item(unsigned bank, size_t table, size_t entry,
                                    size_t group, size_t leaf, size_t item)
{
    return bank < RR95_MAF_FAMILY_BANKS ?
        rr95_maf_family_get_group_leaf_item(&bank_families[bank], table, entry,
                                             group, leaf, item) : NULL;
}

const RR95MafFamily *rr95_maf_root_family(void)
{
    return &root_family;
}

const RR95MafFamily *rr95_maf_bank_family(unsigned bank)
{
    return bank < RR95_MAF_FAMILY_BANKS ? &bank_families[bank] : NULL;
}
