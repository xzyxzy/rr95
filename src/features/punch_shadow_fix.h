#ifndef RR95_PUNCH_SHADOW_FIX_H
#define RR95_PUNCH_SHADOW_FIX_H

#include "rr95/settings.h"
#include <stdbool.h>

bool rr95_punch_shadow_fix_startup(RRSettings *settings);
bool rr95_punch_shadow_fix_enabled(void);
bool rr95_punch_shadow_fix(unsigned char *pixels, unsigned char *width, unsigned char *height);

#endif
