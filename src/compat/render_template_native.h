#ifndef RR95_COMPAT_RENDER_TEMPLATE_NATIVE_H
#define RR95_COMPAT_RENDER_TEMPLATE_NATIVE_H

#include <stddef.h>

struct RenderNode;
enum { RR95_CCB_TAG = 0x43434220, RR95_CCB_HEAD = 0x0c,
       RR95_CCB_WIRE_FIELDS = 0x44, RR95_RENDER_WIRE_FIELDS = 0x68 };

/* A retail CCB ends after the dimensions. Extended templates can also carry
 * initial corners and flags; source, palette, links and queue are runtime state. */
int rr95_decode_render_template(struct RenderNode *node, const void *data, size_t size);
int rr95_encode_render_dimensions(struct RenderNode *node);

#endif
