#ifndef RR95_RIDER_PAINT_H
#define RR95_RIDER_PAINT_H

#include <stdint.h>
#include "rider_livery.h"

typedef enum RRPaintStyle { RR_PAINT_TONAL, RR_PAINT_ACCENTS, RR_PAINT_WILD, RR_PAINT_STYLES } RRPaintStyle;

enum { RR_PAINT_NEUTRALS = 6 };

extern const uint32_t rr95_paint_neutrals[RR_PAINT_NEUTRALS];

uint32_t rr95_paint_next(uint32_t *seed);
uint32_t rr95_paint_chromatic(uint32_t *seed, float hue);
RRPaintStyle rr95_paint_pick(uint32_t *seed, RRLivery *out);

#endif
