#ifndef RR95_FULL_COLOR_SKY_H
#define RR95_FULL_COLOR_SKY_H

#include <stdbool.h>
#include <stdint.h>
#include "rr95/renderer.h"
#include "rr95/settings.h"

typedef enum RRSkyFilter { RR_SKY_FILTER_SMOOTH, RR_SKY_FILTER_CRISP, RR_SKY_FILTER_COUNT } RRSkyFilter;

typedef struct RRSkyBand {
    const void *surface;
    const uint8_t *bits;
    long pitch;
    int x, y, width, rows;
    int pan;
    bool by_tag;
} RRSkyBand;

bool rr95_sky_startup(RRSettings *settings);
bool rr95_sky_enabled(void);
bool rr95_sky_filter_startup(RRSettings *settings);
RRSkyFilter rr95_sky_filter_choice(void);
bool rr95_sky_filter_select(RRSkyFilter choice);
const char *rr95_sky_filter_word(RRSkyFilter choice);
void rr95_sky_reset(void);
void rr95_sky_set_gradient(const RRRaceSkyGradient *value);
const RRRaceSkyGradient *rr95_sky_current_gradient(void);
void rr95_sky_horizon(const uint8_t *pixels, int width, int height, const short *skyline, int limit);
bool rr95_sky_ready(void);
bool rr95_sky_record(const RRSkyBand *band, const RRRaceSkyCloud *clouds, int count, const RRRaceSkyArt *art,
                     int art_count, uint64_t art_generation);
const RRRaceSky *rr95_sky_presented(const void *surface, RRColor tint);

#endif
