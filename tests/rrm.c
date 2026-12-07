#include "../src/audio/rrm.h"
#include "../src/audio/mp3.h"
#include "mp3_fixture.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static void container_tests(void)
{
    CHECK(rr_rrm_checksum((const uint8_t *)"123456789", 9) == 0xcbf43926u);
    uint8_t payload[4096];
    uint32_t seed = 12345;
    for (unsigned i = 0; i < sizeof payload; ++i) {
        seed = seed * 1664525u + 1013904223u;
        payload[i] = (uint8_t)(seed >> 24);
    }
    const size_t lengths[] = {1, 7, 8, 9, 31, 255, 256, 4096};
    char error[160];
    for (unsigned n = 0; n < sizeof lengths / sizeof *lengths; ++n) {
        uint8_t *file = NULL, *other = NULL, *decoded = NULL;
        size_t bytes = 0, other_bytes = 0, decoded_bytes = 0;
        CHECK(rr_rrm_encode(payload, lengths[n], 123, &file, &bytes, error, sizeof error));
        CHECK(rr_rrm_encode(payload, lengths[n], 456, &other, &other_bytes, error, sizeof error));
        if (!file || !other) { free(file); free(other); continue; }
        CHECK(bytes == RR_RRM_HEADER_BYTES + lengths[n] && bytes == other_bytes);
        CHECK(memcmp(file + RR_RRM_HEADER_BYTES, other + RR_RRM_HEADER_BYTES, lengths[n]));
        CHECK(rr_rrm_header(file, bytes, &decoded_bytes) && decoded_bytes == lengths[n]);
        uint8_t *copy = malloc(bytes + 1);
        CHECK(copy != NULL);
        if (copy) {
            for (size_t at = 0; at < RR_RRM_HEADER_BYTES; ++at) {
                memcpy(copy, file, bytes);
                copy[at] ^= 0x40;
                bool valid = rr_rrm_decode(copy, bytes, &decoded, &decoded_bytes, error, sizeof error);
                if (valid) {
                    /* A nonce change can leave a one-byte payload unchanged. */
                    CHECK(at >= 24 && at < 32 && decoded_bytes == lengths[n]);
                    CHECK(!memcmp(decoded, payload, lengths[n]));
                } else CHECK(!decoded && !decoded_bytes);
            }
            memcpy(copy, file, bytes);
            copy[bytes - 1] ^= 1;
            CHECK(!rr_rrm_decode(copy, bytes, &decoded, &decoded_bytes, error, sizeof error));
            CHECK(copy[bytes - 1] == (uint8_t)(file[bytes - 1] ^ 1));
            memcpy(copy, file, bytes);
            CHECK(!rr_rrm_decode(copy, bytes - 1, &decoded, &decoded_bytes, error, sizeof error));
            CHECK(!rr_rrm_decode(copy, bytes + 1, &decoded, &decoded_bytes, error, sizeof error));
            for (size_t short_size = 0; short_size < RR_RRM_HEADER_BYTES; ++short_size)
                CHECK(!rr_rrm_header(copy, short_size, NULL));
            free(copy);
        }
        CHECK(rr_rrm_decode(file, bytes, &decoded, &decoded_bytes, error, sizeof error));
        CHECK(decoded == file + RR_RRM_HEADER_BYTES && decoded_bytes == lengths[n]);
        CHECK(!memcmp(decoded, payload, lengths[n]));
        free(file);
        free(other);
    }
    uint8_t *file = NULL, *decoded = NULL;
    size_t bytes = 0, decoded_bytes = 0;
    CHECK(!rr_rrm_encode(payload, 0, 0, &file, &bytes, error, sizeof error));
    CHECK(!rr_rrm_encode(payload, (size_t)RR_RRM_MAX_BYTES + 1, 0, &file, &bytes, error, sizeof error));
    CHECK(!rr_rrm_encode(NULL, 1, 0, &file, &bytes, error, sizeof error));
    CHECK(!rr_rrm_decode(NULL, 40, &decoded, &decoded_bytes, error, sizeof error));
    CHECK(!rr_rrm_encode(payload, 1, 0, NULL, &bytes, error, sizeof error));
    CHECK(!rr_rrm_decode(payload, 40, NULL, &decoded_bytes, error, sizeof error));
}

static void write_file(const char *path, const uint8_t *data, size_t bytes)
{
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) { CHECK(fwrite(data, 1, bytes, file) == bytes); CHECK(!fclose(file)); }
}

static void stream_container_tests(void)
{
    const char *path = "rrm-stream-container.rrm";
    uint8_t payload[65539], result[517];
    for (unsigned i = 0; i < sizeof payload; ++i) payload[i] = (uint8_t)(i * 31u + (i >> 8));
    const uint64_t nonces[] = {0, 789, UINT64_MAX, UINT64_C(0x72c4a918e5b36d0f)};
    char error[160];
    for (unsigned n = 0; n < sizeof nonces / sizeof *nonces; ++n) {
        uint8_t *rrm = NULL;
        size_t bytes = 0;
        CHECK(rr_rrm_encode(payload, sizeof payload, nonces[n], &rrm, &bytes, error, sizeof error));
        if (!rrm) continue;
        write_file(path, rrm, bytes);
        RRRRMStream *stream = rr_rrm_stream_open(path, error, sizeof error);
        CHECK(stream && rr_rrm_stream_bytes_read(stream) == RR_RRM_HEADER_BYTES);
        if (stream) {
            const unsigned offsets[] = {0, 1, 7, 8, 9, 16381, 32769, 65520, 31, 0};
            for (unsigned i = 0; i < sizeof offsets / sizeof *offsets; ++i) {
                unsigned at = offsets[i];
                size_t take = sizeof payload - at;
                if (take > sizeof result) take = sizeof result;
                CHECK(rr_rrm_stream_seek(stream, at, SEEK_SET));
                CHECK(rr_rrm_stream_read(stream, result, sizeof result) == take);
                CHECK(!memcmp(result, payload + at, take));
                CHECK(rr_rrm_stream_tell(stream) == at + take);
            }
            CHECK(!rr_rrm_stream_seek(stream, INT64_MIN, SEEK_CUR));
            CHECK(!rr_rrm_stream_seek(stream, INT64_MAX, SEEK_END));
            CHECK(!rr_rrm_stream_seek(stream, 0, -1));
            CHECK(rr_rrm_stream_seek(stream, -7, SEEK_END));
            CHECK(rr_rrm_stream_read(stream, result, sizeof result) == 7);
            CHECK(!memcmp(result, payload + sizeof payload - 7, 7));
            CHECK(rr_rrm_stream_seek(stream, 0, SEEK_SET));
            CHECK(rr_rrm_stream_read(stream, result, 3) == 3);
            CHECK(rr_rrm_stream_read(stream, result + 3, 14) == 14);
            CHECK(!memcmp(result, payload, 17));
            CHECK(rr_rrm_stream_validate(stream, error, sizeof error));
            CHECK(rr_rrm_stream_tell(stream) == 0 && !rr_rrm_stream_failed(stream));
            rr_rrm_stream_close(stream);
        }
        rrm[bytes - 1] ^= 1;
        write_file(path, rrm, bytes);
        stream = rr_rrm_stream_open(path, error, sizeof error);
        CHECK(stream && !rr_rrm_stream_validate(stream, error, sizeof error));
        CHECK(!strcmp(error, "RRM checksum failed"));
        rr_rrm_stream_close(stream);
        write_file(path, rrm, bytes - 1);
        CHECK(!rr_rrm_stream_open(path, error, sizeof error));
        free(rrm);
    }
    CHECK(!remove(path));
}

static void stream_decoder_tests(const uint8_t *mp3, size_t bytes, const uint8_t *wave, uint32_t wave_bytes)
{
    const char *path = "rrm-stream-decoder.rrm";
    char error[160];
    uint8_t *rrm = NULL;
    size_t rrm_bytes = 0;
    CHECK(rr_rrm_encode(mp3, bytes, 789, &rrm, &rrm_bytes, error, sizeof error));
    if (!rrm) return;
    write_file(path, rrm, rrm_bytes);
    RRSoundFormat format;
    uint64_t read = 0;
    CHECK(rr_mp3_probe_file(path, &format, &read, error, sizeof error));
    CHECK(read <= RR_RRM_HEADER_BYTES + RR_MP3_PROBE_BYTES && format.rate == 44100);
    RRMP3Stream *stream = rr_mp3_stream_open(path, error, sizeof error);
    CHECK(stream && rr_mp3_stream_wave_bytes(stream) == wave_bytes);
    if (stream) {
        uint8_t result[5003];
        for (uint32_t at = 0; at < wave_bytes;) {
            size_t take = at < 51 ? 1 + at % 7 : sizeof result;
            if (take > wave_bytes - at) take = wave_bytes - at;
            CHECK(rr_mp3_stream_wave_read(stream, result, take) == take);
            CHECK(!memcmp(result, wave + at, take));
            at += (uint32_t)take;
        }
        CHECK(!rr_mp3_stream_wave_read(stream, result, 1));
        read = rr_mp3_stream_bytes_read(stream);
        CHECK(rr_mp3_stream_wave_seek(stream, wave_bytes));
        CHECK(rr_mp3_stream_bytes_read(stream) == read); /* A seek does not decode skipped PCM. */
        CHECK(!rr_mp3_stream_wave_seek(stream, wave_bytes + 1));
        const uint32_t offsets[] = {39, 47, 8193, 0, 44, 1001};
        for (unsigned i = 0; i < sizeof offsets / sizeof *offsets; ++i) {
            uint32_t at = offsets[i];
            CHECK(rr_mp3_stream_wave_seek(stream, at));
            CHECK(rr_mp3_stream_wave_read(stream, result, sizeof result) == sizeof result);
            CHECK(!memcmp(result, wave + at, sizeof result));
        }
        CHECK(rr_mp3_stream_memory(stream) <= RR_MP3_STREAM_MEMORY_LIMIT);
        uint32_t total = rr_mp3_stream_frames(stream);
        CHECK(!rr_mp3_stream_slice(stream, 7, 7) && !rr_mp3_stream_slice(stream, 0, total + 1));
        CHECK(rr_mp3_stream_slice(stream, 701, total - 413));
        uint32_t length = (total - 1114) * format.channels * 2u;
        CHECK(rr_mp3_stream_wave_bytes(stream) == 44 + length);
        CHECK(rr_mp3_stream_wave_read(stream, result, 44) == 44);
        uint32_t riff, data;
        memcpy(&riff, result + 4, 4); memcpy(&data, result + 40, 4);
        CHECK(riff == 36 + length && data == length);
        CHECK(rr_mp3_stream_wave_seek(stream, 44 + length - 19));
        CHECK(rr_mp3_stream_wave_read(stream, result, 32) == 19 && !memcmp(result, wave + wave_bytes - 413 * format.channels * 2u - 19, 19));
        CHECK(!rr_mp3_stream_failed(stream));
        rr_mp3_stream_close(stream);
    }
    free(rrm);
    CHECK(!remove(path));
}

static void large_stream_tests(void)
{
    const char *path = "rrm-stream-long.rrm";
    size_t capacity = 40000u * 417;
    uint8_t *mp3 = malloc(capacity), *rrm = NULL;
    CHECK(mp3 != NULL);
    if (!mp3) return;
    size_t bytes = test_mp3(mp3, 40000, 0, 0, 0), rrm_bytes = 0;
    char error[160];
    CHECK(rr_rrm_encode(mp3, bytes, 123, &rrm, &rrm_bytes, error, sizeof error));
    free(mp3);
    if (!rrm) return;
    write_file(path, rrm, rrm_bytes);
    uint64_t read = 0;
    CHECK(rr_mp3_probe_file(path, NULL, &read, error, sizeof error));
    CHECK(read <= RR_RRM_HEADER_BYTES + RR_MP3_PROBE_BYTES && read < bytes / 100);
    RRMP3Stream *stream = rr_mp3_stream_open(path, error, sizeof error);
    CHECK(stream && rr_mp3_stream_wave_bytes(stream) > 128u * 1024 * 1024);
    if (stream) {
        int16_t pcm[2048];
        CHECK(rr_mp3_stream_read(stream, pcm, 1024) == 1024);
        CHECK(rr_mp3_stream_memory(stream) <= RR_MP3_STREAM_MEMORY_LIMIT);
        printf("Long HQ stream: %u PCM bytes, %u decoder bytes; probe read %llu bytes\n",
               rr_mp3_stream_wave_bytes(stream) - 44, (unsigned)rr_mp3_stream_memory(stream), (unsigned long long)read);
        rr_mp3_stream_close(stream);
    }
    rrm[rrm_bytes - 1] ^= 1;
    write_file(path, rrm, rrm_bytes);
    CHECK(rr_mp3_probe_file(path, NULL, &read, error, sizeof error));
    CHECK(!rr_mp3_stream_open(path, error, sizeof error));
    CHECK(!strcmp(error, "RRM checksum failed"));
    free(rrm);
    CHECK(!remove(path));
}

static void decoder_tests(void)
{
    uint8_t mp3[16000];
    uint8_t *reference = NULL;
    uint32_t reference_bytes = 0;
    char error[160];
    for (int mono = 0; mono <= 1; ++mono) {
        for (int tagged = 0; tagged <= 1; ++tagged) {
            for (int variable = 0; variable <= 1; ++variable) {
                size_t bytes = test_mp3(mp3, 24, mono, tagged, variable);
                RRSoundFormat format = {0};
                CHECK(rr_mp3_probe(mp3, bytes, &format));
                CHECK(format.rate == 44100 && format.channels == (mono ? 1 : 2) && format.bits == 16);
                uint8_t *wave = NULL;
                uint32_t wave_bytes = 0;
                CHECK(rr_mp3_wave(mp3, bytes, &wave, &wave_bytes, error, sizeof error));
                if (!wave) continue;
                stream_decoder_tests(mp3, bytes, wave, wave_bytes);
                CHECK(wave_bytes > 44 && wave_bytes <= 44 + 24 * 1152 * (mono ? 2u : 4u));
                CHECK(!memcmp(wave, "RIFF", 4) && !memcmp(wave + 8, "WAVEfmt ", 8));
                for (uint32_t i = 44; i < wave_bytes; ++i) CHECK(wave[i] == 0);
                if (!mono && !tagged && !variable) { reference = wave; reference_bytes = wave_bytes; wave = NULL; }
                else if (!mono && reference) CHECK(wave_bytes == reference_bytes && !memcmp(wave, reference, wave_bytes));
                free(wave);
            }
        }
    }
    free(reference);
    memset(mp3, 0xaa, sizeof mp3);
    CHECK(!rr_mp3_probe(mp3, sizeof mp3, NULL));
    CHECK(!rr_mp3_probe(NULL, 0, NULL));
    CHECK(!rr_mp3_probe(mp3, (size_t)RR_RRM_MAX_BYTES + 1, NULL));
    uint8_t *wave = NULL;
    uint32_t bytes = 0;
    CHECK(!rr_mp3_wave(mp3, 3, &wave, &bytes, error, sizeof error) && !wave && !bytes);
}

int main(void)
{
    container_tests();
    stream_container_tests();
    decoder_tests();
    large_stream_tests();
    printf("RRM container and MP3 decoder: %d failures\n", failures);
    return failures != 0;
}
