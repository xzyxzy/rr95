#include "../src/features/skip_music_silence.h"
#include "../src/settings/feature_flags.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static void pcm_tests(void)
{
    RRSoundFormat f = {1000, 2, 16};
    int16_t pcm[6000 * 2] = {0};
    RRMusicSpan r = rr95_music_silence_pcm(f, 6000, (const uint8_t *)pcm);
    CHECK(r.first == 0 && r.end == 6000);
    /* Only the right channel is audible. The four-second pause in the middle is music. */
    pcm[100 * 2 + 1] = 33;
    pcm[4850 * 2 + 1] = -33;
    pcm[5960 * 2] = 32;
    r = rr95_music_silence_pcm(f, 6000, (const uint8_t *)pcm);
    CHECK(r.first == 85 && r.end == 4866);
    pcm[4850 * 2 + 1] = 0;
    r = rr95_music_silence_pcm(f, 6000, (const uint8_t *)pcm);
    CHECK(r.first == 85 && r.end == 116); /* Tail longer than the first search window. */
    f = (RRSoundFormat){1000, 1, 8};
    uint8_t mono[500]; memset(mono, 128, sizeof mono);
    mono[79] = 129; mono[420] = 127;
    r = rr95_music_silence_pcm(f, 500, mono);
    CHECK(r.first == 0 && r.end == 500); /* Less than 80 ms on either side. */
    mono[79] = mono[420] = 128; mono[80] = mono[419] = 129;
    r = rr95_music_silence_pcm(f, 500, mono);
    CHECK(r.first == 65 && r.end == 435);
}

static bool quiet(const int16_t *p, unsigned channels)
{
    for (unsigned c = 0; c < channels; ++c) if (abs((int)p[c]) > 32) return false;
    return true;
}

/* Optional local album check. Compare the shipping reader with a linear decode, not seek-table output. */
static void audit(const char *path)
{
    char error[160];
    RRMP3Stream *s = rr_mp3_stream_open(path, error, sizeof error);
    CHECK(s); if (!s) return;
    RRSoundFormat f = rr_mp3_stream_format(s);
    uint32_t total = rr_mp3_stream_frames(s), head = 0, tail = total;
    unsigned ch = f.channels;
    size_t bytes = (size_t)total * ch * 2;
    int16_t *pcm = malloc(bytes);
    if (!pcm || rr_mp3_stream_read(s, pcm, total) != total) {
        CHECK(false); free(pcm); rr_mp3_stream_close(s); return;
    }
    rr_mp3_stream_close(s);
    while (head < total && quiet(pcm + (size_t)head * ch, ch)) ++head;
    while (tail > head && quiet(pcm + (size_t)(tail-1) * ch, ch)) --tail;
    uint32_t guard = (f.rate * 15 + 999) / 1000, min = (f.rate * 80 + 999) / 1000;
    if (head == total) head = 0, tail = total;
    else { head = head >= min ? head - guard : 0; tail = total - tail >= min ? tail + guard : total; }
    for (int pass = 0; pass < 2; ++pass) {
        s = rr_mp3_stream_open(path, error, sizeof error);
        CHECK(s); if (!s) break;
        CHECK(rr95_music_silence_prepare(s));
        uint32_t length = rr_mp3_stream_frames(s);
        CHECK(length == tail-head && rr_mp3_stream_wave_bytes(s) == 44 + (tail-head)*ch*2);
        int16_t block[8192];
        if (length == tail-head) for (uint32_t at = 0; at < length;) {
            uint32_t n = length-at < 4096 ? length-at : 4096;
            if (rr_mp3_stream_read(s, block, n) != n || memcmp(block, pcm + (size_t)(head+at)*ch, n*ch*2)) {
                fprintf(stderr, "%s: PCM differs at block %u, pass %d\n", path, at, pass); ++failures; break;
            }
            at += n;
        }
        if (length > 2048 && length == tail-head) {
            uint32_t pos = length * ch + 1;
            CHECK(rr_mp3_stream_wave_seek(s, 44 + pos));
            CHECK(rr_mp3_stream_wave_read(s, block, 511) == 511);
            CHECK(!memcmp(block, (uint8_t *)(pcm + (size_t)head*ch) + pos, 511));
        }
        CHECK(!rr_mp3_stream_failed(s));
        rr_mp3_stream_close(s);
    }
    printf("%s: %.3f s head, %.3f s tail removed\n", path, head/(double)f.rate, (total-tail)/(double)f.rate);
    free(pcm);
}

int main(int argc, char **argv)
{
    const char *ini = argc > 1 ? argv[1] : "music-silence-test.ini";
    remove(ini);
    RRSettings *settings = NULL;
    CHECK(rr_settings_open(ini, &settings) == RR_OK && rr95_music_silence_startup(settings));
    CHECK(rr95_music_silence_enabled());
    pcm_tests();
    for (int i = 2; i < argc; ++i) audit(argv[i]);
    CHECK(rr_feature_flag_save(settings, "RR95SkipMusicSilence", false) && rr95_music_silence_startup(settings));
    uint8_t pcm[500] = {0}; memset(pcm, 128, sizeof pcm); pcm[250] = 255;
    RRMusicSpan span = rr95_music_silence_pcm((RRSoundFormat){1000,1,8}, 500, pcm);
    CHECK(!rr95_music_silence_enabled() && span.first == 0 && span.end == 500);
    CHECK(rr_settings_close(settings) == RR_OK);
    remove(ini);
    printf("Music boundary checks: %d failures\n", failures);
    return failures != 0;
}
