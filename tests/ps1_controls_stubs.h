#ifndef RR95_TEST_PS1_CONTROLS_STUBS_H
#define RR95_TEST_PS1_CONTROLS_STUBS_H

#include "../src/features/ps1_controls.h"
#include "vibration_stubs.h"
bool rr95_ps1_controls_enabled(void) { return false; }
void rr95_ps1_controls_prepare(int screen) { (void)screen; }
void rr95_ps1_controls_divider(struct MenuControl *control) { (void)control; }
char *rr95_ps1_controls_text(uint32_t id)
{
    if (id == 0x7a000000u) return "Classic controls: Off";
    if (id == 0x7a000001u) return "Classic controls help";
    return NULL;
}
bool rr95_ps1_controls_labels(void *dc, int row, int left, int top, int right, uint32_t color, const RRPadState *pad)
{ (void)dc; (void)row; (void)left; (void)top; (void)right; (void)color; (void)pad; return false; }

#endif
