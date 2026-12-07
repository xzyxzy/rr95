#ifndef RR95_WINDOW_MEMORY_H
#define RR95_WINDOW_MEMORY_H

#include <stdbool.h>
#include <rr95/settings.h>

bool rr95_window_memory_startup(RRSettings *settings);
void rr95_window_memory_tick(bool closing);

#endif
