#include "cinepak.h"

#include <stdlib.h>
#include <string.h>

enum { MAX_STRIPS = 32 };

typedef struct Entry {
    uint32_t pixel[4];
} Entry;

typedef struct Strip {
    Entry v4[256];
    Entry v1[256];
} Strip;

struct RRCinepak {
    uint32_t width, height;
    uint32_t *picture;
    Strip strips[MAX_STRIPS];
};

typedef struct Bounds {
    uint32_t x1, y1, x2, y2;
} Bounds;

static uint32_t be16(const uint8_t *p)
{
    return ((uint32_t)p[0] << 8) | p[1];
}

static uint32_t be24(const uint8_t *p)
{
    return ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
}

static uint32_t be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | be24(p + 1);
}

static uint32_t clip(int value)
{
    return (uint32_t)(value < 0 ? 0 : value > 255 ? 255 : value);
}

RRCinepak *rr_cinepak_create(uint32_t width, uint32_t height)
{
    if (!width || !height || width > 4096 || height > 4096) {
        return NULL;
    }
    RRCinepak *decoder = calloc(1, sizeof *decoder);
    if (!decoder) {
        return NULL;
    }
    decoder->picture = calloc((size_t)width * height, sizeof *decoder->picture);
    if (!decoder->picture) {
        free(decoder);
        return NULL;
    }
    decoder->width = width;
    decoder->height = height;
    return decoder;
}

void rr_cinepak_destroy(RRCinepak *decoder)
{
    if (decoder) {
        free(decoder->picture);
        free(decoder);
    }
}

const uint32_t *rr_cinepak_picture(const RRCinepak *decoder)
{
    return decoder->picture;
}

static void read_codebook(Entry *book, uint8_t id, const uint8_t *data, const uint8_t *end)
{
    int bytes = (id & 0x04) ? 4 : 6;
    bool partial = (id & 0x01) != 0;
    uint32_t flags = 0, mask = 0;
    for (int i = 0; i < 256; ++i) {
        if (partial && !(mask >>= 1)) {
            if (end - data < 4) {
                return;
            }
            flags = be32(data);
            data += 4;
            mask = 0x80000000u;
        }
        if (partial && !(flags & mask)) {
            continue;
        }
        if (end - data < bytes) {
            return;
        }
        int u = 0, v = 0;
        if (bytes == 6) {
            u = (int8_t)data[4];
            v = (int8_t)data[5];
        }
        for (int k = 0; k < 4; ++k) {
            int y = data[k];
            book[i].pixel[k] = (clip(y + 2 * v) << 16) | (clip(y - u / 2 - v) << 8) | clip(y + 2 * u);
        }
        data += bytes;
    }
}

static void put(RRCinepak *decoder, uint32_t x, uint32_t y, uint32_t pixel)
{
    if (x < decoder->width && y < decoder->height) {
        decoder->picture[(size_t)y * decoder->width + x] = pixel;
    }
}

static void put_quad(RRCinepak *decoder, uint32_t x, uint32_t y, const Entry *entry)
{
    put(decoder, x, y, entry->pixel[0]);
    put(decoder, x + 1, y, entry->pixel[1]);
    put(decoder, x, y + 1, entry->pixel[2]);
    put(decoder, x + 1, y + 1, entry->pixel[3]);
}

static void put_square(RRCinepak *decoder, uint32_t x, uint32_t y, uint32_t pixel)
{
    put(decoder, x, y, pixel);
    put(decoder, x + 1, y, pixel);
    put(decoder, x, y + 1, pixel);
    put(decoder, x + 1, y + 1, pixel);
}

static bool read_vectors(RRCinepak *decoder, const Strip *strip, const Bounds *bounds, uint8_t id,
                         const uint8_t *data, const uint8_t *end)
{
    uint32_t flags = 0, mask = 0;
    for (uint32_t y = bounds->y1; y < bounds->y2; y += 4) {
        for (uint32_t x = bounds->x1; x < bounds->x2; x += 4) {
            if ((id & 0x01) && !(mask >>= 1)) {
                if (end - data < 4) {
                    return false;
                }
                flags = be32(data);
                data += 4;
                mask = 0x80000000u;
            }
            if ((id & 0x01) && !(flags & mask)) {
                continue;
            }
            if (!(id & 0x02) && !(mask >>= 1)) {
                if (end - data < 4) {
                    return false;
                }
                flags = be32(data);
                data += 4;
                mask = 0x80000000u;
            }
            if ((id & 0x02) || !(flags & mask)) {
                if (end - data < 1) {
                    return false;
                }
                const Entry *entry = &strip->v1[*data++];
                put_square(decoder, x, y, entry->pixel[0]);
                put_square(decoder, x + 2, y, entry->pixel[1]);
                put_square(decoder, x, y + 2, entry->pixel[2]);
                put_square(decoder, x + 2, y + 2, entry->pixel[3]);
            } else {
                if (end - data < 4) {
                    return false;
                }
                put_quad(decoder, x, y, &strip->v4[data[0]]);
                put_quad(decoder, x + 2, y, &strip->v4[data[1]]);
                put_quad(decoder, x, y + 2, &strip->v4[data[2]]);
                put_quad(decoder, x + 2, y + 2, &strip->v4[data[3]]);
                data += 4;
            }
        }
    }
    return true;
}

static bool read_strip(RRCinepak *decoder, Strip *strip, const Bounds *bounds, const uint8_t *data,
                       const uint8_t *end)
{
    if (bounds->x2 > decoder->width || bounds->y2 > decoder->height || bounds->x1 >= bounds->x2 ||
        bounds->y1 >= bounds->y2) {
        return false;
    }
    while (end - data >= 4) {
        uint8_t id = data[0];
        uint32_t size = be24(data + 1);
        if (size < 4) {
            return false;
        }
        data += 4;
        size -= 4;
        if (size > (size_t)(end - data)) {
            size = (uint32_t)(end - data);
        }
        switch (id) {
        case 0x20: case 0x21: case 0x24: case 0x25:
            read_codebook(strip->v4, id, data, data + size);
            break;
        case 0x22: case 0x23: case 0x26: case 0x27:
            read_codebook(strip->v1, id, data, data + size);
            break;
        case 0x30: case 0x31: case 0x32:
            return read_vectors(decoder, strip, bounds, id, data, data + size);
        default:
            break;
        }
        data += size;
    }
    return false;
}

bool rr_cinepak_decode(RRCinepak *decoder, const uint8_t *data, size_t size)
{
    if (!decoder || !data || size < 10) {
        return false;
    }
    const uint8_t *end = data + size;
    uint8_t frame_flags = data[0];
    uint32_t strips = be16(data + 8);
    if (size < 10 + (size_t)strips * 12) {
        return false;
    }
    if (strips > MAX_STRIPS) {
        strips = MAX_STRIPS;
    }
    data += 10;
    uint32_t top = 0;
    for (uint32_t i = 0; i < strips; ++i) {
        if (end - data < 12) {
            return false;
        }
        Bounds bounds;
        bounds.y1 = be16(data + 4);
        if (!bounds.y1) {
            bounds.y1 = top;
            bounds.y2 = top + be16(data + 8);
        } else {
            bounds.y2 = be16(data + 8);
        }
        bounds.x1 = 0;
        bounds.x2 = decoder->width;
        uint32_t strip_size = be24(data + 1);
        if (strip_size < 12) {
            return false;
        }
        strip_size -= 12;
        data += 12;
        if (strip_size > (size_t)(end - data)) {
            strip_size = (uint32_t)(end - data);
        }
        if (i > 0 && !(frame_flags & 0x01)) {
            decoder->strips[i] = decoder->strips[i - 1];
        }
        if (!read_strip(decoder, &decoder->strips[i], &bounds, data, data + strip_size)) {
            return false;
        }
        data += strip_size;
        top = bounds.y2;
    }
    return true;
}
