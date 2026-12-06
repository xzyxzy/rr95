#include "rran_native.h"
#include "render_template_native.h"
#include "sprite_assets_native.h"
#include "sprite_wire.h"
#include "texture_image_native.h"
#include "ANIMLOOK.H"
#include "ANIMREC.H"
#include "RENDERREC.H"
#include <stdlib.h>

enum {
    RRAN_HEAD = 20, RRFD_HEAD = 8, RRFD_FRAME = 28, PLUT_HEAD = 12,
    CHUNK_RRFD = 0x52524644, CHUNK_PLUT = 0x504c5554, CHUNK_RRPD = 0x52525044,
    CHUNK_PDAT = 0x50444154, CHUNK_RPDT = 0x52504454, RRAN_VIEW = 0x7272616e,
    BOX_BYTES = 4 * sizeof(int), SHARE_ANGLE_TRIPLETS = 1
};

struct AnimShape {
    DWORD tag;
    unsigned count;
    struct RR95SpriteAssets *images;
    struct RenderNode node;
    WORD *palette;
    DWORD colors;
    struct ShapeFrame frames[];
};

extern DWORD g_adwReciprocalTable[1024];

static const BYTE *chunk(const BYTE *image, size_t bytes, size_t offset, DWORD tag, size_t minimum)
{
    const BYTE *start = rr95_sprite_span(image, bytes, offset, minimum);
    if (!start || rr95_sprite_u32(start) != tag) return NULL;
    size_t length = rr95_sprite_u32(start + 4);
    return length >= minimum && length <= bytes - offset ? start : NULL;
}

static DWORD *frame_source(struct AnimShape *shape, const BYTE *image, size_t bytes, size_t offset)
{
    const BYTE *wire = rr95_sprite_span(image, bytes, offset, 12);
    if (!wire) return NULL;
    DWORD tag = rr95_sprite_u32(wire);
    size_t length = rr95_sprite_u32(wire + 4);
    if ((tag != CHUNK_RRPD && tag != CHUNK_PDAT && tag != CHUNK_RPDT) || length < 12 ||
        length > bytes - offset || ((uintptr_t)wire & 3)) return NULL;
    wire += 8;
    /* Rider sheet references and traffic placeholders are one DWORD, not MIPs. */
    if (rr95_sprite_u32(wire) != DYNAMIC_FRAME_MAGIC) return (DWORD *)wire;
    struct DynamicFrame *frame = rr95_sprite_asset_find(shape->images, offset, RR95_SPRITE_FRAME);
    if (frame) return (DWORD *)frame;
    frame = rr95_decode_animation_frame(wire, length - 8);
    if (frame && rr95_sprite_asset_add(&shape->images, offset, RR95_SPRITE_FRAME, frame, NULL))
        return (DWORD *)frame;
    free(frame);
    return NULL;
}

static struct DynamicFrame *dynamic_source(const struct ShapeFrame *frame)
{
    return frame->pSource && *frame->pSource == DYNAMIC_FRAME_MAGIC ? (struct DynamicFrame *)frame->pSource : NULL;
}

static int share_frame_sources(struct AnimShape *shape)
{
    struct DynamicFrame *first = dynamic_source(&shape->frames[0]);
    if (shape->count == 3 && !first) {
        shape->frames[0].pSource = shape->frames[1].pSource = shape->frames[2].pSource;
    } else if (first && (first->dwFlags & SHARE_ANGLE_TRIPLETS)) {
        /* The larger shape has four angle sets. Only the first RRPD in each
         * set contains pixels; the remaining two carry the original offsets. */
        unsigned sets = shape->count == 3 ? 1 : 4;
        if (shape->count < sets * 3) return 0;
        for (unsigned i = 0; i < sets * 3; i += 3) {
            struct DynamicFrame *source = dynamic_source(&shape->frames[i]);
            if (!source) return 0;
            source->dwFlags |= SHARE_ANGLE_TRIPLETS;
            shape->frames[i + 1].pSource = shape->frames[i + 2].pSource = (DWORD *)source;
        }
    }
    return 1;
}

struct AnimShape *rr95_rran_decode(const void *data, size_t bytes)
{
    const BYTE *image = data;
    if (!image || !chunk(image, bytes, 0, ANIM_TAG_RRAN, RRAN_HEAD) || rr95_sprite_u32(image + 4) != RRAN_HEAD)
        return NULL;
    const BYTE *info = chunk(image, bytes, rr95_sprite_u32(image + 8), ANIM_TAG_ANIM, 20);
    size_t template_offset = rr95_sprite_u32(image + 12);
    const BYTE *ccb = chunk(image, bytes, template_offset, RR95_CCB_TAG, RR95_CCB_HEAD + RR95_CCB_WIRE_FIELDS);
    const BYTE *plut = chunk(image, bytes, rr95_sprite_u32(image + 16), CHUNK_PLUT, PLUT_HEAD);
    const BYTE *frames = chunk(image, bytes, RRAN_HEAD, CHUNK_RRFD, RRFD_HEAD);
    if (!info || !ccb || !plut || !frames) return NULL;
    unsigned count = rr95_sprite_u32(info + 16), colors = rr95_sprite_u32(plut + 8);
    if (!count || count > (rr95_sprite_u32(frames + 4) - RRFD_HEAD) / RRFD_FRAME ||
        colors > (rr95_sprite_u32(plut + 4) - PLUT_HEAD) / sizeof(WORD)) return NULL;
    /* Both counts are bounded by 32-bit chunk extents; the x64 sizes cannot wrap. */
    struct AnimShape *shape = calloc(1, sizeof(*shape) + (size_t)count * sizeof(*shape->frames) +
                                       (size_t)colors * sizeof(WORD));
    if (!shape) return NULL;
    shape->tag = RRAN_VIEW;
    shape->count = count;
    shape->palette = colors ? (WORD *)(shape->frames + count) : NULL;
    shape->colors = colors;
    for (unsigned i = 0; i < colors; ++i)
        shape->palette[i] = rr95_sprite_u16(plut + PLUT_HEAD + (size_t)i * sizeof(WORD));
    if (!rr95_decode_render_template(&shape->node, ccb + RR95_CCB_HEAD, rr95_sprite_u32(ccb + 4) - RR95_CCB_HEAD))
        goto failed;
    for (unsigned i = 0; i < count; ++i) {
        const BYTE *wire = frames + RRFD_HEAD + (size_t)i * RRFD_FRAME;
        struct ShapeFrame *frame = &shape->frames[i];
        DWORD node = rr95_sprite_u32(wire), source = rr95_sprite_u32(wire + 4);
        DWORD anchor = rr95_sprite_u32(wire + 8), boxes = rr95_sprite_u32(wire + 12);
        DWORD nboxes = rr95_sprite_u32(wire + 16);
        frame->nWidth = rr95_sprite_u16(wire + 20);
        frame->nHeight = rr95_sprite_u16(wire + 24);
        if ((node && node != template_offset + RR95_CCB_HEAD) || frame->nWidth >= 1024 || frame->nHeight >= 1024 ||
            nboxes > UINT8_MAX) goto failed;
        frame->pNode = node ? &shape->node : NULL;
        if (source && !(frame->pSource = frame_source(shape, image, bytes, source))) goto failed;
        if (anchor) {
            frame->pAnchor = (POINT *)rr95_sprite_span(image, bytes, anchor, sizeof(POINT));
            if (!frame->pAnchor || ((uintptr_t)frame->pAnchor & 3)) goto failed;
        }
        /* Zero-count frames can have a garbage box offset in retail car art. */
        if (nboxes) {
            frame->pBoxes = (int *)rr95_sprite_span(image, bytes, boxes, (size_t)nboxes * BOX_BYTES);
            if (!boxes || !frame->pBoxes || ((uintptr_t)frame->pBoxes & 3)) goto failed;
        }
        frame->nBoxCount = (int)nboxes;
    }
    if (share_frame_sources(shape)) return shape;
 failed:
    rr95_rran_destroy(shape);
    return NULL;
}

void rr95_rran_destroy(void *value)
{
    struct AnimShape *shape = value;
    if (!shape) return;
    rr95_sprite_assets_destroy(shape->images);
    free(shape);
}

size_t rr95_rran_frame_count(const struct AnimShape *shape)
{
    return shape && shape->tag == RRAN_VIEW ? shape->count : 0;
}

struct ShapeFrame *rr95_rran_frame(struct AnimShape *shape, int index)
{
    return (unsigned)index < rr95_rran_frame_count(shape) ? &shape->frames[index] : NULL;
}

struct ShapeFrame *__fastcall SelectShapeFrameRecord(struct AnimShape *shape, int index)
{
    struct ShapeFrame *frame = rr95_rran_frame(shape, index);
    if (!frame) return NULL;
    if (frame->pNode) {
        struct RenderNode *node = frame->pNode;
        node->pPalette = shape->palette;
        node->dwPaletteCount = shape->colors;
        node->pSource = frame->pSource;
        node->nWidth = g_adwReciprocalTable[frame->nWidth];
        node->nHeight = g_adwReciprocalTable[frame->nHeight];
        node->dwFrameIndex = (DWORD)index;
        node->pResource = NULL;
    }
    return frame;
}
