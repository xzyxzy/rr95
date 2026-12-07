#ifndef RR95_DRAW_DISTANCE_H
#define RR95_DRAW_DISTANCE_H

#include "rr95/settings.h"

typedef enum RRDrawDistance {
    RR_DRAW_NORMAL, RR_DRAW_HIGH, RR_DRAW_VERY_HIGH, RR_DRAW_DISTANCE_COUNT
} RRDrawDistance;

bool rr95_draw_distance_startup(RRSettings *settings);
RRDrawDistance rr95_draw_distance_choice(void);
bool rr95_draw_distance_select(RRDrawDistance value);

#endif
