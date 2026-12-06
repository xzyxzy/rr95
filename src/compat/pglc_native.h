#ifndef RR95_COMPAT_PGLC_NATIVE_H
#define RR95_COMPAT_PGLC_NATIVE_H

#include <stddef.h>

struct PglcResource;
struct RenderNode;
struct RR95SpriteAssets;

struct PglcResource *rr95_pglc_decode(struct RR95SpriteAssets **assets, const void *image,
                                     size_t size, size_t offset);

/* MAF lookups can also return ordinary tagged chunks and count tables. */
int rr95_pglc_is_resource(const void *candidate);
int rr95_pglc_has_arch_prefix(const void *candidate);
struct RenderNode *rr95_pglc_prepare(struct PglcResource *resource, int width, int height);
struct RenderNode *rr95_pglc_select_mip(struct PglcResource *resource, int width, int height);
struct RenderNode *rr95_pglc_first_cell(struct PglcResource *resource);
struct RenderNode *rr95_pglc_last_cell(struct PglcResource *resource);

#endif
