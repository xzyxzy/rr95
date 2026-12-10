#include "pglc_native.h"
#include "render_template_native.h"
#include "sprite_assets_native.h"
#include "sprite_wire.h"
#include "texture_image_native.h"
#include "RENDERREC.H"
#include "RENDERNODE.H"
#include "mip_dimensions.h"
#include <stdlib.h>
#include <string.h>

enum {
    PGLC_HEAD = 0x1c, PGLC_LAYOUT = 0x14, NODE_BASE = 0x0c, DATA_BASE = 0x08,
    RESOURCE_GRID = 0, MAX_DIMENSION = 1023
};

struct RR95PglcCell {
    DWORD *source;
    unsigned width, height;
    BYTE threshold[2];
};

struct RR95PglcOwned {
    struct PglcResource view;
    struct RenderNode node;
    struct RR95PglcCell cells[];
};

extern DWORD g_adwReciprocalTable[1024];
extern BYTE g_abFloorLog2[257];

_Static_assert(sizeof(struct PglcLayout) == 8, "wire layout bytes");

static DWORD *decode_cell(struct RR95SpriteAssets **assets, const unsigned char *image,
                          size_t size, size_t offset)
{
    const unsigned char *wire = rr95_sprite_span(image, size, offset, 4);
    struct DynamicFrame *frame;
    if (!wire || ((uintptr_t)wire & 3)) return NULL;
    if (rr95_sprite_u32(wire) != DYNAMIC_FRAME_MAGIC) return (DWORD *)wire;
    frame = rr95_sprite_asset_find(*assets, offset, RR95_SPRITE_FRAME);
    if (frame) return (DWORD *)frame;
    frame = rr95_decode_dynamic_frame(wire, size - offset);
    if (frame && rr95_sprite_asset_add(assets, offset, RR95_SPRITE_FRAME, frame, NULL)) return (DWORD *)frame;
    free(frame);
    return NULL;
}

static struct RenderNode *bind_cell(struct PglcResource *resource, unsigned index)
{
    const struct RR95PglcCell *cell = &resource->pCells[index];
    struct RenderNode *node = resource->pNode;
    node->pSource = cell->source;
    node->pPalette = resource->pPalette;
    node->dwPaletteCount = 0; /* CLGP only establishes a borrowed palette reference. */
    node->nWidth = (int)g_adwReciprocalTable[cell->width];
    node->nHeight = (int)g_adwReciprocalTable[cell->height];
    return node;
}

struct PglcResource *rr95_pglc_decode(struct RR95SpriteAssets **assets, const void *data,
                                     size_t size, size_t offset)
{
    const unsigned char *wire = rr95_sprite_span(data, size, offset, PGLC_HEAD);
    const unsigned char *ccb, *palette, *preamble, *table, *dims = NULL;
    struct PglcLayout layout;
    struct RR95PglcOwned *sprite;
    size_t head_size, ccb_size, cell_table;
    unsigned type, rows, columns, row, col;
    if (!wire || rr95_sprite_u32(wire) != RESOURCE_MAGIC) return NULL;
    sprite = rr95_sprite_asset_find(*assets, offset, RR95_SPRITE_PGLC);
    if (sprite) return &sprite->view;

    size -= offset;
    head_size = rr95_sprite_u32(wire + 4);
    ccb = rr95_sprite_span(wire, size, head_size, RR95_CCB_HEAD);
    if (head_size < PGLC_HEAD || !ccb || rr95_sprite_u32(ccb) != RR95_CCB_TAG) return NULL;
    ccb_size = rr95_sprite_u32(ccb + 4);
    if (ccb_size < RR95_CCB_HEAD + RR95_CCB_WIRE_FIELDS || ccb_size > size - head_size ||
        NODE_BASE + (size_t)rr95_sprite_u32(wire + 8) != head_size + RR95_CCB_HEAD) return NULL;
    palette = rr95_sprite_span(wire, size, NODE_BASE + (size_t)rr95_sprite_u32(wire + 12), sizeof(WORD));
    memcpy(&layout, wire + PGLC_LAYOUT, sizeof(layout));
    type = layout.bFlags & RESOURCE_TYPE_MASK;
    columns = layout.bLastColumn + 1u;
    rows = type == RESOURCE_GRID ? layout.bLastRow + 1u : 1;
    preamble = rr95_sprite_span(wire, size, DATA_BASE + (size_t)rr95_sprite_u32(wire + 16), columns * 8u);
    if (!palette || ((uintptr_t)palette & 1) || !preamble || ((uintptr_t)preamble & 3)) return NULL;
    cell_table = layout.bCellTableIndex * 4u;
    table = rr95_sprite_span(wire, head_size, cell_table, 4u * (type == RESOURCE_GRID ? rows : columns));
    if (!table || cell_table < PGLC_HEAD) return NULL;
    switch (type) {
    case RESOURCE_GRID:
        if (layout.bLogWidth + layout.bLastColumn >= 10 || layout.bLogHeight + layout.bLastRow >= 10) return NULL;
        break;
    case RESOURCE_MIPMAP:
        dims = rr95_sprite_span(wire, head_size, layout.bSizeIndex * 4u, 2u * columns);
        if (!dims || layout.bSizeIndex * 4u < PGLC_HEAD) return NULL;
        break;
    default: return NULL;
    }
    sprite = calloc(1, sizeof(*sprite) + rows * columns * sizeof(*sprite->cells));
    if (!sprite) return NULL;
    sprite->view = (struct PglcResource){
        .dwMagic = RESOURCE_MAGIC, .dwSize = (DWORD)head_size, .pNode = &sprite->node,
        .pPalette = (WORD *)palette, .pPreamble = (const DWORD *)preamble, .layout = layout,
        .pCells = sprite->cells,
        .bArchPrefix = offset >= 8 && rr95_sprite_u32(wire - 8) == RESOURCE_MAGIC
    };
    if (!rr95_decode_render_template(&sprite->node, ccb + RR95_CCB_HEAD, ccb_size - RR95_CCB_HEAD)) goto failed;
    for (row = 0; row < rows; ++row) {
        const unsigned char *cells = table;
        if (type == RESOURCE_GRID) {
            size_t row_offset = rr95_sprite_u32(table + row * 4u);
            cells = rr95_sprite_span(wire, head_size, row_offset, columns * 4u);
            if (!cells || row_offset < PGLC_HEAD) goto failed;
        }
        for (col = 0; col < columns; ++col) {
            struct RR95PglcCell *cell = &sprite->cells[row * columns + col];
            size_t source = DATA_BASE + (size_t)rr95_sprite_u32(cells + col * 4u);
            if (source < PGLC_HEAD) goto failed;
            cell->source = decode_cell(assets, data, offset + size, offset + source);
            if (!cell->source) goto failed;
            if (type == RESOURCE_GRID) {
                cell->width = 1u << (layout.bLogWidth + col);
                cell->height = 1u << (layout.bLogHeight + row);
            } else {
                cell->threshold[0] = dims[col * 2u];
                cell->threshold[1] = dims[col * 2u + 1];
                cell->width = cell->threshold[0];
                cell->height = cell->threshold[1];
                if (layout.bFlags & RESOURCE_LOG_DIMENSIONS) {
                    cell->width = rr95_mip_extent(cell->width, cell->source, 0);
                    cell->height = rr95_mip_extent(cell->height, cell->source, 1);
                }
                if (!cell->width || !cell->height || cell->width > MAX_DIMENSION || cell->height > MAX_DIMENSION)
                    goto failed;
            }
        }
    }
    bind_cell(&sprite->view, rows * columns - 1);
    if (rr95_sprite_asset_add(assets, offset, RR95_SPRITE_PGLC, sprite, NULL)) return &sprite->view;
 failed:
    free(sprite);
    return NULL;
}

int rr95_pglc_is_resource(const void *candidate)
{
    return candidate && rr95_sprite_u32(candidate) == RESOURCE_MAGIC;
}

int rr95_pglc_has_arch_prefix(const void *candidate)
{
    return rr95_pglc_is_resource(candidate) && ((const struct PglcResource *)candidate)->bArchPrefix;
}

struct RenderNode *rr95_pglc_select_mip(struct PglcResource *resource, int width, int height)
{
    unsigned axis, level, flags;
    int metric;
    if (!rr95_pglc_is_resource(resource)) return NULL;
    flags = resource->layout.bFlags;
    if ((flags & RESOURCE_TYPE_MASK) != RESOURCE_MIPMAP) return NULL;
    axis = (flags & RESOURCE_HEIGHT_LOD) != 0;
    metric = (axis ? height : width) >> 16;
    if (flags & RESOURCE_LOG_DIMENSIONS) metric = metric <= 0 ? 0 : metric < 256 ? g_abFloorLog2[metric] : 8;
    level = resource->layout.bLastColumn;
    while (level && resource->pCells[level].threshold[axis] > metric) --level;
    return bind_cell(resource, level);
}

struct RenderNode *rr95_pglc_first_cell(struct PglcResource *resource)
{
    if (!rr95_pglc_is_resource(resource) || (resource->layout.bFlags & RESOURCE_TYPE_MASK) != RESOURCE_GRID) return NULL;
    return bind_cell(resource, 0);
}

struct RenderNode *rr95_pglc_last_cell(struct PglcResource *resource)
{
    unsigned index;
    if (!rr95_pglc_is_resource(resource) || (resource->layout.bFlags & RESOURCE_TYPE_MASK) != RESOURCE_GRID) return NULL;
    index = (resource->layout.bLastRow + 1u) * (resource->layout.bLastColumn + 1u) - 1;
    resource->pNode->pResource = resource;
    return bind_cell(resource, index);
}

struct RenderNode *rr95_pglc_prepare(struct PglcResource *resource, int width, int height)
{
    if (!rr95_pglc_is_resource(resource)) return NULL;
    if ((resource->layout.bFlags & RESOURCE_TYPE_MASK) == RESOURCE_MIPMAP)
        return rr95_pglc_select_mip(resource, width, height);
    return rr95_pglc_last_cell(resource);
}
