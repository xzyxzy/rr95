#include "pixel_convert.h"

#include <string.h>

bool rr_pixel_format_info(RRPixelFormat format, RRPixelFormatInfo *out)
{
    RRPixelFormatInfo info;
    memset(&info, 0, sizeof info);
    info.format = format;
    switch (format) {
    case RR_PIXEL_INDEX8:
        info.bits_per_pixel = 8;
        break;
    case RR_PIXEL_RGB555:
        info.bits_per_pixel = 16;
        info.red_mask = 0x7c00;
        info.green_mask = 0x03e0;
        info.blue_mask = 0x001f;
        break;
    case RR_PIXEL_RGB565:
        info.bits_per_pixel = 16;
        info.red_mask = 0xf800;
        info.green_mask = 0x07e0;
        info.blue_mask = 0x001f;
        break;
    case RR_PIXEL_XRGB8888:
    case RR_PIXEL_ARGB8888:
        info.bits_per_pixel = 32;
        info.red_mask = 0x00ff0000;
        info.green_mask = 0x0000ff00;
        info.blue_mask = 0x000000ff;
        info.alpha_mask = format == RR_PIXEL_ARGB8888 ? 0xff000000u : 0;
        break;
    default:
        return false;
    }
    *out = info;
    return true;
}

uint32_t rr_pixel_bytes(RRPixelFormat format)
{
    RRPixelFormatInfo info;
    return rr_pixel_format_info(format, &info) ? info.bits_per_pixel / 8 : 0;
}

static uint32_t expand5(uint32_t value)
{
    return (value << 3) | (value >> 2);
}

static uint32_t expand6(uint32_t value)
{
    return (value << 2) | (value >> 4);
}

bool rr_convert_row_xrgb8888(RRPixelFormat format, const void *source, uint32_t width,
                             const RRColor *palette, uint32_t *destination)
{
    const uint8_t *bytes = source;
    switch (format) {
    case RR_PIXEL_INDEX8:
        if (!palette) {
            return false;
        }
        for (uint32_t x = 0; x < width; ++x) {
            const RRColor *c = &palette[bytes[x]];
            destination[x] = ((uint32_t)c->red << 16) | ((uint32_t)c->green << 8) | c->blue;
        }
        return true;
    case RR_PIXEL_RGB555:
        for (uint32_t x = 0; x < width; ++x) {
            uint32_t p = (uint32_t)bytes[2 * x] | ((uint32_t)bytes[2 * x + 1] << 8);
            destination[x] = (expand5((p >> 10) & 31) << 16) | (expand5((p >> 5) & 31) << 8)
                           | expand5(p & 31);
        }
        return true;
    case RR_PIXEL_RGB565:
        for (uint32_t x = 0; x < width; ++x) {
            uint32_t p = (uint32_t)bytes[2 * x] | ((uint32_t)bytes[2 * x + 1] << 8);
            destination[x] = (expand5((p >> 11) & 31) << 16) | (expand6((p >> 5) & 63) << 8)
                           | expand5(p & 31);
        }
        return true;
    case RR_PIXEL_XRGB8888:
    case RR_PIXEL_ARGB8888:
        for (uint32_t x = 0; x < width; ++x) {
            uint32_t p = (uint32_t)bytes[4 * x] | ((uint32_t)bytes[4 * x + 1] << 8)
                       | ((uint32_t)bytes[4 * x + 2] << 16);
            destination[x] = p;
        }
        return true;
    }
    return false;
}

void rr_convert_bgr24_row_xrgb8888(const void *source, uint32_t width, uint32_t *destination)
{
    const uint8_t *bytes = source;
    for (uint32_t x = 0; x < width; ++x) {
        destination[x] = ((uint32_t)bytes[3 * x + 2] << 16) | ((uint32_t)bytes[3 * x + 1] << 8)
                       | bytes[3 * x];
    }
}
