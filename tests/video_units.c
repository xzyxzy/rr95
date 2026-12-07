#include <stdio.h>
#include <string.h>

#include "../src/renderer/pixel_convert.h"
#include "../src/video/avi.h"
#include "../src/video/cinepak.h"
#include "../src/video/clip_clock.h"
#include "../src/video/ima_adpcm.h"
#include "../src/video/video_decoder.h"
#include "avi_fixture.h"

static int failures;

#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                         \
        }                                                                       \
    } while (0)

static uint8_t frame_bytes[4][7];
static FixtureFrame frames[4];
static int16_t samples[4 * 5];

static FixtureClip sample_clip(bool audio, bool extras)
{
    for (int i = 0; i < 4; ++i) {
        memset(frame_bytes[i], 0x40 + i, sizeof frame_bytes[i]);
        frames[i].data = frame_bytes[i];
        frames[i].size = (uint32_t)(i == 0 ? 7 : 4 + i);
    }
    for (int i = 0; i < 20; ++i) {
        samples[i] = (int16_t)(i * 100);
    }
    FixtureClip clip = {8, 4, FIXTURE_FOURCC('c', 'v', 'i', 'd'), 24, 1, 15, frames, 4, audio, 8000, samples, 5, extras};
    return clip;
}

static void test_parse_layout(void)
{
    FixtureClip clip = sample_clip(true, true);
    FixtureBuffer b = {0};
    fixture_build(&b, &clip);
    RRAvi avi;
    char error[128] = "";
    CHECK(rr_avi_parse(b.data, b.size, &avi, error, sizeof error));
    CHECK(!avi.truncated);
    CHECK(avi.width == 8 && avi.height == 4);
    CHECK(avi.microseconds_per_frame == 66666);
    CHECK(avi.video.present && avi.video.scale == 1 && avi.video.rate == 15 && avi.video.length == 4);
    CHECK(avi.video.handler == FIXTURE_FOURCC('c', 'v', 'i', 'd'));
    CHECK(avi.video.format_size == 40 && avi.video.format[0] == 40);
    CHECK(avi.video.count == 4);
    for (uint32_t i = 0; i < avi.video.count && i < 4; ++i) {
        CHECK(avi.video.chunks[i].size == frames[i].size);
        CHECK(!memcmp(b.data + avi.video.chunks[i].offset, frames[i].data, frames[i].size));
    }
    CHECK(avi.video.bytes == 7 + 5 + 6 + 7);
    CHECK(avi.audio.present && avi.audio.count == 4 && avi.audio.bytes == 40);
    CHECK(avi.audio.format_size == 18 && avi.audio.format[0] == 1);
    CHECK(avi.audio.scale == 2 && avi.audio.rate == 16000);
    for (uint32_t i = 0; i < avi.audio.count && i < 4; ++i) {
        int16_t first;
        memcpy(&first, b.data + avi.audio.chunks[i].offset, 2);
        CHECK(first == (int16_t)(i * 500));
    }
    rr_avi_free(&avi);
    CHECK(avi.video.chunks == NULL);

    FixtureClip silent = sample_clip(false, false);
    FixtureBuffer c = {0};
    fixture_build(&c, &silent);
    CHECK(rr_avi_parse(c.data, c.size, &avi, error, sizeof error));
    CHECK(!avi.audio.present && avi.audio.count == 0 && avi.video.count == 4);
    rr_avi_free(&avi);
    free(b.data);
    free(c.data);
}

static void test_parse_damage(void)
{
    FixtureClip clip = sample_clip(true, false);
    FixtureBuffer b = {0};
    fixture_build(&b, &clip);
    RRAvi avi;
    char error[128] = "";

    RRAvi whole;
    CHECK(rr_avi_parse(b.data, b.size, &whole, error, sizeof error));
    uint32_t cut = whole.video.chunks[2].offset + 2;
    rr_avi_free(&whole);
    CHECK(rr_avi_parse(b.data, cut, &avi, error, sizeof error));
    CHECK(avi.truncated);
    CHECK(avi.video.count == 2);
    CHECK(avi.audio.count == 3);
    rr_avi_free(&avi);

    uint8_t copy[4096];
    memcpy(copy, b.data, b.size);
    copy[0] = 'X';
    CHECK(!rr_avi_parse(copy, b.size, &avi, error, sizeof error));
    CHECK(strstr(error, "RIFF") != NULL);
    CHECK(!rr_avi_parse(b.data, 11, &avi, error, sizeof error));
    CHECK(!rr_avi_parse(NULL, 0, &avi, error, sizeof error));

    RRAvi first;
    CHECK(rr_avi_parse(b.data, b.size, &first, error, sizeof error));
    uint32_t frame0 = first.video.chunks[0].offset;
    rr_avi_free(&first);
    memcpy(copy, b.data, b.size);
    copy[frame0 - 4] = 0xff;
    copy[frame0 - 3] = 0xff;
    copy[frame0 - 2] = 0xff;
    copy[frame0 - 1] = 0x7f;
    CHECK(rr_avi_parse(copy, b.size, &avi, error, sizeof error) == false);
    CHECK(strstr(error, "no video frames") != NULL);

    FixtureClip none = sample_clip(true, false);
    none.frame_count = 0;
    FixtureBuffer empty = {0};
    fixture_build(&empty, &none);
    CHECK(!rr_avi_parse(empty.data, empty.size, &avi, error, sizeof error));
    CHECK(strstr(error, "no video frames") != NULL);

    memcpy(copy, b.data, b.size);
    uint8_t *vids = NULL;
    for (size_t i = 0; i + 4 <= b.size; ++i) {
        if (!memcmp(copy + i, "vids", 4)) {
            vids = copy + i;
            break;
        }
    }
    CHECK(vids != NULL);
    if (vids) {
        memcpy(vids, "txts", 4);
        CHECK(!rr_avi_parse(copy, b.size, &avi, error, sizeof error));
        CHECK(strstr(error, "no video stream") != NULL);
    }
    free(b.data);
    free(empty.data);
}

static void test_frame_times(void)
{
    CHECK(rr_avi_frame_start_us(0, 1, 15) == 0);
    CHECK(rr_avi_frame_start_us(15, 1, 15) == 1000000);
    CHECK(rr_avi_frame_start_us(1294, 1, 15) == 86266666);
    CHECK(rr_avi_frame_at_us(0, 1, 15) == 0);
    CHECK(rr_avi_frame_at_us(66666, 1, 15) == 0);
    CHECK(rr_avi_frame_at_us(66667, 1, 15) == 1);
    CHECK(rr_avi_frame_at_us(999999, 1, 15) == 14);
    CHECK(rr_avi_frame_at_us(1000000, 1, 15) == 15);
    CHECK(rr_avi_frame_at_us(86266666, 1, 15) == 1293);
    CHECK(rr_avi_frame_at_us(86266667, 1, 15) == 1294);
    CHECK(rr_avi_frame_at_us(500000, 100, 2997) == 14);
    CHECK(rr_avi_frame_start_us(3, 0, 0) == 0 && rr_avi_frame_at_us(3, 0, 15) == 0);
    for (uint32_t frame = 0; frame < 2000; ++frame) {
        CHECK(rr_avi_frame_at_us(rr_avi_frame_start_us(frame, 1, 15) + 1, 1, 15) == frame);
    }
    uint64_t audio_us = (uint64_t)1870 * 1017 * 1000000u / 22050;
    uint64_t video_us = rr_avi_frame_start_us(1294, 1, 15);
    CHECK(audio_us == 86248979);
    CHECK(video_us - audio_us < 20000);
}

static void test_bgr24(void)
{
    const uint8_t row[] = {0x10, 0x20, 0x30, 0xff, 0x00, 0x80, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff};
    uint32_t out[4];
    rr_convert_bgr24_row_xrgb8888(row, 4, out);
    CHECK(out[0] == 0x00302010);
    CHECK(out[1] == 0x008000ff);
    CHECK(out[2] == 0x00000000);
    CHECK(out[3] == 0x00ffffff);
    const uint8_t dib32[] = {0x10, 0x20, 0x30, 0x99};
    CHECK(rr_convert_row_xrgb8888(RR_PIXEL_XRGB8888, dib32, 1, NULL, out));
    CHECK(out[0] == 0x00302010);
    CHECK(cinepak_rgb(100, 20, -10) == 0x0050648c);
    CHECK(cinepak_rgb(128, 0, 0) == 0x00808080);
    CHECK(cinepak_rgb(250, 60, 60) == 0x00ffa0ff);
}

static uint32_t at(const uint32_t *picture, uint32_t x, uint32_t y)
{
    return picture[y * 16 + x];
}

static bool v1_block_is(const uint32_t *picture, uint32_t block, const CinepakEntry *entry)
{
    uint32_t x0 = (block % 4) * 4, y0 = (block / 4) * 4;
    bool ok = true;
    for (uint32_t y = 0; y < 4; ++y) {
        for (uint32_t x = 0; x < 4; ++x) {
            uint32_t quadrant = (y / 2) * 2 + x / 2;
            ok = ok && at(picture, x0 + x, y0 + y) == cinepak_rgb(entry->y[quadrant], entry->u, entry->v);
        }
    }
    return ok;
}

static void test_cinepak(void)
{
    const CinepakEntry e0 = {{50, 100, 150, 200}, 0, 0};
    const CinepakEntry e1 = {{100, 100, 100, 100}, 20, -10};
    const CinepakEntry book[2] = {e0, e1};
    RRCinepak *decoder = rr_cinepak_create(16, 8);
    CHECK(decoder != NULL);
    CHECK(rr_cinepak_create(0, 8) == NULL);

    const uint8_t indices[8] = {0, 1, 0, 1, 1, 0, 1, 0};
    FixtureBuffer key = {0};
    cinepak_frame(&key, 16, 8, book, 2, indices, 8);
    CHECK(rr_cinepak_decode(decoder, key.data, key.size));
    const uint32_t *picture = rr_cinepak_picture(decoder);
    for (uint32_t block = 0; block < 8; ++block) {
        CHECK(v1_block_is(picture, block, indices[block] ? &e1 : &e0));
    }
    CHECK(at(picture, 0, 0) == 0x00323232 && at(picture, 2, 0) == 0x00646464);
    CHECK(at(picture, 0, 2) == 0x00969696 && at(picture, 3, 3) == 0x00c8c8c8);
    CHECK(at(picture, 4, 0) == 0x0050648c);

    FixtureBuffer inter = {0};
    size_t frame = cinepak_begin(&inter, 0, 16, 8, 1);
    size_t strip = cinepak_strip(&inter, 0x11, 0, 8, 16);
    const uint8_t coded_first[5] = {0x80, 0, 0, 0, 1};
    cinepak_chunk(&inter, 0x31, coded_first, 5);
    cinepak_end(&inter, strip);
    cinepak_end(&inter, frame);
    CHECK(rr_cinepak_decode(decoder, inter.data, inter.size));
    CHECK(v1_block_is(picture, 0, &e1));
    for (uint32_t block = 1; block < 8; ++block) {
        CHECK(v1_block_is(picture, block, indices[block] ? &e1 : &e0));
    }

    const CinepakEntry quads[4] = {
        {{10, 20, 30, 40}, 0, 0}, {{50, 60, 70, 80}, 0, 0}, {{90, 100, 110, 120}, 0, 0}, {{130, 140, 150, 160}, 0, 0}};
    FixtureBuffer v4 = {0};
    frame = cinepak_begin(&v4, 0, 16, 8, 1);
    strip = cinepak_strip(&v4, 0x10, 0, 8, 16);
    cinepak_codebook(&v4, 0x20, quads, 4);
    const uint8_t mixed[15] = {0x80, 0, 0, 0, 0, 1, 2, 3, 0, 0, 0, 0, 0, 0, 0};
    cinepak_chunk(&v4, 0x30, mixed, 15);
    cinepak_end(&v4, strip);
    cinepak_end(&v4, frame);
    CHECK(rr_cinepak_decode(decoder, v4.data, v4.size));
    const uint8_t expected_rows[4][4] = {{10, 20, 50, 60}, {30, 40, 70, 80}, {90, 100, 130, 140}, {110, 120, 150, 160}};
    for (uint32_t y = 0; y < 4; ++y) {
        for (uint32_t x = 0; x < 4; ++x) {
            uint32_t grey = expected_rows[y][x];
            CHECK(at(picture, x, y) == (grey << 16 | grey << 8 | grey));
        }
    }
    for (uint32_t block = 1; block < 8; ++block) {
        CHECK(v1_block_is(picture, block, &e0));
    }

    const CinepakEntry bright = {{250, 250, 250, 250}, 60, 60};
    FixtureBuffer partial = {0};
    frame = cinepak_begin(&partial, 0, 16, 8, 1);
    strip = cinepak_strip(&partial, 0x10, 0, 8, 16);
    const uint8_t update[10] = {0x40, 0, 0, 0, 250, 250, 250, 250, 60, 60};
    cinepak_chunk(&partial, 0x23, update, 10);
    const uint8_t alternate[8] = {1, 0, 1, 0, 1, 0, 1, 0};
    cinepak_chunk(&partial, 0x32, alternate, 8);
    cinepak_end(&partial, strip);
    cinepak_end(&partial, frame);
    CHECK(rr_cinepak_decode(decoder, partial.data, partial.size));
    CHECK(v1_block_is(picture, 0, &bright) && v1_block_is(picture, 1, &e0));
    CHECK(at(picture, 0, 0) == 0x00ffa0ff);

    FixtureBuffer grey = {0};
    frame = cinepak_begin(&grey, 0, 16, 8, 1);
    strip = cinepak_strip(&grey, 0x10, 0, 8, 16);
    const uint8_t grey_entry[4] = {5, 6, 7, 8};
    cinepak_chunk(&grey, 0x26, grey_entry, 4);
    const uint8_t zeros[8] = {0};
    cinepak_chunk(&grey, 0x32, zeros, 8);
    cinepak_end(&grey, strip);
    cinepak_end(&grey, frame);
    CHECK(rr_cinepak_decode(decoder, grey.data, grey.size));
    CHECK(at(picture, 0, 0) == 0x00050505 && at(picture, 15, 7) == 0x00080808);

    for (int own = 0; own < 2; ++own) {
        RRCinepak *strips = rr_cinepak_create(16, 8);
        FixtureBuffer two_strips = {0};
        frame = cinepak_begin(&two_strips, own ? 1 : 0, 16, 8, 2);
        strip = cinepak_strip(&two_strips, 0x10, 0, 4, 16);
        cinepak_codebook(&two_strips, 0x22, book, 2);
        const uint8_t ones[4] = {1, 1, 1, 1};
        cinepak_chunk(&two_strips, 0x32, ones, 4);
        cinepak_end(&two_strips, strip);
        strip = cinepak_strip(&two_strips, 0x10, 0, 4, 16);
        cinepak_chunk(&two_strips, 0x32, ones, 4);
        cinepak_end(&two_strips, strip);
        cinepak_end(&two_strips, frame);
        CHECK(rr_cinepak_decode(strips, two_strips.data, two_strips.size));
        const uint32_t *lower = rr_cinepak_picture(strips);
        CHECK(lower[0] == 0x0050648c);
        CHECK(lower[5 * 16] == (own ? 0x00000000u : 0x0050648cu));
        rr_cinepak_destroy(strips);
        free(two_strips.data);
    }

    RRCinepak *damaged = rr_cinepak_create(16, 8);
    FixtureBuffer cut = {0};
    cinepak_frame(&cut, 16, 8, book, 2, indices, 8);
    CHECK(!rr_cinepak_decode(damaged, cut.data, cut.size - 5));
    const uint32_t *partly = rr_cinepak_picture(damaged);
    CHECK(partly[0] == 0x00323232 && partly[4] == 0x0050648c && partly[8] == 0x00323232);
    CHECK(partly[12] == 0 && partly[4 * 16] == 0);
    CHECK(!rr_cinepak_decode(damaged, cut.data, 9));
    uint8_t tall[64];
    memcpy(tall, key.data, key.size);
    tall[10 + 8] = 0;
    tall[10 + 9] = 12;
    CHECK(!rr_cinepak_decode(damaged, tall, key.size));
    rr_cinepak_destroy(damaged);

    rr_cinepak_destroy(decoder);
    free(key.data);
    free(inter.data);
    free(v4.data);
    free(partial.data);
    free(grey.data);
    free(cut.data);
}

static void test_ima_adpcm(void)
{
    CHECK(rr_ima_adpcm_block_samples(1024, 2) == 1017);
    CHECK(rr_ima_adpcm_block_samples(256, 1) == 505);
    CHECK(rr_ima_adpcm_block_samples(4, 2) == 0);

    const uint8_t mono[8] = {0xe8, 0x03, 0, 0, 0x07, 0x08, 0x77, 0x77};
    int16_t out[64];
    CHECK(rr_ima_adpcm_decode_block(mono, sizeof mono, 1, out) == 9);
    const int16_t expected[9] = {1000, 1011, 1013, 1012, 1013, 1035, 1081, 1182, 1402};
    CHECK(!memcmp(out, expected, sizeof expected));

    const uint8_t loud[8] = {0xf8, 0x7f, 88, 0, 0xf7, 0, 0, 0};
    CHECK(rr_ima_adpcm_decode_block(loud, sizeof loud, 1, out) == 9);
    CHECK(out[0] == 32760 && out[1] == 32767 && out[2] == -28669);

    const uint8_t stereo[16] = {100, 0, 0, 0, 0x9c, 0xff, 0, 0, 0x07, 0, 0, 0, 0x0f, 0, 0, 0};
    CHECK(rr_ima_adpcm_decode_block(stereo, 16, 2, out) == 9);
    CHECK(out[0] == 100 && out[1] == -100 && out[2] == 111 && out[3] == -111);
    CHECK(rr_ima_adpcm_decode_block(stereo, 8, 2, out) == 1);
    CHECK(rr_ima_adpcm_decode_block(stereo, 7, 2, out) == 0);
    CHECK(rr_ima_adpcm_decode_block(mono, 7, 1, out) == 1);

    uint8_t format[20] = {0x11, 0, 1, 0, 0x22, 0x56, 0, 0, 0, 0, 0, 0, 0, 1, 4, 0, 2, 0, 0xf9, 1};
    uint8_t blocks[256 * 2 + 12];
    memset(blocks, 0, sizeof blocks);
    blocks[0] = 0xe8;
    blocks[1] = 0x03;
    RRSoundFormat decoded;
    uint8_t *pcm = NULL;
    size_t pcm_bytes = 0;
    char error[128] = "";
    CHECK(rr_audio_decode_track(format, sizeof format, blocks, sizeof blocks, &decoded, &pcm, &pcm_bytes, error,
                                sizeof error));
    CHECK(decoded.rate == 22050 && decoded.channels == 1 && decoded.bits == 16);
    CHECK(pcm_bytes == (505 * 2 + 17) * 2);
    CHECK(pcm && ((int16_t *)pcm)[0] == 1000);
    free(pcm);

    const uint8_t pcm_format[16] = {1, 0, 2, 0, 0x40, 0x1f, 0, 0, 0, 0x7d, 0, 0, 4, 0, 16, 0};
    const uint8_t pcm_data[10] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    CHECK(rr_audio_decode_track(pcm_format, sizeof pcm_format, pcm_data, sizeof pcm_data, &decoded, &pcm, &pcm_bytes,
                                error, sizeof error));
    CHECK(decoded.rate == 8000 && decoded.channels == 2 && pcm_bytes == 8 && !memcmp(pcm, pcm_data, 8));
    free(pcm);

    uint8_t other[16];
    memcpy(other, pcm_format, sizeof other);
    other[0] = 0x55;
    CHECK(!rr_audio_decode_track(other, sizeof other, pcm_data, sizeof pcm_data, &decoded, &pcm, &pcm_bytes, error,
                                 sizeof error));
    CHECK(strstr(error, "0x0055") != NULL && pcm == NULL);
    format[14] = 3;
    CHECK(!rr_audio_decode_track(format, sizeof format, blocks, sizeof blocks, &decoded, &pcm, &pcm_bytes, error,
                                 sizeof error));
}

static void bitmap_header(uint8_t header[40], int32_t width, int32_t height, uint32_t bits, const char *fourcc)
{
    memset(header, 0, 40);
    header[0] = 40;
    memcpy(header + 4, &width, 4);
    memcpy(header + 8, &height, 4);
    header[12] = 1;
    header[14] = (uint8_t)bits;
    if (fourcc) {
        memcpy(header + 16, fourcc, 4);
    }
}

static void test_video_decoder(void)
{
    uint8_t header[40];
    char error[128] = "";
    bitmap_header(header, 2, 2, 24, NULL);
    RRVideoDecoder *decoder = rr_video_decoder_open(header, sizeof header, error, sizeof error);
    CHECK(decoder != NULL);
    if (decoder) {
        const uint8_t bottom_up[16] = {1, 2, 3, 4, 5, 6, 0, 0, 7, 8, 9, 10, 11, 12, 0, 0};
        CHECK(rr_video_decoder_decode(decoder, bottom_up, sizeof bottom_up));
        const uint32_t *picture = rr_video_decoder_picture(decoder);
        CHECK(picture[0] == 0x00090807 && picture[1] == 0x000c0b0a);
        CHECK(picture[2] == 0x00030201 && picture[3] == 0x00060504);
        CHECK(!rr_video_decoder_decode(decoder, bottom_up, 15));
        CHECK(rr_video_decoder_decode(decoder, bottom_up, 0));
        CHECK(!strcmp(rr_video_decoder_describe(decoder), "uncompressed 24-bit"));
        rr_video_decoder_close(decoder);
    }
    bitmap_header(header, 16, 8, 24, "CVID");
    decoder = rr_video_decoder_open(header, sizeof header, error, sizeof error);
    CHECK(decoder && rr_video_decoder_width(decoder) == 16 && rr_video_decoder_height(decoder) == 8);
    CHECK(decoder && !strcmp(rr_video_decoder_describe(decoder), "Cinepak"));
    rr_video_decoder_close(decoder);
    bitmap_header(header, 16, 8, 24, "MJPG");
    CHECK(rr_video_decoder_open(header, sizeof header, error, sizeof error) == NULL);
    CHECK(strstr(error, "MJPG") != NULL);
    bitmap_header(header, 0, 8, 24, "cvid");
    CHECK(rr_video_decoder_open(header, sizeof header, error, sizeof error) == NULL);
    CHECK(rr_video_decoder_open(header, 20, error, sizeof error) == NULL);
}

static void test_clock(void)
{
    RRClipClock clock;
    rr_clip_clock_start(&clock, 1000, 0);
    CHECK(rr_clip_clock_us(&clock, 1000) == 0);
    CHECK(rr_clip_clock_us(&clock, 1100) == 100000);
    CHECK(rr_clip_clock_us(&clock, 900) == 0);

    rr_clip_clock_audio(&clock, 1100, 120000);
    CHECK(clock.resyncs == 0 && rr_clip_clock_us(&clock, 1100) == 100000);
    rr_clip_clock_audio(&clock, 1110, 200000);
    CHECK(clock.resyncs == 1 && rr_clip_clock_us(&clock, 1110) == 200000);
    CHECK(rr_clip_clock_us(&clock, 1120) == 210000);

    for (uint64_t now = 1120; now <= 2000; now += 10) {
        rr_clip_clock_audio(&clock, now, 200000);
    }
    CHECK(clock.resyncs == 1);
    CHECK(rr_clip_clock_us(&clock, 2000) == 1090000);

    rr_clip_clock_audio(&clock, 2000, 1060000);
    CHECK(clock.resyncs == 1 && rr_clip_clock_us(&clock, 2000) == 1090000);
    rr_clip_clock_audio(&clock, 2010, 1000000);
    CHECK(clock.resyncs == 2 && rr_clip_clock_us(&clock, 2010) == 1000000);

    rr_clip_clock_pause(&clock, 2100);
    CHECK(rr_clip_clock_us(&clock, 2100) == 1090000);
    CHECK(rr_clip_clock_us(&clock, 5000) == 1090000);
    rr_clip_clock_audio(&clock, 5000, 0);
    CHECK(rr_clip_clock_us(&clock, 5000) == 1090000);
    rr_clip_clock_resume(&clock, 5000);
    CHECK(rr_clip_clock_us(&clock, 5000) == 1090000);
    CHECK(rr_clip_clock_us(&clock, 5250) == 1340000);
    rr_clip_clock_resume(&clock, 6000);
    CHECK(rr_clip_clock_us(&clock, 6000) == 2090000);

    rr_clip_clock_start(&clock, 500, 2000000);
    CHECK(rr_clip_clock_us(&clock, 500) == 2000000);
    CHECK(rr_clip_clock_us(&clock, 1500) == 3000000);

    rr_clip_clock_start(&clock, 0, 0);
    uint64_t audio = 0;
    uint32_t shown = 0;
    for (uint64_t now = 0; now <= 2000; ++now) {
        if (now % 23 == 0) {
            audio = now * 1000 + 23000;
        }
        rr_clip_clock_audio(&clock, now, audio);
        uint64_t video = rr_clip_clock_us(&clock, now);
        uint64_t heard = now * 1000;
        CHECK(video + 5000 >= heard && video <= heard + 2 * 23000 + RR_CLIP_SYNC_US);
        shown = rr_avi_frame_at_us(video, 1, 15);
    }
    CHECK(shown >= 29 && shown <= 31);
}

static void put_u32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static bool parse_nested(int lists, char *error, size_t error_size)
{
    size_t size = 12 + (size_t)lists * 12;
    uint8_t *data = calloc(1, size);
    if (!data) return false;
    memcpy(data, "RIFF", 4);
    put_u32(data + 4, (uint32_t)(size - 8));
    memcpy(data + 8, "AVI ", 4);
    for (int i = 0; i < lists; ++i) {
        uint8_t *at = data + 12 + (size_t)i * 12;
        memcpy(at, "LIST", 4);
        put_u32(at + 4, (uint32_t)(size - 12 - (size_t)i * 12 - 8));
        memcpy(at + 8, "junk", 4);
    }
    RRAvi avi;
    error[0] = 0;
    bool parsed = rr_avi_parse(data, size, &avi, error, error_size);
    if (parsed) rr_avi_free(&avi);
    free(data);
    return parsed;
}

static void test_parse_nesting(void)
{
    char error[128];
    CHECK(!parse_nested(8, error, sizeof error) && strstr(error, "no video stream"));
    CHECK(!parse_nested(9, error, sizeof error) && strstr(error, "nested more than 8 deep"));
    CHECK(!parse_nested(200000, error, sizeof error) && strstr(error, "nested more than 8 deep"));
}

int main(void)
{
    test_parse_layout();
    test_parse_damage();
    test_parse_nesting();
    test_frame_times();
    test_bgr24();
    test_clock();
    test_cinepak();
    test_ima_adpcm();
    test_video_decoder();
    if (failures) {
        fprintf(stderr, "%d video unit check(s) failed\n", failures);
        return 1;
    }
    puts("AVI reader, Cinepak, IMA ADPCM, frame timing, bitmap conversion and clip clock checks passed.");
    return 0;
}
