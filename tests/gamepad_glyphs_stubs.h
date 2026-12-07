#ifndef RR95_TEST_GAMEPAD_GLYPHS_STUBS_H
#define RR95_TEST_GAMEPAD_GLYPHS_STUBS_H

#include "../src/features/gamepad_glyphs.h"

bool rr95_gamepad_glyphs_busy(void) { return false; }
void rr95_gamepad_glyphs_prepare(int screen) { (void)screen; }
int rr95_gamepad_glyphs_begin(struct MenuControl *control) { (void)control; return 0; }
int rr95_gamepad_glyphs_defaults(struct MenuControl *control) { (void)control; return 0; }
int rr95_gamepad_glyphs_message(struct MenuControl *control, unsigned message, uintptr_t key, intptr_t param)
{ (void)control; (void)message; (void)key; (void)param; return 0; }
int rr95_gamepad_glyphs_draw(void *window, void *dc, uint32_t color)
{ (void)window; (void)dc; (void)color; return 0; }

#endif
