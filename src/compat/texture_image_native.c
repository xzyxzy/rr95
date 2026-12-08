#include "texture_image_native.h"
#include "sprite_wire.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

/* MIP offsets count from the embedded image header, not the dynamic frame. */
enum { DYNAMIC_HEAD = 0x1c, MIP_HEAD = 0x1c, MIP_LEVEL_BYTES = 12 };
_Static_assert(offsetof(struct DynamicFrame, pPixels) == 0x38 &&
               offsetof(struct DynamicFrame, ppMipPixels) == 0x40 &&
               sizeof(struct DynamicFrame) == 0x48, "native dynamic frame");

static int bind_mip_pixels(struct DynamicFrame *frame, BYTE **levels, size_t *spans,
                           const unsigned char *image, size_t size)
{
    uint32_t width, height, count;
    size_t table_end;
    unsigned i;
    if (size < MIP_HEAD) return 0;
    width = rr95_sprite_u32(image + 4);
    height = rr95_sprite_u32(image + 8);
    count = rr95_sprite_u32(image + 12);
    if (!width || !height || width > INT16_MAX + 1u || height > INT16_MAX + 1u ||
        !count || count > RR95_MIP_LEVEL_LIMIT) return 0;
    /* Only the first word in each level record is an offset. Some tiny
     * retail MIPs begin their pixels inside the last record's unused words. */
    table_end = MIP_HEAD + (count - 1) * MIP_LEVEL_BYTES + sizeof(DWORD);
    if (table_end > size) return 0;
    for (i = 0; i < count; ++i) {
        size_t offset = rr95_sprite_u32(image + MIP_HEAD + i * MIP_LEVEL_BYTES);
        size_t end = size, pitch = width >> i, rows = 1 + ((height - 1) >> i);
        if (offset < table_end || offset >= size) return 0;
        /* Levels can share an offset or be stored out of order. Only a later
         * distinct pixel address bounds the bytes owned by this level. */
        for (unsigned j = 0; j < count; ++j) {
            size_t next = rr95_sprite_u32(image + MIP_HEAD + j * MIP_LEVEL_BYTES);
            if (next > offset && next < end) end = next;
        }
        if (!pitch) pitch = 1;
        if (pitch * rows > end - offset) return 0;
        if (spans) spans[i] = end - offset;
        levels[i] = (BYTE *)(image + offset);
    }
    frame->dwMipBase = rr95_sprite_u32(image);
    frame->nWidth = (int)width;
    frame->nHeight = (int)height;
    frame->nFrameCount = (int)count;
    frame->dwFlatColor = rr95_sprite_u32(image + 16);
    frame->adwUnusedMasks[0] = rr95_sprite_u32(image + 20);
    frame->adwUnusedMasks[1] = rr95_sprite_u32(image + 24);
    frame->pPixels = levels[0];
    return 1;
}

int rr95_bind_mip_pixels(struct DynamicFrame *frame, BYTE *levels[RR95_MIP_LEVEL_LIMIT],
                         const unsigned char *image, size_t size)
{
    return bind_mip_pixels(frame, levels, NULL, image, size);
}

/* An inclusive RRAN rectangle may extend into padding owned by the level. */
static int mip_rect_is_backed(const struct DynamicFrame *frame, const size_t *spans)
{
    for (unsigned i = 0; i < (unsigned)frame->nFrameCount; ++i) {
        size_t pitch = (unsigned)frame->nWidth >> i;
        if (!pitch) pitch = 1;
        if (((unsigned)frame->nBottom >> i) * pitch + ((unsigned)frame->nRight >> i) >= spans[i]) return 0;
    }
    return 1;
}

static struct DynamicFrame *decode_frame(const void *data, size_t size, int animation)
{
    const unsigned char *wire = data;
    struct DynamicFrame header = {0}, *frame;
    BYTE *levels[RR95_MIP_LEVEL_LIMIT];
    size_t level_bytes, spans[RR95_MIP_LEVEL_LIMIT];
    int overhang;
    unsigned i;
    if (size < DYNAMIC_HEAD || rr95_sprite_u32(wire) != DYNAMIC_FRAME_MAGIC ||
        !bind_mip_pixels(&header, levels, spans, wire + DYNAMIC_HEAD, size - DYNAMIC_HEAD)) return NULL;
    header.dwMagic = DYNAMIC_FRAME_MAGIC;
    header.nLeft = (short)rr95_sprite_u16(wire + 4);
    header.nTop = (short)rr95_sprite_u16(wire + 6);
    header.nRight = (short)rr95_sprite_u16(wire + 8);
    header.nBottom = (short)rr95_sprite_u16(wire + 10);
    if (header.nLeft < 0 || header.nTop < 0 || header.nRight < header.nLeft || header.nBottom < header.nTop)
        return NULL;
    overhang = header.nRight >= header.nWidth || header.nBottom >= header.nHeight;
    if (overhang && !animation) return NULL;
    if (!mip_rect_is_backed(&header, spans)) {
        if (!overhang) return NULL;
        if (header.nRight >= header.nWidth) header.nRight = (short)(header.nWidth - 1);
        if (header.nBottom >= header.nHeight) header.nBottom = (short)(header.nHeight - 1);
        if (header.nRight < header.nLeft || header.nBottom < header.nTop || !mip_rect_is_backed(&header, spans))
            return NULL;
    }
    header.dwFlags = rr95_sprite_u32(wire + 12);
    for (i = 0; i < 3; ++i) header.adwFrameData[i] = rr95_sprite_u32(wire + 16 + i * 4);
    level_bytes = (size_t)header.nFrameCount * sizeof(*levels);
    frame = malloc(sizeof(*frame) + level_bytes);
    if (!frame) return NULL;
    *frame = header;
    frame->ppMipPixels = (BYTE **)(frame + 1);
    memcpy(frame->ppMipPixels, levels, level_bytes);
    return frame;
}

struct DynamicFrame *rr95_decode_dynamic_frame(const void *data, size_t size)
{
    return decode_frame(data, size, 0);
}

struct DynamicFrame *rr95_decode_animation_frame(const void *data, size_t size)
{
    return decode_frame(data, size, 1);
}
