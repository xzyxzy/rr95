#ifndef RR95_INPUT_SOURCE_H
#define RR95_INPUT_SOURCE_H

#include <stdbool.h>

#include "rr95/platform.h"

void rr_input_source_reset(void);
void rr_input_source_event(const RREvent *event);
void rr_input_source_pad(const RRPadState *pad);
bool rr_input_source_controller(void);
/* Unlike the default choice for prompts, this requires input from the selected pad. */
uint32_t rr_input_source_active_pad(void);

#endif
