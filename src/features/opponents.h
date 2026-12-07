#ifndef RR95_OPPONENTS_H
#define RR95_OPPONENTS_H

#include "rr95/settings.h"
#include <stdbool.h>

enum { RR95_MODE_THRASH = 1, RR95_MODE_BIG_GAME = 2 };

bool rr95_opponents_startup(RRSettings *settings);
bool rr95_opponents_enabled(void);
const char *rr95_opponents_original_reason(bool network, int game_mode);
int rr95_opponents_choice(void);
int rr95_opponents_start_choice(void);
bool rr95_opponents_select(int opponents);
bool rr95_opponents_select_start(int start);

#endif
