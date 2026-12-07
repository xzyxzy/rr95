#ifndef RR95_MENU_NAVIGATION_H
#define RR95_MENU_NAVIGATION_H

#include "rr95/settings.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct RRMenuRepeat {
    int direction;
    uint64_t due;
} RRMenuRepeat;

bool rr95_menu_nav_repeat_at(RRMenuRepeat *repeat, int direction, uint64_t now_ms);
bool rr95_menu_nav_startup(RRSettings *settings);
bool rr95_menu_nav_enabled(void);
int rr95_menu_nav_ring(void *controls, int count);
void rr95_menu_nav_screen(int screen, void *controls, int count);
int rr95_menu_nav_drop_at(unsigned message, uintptr_t key, intptr_t lparam, int cursor, uint64_t now_ms);
int rr95_menu_nav_drop(unsigned message, uintptr_t key, intptr_t lparam, int cursor);
void rr95_menu_nav_joy_tick_at(int *counter, int direction, int axis, uint64_t now_ms);
void rr95_menu_nav_joy_tick(int *counter, int direction, int axis);

#endif
