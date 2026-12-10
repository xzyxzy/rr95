#ifndef RR95_CANS_NATIVE_H
#define RR95_CANS_NATIVE_H

#include <stddef.h>

struct RR95Cans;

/* CANS scalars stay in the immutable image. This sidecar indexes each group. */
struct RR95Cans *rr95_cans_decode(const void *image, size_t bytes);
int rr95_cans_group_count(const void *view);

#endif
