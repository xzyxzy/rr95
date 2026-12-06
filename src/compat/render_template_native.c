#include "render_template_native.h"
#include "sprite_wire.h"
#include <windows.h>
#include "RENDERREC.H"

extern DWORD g_adwReciprocalTable[1024];

int rr95_decode_render_template(struct RenderNode *node, const void *data, size_t size)
{
    const unsigned char *wire = data;
    unsigned i;
    if (!wire || size < RR95_CCB_WIRE_FIELDS) return 0;
    *node = (struct RenderNode){0};
    node->dwFlags = rr95_sprite_u32(wire);
    node->nX = (int)rr95_sprite_u32(wire + 0x10);
    node->nY = (int)rr95_sprite_u32(wire + 0x14);
    node->nHdx = (int)rr95_sprite_u32(wire + 0x18);
    node->nHdy = (int)rr95_sprite_u32(wire + 0x1c);
    node->nVdx = (int)rr95_sprite_u32(wire + 0x20);
    node->nVdy = (int)rr95_sprite_u32(wire + 0x24);
    node->nHddx = (int)rr95_sprite_u32(wire + 0x28);
    node->nHddy = (int)rr95_sprite_u32(wire + 0x2c);
    node->dwPixc = rr95_sprite_u32(wire + 0x30);
    node->dwFrameIndex = rr95_sprite_u32(wire + 0x34);
    node->dwRemapIndex = rr95_sprite_u32(wire + 0x38);
    node->nWidth = (int)rr95_sprite_u32(wire + 0x3c);
    node->nHeight = (int)rr95_sprite_u32(wire + 0x40);
    if (size >= RR95_RENDER_WIRE_FIELDS) {
        for (i = 0; i < 8; ++i) node->aCorners[i] = (int)rr95_sprite_u32(wire + 0x44 + i * 4);
        node->bFlipX = wire[0x64];
        node->bFlipY = wire[0x65];
        node->bFlatColor = wire[0x66];
        node->bColor = wire[0x67];
    }
    return 1;
}

static unsigned dimension_index(int encoded)
{
    unsigned value = (unsigned)encoded;
    return encoded < 0 ? 1u << (value & 31) : value & 0x1ff;
}

int rr95_encode_render_dimensions(struct RenderNode *node)
{
    unsigned width = dimension_index(node->nWidth), height = dimension_index(node->nHeight);
    if (width >= 1024 || height >= 1024) return 0;
    node->nWidth = (int)g_adwReciprocalTable[width];
    node->nHeight = (int)g_adwReciprocalTable[height];
    return 1;
}
