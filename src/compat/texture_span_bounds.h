#ifndef RR95_TEXTURE_SPAN_BOUNDS_H
#define RR95_TEXTURE_SPAN_BOUNDS_H

#include "TEXTURE.H"

TextureSpanFn rr95_mip_span(const TextureSpanFn spans[9], int width, int height, int level);

#endif
