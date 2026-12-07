#ifndef RR95_BIKE_SHADOWS_H
#define RR95_BIKE_SHADOWS_H

#include <stdbool.h>
#include <stdint.h>
#include "rr95/settings.h"

typedef enum RRBikeShadows { RR_BIKE_SHADOWS_SOLID, RR_BIKE_SHADOWS_3DO, RR_BIKE_SHADOWS_COUNT } RRBikeShadows;

enum { RR_BIKE_SHADOW_COP = 223, RR_BIKE_SHADOW_RIDER = 224, RR_BIKE_SHADOW_SKY = 3 };

bool rr95_bike_shadows_startup(RRSettings *settings);
RRBikeShadows rr95_bike_shadows_choice(void);
bool rr95_bike_shadows_select(RRBikeShadows choice);
const char *rr95_bike_shadows_word(RRBikeShadows choice);
void rr95_bike_shadows_table(const uint8_t palette[1024], uint8_t table[256]);
const uint8_t *rr95_bike_shadows_for(bool skin, unsigned sprite, const uint8_t palette[1024]);

#endif
