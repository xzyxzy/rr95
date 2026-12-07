#ifndef RR95_SYMMETRIC_STEERING_H
#define RR95_SYMMETRIC_STEERING_H

#include "rr95/settings.h"
#include <stdbool.h>

bool rr95_symmetric_steering_startup(RRSettings *settings);
bool rr95_symmetric_steering_enabled(void);
int rr95_symmetric_steering_value(int control, int value);

#endif
