#ifndef RR95_FULL_COLOR_TWIN_H
#define RR95_FULL_COLOR_TWIN_H

#include <stdbool.h>
#include <stdint.h>
#include "rr95/settings.h"

bool rr95_twin_startup(RRSettings *settings, bool check);
bool rr95_twin_enabled(void);
bool rr95_twin_select(bool value);
uint8_t rr95_twin_source_tag(void *source);

#endif
