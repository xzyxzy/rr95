#ifndef RR95_HAZE_LAYER_H
#define RR95_HAZE_LAYER_H

#include <stdbool.h>
#include <stdint.h>
#include <rr95/renderer.h>

void rr_haze_colors(const RRRaceHaze *haze, const RRColor *live, uint32_t out[RR_RACE_HAZE_STEPS][256]);

uint32_t rr_haze_apply(const RRRaceHaze *haze, const uint32_t colors[RR_RACE_HAZE_STEPS][256], const uint8_t *frame,
                       int32_t frame_pitch, uint32_t width, uint32_t height, uint32_t *xrgb, uint32_t xrgb_pitch);

/*
 * rr_haze_apply for a frame shown from its full-color twin, worked out on each pixel's own color: with
 * haze->low and haze->fraction, a pixel fades from level low to its step by its fraction; without them,
 * every pixel takes its step. Under check (smooth haze only), each hazed pixel is compared with the
 * 8-bit haze colors of its two levels (colors, and live for no level) blended the same way.
 */
uint32_t rr_haze_apply_twin(const RRRaceHaze *haze, const uint32_t colors[RR_RACE_HAZE_STEPS][256], const RRColor *live,
                            const uint8_t *frame, int32_t frame_pitch, const uint32_t *twin, int32_t twin_pitch,
                            uint32_t width, uint32_t height, uint32_t *xrgb, uint32_t xrgb_pitch, RRTwinCheck *check);

#endif
