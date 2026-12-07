#ifndef RR95_TEST_JPEG_FIXTURE_H
#define RR95_TEST_JPEG_FIXTURE_H

#include <stddef.h>
#include <stdint.h>

typedef void (*TestJpegColor)(uint32_t block_x, uint32_t block_y, uint8_t *components);

typedef struct TestJpegBits {
    uint8_t *out;
    size_t at;
    uint32_t value, count;
} TestJpegBits;

static void test_jpeg_bits(TestJpegBits *bits, uint32_t value, uint32_t count)
{
    while (count--) {
        bits->value = bits->value << 1 | ((value >> count) & 1);
        if (++bits->count == 8) {
            bits->out[bits->at++] = (uint8_t)bits->value;
            if ((uint8_t)bits->value == 0xff) bits->out[bits->at++] = 0;
            bits->value = bits->count = 0;
        }
    }
}

static void test_jpeg_bytes(uint8_t *out, size_t *at, const uint8_t *bytes, size_t count)
{
    for (size_t i = 0; i < count; ++i) out[(*at)++] = bytes[i];
}

static size_t test_jpeg(uint8_t *out, uint32_t width, uint32_t height, unsigned components, TestJpegColor color)
{
    size_t at = 0;
    const uint8_t start[] = {0xff, 0xd8, 0xff, 0xdb, 0, 67, 0};
    test_jpeg_bytes(out, &at, start, sizeof start);
    for (int i = 0; i < 64; ++i) out[at++] = 1;
    const uint8_t frame[] = {0xff, 0xc0, 0, (uint8_t)(8 + 3 * components), 8, (uint8_t)(height >> 8), (uint8_t)height,
                             (uint8_t)(width >> 8), (uint8_t)width, (uint8_t)components};
    test_jpeg_bytes(out, &at, frame, sizeof frame);
    for (unsigned c = 0; c < components; ++c) {
        const uint8_t component[] = {(uint8_t)(c + 1), 0x11, 0};
        test_jpeg_bytes(out, &at, component, sizeof component);
    }
    const uint8_t dc[] = {0xff, 0xc4, 0, 31, 0x00, 0, 0, 0, 12, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                          0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    const uint8_t ac[] = {0xff, 0xc4, 0, 20, 0x10, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x00};
    test_jpeg_bytes(out, &at, dc, sizeof dc);
    test_jpeg_bytes(out, &at, ac, sizeof ac);
    const uint8_t scan[] = {0xff, 0xda, 0, (uint8_t)(6 + 2 * components), (uint8_t)components};
    test_jpeg_bytes(out, &at, scan, sizeof scan);
    for (unsigned c = 0; c < components; ++c) {
        const uint8_t selector[] = {(uint8_t)(c + 1), 0x00};
        test_jpeg_bytes(out, &at, selector, sizeof selector);
    }
    const uint8_t spectral[] = {0, 63, 0};
    test_jpeg_bytes(out, &at, spectral, sizeof spectral);
    TestJpegBits bits = {out, at, 0, 0};
    int previous[3] = {0, 0, 0};
    for (uint32_t by = 0; by < (height + 7) / 8; ++by) {
        for (uint32_t bx = 0; bx < (width + 7) / 8; ++bx) {
            uint8_t values[3] = {128, 128, 128};
            color(bx, by, values);
            for (unsigned c = 0; c < components; ++c) {
                int coefficient = 8 * (values[c] - 128), diff = coefficient - previous[c];
                previous[c] = coefficient;
                uint32_t magnitude = (uint32_t)(diff < 0 ? -diff : diff), category = 0;
                while (magnitude >> category) ++category;
                test_jpeg_bits(&bits, category, 4);
                if (category) test_jpeg_bits(&bits, (uint32_t)(diff < 0 ? diff - 1 : diff), category);
                test_jpeg_bits(&bits, 0, 1);
            }
        }
    }
    if (bits.count) test_jpeg_bits(&bits, 0xff, 8 - bits.count);
    at = bits.at;
    const uint8_t end[] = {0xff, 0xd9};
    test_jpeg_bytes(out, &at, end, sizeof end);
    return at;
}

#endif
