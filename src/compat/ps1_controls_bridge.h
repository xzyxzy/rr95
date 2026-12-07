#ifndef RR95_PS1_CONTROLS_BRIDGE_H
#define RR95_PS1_CONTROLS_BRIDGE_H

#include <stdbool.h>
#include <stdint.h>
struct Racer;
struct MenuControl;
void rr95_ps1_controls_divider(struct MenuControl *control);
bool rr95_ps1_controls_enabled(void);
uint32_t rr95_ps1_controls_poll(uint32_t keyboard);
bool rr95_ps1_controls_drive(struct Racer *bike);
bool rr95_ps1_controls_repeat(uint32_t input);
bool rr95_ps1_controls_backhand(uint32_t input);
bool rr95_ps1_controls_pause_abort(void);
void rr95_ps1_controls_reset(void);

#endif
