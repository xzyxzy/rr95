#include "symmetric_steering.h"
#include "../settings/feature_flags.h"

enum { STEER_LEFT_CONTROL = 2, STEER_RIGHT_CONTROL = 9, AXIS_UNIT = 800, FULL_STEER = 32, AXIS_HALF = 0x7fff };

static bool enabled = true;

bool rr95_symmetric_steering_startup(RRSettings *settings)
{
    enabled = true;
    return rr_feature_flag_load_default(settings, "RR95SymmetricSteering", true, &enabled);
}

bool rr95_symmetric_steering_enabled(void) { return enabled; }

int rr95_symmetric_steering_value(int control, int value)
{
    if (!enabled) return value;
    if (control == STEER_LEFT_CONTROL) return value < FULL_STEER * AXIS_UNIT ? value : FULL_STEER * AXIS_UNIT;
    if (control != STEER_RIGHT_CONTROL) return value;
    int steer = FULL_STEER - (AXIS_HALF - value) / AXIS_UNIT;
    if (steer < 0) steer = 0;
    if (steer > FULL_STEER) steer = FULL_STEER;
    return steer * AXIS_UNIT;
}
