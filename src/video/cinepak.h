#ifndef RR95_VIDEO_CINEPAK_H
#define RR95_VIDEO_CINEPAK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RRCinepak RRCinepak;

RRCinepak *rr_cinepak_create(uint32_t width, uint32_t height);
void rr_cinepak_destroy(RRCinepak *decoder);
/* Frames must arrive in order: inter frames and codebook updates build on the
 * previous frame. A damaged frame keeps whatever it decoded and returns false. */
bool rr_cinepak_decode(RRCinepak *decoder, const uint8_t *data, size_t size);
/* Top-down XRGB8888, width * height pixels. */
const uint32_t *rr_cinepak_picture(const RRCinepak *decoder);

#ifdef __cplusplus
}
#endif

#endif
