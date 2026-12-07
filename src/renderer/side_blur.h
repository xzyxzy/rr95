#ifndef RR95_SIDE_BLUR_H
#define RR95_SIDE_BLUR_H

#include <stdbool.h>
#include <stdint.h>

enum { RR_SIDE_BLUR_HEIGHT = 60, RR_SIDE_BLUR_MAX_WIDTH = 160, RR_SIDE_BLUR_FILL_MAX = 800 };

typedef struct RRSideBlur {
    uint32_t width, height;
    float aspect;
    uint64_t signature;
    uint16_t pixels[RR_SIDE_BLUR_MAX_WIDTH * RR_SIDE_BLUR_HEIGHT * 3];
    float work[2][RR_SIDE_BLUR_MAX_WIDTH * RR_SIDE_BLUR_HEIGHT * 3];
} RRSideBlur;

typedef struct RRSideBlurRect {
    float x, y, width, height;
} RRSideBlurRect;

bool rr_side_blur_build(RRSideBlur *blur, const uint32_t *xrgb, uint32_t pitch, uint32_t width, uint32_t height);

uint32_t rr_side_blur_fill_divisor(uint32_t output_width, uint32_t output_height);

void rr_side_blur_render(const RRSideBlur *blur, uint32_t *pixels, uint32_t width, uint32_t height,
                         RRSideBlurRect picture);

#endif
