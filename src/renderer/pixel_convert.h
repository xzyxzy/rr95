#ifndef RR95_PIXEL_CONVERT_H
#define RR95_PIXEL_CONVERT_H

#include <stdbool.h>
#include <stdint.h>
#include "rr95/renderer.h"

#ifdef __cplusplus
extern "C" {
#endif

bool rr_pixel_format_info(RRPixelFormat format, RRPixelFormatInfo *out);
uint32_t rr_pixel_bytes(RRPixelFormat format);

/* Converts one row to XRGB8888 (0x00RRGGBB). Index8 needs a 256-entry palette. */
bool rr_convert_row_xrgb8888(RRPixelFormat format, const void *source, uint32_t width,
                             const RRColor *palette, uint32_t *destination);

/* Converts one row of a 24-bit Windows bitmap (blue, green, red bytes) to XRGB8888. */
void rr_convert_bgr24_row_xrgb8888(const void *source, uint32_t width, uint32_t *destination);

#ifdef __cplusplus
}
#endif

#endif
