#ifndef RR95_TAUNT_H
#define RR95_TAUNT_H

#include <stdbool.h>
#include <stdint.h>
#include <rr95/pad.h>
#include <rr95/settings.h>
#include "../compat/taunt_bridge.h"

enum { RR95_TAUNT_INPUT = 0x8000, RR95_TAUNT_RANGE = 0xa00, RR95_TAUNT_HOLD_FRAMES = 6, RR95_TAUNT_LOOPS = 3,
       RR95_TAUNT_RIGHT_MIRROR = 1 };
typedef enum { RR95_TAUNT_KEYBOARD, RR95_TAUNT_STANDARD, RR95_TAUNT_CLASSIC, RR95_TAUNT_SLOTS } RRTauntSlot;

bool rr95_taunt_startup(RRSettings *settings);
void rr95_taunt_shutdown(void);
uint8_t rr95_taunt_binding(RRTauntSlot slot);
bool rr95_taunt_bind(RRTauntSlot slot, uint8_t code);
bool rr95_taunt_angers(void);
bool rr95_taunt_pad_held(const RRPadState *pad, uint8_t code);
bool rr95_taunt_start(struct Racer *bike, bool local);
bool rr95_taunt_side(const void *rider, bool *right);
bool rr95_taunt_busy(void);
void rr95_taunt_focus(bool focused);
void rr95_taunt_pad_focus(bool focused);
void rr95_taunt_pad(const RRPadState *pad);
void rr95_taunt_prepare(int screen);
char *rr95_taunt_text(uint32_t id);
int rr95_taunt_draw(void *window, void *dc, uint32_t color);

#endif
