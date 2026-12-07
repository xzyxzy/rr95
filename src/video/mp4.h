#ifndef RR95_VIDEO_MP4_H
#define RR95_VIDEO_MP4_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "../audio/mixer.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RRMP4 RRMP4;

typedef struct RRMP4Info {
    uint32_t width, height;
    uint32_t rate, scale, frames;
    uint64_t duration_us;
} RRMP4Info;

/* Video is streamed with one displayed frame and one lookahead. Pictures are
 * borrowed until the next decode or close. Audio decodes on its own thread from open. */
RRMP4 *rr_mp4_open(const char *path, char *error, size_t error_size);
void rr_mp4_close(RRMP4 *clip);
const RRMP4Info *rr_mp4_info(const RRMP4 *clip);
const uint32_t *rr_mp4_picture(const RRMP4 *clip);
uint64_t rr_mp4_picture_us(const RRMP4 *clip);
bool rr_mp4_decode_at(RRMP4 *clip, uint64_t at_us, char *error, size_t error_size);
/* Waits for the 16-bit PCM format. bytes is the zeroed buffer the whole track needs, 0 without audio. */
bool rr_mp4_audio_format(RRMP4 *clip, RRSoundFormat *format, size_t *bytes, char *error, size_t error_size);
/* The thread fills pcm from the start, ahead of playback, and stops writing by rr_mp4_close. */
void rr_mp4_audio_stream(RRMP4 *clip, uint8_t *pcm);
size_t rr_mp4_audio_ready(const RRMP4 *clip, bool *done, bool *failed);
/* Starts Media Foundation and loads this clip's decoders in the background, once per process. */
void rr_mp4_warm(const char *path);
void rr_mp4_shutdown(void);
/* The whole track at once, as owned PCM. */
bool rr_mp4_audio(RRMP4 *clip, RRSoundFormat *format, uint8_t **pcm, size_t *bytes,
                  char *error, size_t error_size);

#ifdef __cplusplus
}
#endif

#endif
