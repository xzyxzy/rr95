#ifndef RR95_RACE_PAUSE_BRIDGE_H
#define RR95_RACE_PAUSE_BRIDGE_H

#include <stdbool.h>
#include <stdint.h>
#include <windows.h>

bool rr95_race_pause_root(uintptr_t key);
void rr95_race_pause_keydown(uintptr_t key, intptr_t data);
bool rr95_race_pause_holds_message(void);
void rr95_race_pause_begin(int choice, const char *format);
void rr95_race_pause_end(void);
int rr95_race_pause_poll(void);
int rr95_race_pause_key(int choice, uintptr_t key);
bool rr95_race_pause_accelerate_press(uintptr_t key);
bool rr95_race_pause_legacy_pad(void);
bool rr95_race_pause_draw(void *dc, const RECT *rect, unsigned format, uint32_t color);

#endif
