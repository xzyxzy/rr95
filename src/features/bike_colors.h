#ifndef RR95_BIKE_COLORS_H
#define RR95_BIKE_COLORS_H

#include <stdbool.h>
#include <stdint.h>
#include "rr95/settings.h"

typedef enum RRBikeColors {
    RR_BIKE_COLORS_ORIGINAL, RR_BIKE_COLORS_FIXED, RR_BIKE_COLORS_SATURN, RR_BIKE_COLORS_COUNT
} RRBikeColors;

typedef enum RRBikeColorsText {
    RR_BIKE_COLORS_ROW, RR_BIKE_COLORS_HELP, RR_BIKE_COLORS_ERROR, RR_BIKE_COLORS_NAME
} RRBikeColorsText;

extern const uint8_t rr95_saturn_bike_colors[15][256];

bool rr95_bike_colors_startup(RRSettings *settings);
bool rr95_bike_colors_available(void);
bool rr95_bike_colors_rows(RRBikeColors choice, uint8_t out[15][256]);
RRBikeColors rr95_bike_colors_choice(void);
bool rr95_bike_colors_select(RRBikeColors choice);
char *rr95_bike_colors_text(RRBikeColorsText text, RRBikeColors choice);

#endif
