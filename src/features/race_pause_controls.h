#ifndef RR95_RACE_PAUSE_CONTROLS_H
#define RR95_RACE_PAUSE_CONTROLS_H

#include <rr95/pad.h>
#include <rr95/platform.h>
#include <rr95/renderer.h>

void rr95_race_pause_startup(void);
void rr95_race_pause_shutdown(void);
void rr95_race_pause_focus(bool focused);
void rr95_race_pause_pad_focus(bool focused);
void rr95_race_pause_input(const RREvent *event);
void rr95_race_pause_layer(RRPresentation *presentation);
bool rr95_race_pause_pad(const RRPadState *pad, uint32_t *game, uint32_t *capture);

#endif
