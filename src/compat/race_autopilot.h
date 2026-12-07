#ifndef RR95_RACE_AUTOPILOT_H
#define RR95_RACE_AUTOPILOT_H

#include <stdbool.h>

void rr95_autopilot_use_pad(bool enabled);
void rr95_autopilot_idle(bool enabled);
void rr95_autopilot_no_cops(bool enabled);
void rr95_autopilot_left(bool enabled);
void rr95_autopilot_step(void);

#endif
