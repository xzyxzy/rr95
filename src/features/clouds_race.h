#ifndef RR95_CLOUDS_RACE_H
#define RR95_CLOUDS_RACE_H

#include <stdbool.h>
#include "rr95/renderer.h"
#include "rr95/settings.h"

bool rr95_clouds_race_startup(RRSettings *settings);
const RRRaceSky *rr95_clouds_race_sky(void);

#endif
