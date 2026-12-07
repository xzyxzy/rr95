#ifndef RR95_TESTS_AVI_FIXTURE_H
#define RR95_TESTS_AVI_FIXTURE_H

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct FixtureBuffer {
    uint8_t *data;
    size_t size, capacity;
} FixtureBuffer;

static inline void fixture_put(FixtureBuffer *b, const void *data, size_t size)
{
    if (b->size + size > b->capacity) {
        size_t grown = b->capacity ? b->capacity * 2 : 4096;
        while (grown < b->size + size) {
            grown *= 2;
        }
        b->data = realloc(b->data, grown);
        b->capacity = grown;
    }
    memcpy(b->data + b->size, data, size);
    b->size += size;
}

static inline void fixture_u8(FixtureBuffer *b, uint32_t v)
{
    uint8_t byte = (uint8_t)v;
    fixture_put(b, &byte, 1);
}

static inline void fixture_u16(FixtureBuffer *b, uint32_t v)
{
    fixture_u8(b, v);
    fixture_u8(b, v >> 8);
}

static inline void fixture_u32(FixtureBuffer *b, uint32_t v)
{
    fixture_u16(b, v);
    fixture_u16(b, v >> 16);
}

static inline void fixture_be16(FixtureBuffer *b, uint32_t v)
{
    fixture_u8(b, v >> 8);
    fixture_u8(b, v);
}

static inline void fixture_be24(FixtureBuffer *b, uint32_t v)
{
    fixture_u8(b, v >> 16);
    fixture_be16(b, v);
}

static inline void fixture_be32(FixtureBuffer *b, uint32_t v)
{
    fixture_be16(b, v >> 16);
    fixture_be16(b, v);
}

static inline void fixture_patch32(FixtureBuffer *b, size_t at, uint32_t v)
{
    for (int i = 0; i < 4; ++i) {
        b->data[at + i] = (uint8_t)(v >> (8 * i));
    }
}

static inline void fixture_patch_be24(FixtureBuffer *b, size_t at, uint32_t v)
{
    b->data[at] = (uint8_t)(v >> 16);
    b->data[at + 1] = (uint8_t)(v >> 8);
    b->data[at + 2] = (uint8_t)v;
}

static inline size_t fixture_begin(FixtureBuffer *b, const char *id, const char *list_type)
{
    fixture_put(b, id, 4);
    size_t at = b->size;
    fixture_u32(b, 0);
    if (list_type) {
        fixture_put(b, list_type, 4);
    }
    return at;
}

static inline void fixture_end(FixtureBuffer *b, size_t at)
{
    uint32_t size = (uint32_t)(b->size - at - 4);
    fixture_patch32(b, at, size);
    if (size & 1) {
        fixture_u8(b, 0);
    }
}

static inline void fixture_chunk(FixtureBuffer *b, const char *id, const void *data, size_t size)
{
    size_t at = fixture_begin(b, id, NULL);
    fixture_put(b, data, size);
    fixture_end(b, at);
}

typedef struct FixtureFrame {
    const uint8_t *data;
    uint32_t size;
} FixtureFrame;

typedef struct FixtureClip {
    uint32_t width, height;
    uint32_t compression;
    uint32_t bits;
    uint32_t scale, rate;
    const FixtureFrame *frames;
    uint32_t frame_count;
    bool audio;
    uint32_t audio_rate;
    const int16_t *samples;
    uint32_t samples_per_frame;
    bool extras;
} FixtureClip;

#define FIXTURE_FOURCC(a, b, c, d) ((uint32_t)(a) | ((uint32_t)(b) << 8) | ((uint32_t)(c) << 16) | ((uint32_t)(d) << 24))

static inline void fixture_build(FixtureBuffer *b, const FixtureClip *clip)
{
    size_t riff = fixture_begin(b, "RIFF", "AVI ");
    size_t hdrl = fixture_begin(b, "LIST", "hdrl");
    size_t avih = fixture_begin(b, "avih", NULL);
    fixture_u32(b, (uint32_t)((uint64_t)clip->scale * 1000000u / clip->rate));
    fixture_u32(b, 0);
    fixture_u32(b, 0);
    fixture_u32(b, 0x10);
    fixture_u32(b, clip->frame_count);
    fixture_u32(b, 0);
    fixture_u32(b, clip->audio ? 2 : 1);
    fixture_u32(b, 0);
    fixture_u32(b, clip->width);
    fixture_u32(b, clip->height);
    for (int i = 0; i < 4; ++i) fixture_u32(b, 0);
    fixture_end(b, avih);

    size_t strl = fixture_begin(b, "LIST", "strl");
    size_t strh = fixture_begin(b, "strh", NULL);
    fixture_put(b, "vids", 4);
    fixture_u32(b, clip->compression);
    fixture_u32(b, 0);
    fixture_u32(b, 0);
    fixture_u32(b, 0);
    fixture_u32(b, clip->scale);
    fixture_u32(b, clip->rate);
    fixture_u32(b, 0);
    fixture_u32(b, clip->frame_count);
    fixture_u32(b, 0);
    fixture_u32(b, 10000);
    fixture_u32(b, 0);
    for (int i = 0; i < 4; ++i) fixture_u16(b, 0);
    fixture_end(b, strh);
    size_t strf = fixture_begin(b, "strf", NULL);
    fixture_u32(b, 40);
    fixture_u32(b, clip->width);
    fixture_u32(b, clip->height);
    fixture_u16(b, 1);
    fixture_u16(b, clip->bits);
    fixture_u32(b, clip->compression);
    fixture_u32(b, clip->compression ? 0 : clip->width * clip->height * clip->bits / 8);
    for (int i = 0; i < 4; ++i) fixture_u32(b, 0);
    fixture_end(b, strf);
    fixture_end(b, strl);

    if (clip->audio) {
        strl = fixture_begin(b, "LIST", "strl");
        strh = fixture_begin(b, "strh", NULL);
        fixture_put(b, "auds", 4);
        fixture_u32(b, 0);
        fixture_u32(b, 0);
        fixture_u32(b, 0);
        fixture_u32(b, 0);
        fixture_u32(b, 2);
        fixture_u32(b, clip->audio_rate * 2);
        fixture_u32(b, 0);
        fixture_u32(b, clip->samples_per_frame * clip->frame_count);
        fixture_u32(b, 0);
        fixture_u32(b, 10000);
        fixture_u32(b, 2);
        for (int i = 0; i < 4; ++i) fixture_u16(b, 0);
        fixture_end(b, strh);
        strf = fixture_begin(b, "strf", NULL);
        fixture_u16(b, 1);
        fixture_u16(b, 1);
        fixture_u32(b, clip->audio_rate);
        fixture_u32(b, clip->audio_rate * 2);
        fixture_u16(b, 2);
        fixture_u16(b, 16);
        fixture_u16(b, 0);
        fixture_end(b, strf);
        fixture_end(b, strl);
    }
    fixture_end(b, hdrl);

    if (clip->extras) {
        fixture_chunk(b, "JUNK", "abc", 3);
    }
    size_t movi = fixture_begin(b, "LIST", "movi");
    for (uint32_t i = 0; i < clip->frame_count; ++i) {
        size_t rec = 0;
        bool grouped = clip->extras && i == 1;
        if (grouped) {
            rec = fixture_begin(b, "LIST", "rec ");
        }
        if (clip->audio) {
            fixture_chunk(b, "01wb", clip->samples + (size_t)i * clip->samples_per_frame,
                          (size_t)clip->samples_per_frame * 2);
        }
        if (clip->extras && i == 2) {
            fixture_chunk(b, "00pc", "\0\0\0\0", 4);
            fixture_chunk(b, "05dc", "zz", 2);
        }
        fixture_chunk(b, "00dc", clip->frames[i].data, clip->frames[i].size);
        if (grouped) {
            fixture_end(b, rec);
        }
    }
    fixture_end(b, movi);
    size_t idx1 = fixture_begin(b, "idx1", NULL);
    fixture_end(b, idx1);
    fixture_end(b, riff);
}

typedef struct CinepakEntry {
    uint8_t y[4];
    int8_t u, v;
} CinepakEntry;

static inline size_t cinepak_begin(FixtureBuffer *b, uint32_t flags, uint32_t width, uint32_t height, uint32_t strips)
{
    size_t start = b->size;
    fixture_u8(b, flags);
    fixture_be24(b, 0);
    fixture_be16(b, width);
    fixture_be16(b, height);
    fixture_be16(b, strips);
    return start;
}

static inline size_t cinepak_strip(FixtureBuffer *b, uint32_t id, uint32_t y1, uint32_t y2, uint32_t width)
{
    size_t start = b->size;
    fixture_u8(b, id);
    fixture_be24(b, 0);
    fixture_be16(b, y1);
    fixture_be16(b, 0);
    fixture_be16(b, y2);
    fixture_be16(b, width);
    return start;
}

static inline void cinepak_end(FixtureBuffer *b, size_t start)
{
    fixture_patch_be24(b, start + 1, (uint32_t)(b->size - start));
}

static inline void cinepak_codebook(FixtureBuffer *b, uint32_t id, const CinepakEntry *entries, uint32_t count)
{
    fixture_u8(b, id);
    fixture_be24(b, 4 + 6 * count);
    for (uint32_t i = 0; i < count; ++i) {
        fixture_put(b, entries[i].y, 4);
        fixture_u8(b, (uint8_t)entries[i].u);
        fixture_u8(b, (uint8_t)entries[i].v);
    }
}

static inline void cinepak_chunk(FixtureBuffer *b, uint32_t id, const uint8_t *data, uint32_t size)
{
    fixture_u8(b, id);
    fixture_be24(b, 4 + size);
    fixture_put(b, data, size);
}

/* One key strip with a V1 codebook and V1-only vectors, one index per 4x4 block. */
static inline void cinepak_frame(FixtureBuffer *b, uint32_t width, uint32_t height, const CinepakEntry *entries,
                          uint32_t entry_count, const uint8_t *vectors, uint32_t vector_bytes)
{
    size_t frame = cinepak_begin(b, 0, width, height, 1);
    size_t strip = cinepak_strip(b, 0x10, 0, height, width);
    cinepak_codebook(b, 0x22, entries, entry_count);
    cinepak_chunk(b, 0x32, vectors, vector_bytes);
    cinepak_end(b, strip);
    cinepak_end(b, frame);
}

static inline uint8_t cinepak_clip(int value)
{
    return (uint8_t)(value < 0 ? 0 : value > 255 ? 255 : value);
}

/* The Cinepak color conversion: r = y + 2v, g = y - u/2 - v, b = y + 2u. */
static inline uint32_t cinepak_rgb(uint8_t y, int8_t u, int8_t v)
{
    return ((uint32_t)cinepak_clip(y + 2 * v) << 16) | ((uint32_t)cinepak_clip(y - u / 2 - v) << 8) |
           cinepak_clip(y + 2 * u);
}

#endif
