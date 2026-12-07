#ifndef RR95_FORK_COP_FIX_H
#define RR95_FORK_COP_FIX_H

#include "rr95/settings.h"
#include <stdbool.h>

bool rr95_fork_cop_fix_startup(RRSettings *settings);
bool rr95_fork_cop_fix_enabled(void);
int rr95_fork_cop_fix_x(int center, int road_x);

#endif
