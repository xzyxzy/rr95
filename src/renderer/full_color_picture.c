#include "full_color_picture.h"
#include "pixel_convert.h"

#define FIX(x) ((int32_t)((x) * 65536 + 0.5))

bool rr_full_color_origin(uint32_t width, uint32_t height, uint32_t *x, uint32_t *y)
{
    if (!x || !y || !width || !height) return false;
    uint32_t left = width == RR_PICTURE_WIDTH || width == 243 ? 0 : width == 397 ? 243 : 146;
    uint32_t top = height == RR_PICTURE_HEIGHT ? 0 : 230;
    if (left + width > RR_PICTURE_WIDTH || top + height > RR_PICTURE_HEIGHT) return false;
    *x = left;
    *y = top;
    return true;
}

static uint32_t clamp(int32_t value)
{
    return value < 0 ? 0 : value > 255 ? 255 : (uint32_t)value;
}

void rr_full_color_ycc_row(const uint8_t *ycc, uint32_t width, uint32_t *xrgb)
{
    for (uint32_t i = 0; i < width; ++i, ycc += 3) {
        int32_t y = ycc[0], cb = ycc[1] - 128, cr = ycc[2] - 128;
        int32_t red = y + ((FIX(1.40200) * cr + 32768) >> 16);
        int32_t green = y + ((-FIX(0.34414) * cb + 32768 - FIX(0.71414) * cr) >> 16);
        int32_t blue = y + ((FIX(1.77200) * cb + 32768) >> 16);
        xrgb[i] = clamp(red) << 16 | clamp(green) << 8 | clamp(blue);
    }
}

static uint32_t difference(uint32_t a, uint32_t b)
{
    uint32_t largest = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        uint32_t x = a >> shift & 255, y = b >> shift & 255, d = x > y ? x - y : y - x;
        if (d > largest) largest = d;
    }
    return largest;
}

uint32_t rr_full_color_reconcile(uint32_t *picture, uint32_t width, uint32_t height, RRPixelFormat format,
                                 const uint8_t *pixels, int32_t pitch, uint32_t tolerance, uint32_t *largest)
{
    uint32_t replaced = 0, kept = 0, bytes = rr_pixel_bytes(format);
    for (uint32_t y = 0; y < height; ++y) {
        const uint8_t *row = pixels + (intptr_t)y * pitch;
        for (uint32_t x = 0; x < width; ++x) {
            uint32_t original = 0, *pixel = &picture[(size_t)y * width + x];
            if (!bytes || !rr_convert_row_xrgb8888(format, row + (size_t)x * bytes, 1, NULL, &original)) return width * height;
            uint32_t d = difference(*pixel & 0xffffff, original);
            if (d > tolerance) {
                *pixel = original;
                ++replaced;
            } else if (d > kept) {
                kept = d;
            }
        }
    }
    if (largest) *largest = kept;
    return replaced;
}
