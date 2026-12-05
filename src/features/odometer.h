#ifndef RR95_ODOMETER_H
#define RR95_ODOMETER_H

#include "rr95/settings.h"
#include <stdbool.h>

enum {
    RR_DISTANCE_TENTH_MILE = 33 << 8,
    RR_DISTANCE_TENTH_KM = 165 << 5
};

bool rr95_odometer_startup(RRSettings *settings);
bool rr95_odometer_remaining(void);
bool rr95_odometer_select_remaining(bool remaining);
int rr95_distance_remaining_tenths(int remaining, bool metric);
int rr95_distance_shown(int odometer, int remaining, int metric);
int rr95_distance_ridden_tenths(int draw_z, bool metric);
void rr95_distance_record(int draw_z, int metric);
int rr95_distance_ridden(void);

#endif
