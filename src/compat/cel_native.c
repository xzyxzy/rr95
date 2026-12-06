#include "cel_native.h"
#include "render_template_native.h"
#include "sprite_wire.h"
#include "texture_image_native.h"
#include "RENDERREC.H"
#include <stdlib.h>

/* The AACL offsets count from the end of its 16-byte header. CCB and PLUT
 * have one extra word before the payload; packed-data chunks do not. */
enum {
    CHUNK_HEAD = 8, AACL_HEAD = 16, PLUT_HEAD = 12,
    CHUNK_AACL = 0x4141434c, CHUNK_PLUT = 0x504c5554,
    CHUNK_PDAT = 0x50444154, CHUNK_RPDT = 0x52504454, CHUNK_RRPD = 0x52525044,
    CEL_BIND_PALETTE = 0x08000000, CEL_BIND_SOURCE = 0x10000000
};

struct RR95Cel {
    struct RenderNode node;
    struct DynamicFrame *frame;
    DWORD palette_count;
    int has_template;
    WORD palette[];
};

struct CelParts {
    const unsigned char *node, *palette, *source;
    size_t node_size, palette_count, source_size;
};

static int aacl_parts(const unsigned char *chunk, size_t size, struct CelParts *parts)
{
    const unsigned char *body;
    size_t node, palette, palette_end;
    if (size < AACL_HEAD) return 0;
    body = chunk + AACL_HEAD;
    size -= AACL_HEAD;
    node = rr95_sprite_u32(chunk + 8);
    palette = rr95_sprite_u32(chunk + 12);
    parts->node_size = RR95_RENDER_WIRE_FIELDS;
    parts->node = rr95_sprite_span(body, size, node, parts->node_size);
    parts->palette = rr95_sprite_span(body, size, palette, sizeof(WORD));
    if (!parts->node || !parts->palette) return 0;
    /* An inline palette ends at the template or at the end of the chunk. */
    palette_end = palette < node ? node : size;
    if (palette >= node && palette < node + RR95_RENDER_WIRE_FIELDS) return 0;
    if (palette_end - palette < sizeof(WORD)) return 0;
    parts->palette_count = (palette_end - palette) / sizeof(WORD);
    return 1;
}

static int find_parts(const unsigned char *chunk, size_t size, struct CelParts *parts)
{
    while (size >= CHUNK_HEAD) {
        size_t length = rr95_sprite_u32(chunk + 4);
        if (length < CHUNK_HEAD || length > size) return 0;
        switch (rr95_sprite_u32(chunk)) {
        case RR95_CCB_TAG:
            if (length < RR95_CCB_HEAD + RR95_CCB_WIRE_FIELDS) return 0;
            parts->node = chunk + RR95_CCB_HEAD;
            parts->node_size = length - RR95_CCB_HEAD;
            break;
        case CHUNK_PLUT:
            if (length < PLUT_HEAD) return 0;
            parts->palette_count = rr95_sprite_u32(chunk + 8);
            if (parts->palette_count > (length - PLUT_HEAD) / sizeof(WORD)) return 0;
            parts->palette = chunk + PLUT_HEAD;
            break;
        case CHUNK_AACL:
            return aacl_parts(chunk, length, parts);
        case CHUNK_PDAT: case CHUNK_RPDT: case CHUNK_RRPD:
            parts->source = chunk + CHUNK_HEAD;
            parts->source_size = length - CHUNK_HEAD;
            return parts->source_size >= sizeof(DWORD);
        }
        chunk += length;
        size -= length;
    }
    return 0; /* No image or AACL terminator. */
}

struct RR95Cel *rr95_cel_decode(const void *image, size_t size)
{
    struct CelParts parts = {0};
    struct RenderNode node = {0};
    struct RR95Cel *cel;
    size_t i;
    if (!image || !find_parts(image, size, &parts)) return NULL;
    if (parts.node && (!rr95_decode_render_template(&node, parts.node, parts.node_size) ||
                       !rr95_encode_render_dimensions(&node))) return NULL;
    if (parts.palette_count > (SIZE_MAX - sizeof(*cel)) / sizeof(WORD)) return NULL;
    cel = calloc(1, sizeof(*cel) + parts.palette_count * sizeof(WORD));
    if (!cel) return NULL;
    cel->node = node;
    cel->has_template = parts.node != NULL;
    cel->palette_count = (DWORD)parts.palette_count;
    for (i = 0; i < parts.palette_count; ++i) cel->palette[i] = rr95_sprite_u16(parts.palette + i * 2);
    if ((node.dwFlags & CEL_BIND_PALETTE) && cel->palette_count) {
        cel->node.pPalette = cel->palette;
        cel->node.dwPaletteCount = cel->palette_count;
    }
    if (parts.source) {
        DWORD *source;
        if (rr95_sprite_u32(parts.source) == DYNAMIC_FRAME_MAGIC) {
            cel->frame = rr95_decode_dynamic_frame(parts.source, parts.source_size);
            if (!cel->frame) goto failed;
            source = (DWORD *)cel->frame;
        } else {
            if ((uintptr_t)parts.source & (sizeof(DWORD) - 1)) goto failed;
            source = (DWORD *)parts.source;
        }
        if (node.dwFlags & CEL_BIND_SOURCE) cel->node.pSource = source;
    }
    return cel;

 failed:
    rr95_cel_destroy(cel);
    return NULL;
}

void rr95_cel_destroy(void *data)
{
    struct RR95Cel *cel = data;
    if (!cel) return;
    free(cel->frame);
    free(cel);
}

struct RenderNode *rr95_cel_node(struct RR95Cel *cel)
{
    return cel && cel->has_template ? &cel->node : NULL;
}

WORD *rr95_cel_palette(struct RR95Cel *cel, DWORD *count)
{
    if (count) *count = cel ? cel->palette_count : 0;
    return cel && cel->palette_count ? cel->palette : NULL;
}

void rr95_cel_set_frame_flags(struct RR95Cel *cel, DWORD flags)
{
    if (cel && cel->frame && cel->node.pSource == (DWORD *)cel->frame) cel->frame->dwFlags |= flags;
}
