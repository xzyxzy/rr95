#ifndef RR95_TEST_VIBRATION_STUBS_H
#define RR95_TEST_VIBRATION_STUBS_H

#include "../src/features/vibration.h"
#include "cd_player_stubs.h"
#include "taunt_stubs.h"
void rr95_vibration_prepare(int screen) { (void)screen; }
void rr95_vibration_navigation(int screen) { (void)screen; }
char *rr95_vibration_text(uint32_t id) { (void)id; return NULL; }
void rr95_vibration_stop(void) {}
void rr95_vibration_combat(void *attacker, void *victim) { (void)attacker; (void)victim; }
void rr95_vibration_surface(void *bike, int surface) { (void)bike; (void)surface; }

#endif
