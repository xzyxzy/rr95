#ifndef RR95_FRAME_LIMIT_H
#define RR95_FRAME_LIMIT_H

#include <stdbool.h>
#include <stdint.h>
#include "rr95/settings.h"

bool rr95_frame_limit_startup(RRSettings *settings);
uint32_t rr95_frame_limit_choice(void);
uint32_t rr95_frame_limit_physics(void);
uint32_t rr95_frame_limit_presentation(uint32_t override);
bool rr95_frame_limit_select(uint32_t frames_per_second);

#endif
