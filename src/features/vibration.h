#ifndef RR95_VIBRATION_H
#define RR95_VIBRATION_H

#include "rr95/settings.h"
#include "rr95/pad.h"
#include "../compat/vibration_bridge.h"

bool rr95_vibration_startup(RRSettings *settings);
void rr95_vibration_shutdown(void);
bool rr95_vibration_enabled(void);
bool rr95_vibration_select(bool value);
void rr95_vibration_focus(bool focused);
void rr95_vibration_pump(const RRPadState *pad);
void rr95_vibration_stop(void);
void rr95_vibration_prepare(int screen);
void rr95_vibration_navigation(int screen);
char *rr95_vibration_text(uint32_t id);

#endif
