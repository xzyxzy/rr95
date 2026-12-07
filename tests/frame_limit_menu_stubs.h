#ifndef RR95_FRAME_LIMIT_MENU_STUBS_H
#define RR95_FRAME_LIMIT_MENU_STUBS_H

#include "../src/features/frame_limit.h"

static bool fail_frame_limit;
static uint32_t frame_choice = 120;
uint32_t rr95_frame_limit_choice(void) { return frame_choice; }
bool rr95_frame_limit_select(uint32_t value)
{
    if (fail_frame_limit) { fail_frame_limit = false; return false; }
    if (value != 30 && value != 60 && value != 120) return false;
    frame_choice = value;
    return true;
}

#endif
