#ifndef RR95_VIBRATION_BRIDGE_H
#define RR95_VIBRATION_BRIDGE_H

#include <stdbool.h>
#include <stdint.h>

void rr95_vibration_stop(void);
void rr95_vibration_contact(void *bike, uint16_t strength, uint32_t milliseconds);
void rr95_vibration_collision(void *bike, int damage, int reason, uint32_t kind);
void rr95_vibration_combat(void *attacker, void *victim);
void rr95_vibration_surface(void *bike, int surface);
void rr95_vibration_rebind(bool capturing);

#endif
