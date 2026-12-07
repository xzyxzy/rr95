#ifndef RR95_GAMEPAD_GLYPHS_BRIDGE_H
#define RR95_GAMEPAD_GLYPHS_BRIDGE_H

#include <stdbool.h>
#include <stdint.h>

struct MenuControl;
int rr95_gamepad_glyphs_begin(struct MenuControl *control);
int rr95_gamepad_glyphs_defaults(struct MenuControl *control);
int rr95_gamepad_glyphs_message(struct MenuControl *control, unsigned message, uintptr_t key, intptr_t param);

#endif
