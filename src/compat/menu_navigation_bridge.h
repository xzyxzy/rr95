#ifndef RR95_MENU_NAVIGATION_BRIDGE_H
#define RR95_MENU_NAVIGATION_BRIDGE_H

#include <stdint.h>

void rr95_menu_nav_screen(int screen, void *controls, int count);
int rr95_menu_nav_drop(unsigned message, uintptr_t key, intptr_t lparam, int cursor);
void rr95_menu_nav_joy_tick(int *counter, int direction, int axis);

#endif
