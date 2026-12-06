#ifndef RR95_AUDIO_RRM_H
#define RR95_AUDIO_RRM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    RR_RRM_HEADER_BYTES = 40,
    RR_RRM_MAX_BYTES = 64 * 1024 * 1024,
    RR_PLAIN_MAX_BYTES = 256 * 1024 * 1024
};

/* RRM is obfuscation, not encryption. Decoding restores the exact MP3 bytes. */
bool rr_rrm_encode(const uint8_t *mp3, size_t bytes, uint64_t nonce,
                   uint8_t **out, size_t *out_bytes, char *error, size_t error_size);
bool rr_rrm_decode(uint8_t *file, size_t bytes, uint8_t **mp3, size_t *mp3_bytes,
                   char *error, size_t error_size);
bool rr_rrm_header(const uint8_t *header, size_t bytes, size_t *payload_bytes);
uint32_t rr_rrm_checksum(const uint8_t *data, size_t bytes);

typedef struct RRRRMStream RRRRMStream;
RRRRMStream *rr_rrm_stream_open(const char *path, char *error, size_t error_size);
void rr_rrm_stream_close(RRRRMStream *stream);
size_t rr_rrm_stream_read(RRRRMStream *stream, void *out, size_t bytes);
bool rr_rrm_stream_seek(RRRRMStream *stream, int64_t offset, int origin);
uint64_t rr_rrm_stream_content_id(const RRRRMStream *stream);
uint32_t rr_rrm_stream_tell(const RRRRMStream *stream);
uint64_t rr_rrm_stream_bytes_read(const RRRRMStream *stream);
bool rr_rrm_stream_failed(const RRRRMStream *stream);
bool rr_rrm_stream_validate(RRRRMStream *stream, char *error, size_t error_size);
RRRRMStream* rr_rrm_stream_open_plain(const char* path, char* error, size_t error_size);


#endif
