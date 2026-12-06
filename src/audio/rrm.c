#include "rrm.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <share.h>
#endif

static uint64_t read_le(const uint8_t *p, unsigned bytes)
{
    uint64_t value = 0;
    for (unsigned i = 0; i < bytes; ++i) value |= (uint64_t)p[i] << (i * 8);
    return value;
}

static void write_le(uint8_t *p, uint64_t value, unsigned bytes)
{
    for (unsigned i = 0; i < bytes; ++i) p[i] = (uint8_t)(value >> (i * 8));
}

static void checksum_table(uint32_t table[256])
{
    for (unsigned i = 0; i < 256; ++i) {
        uint32_t value = i;
        for (unsigned bit = 0; bit < 8; ++bit) value = (value >> 1) ^ (0xedb88320u & (0u - (value & 1)));
        table[i] = value;
    }
}

static uint32_t checksum_update(uint32_t crc, const uint32_t table[256], const uint8_t *data, size_t bytes)
{
    for (size_t i = 0; i < bytes; ++i) crc = (crc >> 8) ^ table[(crc ^ data[i]) & 255];
    return crc;
}

uint32_t rr_rrm_checksum(const uint8_t *data, size_t bytes)
{
    uint32_t table[256];
    checksum_table(table);
    return checksum_update(0xffffffffu, table, data, bytes) ^ 0xffffffffu;
}

static uint64_t initial_state(uint64_t nonce)
{
    uint64_t state = nonce ^ UINT64_C(0x72c4a918e5b36d0f);
    return state ? state : UINT64_C(0x9e3779b97f4a7c15);
}

static uint64_t next_state(uint64_t state)
{
    state ^= state >> 12;
    state ^= state << 25;
    return state ^ (state >> 27);
}

static void transform(uint8_t *data, size_t bytes, uint64_t nonce)
{
    uint64_t state = initial_state(nonce), word = 0;
    for (size_t i = 0; i < bytes; ++i) {
        if (!(i & 7)) {
            state = next_state(state);
            word = state * UINT64_C(0x2545f4914f6cdd1d);
        }
        data[i] ^= (uint8_t)(word >> ((i & 7) * 8));
    }
}

bool rr_rrm_header(const uint8_t *header, size_t bytes, size_t *payload_bytes)
{
    if (!header || bytes < RR_RRM_HEADER_BYTES || memcmp(header, "RR95RRM\0", 8) ||
        read_le(header + 8, 2) != 1 || read_le(header + 10, 2) != RR_RRM_HEADER_BYTES ||
        memcmp(header + 12, "MP3 ", 4) || read_le(header + 36, 4)) return false;
    uint64_t length = read_le(header + 16, 8);
    if (!length || length > RR_RRM_MAX_BYTES) return false;
    if (payload_bytes) *payload_bytes = (size_t)length;
    return true;
}

static bool fail(char *error, size_t size, const char *message)
{
    if (error && size) snprintf(error, size, "%s", message);
    return false;
}

bool rr_rrm_encode(const uint8_t *mp3, size_t bytes, uint64_t nonce,
                   uint8_t **out, size_t *out_bytes, char *error, size_t error_size)
{
    if (!out || !out_bytes) return fail(error, error_size, "missing output");
    *out = NULL;
    *out_bytes = 0;
    if (!mp3 || !bytes || bytes > RR_RRM_MAX_BYTES) return fail(error, error_size, "MP3 size must be from 1 byte to 64 MiB");
    uint8_t *file = calloc(1, RR_RRM_HEADER_BYTES + bytes);
    if (!file) return fail(error, error_size, "out of memory");
    memcpy(file, "RR95RRM\0", 8);
    write_le(file + 8, 1, 2);
    write_le(file + 10, RR_RRM_HEADER_BYTES, 2);
    memcpy(file + 12, "MP3 ", 4);
    write_le(file + 16, bytes, 8);
    write_le(file + 24, nonce, 8);
    write_le(file + 32, rr_rrm_checksum(mp3, bytes), 4);
    memcpy(file + RR_RRM_HEADER_BYTES, mp3, bytes);
    transform(file + RR_RRM_HEADER_BYTES, bytes, nonce);
    *out = file;
    *out_bytes = RR_RRM_HEADER_BYTES + bytes;
    return true;
}

bool rr_rrm_decode(uint8_t *file, size_t bytes, uint8_t **mp3, size_t *mp3_bytes,
                   char *error, size_t error_size)
{
    if (!mp3 || !mp3_bytes) return fail(error, error_size, "missing output");
    *mp3 = NULL;
    *mp3_bytes = 0;
    size_t payload = 0;
    if (!rr_rrm_header(file, bytes, &payload)) return fail(error, error_size, "invalid or unsupported RRM header");
    if (bytes != RR_RRM_HEADER_BYTES + payload) return fail(error, error_size, "RRM length does not match its header");
    uint8_t *data = file + RR_RRM_HEADER_BYTES;
    transform(data, payload, read_le(file + 24, 8));
    if (rr_rrm_checksum(data, payload) != (uint32_t)read_le(file + 32, 4)) {
        transform(data, payload, read_le(file + 24, 8));
        return fail(error, error_size, "RRM checksum failed");
    }
    *mp3 = data;
    *mp3_bytes = payload;
    return true;
}

struct RRRRMStream {
    FILE* file;
    uint32_t bytes, position, checksum;
    uint64_t seed, state, word, bytes_read;
    long data_offset;   /* RR_RRM_HEADER_BYTES, or 0 for plain files */
    bool failed, plain;
};


/* Powers of the linear XOR transition let even a tail probe seek without
 * unscrambling every earlier byte. The v1 file format stays unchanged. */
static uint64_t jumps[24][64];
static atomic_bool jumps_ready;
static atomic_flag jumps_lock = ATOMIC_FLAG_INIT;

static uint64_t apply_jump(const uint64_t columns[64], uint64_t state)
{
    uint64_t result = 0;
    for (unsigned bit = 0; state; ++bit, state >>= 1)
        if (state & 1) result ^= columns[bit];
    return result;
}

static uint64_t jump_state(uint64_t state, uint32_t words)
{
    if (!words) return state;
    if (!atomic_load_explicit(&jumps_ready, memory_order_acquire)) {
        while (atomic_flag_test_and_set_explicit(&jumps_lock, memory_order_acquire)) {}
        if (!atomic_load_explicit(&jumps_ready, memory_order_relaxed)) {
            for (unsigned bit = 0; bit < 64; ++bit) jumps[0][bit] = next_state(UINT64_C(1) << bit);
            for (unsigned power = 1; power < 24; ++power)
                for (unsigned bit = 0; bit < 64; ++bit)
                    jumps[power][bit] = apply_jump(jumps[power - 1], jumps[power - 1][bit]);
            atomic_store_explicit(&jumps_ready, true, memory_order_release);
        }
        atomic_flag_clear_explicit(&jumps_lock, memory_order_release);
    }
    for (unsigned power = 0; words; ++power, words >>= 1)
        if (words & 1) state = apply_jump(jumps[power], state);
    return state;
}

RRRRMStream *rr_rrm_stream_open(const char *path, char *error, size_t error_size)
{
    if (!path) { fail(error, error_size, "cannot read track"); return NULL; }
#ifdef _WIN32
    FILE *file = _fsopen(path, "rb", _SH_DENYWR);
#else
    FILE *file = fopen(path, "rb");
#endif
    if (!file) { fail(error, error_size, "cannot read track"); return NULL; }
    uint8_t header[RR_RRM_HEADER_BYTES];
    size_t bytes = 0;
    const char *problem = "invalid or unsupported RRM header";
    if (fread(header, 1, sizeof header, file) != sizeof header) {
        if (ferror(file)) problem = "cannot read track";
        goto failed;
    }
    if (!rr_rrm_header(header, sizeof header, &bytes)) goto failed;
    problem = "RRM length does not match its header";
    if (fseek(file, 0, SEEK_END)) { problem = "cannot read track"; goto failed; }
    long length = ftell(file);
    if (length < 0) { problem = "cannot read track"; goto failed; }
    if (length != (long)(RR_RRM_HEADER_BYTES + bytes)) goto failed;
    if (fseek(file, RR_RRM_HEADER_BYTES, SEEK_SET)) { problem = "cannot read track"; goto failed; }
    RRRRMStream *stream = calloc(1, sizeof *stream);
    if (!stream) { problem = "out of memory"; goto failed; }
    stream->file = file;
    stream->bytes = (uint32_t)bytes;
    stream->checksum = (uint32_t)read_le(header + 32, 4);
    stream->seed = stream->state = initial_state(read_le(header + 24, 8));
    stream->bytes_read = sizeof header;
    return stream;
failed:
    fclose(file);
    fail(error, error_size, problem);
    return NULL;
}

void rr_rrm_stream_close(RRRRMStream *stream)
{
    if (stream) { fclose(stream->file); free(stream); }
}

bool rr_rrm_stream_seek(RRRRMStream* stream, int64_t offset, int origin)
{
    if (!stream) return false;
    int64_t base = origin == SEEK_SET ? 0 : origin == SEEK_CUR ? (int64_t)stream->position :
        origin == SEEK_END ? (int64_t)stream->bytes : -1;
    if (base < 0 || offset < -base || offset >(int64_t)stream->bytes - base) return false;
    uint32_t position = (uint32_t)(base + offset);
    if (!stream->plain && position == stream->position) return true;
    if (fseek(stream->file, stream->data_offset + (long)position, SEEK_SET)) { stream->failed = true; return false; }
    stream->position = position;
    if (stream->plain) return true;
    stream->state = jump_state(stream->seed, position / 8);
    stream->word = 0;
    if (position & 7) {
        stream->state = next_state(stream->state);
        stream->word = stream->state * UINT64_C(0x2545f4914f6cdd1d);
    }
    return true;
}

size_t rr_rrm_stream_read(RRRRMStream *stream, void *out, size_t bytes)
{
    if (!stream || stream->failed) return 0;
    if (bytes > stream->bytes - stream->position) bytes = stream->bytes - stream->position;
    if (!out) return rr_rrm_stream_seek(stream, (int64_t)bytes, SEEK_CUR) ? bytes : 0;
    if (stream->plain && fseek(stream->file, (long)stream->position, SEEK_SET)) { stream->failed = true; return 0; }
    size_t read = fread(out, 1, bytes, stream->file);
    stream->bytes_read += read;
    if (read != bytes) { fprintf(stderr, "RRM short read: want %zu got %zu pos %u/%u ftell %ld\n", bytes, read, stream->position, stream->bytes, ftell(stream->file)); }
    if (stream->plain) { stream->position += (uint32_t)read; return read; }
    uint8_t *data = out;
    for (size_t i = 0; i < read; ++i, ++stream->position) {
        if (!(stream->position & 7)) {
            stream->state = next_state(stream->state);
            stream->word = stream->state * UINT64_C(0x2545f4914f6cdd1d);
        }
        data[i] ^= (uint8_t)(stream->word >> ((stream->position & 7) * 8));
    }
    return read;
}

uint64_t rr_rrm_stream_content_id(const RRRRMStream *stream)
{
    return stream ? ((uint64_t)stream->checksum << 32) | stream->bytes : 0;
}

uint32_t rr_rrm_stream_tell(const RRRRMStream *stream) { return stream ? stream->position : 0; }
uint64_t rr_rrm_stream_bytes_read(const RRRRMStream *stream) { return stream ? stream->bytes_read : 0; }
bool rr_rrm_stream_failed(const RRRRMStream *stream) { return !stream || stream->failed; }

bool rr_rrm_stream_validate(RRRRMStream *stream, char *error, size_t error_size)
{
    if (stream->plain) return true;
    if (!stream || !rr_rrm_stream_seek(stream, 0, SEEK_SET)) return fail(error, error_size, "cannot read track");
    uint8_t buffer[16384];
    uint32_t table[256], crc = 0xffffffffu;
    checksum_table(table);
    while (stream->position < stream->bytes) {
        size_t read = rr_rrm_stream_read(stream, buffer, sizeof buffer);
        if (!read || stream->failed) return fail(error, error_size, "cannot read track");
        crc = checksum_update(crc, table, buffer, read);
    }
    if (!rr_rrm_stream_seek(stream, 0, SEEK_SET)) return fail(error, error_size, "cannot read track");
    return (crc ^ 0xffffffffu) == stream->checksum || fail(error, error_size, "RRM checksum failed");
}

RRRRMStream* rr_rrm_stream_open_plain(const char* path, char* error, size_t error_size)
{
    const char* problem = "cannot read track";
    if (!path) { fail(error, error_size, problem); return NULL; }
#ifdef _WIN32
    FILE* file = _fsopen(path, "rb", _SH_DENYWR);
#else
    FILE* file = fopen(path, "rb");
#endif
    if (!file) { fail(error, error_size, "plain: fopen failed"); return NULL; }
    long length = fseek(file, 0, SEEK_END) ? -1 : ftell(file);
    if (length <= 0 || fseek(file, 0, SEEK_SET)) { problem = "plain: bad length or seek"; goto failed; }
    if ((unsigned long)length > RR_PLAIN_MAX_BYTES) { problem = "MP3 file is too large"; goto failed; }
    RRRRMStream* stream = calloc(1, sizeof * stream);
    if (!stream) { problem = "out of memory"; goto failed; }
    stream->file = file;
    stream->bytes = (uint32_t)length;
    stream->data_offset = RR_RRM_HEADER_BYTES;
    stream->plain = true;
    return stream;
failed:
    fclose(file);
    fail(error, error_size, problem);
    return NULL;
}