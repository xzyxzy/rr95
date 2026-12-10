#ifndef RR95_COMPAT_TEXTURE_IMAGE_NATIVE_H
#define RR95_COMPAT_TEXTURE_IMAGE_NATIVE_H

#include <stddef.h>
#include <stdint.h>
#include <windows.h>
#include "DYNFRAME.H"

struct PooledAlloc;

enum { RR95_MIP_LEVEL_LIMIT = 31 };

/* Decode the dynamic header and MIP tail without relocating the wire image.
 * The caller owns the result; the level pointers borrow the input bytes. */
struct DynamicFrame *rr95_decode_dynamic_frame(const void *data, size_t size);
/* RRAN rectangles can extend beyond the stored MIP's last column or row. */
struct DynamicFrame *rr95_decode_animation_frame(const void *data, size_t size);
int rr95_bind_mip_pixels(struct DynamicFrame *frame, BYTE *levels[RR95_MIP_LEVEL_LIMIT],
                         const unsigned char *image, size_t size);
struct DynamicFrame *rr95_load_sprite_sheet_mip(const char *path, BYTE prefer_vxd,
                                               struct PooledAlloc *record);

static inline BYTE *rr95_texture_level(const struct DynamicFrame *frame, unsigned level)
{
    if (!frame || frame->dwMagic != DYNAMIC_FRAME_MAGIC || frame->nFrameCount <= 0 ||
        level >= (unsigned)frame->nFrameCount) return NULL;
    if (!level) return frame->pPixels;
    return frame->ppMipPixels ? frame->ppMipPixels[level] : NULL;
}

#endif
