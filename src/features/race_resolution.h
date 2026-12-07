#ifndef RR95_RACE_RESOLUTION_H
#define RR95_RACE_RESOLUTION_H

#include <stdbool.h>
#include <rr95/settings.h>

typedef enum RRRaceResolution {
    RR_RACE_480P, RR_RACE_540P, RR_RACE_720P, RR_RACE_1080P, RR_RACE_HEIGHTS
} RRRaceResolution;

bool rr95_race_resolution_startup(RRSettings *settings);
bool rr95_race_resolution_enabled(void);
RRRaceResolution rr95_race_resolution_choice(void);
bool rr95_race_resolution_select(RRRaceResolution value);
void rr95_race_resolution_begin(bool full_high_res);

#endif
