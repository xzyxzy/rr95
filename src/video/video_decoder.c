#include "video_decoder.h"
#include "../common/byte_order.h"
#include "cinepak.h"
#include "ima_adpcm.h"
#include "../renderer/pixel_convert.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { WAVE_PCM = 1, WAVE_IMA_ADPCM = 0x11 };

struct RRVideoDecoder {
    uint32_t width, height;
    RRCinepak *cinepak;
    uint32_t bits;
    bool bottom_up;
    uint32_t *picture;
    char description[64];
};

static uint32_t lower_fourcc(uint32_t code)
{
    uint32_t out = 0;
    for (int i = 0; i < 4; ++i) {
        uint32_t c = (code >> (8 * i)) & 0xff;
        if (c >= 'A' && c <= 'Z') {
            c += 'a' - 'A';
        }
        out |= c << (8 * i);
    }
    return out;
}

RRVideoDecoder *rr_video_decoder_open(const uint8_t *format, uint32_t format_size, char *error, size_t error_size)
{
    if (!format || format_size < 40) {
        snprintf(error, error_size, "the video format is shorter than a bitmap header");
        return NULL;
    }
    int32_t width = (int32_t)rr_le32(format + 4);
    int32_t height = (int32_t)rr_le32(format + 8);
    uint32_t bits = rr_le16(format + 14);
    uint32_t compression = rr_le32(format + 16);
    uint32_t rows = (uint32_t)(height < 0 ? -height : height);
    if (width <= 0 || !rows || width > 4096 || rows > 4096) {
        snprintf(error, error_size, "unusable picture size %ldx%ld", (long)width, (long)height);
        return NULL;
    }
    RRVideoDecoder *decoder = calloc(1, sizeof *decoder);
    if (!decoder) {
        snprintf(error, error_size, "out of memory");
        return NULL;
    }
    decoder->width = (uint32_t)width;
    decoder->height = rows;
    if (lower_fourcc(compression) == RR_FOURCC('c', 'v', 'i', 'd')) {
        decoder->cinepak = rr_cinepak_create(decoder->width, decoder->height);
        if (!decoder->cinepak) {
            snprintf(error, error_size, "out of memory");
            free(decoder);
            return NULL;
        }
        snprintf(decoder->description, sizeof decoder->description, "Cinepak");
        return decoder;
    }
    if (compression != 0 || (bits != 16 && bits != 24 && bits != 32)) {
        char name[5];
        for (int i = 0; i < 4; ++i) {
            char c = (char)(compression >> (8 * i));
            name[i] = c >= 32 && c < 127 ? c : '?';
        }
        name[4] = 0;
        snprintf(error, error_size, "unsupported video compression '%s' (%u bits)", compression ? name : "none",
                 (unsigned)bits);
        free(decoder);
        return NULL;
    }
    decoder->picture = calloc((size_t)decoder->width * decoder->height, sizeof *decoder->picture);
    if (!decoder->picture) {
        snprintf(error, error_size, "out of memory");
        free(decoder);
        return NULL;
    }
    decoder->bits = bits;
    decoder->bottom_up = height > 0;
    snprintf(decoder->description, sizeof decoder->description, "uncompressed %u-bit", (unsigned)bits);
    return decoder;
}

bool rr_video_decoder_decode(RRVideoDecoder *decoder, const uint8_t *data, uint32_t size)
{
    if (!size) {
        return true;
    }
    if (decoder->cinepak) {
        return rr_cinepak_decode(decoder->cinepak, data, size);
    }
    uint32_t stride = ((decoder->width * decoder->bits / 8) + 3) & ~3u;
    if ((uint64_t)stride * decoder->height > size) {
        return false;
    }
    for (uint32_t y = 0; y < decoder->height; ++y) {
        const uint8_t *row = data + (size_t)(decoder->bottom_up ? decoder->height - 1 - y : y) * stride;
        uint32_t *out = decoder->picture + (size_t)y * decoder->width;
        if (decoder->bits == 24) {
            rr_convert_bgr24_row_xrgb8888(row, decoder->width, out);
        } else {
            rr_convert_row_xrgb8888(decoder->bits == 16 ? RR_PIXEL_RGB555 : RR_PIXEL_XRGB8888, row, decoder->width,
                                    NULL, out);
        }
    }
    return true;
}

const uint32_t *rr_video_decoder_picture(const RRVideoDecoder *decoder)
{
    return decoder->cinepak ? rr_cinepak_picture(decoder->cinepak) : decoder->picture;
}

uint32_t rr_video_decoder_width(const RRVideoDecoder *decoder)
{
    return decoder->width;
}

uint32_t rr_video_decoder_height(const RRVideoDecoder *decoder)
{
    return decoder->height;
}

const char *rr_video_decoder_describe(const RRVideoDecoder *decoder)
{
    return decoder->description;
}

void rr_video_decoder_close(RRVideoDecoder *decoder)
{
    if (decoder) {
        rr_cinepak_destroy(decoder->cinepak);
        free(decoder->picture);
        free(decoder);
    }
}

static bool decode_ima(const uint8_t *format, uint32_t format_size, const uint8_t *data, size_t bytes,
                       RRSoundFormat *out_format, uint8_t **out_pcm, size_t *out_bytes, char *error, size_t error_size)
{
    uint32_t channels = rr_le16(format + 2);
    uint32_t rate = rr_le32(format + 4);
    uint32_t block_align = rr_le16(format + 12);
    uint32_t bits = format_size >= 16 ? rr_le16(format + 14) : 0;
    uint32_t per_block = rr_ima_adpcm_block_samples(block_align, channels);
    RRSoundFormat pcm = {rate, (uint16_t)channels, 16};
    if (bits != 4 || !per_block || channels > 2 || !rr_audio_format_valid(&pcm)) {
        snprintf(error, error_size, "unsupported IMA ADPCM layout (%u channels, %u bits, %u-byte blocks)",
                 (unsigned)channels, (unsigned)bits, (unsigned)block_align);
        return false;
    }
    size_t blocks = (bytes + block_align - 1) / block_align;
    int16_t *samples = malloc(blocks * per_block * channels * sizeof *samples + 1);
    if (!samples) {
        snprintf(error, error_size, "out of memory");
        return false;
    }
    size_t frames = 0;
    for (size_t at = 0; at < bytes; at += block_align) {
        size_t take = bytes - at < block_align ? bytes - at : block_align;
        frames += rr_ima_adpcm_decode_block(data + at, take, channels, samples + frames * channels);
    }
    *out_format = pcm;
    *out_pcm = (uint8_t *)samples;
    *out_bytes = frames * channels * sizeof *samples;
    return true;
}

bool rr_audio_decode_track(const uint8_t *format, uint32_t format_size, const uint8_t *data, size_t bytes,
                           RRSoundFormat *out_format, uint8_t **out_pcm, size_t *out_bytes,
                           char *error, size_t error_size)
{
    *out_pcm = NULL;
    *out_bytes = 0;
    if (!format || format_size < 14) {
        snprintf(error, error_size, "the audio format is shorter than a wave header");
        return false;
    }
    uint32_t tag = rr_le16(format);
    if (tag == WAVE_IMA_ADPCM) {
        return decode_ima(format, format_size, data, bytes, out_format, out_pcm, out_bytes, error, error_size);
    }
    if (tag != WAVE_PCM || format_size < 16) {
        snprintf(error, error_size, "unsupported audio format 0x%04x", (unsigned)tag);
        return false;
    }
    RRSoundFormat pcm = {rr_le32(format + 4), (uint16_t)rr_le16(format + 2), (uint16_t)rr_le16(format + 14)};
    if (!rr_audio_format_valid(&pcm)) {
        snprintf(error, error_size, "unsupported PCM format (%u Hz, %u channels, %u bits)", (unsigned)pcm.rate,
                 pcm.channels, pcm.bits);
        return false;
    }
    size_t frame = (size_t)pcm.channels * pcm.bits / 8;
    size_t usable = bytes - bytes % frame;
    uint8_t *copy = malloc(usable + 1);
    if (!copy) {
        snprintf(error, error_size, "out of memory");
        return false;
    }
    memcpy(copy, data, usable);
    *out_format = pcm;
    *out_pcm = copy;
    *out_bytes = usable;
    return true;
}
