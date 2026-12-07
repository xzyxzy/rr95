#ifndef RR95_FULL_COLOR_PICTURE_H
#define RR95_FULL_COLOR_PICTURE_H

#include <stdbool.h>
#include <stdint.h>
#include <rr95/renderer.h>

enum { RR_PICTURE_WIDTH = 640, RR_PICTURE_HEIGHT = 480, RR_PICTURE_TOLERANCE = 48 };

bool rr_full_color_origin(uint32_t width, uint32_t height, uint32_t *x, uint32_t *y);

void rr_full_color_ycc_row(const uint8_t *ycc, uint32_t width, uint32_t *xrgb);

uint32_t rr_full_color_reconcile(uint32_t *picture, uint32_t width, uint32_t height, RRPixelFormat format,
                                 const uint8_t *pixels, int32_t pitch, uint32_t tolerance, uint32_t *largest);

#endif
