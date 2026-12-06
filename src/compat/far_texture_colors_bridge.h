#ifndef RR95_FAR_TEXTURE_COLORS_BRIDGE_H
#define RR95_FAR_TEXTURE_COLORS_BRIDGE_H

void rr95_far_texture_colors_begin(int family, void *data);
unsigned rr95_far_texture_colors_image(void *frame);
void rr95_far_texture_colors_shape(void *shape);
void rr95_far_texture_colors_family(int family);

#if defined(_WIN64)
struct RR95MafFamily;
/* Run after a successful bind, which decodes the frames and leaves the image bytes unchanged. */
void rr95_far_texture_colors_maf_family(int family, const struct RR95MafFamily *bound);
#endif

#endif
