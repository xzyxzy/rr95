#ifndef RR95_SKIP_INTRO_CREDITS_H
#define RR95_SKIP_INTRO_CREDITS_H

#include "rr95/settings.h"
#include <stdbool.h>

bool rr95_skip_intro_startup(RRSettings *settings);
bool rr95_skip_intro_enabled(void);
bool rr95_skip_intro_select(bool enabled);

#endif
