#ifndef RR95_AUDIO_MP3_H
#define RR95_AUDIO_MP3_H

#include "mixer.h"
#include <stddef.h>

/* Software decoding, independent of platform codecs. */
bool rr_mp3_probe(const uint8_t *data, size_t bytes, RRSoundFormat *format);
bool rr_mp3_wave(const uint8_t *data, size_t bytes, uint8_t **wave, uint32_t *wave_bytes,
                  char *error, size_t error_size);

enum { RR_MP3_PROBE_BYTES = 65536, RR_MP3_STREAM_MEMORY_LIMIT = 256 * 1024 };
typedef struct RRMP3Stream RRMP3Stream;
bool rr_mp3_probe_file(const char *path, RRSoundFormat *format, uint64_t *bytes_read,
                       char *error, size_t error_size);
RRMP3Stream *rr_mp3_stream_open(const char *path, char *error, size_t error_size);
void rr_mp3_stream_close(RRMP3Stream *stream);
RRSoundFormat rr_mp3_stream_format(const RRMP3Stream *stream);
uint32_t rr_mp3_stream_frames(const RRMP3Stream *stream);
uint64_t rr_mp3_stream_content_id(const RRMP3Stream *stream);
bool rr_mp3_stream_index(RRMP3Stream *stream);
bool rr_mp3_stream_seek(RRMP3Stream *stream, uint32_t frame);
/* Set the logical PCM and virtual WAV range on an open, unsliced stream. */
bool rr_mp3_stream_slice(RRMP3Stream *stream, uint32_t first, uint32_t end);
uint32_t rr_mp3_stream_read(RRMP3Stream *stream, int16_t *out, uint32_t frames);
bool rr_mp3_stream_failed(const RRMP3Stream *stream);
uint64_t rr_mp3_stream_bytes_read(const RRMP3Stream *stream);
size_t rr_mp3_stream_memory(const RRMP3Stream *stream);
uint32_t rr_mp3_stream_wave_bytes(const RRMP3Stream *stream);
size_t rr_mp3_stream_wave_read(RRMP3Stream *stream, void *out, size_t bytes);
bool rr_mp3_stream_wave_seek(RRMP3Stream *stream, uint32_t position);
bool rr_mp3_probe_file_plain(const char* path, RRSoundFormat* format, uint64_t* bytes_read, char* error, size_t error_size);
RRMP3Stream* rr_mp3_stream_open_plain(const char* path, uint64_t known_frames, char* error, size_t error_size);

#endif
