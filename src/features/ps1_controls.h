#ifndef RR95_PS1_CONTROLS_H
#define RR95_PS1_CONTROLS_H

#include <rr95/pad.h>
#include <rr95/settings.h>

struct MenuControl;
struct Racer;
bool rr95_ps1_controls_startup(RRSettings *settings);
void rr95_ps1_controls_shutdown(void);
bool rr95_ps1_controls_enabled(void);
uint8_t rr95_ps1_controls_accelerate_binding(void);
uint8_t rr95_ps1_controls_binding(int slot);
bool rr95_ps1_controls_set(bool value);
void rr95_ps1_controls_reset(void);
void rr95_ps1_controls_focus(bool focused);
uint32_t rr95_ps1_controls_map(const RRPadState *pad);
uint32_t rr95_ps1_controls_poll(uint32_t keyboard);
bool rr95_ps1_controls_drive(struct Racer *bike);
bool rr95_ps1_controls_repeat(uint32_t input);
bool rr95_ps1_controls_backhand(uint32_t input);
bool rr95_ps1_controls_pause_abort(void);
bool rr95_ps1_controls_policy(const RRPadState *pad, uint32_t *game, uint32_t *capture);
void rr95_ps1_controls_consume_pad(const RRPadState *pad);
void rr95_ps1_controls_prepare(int screen);
char *rr95_ps1_controls_text(uint32_t id);
bool rr95_ps1_controls_labels(void *dc, int row, int left, int top, int right, uint32_t color, const RRPadState *pad);
void rr95_ps1_controls_divider(struct MenuControl *control);

#endif
