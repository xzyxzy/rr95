#ifndef RR95_RRAN_NATIVE_H
#define RR95_RRAN_NATIVE_H

#include <stddef.h>

struct AnimShape;
struct ShapeFrame;

/* Pixel and metadata spans borrow the bounded, unchanged resource image. */
struct AnimShape *rr95_rran_decode(const void *image, size_t bytes);
void rr95_rran_destroy(void *shape);
size_t rr95_rran_frame_count(const struct AnimShape *shape);
struct ShapeFrame *rr95_rran_frame(struct AnimShape *shape, int index);

#endif
