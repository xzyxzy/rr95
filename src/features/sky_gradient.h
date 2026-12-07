#ifndef RR95_SKY_GRADIENT_H
#define RR95_SKY_GRADIENT_H

#include <stdbool.h>
#include <stdint.h>
#include "rr95/renderer.h"
#include "rr95/settings.h"

typedef enum RRSkyStyle { RR_SKY_FLAT, RR_SKY_SATURN, RR_SKY_STYLE_COUNT } RRSkyStyle;

enum { RR_SKY_INDEX = 3 };

bool rr95_sky_style_startup(RRSettings *settings);
RRSkyStyle rr95_sky_style_choice(void);
bool rr95_sky_style_available(RRSkyStyle style);
bool rr95_sky_style_select(RRSkyStyle style);
const char *rr95_sky_style_word(RRSkyStyle style);
bool rr95_sky_gradient_for(const char *horizon_path, uint32_t depth, RRRaceSkyGradient *out);
uint32_t rr95_sky_gradient_depth(const unsigned char *pixels, int width, int height, uint8_t index);

#endif
