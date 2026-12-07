#include "../src/features/ps1_music.h"
#include "ps1_music_fixture.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
static RRPS1Song *load(const PS1Fixture *f)
{ return rr95_ps1_load_memory(f->header, sizeof f->header, f->body, sizeof f->body, f->score, f->score_bytes); }
static int peak(const int16_t *p, int count)
{
    int result = 0;
    for (int i = 0; i < count; ++i) if (abs(p[i]) > result) result = abs(p[i]);
    return result;
}
static void adpcm_tests(void)
{
    uint8_t block[16] = {0};
    int16_t pcm[28]; int32_t history[2] = {0};
    block[2] = 0x87;
    CHECK(rr95_ps1_decode_block(block, pcm, history));
    CHECK(pcm[0] == 28672 && pcm[1] == -32768 && pcm[2] == 0);
    memset(block, 0, sizeof block); block[0] = 0x13;
    history[0] = 1024; history[1] = 0;
    CHECK(rr95_ps1_decode_block(block, pcm, history));
    CHECK(pcm[0] == 960 && pcm[1] == 900 && pcm[2] == 844);
    block[0] = 0x50; CHECK(!rr95_ps1_decode_block(block, pcm, history));
    block[0] = 0x0d; CHECK(!rr95_ps1_decode_block(block, pcm, history));
    block[0] = 0; block[1] = 8; CHECK(!rr95_ps1_decode_block(block, pcm, history));
}
static void render_tests(void)
{
    for (int reverb = 0; reverb < 2; ++reverb) {
        PS1Fixture f = ps1_fixture(37, 64, reverb != 0);
        RRPS1Song *song = load(&f);
        CHECK(song != NULL);
        if (!song) continue;
        CHECK(rr95_ps1_loop_ticks(song) == 121);
        CHECK(rr95_ps1_loop_frames(song) == 22234);
        int frames = rr95_ps1_loop_frames(song) * 3 + 333;
        int16_t *whole = calloc((size_t)frames * 2, sizeof *whole);
        int16_t *split = calloc((size_t)frames * 2, sizeof *split);
        CHECK(whole && split);
        if (!whole || !split) exit(1);
        rr95_ps1_render(song, whole, frames);
        uint64_t hash = UINT64_C(14695981039346656037);
        for (int i = 0; i < frames * 2; ++i) {
            hash = (hash ^ ((uint16_t)whole[i] & 255)) * UINT64_C(1099511628211);
            hash = (hash ^ ((uint16_t)whole[i] >> 8)) * UINT64_C(1099511628211);
        }
        CHECK(hash == (reverb ? UINT64_C(5899132105477852366) : UINT64_C(15494367366141974815)));
        CHECK(peak(whole, 366) == 0);
        CHECK(peak(whole + 1024, 4096) > 1000);
        if (!reverb) CHECK(peak(whole + 20000, 10000) == 0);
        rr95_ps1_rewind(song);
        for (int at = 0; at < frames;) {
            int count = (at % 257) + 1;
            if (count > frames - at) count = frames - at;
            rr95_ps1_render(song, split + at * 2, count); at += count;
        }
        CHECK(!memcmp(whole, split, (size_t)frames * 4));
        rr95_ps1_rewind(song); rr95_ps1_render(song, split, frames);
        CHECK(!memcmp(whole, split, (size_t)frames * 4));
        free(whole); free(split); rr95_ps1_free(song);
    }
    for (unsigned pan = 0; pan <= 127; pan += 127) {
        PS1Fixture f = ps1_fixture(113, pan, false);
        RRPS1Song *song = load(&f); CHECK(song != NULL);
        if (!song) continue;
        int16_t stereo[8192]; rr95_ps1_render(song, stereo, 4096);
        int left = 0, right = 0;
        for (int i = 0; i < 4096; ++i) { left += abs(stereo[i * 2]); right += abs(stereo[i * 2 + 1]); }
        CHECK(pan == 0 ? left > 0 && right == 0 : right > 0 && left == 0);
        rr95_ps1_free(song);
    }
    PS1Fixture dry = ps1_fixture(37, 64, false), wet = ps1_fixture(37, 64, true);
    RRPS1Song *a = load(&dry), *b = load(&wet);
    int16_t first[18000], second[18000];
    CHECK(a && b);
    rr95_ps1_render(a, first, 9000); rr95_ps1_render(b, second, 9000);
    CHECK(memcmp(first, second, sizeof first) != 0);
    CHECK(peak(second + 8000, 8000) != 0);
    rr95_ps1_free(a); rr95_ps1_free(b);
    memset(first, 1, sizeof first); rr95_ps1_render(NULL, first, 9000);
    CHECK(peak(first, 18000) == 0);
}
static void event_tests(void)
{
    PS1Fixture f = ps1_fixture(37, 64, false);
    const uint8_t notes[] = {
        0,0xc0,37, 0,0x90,60,127, 120,0xe0,0,127, 120,0x80,60,0, 0,0xff,0x51,0x0f,0x42,0x40,
        120,0x90,60,64, 120,0xb0,7,0, 120,0xff,0x2f,0
    };
    memcpy(f.score + 15, notes, sizeof notes); f.score_bytes = 15 + sizeof notes;
    RRPS1Song *song = load(&f); CHECK(song != NULL);
    CHECK(rr95_ps1_loop_ticks(song) == 240);
    int16_t stereo[512];
    for (int i = 0; i < 200; ++i) rr95_ps1_render(song, stereo, 256);
    rr95_ps1_free(song);
    f.score[15 + 6] = 128; CHECK(load(&f) == NULL);
}
static int crossings(const int16_t *pcm, int start, int end)
{
    int count = 0;
    for (int i = start + 1; i < end; ++i) if (pcm[(i - 1) * 2] < 0 && pcm[i * 2] >= 0) ++count;
    return count;
}
static void pitch_tests(void)
{
    PS1Fixture base = ps1_fixture(37, 64, false), octave = base, bent = base;
    octave.score[20] = 72;
    const uint8_t events[] = {0,0xc0,37,0,0x90,60,127,0,0xe0,127,127,120,0x90,60,0,0x82,0x68,0xff,0x2f,0};
    memcpy(bent.score + 15, events, sizeof events); bent.score_bytes = 15 + sizeof events;
    RRPS1Song *a = load(&base), *b = load(&octave), *c = load(&bent);
    CHECK(a && b && c);
    int16_t first[8192], second[8192], third[8192];
    rr95_ps1_render(a, first, 4096); rr95_ps1_render(b, second, 4096); rr95_ps1_render(c, third, 4096);
    int x = crossings(first, 1000, 4000), y = crossings(second, 1000, 4000), z = crossings(third, 1000, 4000);
    CHECK(x > 40 && abs(y - x * 2) <= 2 && z > x && z < y);
    rr95_ps1_free(a); rr95_ps1_free(b); rr95_ps1_free(c);
    PS1Fixture one_shot = base;
    one_shot.body[33] = 1;
    a = load(&one_shot); CHECK(a != NULL);
    rr95_ps1_render(a, first, 4096);
    CHECK(peak(first, 8192) > 0 && peak(first + 1024, 7168) == 0);
    rr95_ps1_free(a);
}

static void invalid_tests(void)
{
    PS1Fixture f = ps1_fixture(37, 64, false);
    for (uint32_t i = 0; i < sizeof f.header; ++i) {
        RRPS1Song *song = rr95_ps1_load_memory(f.header, i, f.body, sizeof f.body, f.score, f.score_bytes);
        CHECK(!song); rr95_ps1_free(song);
    }
    for (uint32_t i = 0; i < sizeof f.body; ++i) {
        RRPS1Song *song = rr95_ps1_load_memory(f.header, sizeof f.header, f.body, i, f.score, f.score_bytes);
        CHECK(!song); rr95_ps1_free(song);
    }
    for (uint32_t i = 0; i < f.score_bytes; ++i) {
        RRPS1Song *song = rr95_ps1_load_memory(f.header, sizeof f.header, f.body, sizeof f.body, f.score, i);
        CHECK(!song); rr95_ps1_free(song);
    }
    PS1Fixture bad = f; bad.header[32 + 37 * 16] = 17; CHECK(!load(&bad));
    bad = f; ps1_le16(bad.header + 32 + 2048 + 20, 36); CHECK(!load(&bad));
    bad = f; ps1_le16(bad.header + 32 + 2048 + 22, 2); CHECK(!load(&bad));
    bad = f; bad.header[32 + 2048 + 6] = 126; CHECK(!load(&bad));
    bad = f; bad.body[16] = 0x50; CHECK(!load(&bad));
    bad = f; bad.score[15] = 0x80; CHECK(!load(&bad));
    bad = f; bad.score[16] = 0xc1; bad.score[20] = 0x90; CHECK(!load(&bad));
    uint32_t random = 0x712391u;
    for (int i = 0; i < 2000; ++i) {
        bad = f; random = random * 1664525u + 1013904223u;
        uint8_t *bytes = i & 1 ? bad.header : bad.score;
        unsigned count = i & 1 ? sizeof bad.header : bad.score_bytes;
        bytes[random % count] ^= (uint8_t)(random >> 24);
        RRPS1Song *song = load(&bad);
        if (song) { int16_t stereo[512]; rr95_ps1_render(song, stereo, 256); rr95_ps1_free(song); }
    }
}
int main(void)
{
    adpcm_tests(); render_tests(); event_tests(); pitch_tests(); invalid_tests();
    if (failures) fprintf(stderr, "%d PS1 music failures\n", failures);
    return failures ? 1 : 0;
}
