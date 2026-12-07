#include "../src/video/mp4.h"
#include "../src/video/avi.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static bool audio(RRMP4 *clip, uint64_t *duration)
{
    char error[160];
    RRSoundFormat format;
    uint8_t *pcm = NULL;
    size_t bytes = 0;
    bool ok = rr_mp4_audio(clip, &format, &pcm, &bytes, error, sizeof error);
    if (!ok) fprintf(stderr, "%s\n", error);
    CHECK(ok && pcm && bytes && format.rate == 48000 && format.channels == 2 && format.bits == 16);
    if (ok && pcm) {
        bool nonzero = false;
        for (size_t i = 0; i < bytes; ++i) nonzero |= pcm[i] != 0;
        CHECK(nonzero);
        *duration = (uint64_t)(bytes / 4) * 1000000u / format.rate;
    }
    free(pcm);
    return ok;
}

static void probe(const char *path, bool full)
{
    char error[160];
    RRMP4 *clip = rr_mp4_open(path, error, sizeof error);
    if (!clip) { fprintf(stderr, "%s: %s\n", path, error); ++failures; return; }
    const RRMP4Info *info = rr_mp4_info(clip);
    uint64_t before = 0;
    uint32_t frames = full ? info->frames : (info->frames < 10 ? info->frames : 10);
    for (uint32_t i = 0; i < frames; ++i) {
        uint64_t at = rr_avi_frame_start_us(i, info->scale, info->rate);
        if (!rr_mp4_decode_at(clip, at, error, sizeof error)) {
            fprintf(stderr, "%s frame %u: %s\n", path, i, error); ++failures; break;
        }
        CHECK(rr_mp4_picture_us(clip) >= before);
        before = rr_mp4_picture_us(clip);
    }
    uint64_t duration = 0;
    audio(clip, &duration);
    printf("%s: %ux%u, %u/%u fps, %u frames, %llu ms video, %llu ms PCM; %u video frames decoded\n",
           path, info->width, info->height, info->rate, info->scale, info->frames,
           (unsigned long long)(info->duration_us / 1000), (unsigned long long)(duration / 1000), frames);
    fflush(stdout);
    rr_mp4_close(clip);
}

int main(int argc, char **argv)
{
    if (argc >= 3 && (!strcmp(argv[1], "--probe") || !strcmp(argv[1], "--full"))) {
        bool full = !strcmp(argv[1], "--full");
        DWORD attributes = GetFileAttributesA(argv[2]);
        if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY)) {
            const char *folders[] = {"VIDEO", "VIDEO_UP"};
            unsigned total = 0;
            for (unsigned i = 0; i < 2; ++i) {
                char pattern[1024], path[1024];
                snprintf(pattern, sizeof pattern, "%s/%s/*.mp4", argv[2], folders[i]);
                WIN32_FIND_DATAA found;
                HANDLE search = FindFirstFileA(pattern, &found);
                if (search == INVALID_HANDLE_VALUE) { ++failures; continue; }
                do {
                    snprintf(path, sizeof path, "%s/%s/%s", argv[2], folders[i], found.cFileName);
                    probe(path, full); ++total;
                } while (FindNextFileA(search, &found));
                FindClose(search);
            }
            printf("Probed %u clips, %d failures.\n", total, failures);
        } else probe(argv[2], full);
        return failures ? 1 : 0;
    }
    if (argc == 5 && !strcmp(argv[1], "--image")) {
        char error[160];
        RRMP4 *clip = rr_mp4_open(argv[2], error, sizeof error);
        if (!clip) { fprintf(stderr, "%s\n", error); return 1; }
        bool ok = rr_mp4_decode_at(clip, strtoull(argv[4], NULL, 10) * 1000u, error, sizeof error);
        const RRMP4Info *info = rr_mp4_info(clip);
        FILE *file = ok ? fopen(argv[3], "wb") : NULL;
        if (file) {
            fprintf(file, "P6\n%u %u\n255\n", info->width, info->height);
            const uint32_t *picture = rr_mp4_picture(clip);
            for (size_t i = 0; i < (size_t)info->width * info->height; ++i) {
                uint8_t rgb[] = {(uint8_t)(picture[i] >> 16), (uint8_t)(picture[i] >> 8), (uint8_t)picture[i]};
                fwrite(rgb, 1, 3, file);
            }
            fclose(file);
        }
        rr_mp4_close(clip);
        return file ? 0 : 1;
    }
    if (argc != 3) return 2;
    char error[160];
    RRMP4 *clip = rr_mp4_open(argv[1], error, sizeof error);
    if (!clip) { fprintf(stderr, "%s\n", error); return 1; }
    const RRMP4Info *info = rr_mp4_info(clip);
    CHECK(info->width == 64 && info->height == 48 && info->frames == 6 && info->rate == 10 && info->scale == 1);
    CHECK(info->duration_us == 600000);
    CHECK(rr_mp4_picture(clip) != NULL);
    uint32_t first = rr_mp4_picture(clip)[16 * 64 + 16] & 255;
    CHECK(rr_mp4_decode_at(clip, 400000, error, sizeof error));
    uint32_t fourth = rr_mp4_picture(clip)[16 * 64 + 16] & 255;
    CHECK(fourth > first + 80 && rr_mp4_picture_us(clip) == 400000);
    CHECK(rr_mp4_decode_at(clip, 250000, error, sizeof error));
    uint32_t second = rr_mp4_picture(clip)[16 * 64 + 16] & 255;
    CHECK(second > first + 40 && second < fourth - 40 && rr_mp4_picture_us(clip) == 200000);
    CHECK(rr_mp4_decode_at(clip, 0, error, sizeof error));
    CHECK((rr_mp4_picture(clip)[16 * 64 + 16] & 255) == first);
    CHECK(rr_mp4_decode_at(clip, info->duration_us, error, sizeof error));
    CHECK(rr_mp4_picture_us(clip) == 500000);
    uint64_t duration = 0;
    audio(clip, &duration);
    CHECK(duration >= 590000 && duration <= 650000);
    RRMP4 *streamed = rr_mp4_open(argv[1], error, sizeof error);
    RRSoundFormat format;
    size_t capacity = 0;
    CHECK(streamed && rr_mp4_audio_format(streamed, &format, &capacity, error, sizeof error));
    CHECK(capacity >= (size_t)format.rate * 4 * 6 / 10 && capacity % 4 == 0);
    uint8_t *target = calloc(capacity ? capacity : 1, 1);
    if (streamed && target && capacity) {
        rr_mp4_audio_stream(streamed, target);
        bool done = false, failed = true;
        for (int i = 0; i < 500 && !done; ++i) {
            rr_mp4_audio_ready(streamed, &done, &failed);
            if (!done) Sleep(2);
        }
        size_t ready = rr_mp4_audio_ready(streamed, &done, &failed);
        CHECK(done && !failed && ready <= capacity && (uint64_t)(ready / 4) * 1000000u / format.rate == duration);
    }
    rr_mp4_close(streamed);
    streamed = rr_mp4_open(argv[1], error, sizeof error);
    CHECK(streamed && rr_mp4_audio_format(streamed, &format, &capacity, error, sizeof error));
    if (streamed && target) rr_mp4_audio_stream(streamed, target);
    rr_mp4_close(streamed);
    free(target);
    RRMP4 *other = rr_mp4_open(argv[1], error, sizeof error);
    CHECK(other != NULL);
    rr_mp4_close(clip);
    if (other) CHECK(rr_mp4_decode_at(other, 300000, error, sizeof error));
    rr_mp4_close(other);
    for (int i = 0; i < 5; ++i) {
        clip = rr_mp4_open(argv[1], error, sizeof error);
        CHECK(clip != NULL);
        rr_mp4_close(clip);
    }
    char path[1024];
    snprintf(path, sizeof path, "%s/mp4-junk.bin", argv[2]);
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) { fputs("not a video", file); fclose(file); }
    CHECK(rr_mp4_open(path, error, sizeof error) == NULL);
    remove(path);
    CHECK(rr_mp4_open(path, error, sizeof error) == NULL);
    CHECK(!rr_mp4_decode_at(NULL, 0, error, sizeof error));
    rr_mp4_close(NULL);
    puts("H.264 frames, AAC audio, streamed audio, timestamps, seek/replay, concurrent decoders and invalid files checked.");
    return failures ? 1 : 0;
}
