#ifndef RR95_TEST_TAUNT_STUBS_H
#define RR95_TEST_TAUNT_STUBS_H

#include "../src/features/taunt.h"
uint32_t rr95_taunt_poll(uint32_t input) { return input; }
void rr95_taunt_player(struct Racer *bike, uint32_t input) { (void)bike; (void)input; }
void rr95_taunt_prepare(int screen) { (void)screen; }
char *rr95_taunt_text(uint32_t id) { (void)id; return NULL; }
int rr95_taunt_draw(void *window, void *dc, uint32_t color) { (void)window; (void)dc; (void)color; return 0; }
int rr95_taunt_message(struct MenuControl *control, unsigned message, uintptr_t key, intptr_t param)
{ (void)control; (void)message; (void)key; (void)param; return 0; }
bool rr95_taunt_busy(void) { return false; }

#endif
