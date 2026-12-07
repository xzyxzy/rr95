#ifndef RR95_RACE_RESOLUTION_LIMITS_H
#define RR95_RACE_RESOLUTION_LIMITS_H

/* The high-res game's artwork and HUD use 480-line coordinates. Scale is in eighths. */
enum {
    RR_RACE_SCALE_ONE = 8, RR_RACE_SCALE_MAX = 18,
    RR_RACE_MAX_HEIGHT = 480 * RR_RACE_SCALE_MAX / RR_RACE_SCALE_ONE
};

#endif
