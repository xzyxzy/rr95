#ifndef RR95_COMPAT_CEL_NATIVE_H
#define RR95_COMPAT_CEL_NATIVE_H

#include <stddef.h>
#include <windows.h>

struct RR95Cel;
struct RenderNode;

/* The returned CEL owns its template, dynamic-frame metadata and palette.
 * Pixel data and non-dynamic source tokens borrow the input bytes. */
struct RR95Cel *rr95_cel_decode(const void *image, size_t size);
void rr95_cel_destroy(void *cel);
/* A valid image-only CEL has no template and uses the caller's default node. */
struct RenderNode *rr95_cel_node(struct RR95Cel *cel);
WORD *rr95_cel_palette(struct RR95Cel *cel, DWORD *count);
void rr95_cel_set_frame_flags(struct RR95Cel *cel, DWORD flags);

#endif
