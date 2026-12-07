#ifndef RR95_PAD_CONTROLS_H
#define RR95_PAD_CONTROLS_H

#include "../shim/shim.h"

void rr95_pad_install_defaults(void);
ShimPadView rr95_pad_policy(const RRPadState *pad, uint32_t joystick_buttons);

#endif
