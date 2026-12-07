#ifndef RR95_VIDEO_IMA_ADPCM_H
#define RR95_VIDEO_IMA_ADPCM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Microsoft IMA ADPCM (wave format 0x0011): each block starts with one header
 * per channel, then four-byte groups of eight samples per channel in turn. */
uint32_t rr_ima_adpcm_block_samples(uint32_t block_align, uint32_t channels);
/* Decodes one block, which may be shorter than block_align at the end of a
 * track, into interleaved 16-bit samples. Returns the samples per channel. */
uint32_t rr_ima_adpcm_decode_block(const uint8_t *block, size_t bytes, uint32_t channels, int16_t *out);

#ifdef __cplusplus
}
#endif

#endif
