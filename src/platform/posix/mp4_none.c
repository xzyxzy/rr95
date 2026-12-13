#include "../../video/mp4.h"

#include <stdio.h>

/* No MP4 decoder on this platform: callers fall back to the original Cinepak videos. */

RRMP4 *rr_mp4_open(const char *path, char *error, size_t error_size)
{
    (void)path;
    if (error && error_size) snprintf(error, error_size, "MP4 video is not supported on this platform");
    return NULL;
}

void rr_mp4_close(RRMP4 *clip)
{
    (void)clip;
}

const RRMP4Info *rr_mp4_info(const RRMP4 *clip)
{
    (void)clip;
    return NULL;
}

const uint32_t *rr_mp4_picture(const RRMP4 *clip)
{
    (void)clip;
    return NULL;
}

uint64_t rr_mp4_picture_us(const RRMP4 *clip)
{
    (void)clip;
    return 0;
}

bool rr_mp4_decode_at(RRMP4 *clip, uint64_t at_us, char *error, size_t error_size)
{
    (void)clip;
    (void)at_us;
    if (error && error_size) snprintf(error, error_size, "MP4 video is not supported on this platform");
    return false;
}

bool rr_mp4_audio_format(RRMP4 *clip, RRSoundFormat *format, size_t *bytes, char *error, size_t error_size)
{
    (void)clip;
    (void)format;
    if (bytes) *bytes = 0;
    if (error && error_size) snprintf(error, error_size, "MP4 audio is not supported on this platform");
    return false;
}

void rr_mp4_audio_stream(RRMP4 *clip, uint8_t *pcm)
{
    (void)clip;
    (void)pcm;
}

size_t rr_mp4_audio_ready(const RRMP4 *clip, bool *done, bool *failed)
{
    (void)clip;
    if (done) *done = true;
    if (failed) *failed = true;
    return 0;
}

void rr_mp4_warm(const char *path)
{
    (void)path;
}

void rr_mp4_shutdown(void)
{
}

bool rr_mp4_audio(RRMP4 *clip, RRSoundFormat *format, uint8_t **pcm, size_t *bytes, char *error, size_t error_size)
{
    (void)clip;
    (void)format;
    if (pcm) *pcm = NULL;
    if (bytes) *bytes = 0;
    if (error && error_size) snprintf(error, error_size, "MP4 audio is not supported on this platform");
    return false;
}
