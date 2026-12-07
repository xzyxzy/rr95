#ifndef RR95_KEYMAP_H
#define RR95_KEYMAP_H

#include <stdint.h>
#include "rr95/keycodes.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Win32 virtual key for a physical key, or 0 when it has none. */
uint8_t rr_key_to_vk(RRKey key);
/* PC set 1 scan code; bit 8 marks an extended (E0) key. 0 when unknown. */
uint16_t rr_key_to_scancode(RRKey key);
/* Builds the legacy 256-byte virtual-key array: 0x80 down, 0x01 toggled. */
void rr_keyboard_to_vk_state(const RRKeyboardState *state, uint8_t vk_state[256]);

#ifdef __cplusplus
}
#endif

#endif
