#ifndef RR95_VIDEO_DECODER_H
#define RR95_VIDEO_DECODER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../audio/mixer.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RRVideoDecoder RRVideoDecoder;

/* format is the stream's BITMAPINFOHEADER bytes. Cinepak and 16, 24 and 32-bit
 * uncompressed frames are supported. */
RRVideoDecoder *rr_video_decoder_open(const uint8_t *format, uint32_t format_size, char *error, size_t error_size);
/* Frames must arrive in order. A frame that fails keeps the last good picture. */
bool rr_video_decoder_decode(RRVideoDecoder *decoder, const uint8_t *data, uint32_t size);
/* Top-down XRGB8888, width * height pixels. */
const uint32_t *rr_video_decoder_picture(const RRVideoDecoder *decoder);
uint32_t rr_video_decoder_width(const RRVideoDecoder *decoder);
uint32_t rr_video_decoder_height(const RRVideoDecoder *decoder);
const char *rr_video_decoder_describe(const RRVideoDecoder *decoder);
void rr_video_decoder_close(RRVideoDecoder *decoder);

/* format is the stream's WAVEFORMATEX bytes. PCM is copied and IMA ADPCM is
 * decoded to 16-bit PCM. The caller frees *out_pcm. */
bool rr_audio_decode_track(const uint8_t *format, uint32_t format_size, const uint8_t *data, size_t bytes,
                           RRSoundFormat *out_format, uint8_t **out_pcm, size_t *out_bytes,
                           char *error, size_t error_size);

#ifdef __cplusplus
}
#endif

#endif
