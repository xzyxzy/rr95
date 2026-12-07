#ifndef RR95_SKY_LAYER_H
#define RR95_SKY_LAYER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <rr95/renderer.h>

#include "wide_layout.h"

enum { RR_SKY_MAX_WIDTH = 4096, RR_SKY_MAX_ROWS = 1024, RR_SKY_ART_PAD = 1, RR_SKY_ART_LIMIT = 64, RR_SKY_ART_MAX = 256 };

typedef struct RRSkyRect {
    float x, y, width, height;
} RRSkyRect;

typedef struct RRSkyQuad {
    RRSkyRect source;
    RRLayoutRect target;
} RRSkyQuad;

bool rr_sky_valid(const RRRaceSky *sky, uint32_t frame_width, uint32_t frame_height);

RRColor rr_sky_gradient_color(const RRRaceSkyGradient *gradient, RRColor live, uint32_t row);

uint64_t rr_sky_gradient_key(const RRRaceSkyGradient *gradient);

uint32_t rr_sky_horizon_column(int32_t pan, uint32_t horizon_width, uint32_t column);

uint32_t rr_sky_horizon_repeats(uint32_t band_width, uint32_t horizon_width);

void rr_sky_horizon_pixels(const RRRaceSky *sky, const RRColor *palette, uint32_t repeats, uint32_t *opaque,
                           uint32_t *cutout);

bool rr_sky_art_pixels(const RRRaceSkyArt *art, bool flip, uint32_t *out);

uint32_t rr_sky_foreground(const uint8_t *frame, int32_t frame_pitch, const uint32_t *xrgb, uint32_t xrgb_pitch,
                           const uint8_t *written, uint32_t written_pitch, uint32_t width, uint32_t rows,
                           uint32_t *out);

/* A twin pixel the sky pass or its clouds wrote last, which the full-color sky may replace. */
bool rr_sky_tagged(uint32_t twin);

/*
 * rr_sky_foreground for a frame shown from its twin: out is 0 where the twin's tag says sky and the
 * opaque xrgb pixel everywhere else. Returns the number of sky pixels.
 */
uint32_t rr_sky_foreground_twin(const uint32_t *twin, int32_t twin_pitch, const uint32_t *xrgb, uint32_t xrgb_pitch,
                                uint32_t width, uint32_t rows, uint32_t *out);

RRSkyRect rr_sky_cloud_rect(const RRRaceSkyCloud *cloud, const RRRaceSkyArt *art, RRSkyRect frame, float sx,
                            float sy);

bool rr_sky_clip(RRSkyRect target, RRSkyRect source, RRLayoutRect box, RRSkyQuad *out);

uint64_t rr_sky_palette_key(const RRColor *palette);

uint32_t rr_sky_compose(const RRRaceSky *sky, const RRColor *palette, const uint32_t *const *art, const uint8_t *frame,
                        int32_t frame_pitch, uint32_t *xrgb, uint32_t xrgb_pitch, uint32_t *scratch);

/*
 * rr_sky_compose for a frame shown from its twin: the sky replaces exactly the pixels tagged sky. A
 * check, when given, counts the cloud pixels drawn and those blended with less than full cover.
 */
uint32_t rr_sky_compose_twin(const RRRaceSky *sky, const RRColor *palette, const uint32_t *const *art,
                             const uint32_t *twin, int32_t twin_pitch, uint32_t *xrgb, uint32_t xrgb_pitch,
                             uint32_t *scratch, RRTwinCheck *check);

/*
 * The frame check's view of a sky composed by tag. before and after are the band's xrgb pixels around
 * rr_sky_compose_twin. Counts sky pixels, pixels changed outside them, and, when sky->written is kept
 * and frame is given, the pixels the palette-index rule would have decided the other way (scratch holds
 * width * rows words).
 */
void rr_sky_check_tags(const RRRaceSky *sky, const uint8_t *frame, int32_t frame_pitch, const uint32_t *twin,
                       int32_t twin_pitch, const uint32_t *before, uint32_t before_pitch, const uint32_t *after,
                       uint32_t after_pitch, uint32_t *scratch, RRTwinCheck *check);

#endif
