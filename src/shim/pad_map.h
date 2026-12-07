#ifndef RR95_PAD_MAP_H
#define RR95_PAD_MAP_H

#include <stdbool.h>
#include <stdint.h>

#include "rr95/pad.h"

enum {
    RR_JOY_AXIS_MAX = 65535,
    RR_JOY_AXIS_CENTER = 32767,
    RR_JOY_POV_CENTERED = 0xffff,
    RR_JOY_BUTTON_COUNT = 12,
    RR_PAD_LEFT_DEADZONE = 7849,
    RR_PAD_RIGHT_DEADZONE = 8689,
    RR_PAD_TRIGGER_PRESSED = 30 * 32767 / 255,
    RR_CONTROL_SLOTS = 11,
    RR_CONTROL_BYTES = RR_CONTROL_SLOTS * 2
};

/* The game's joystick button numbers (JOY_BUTTONn is bit n - 1), as the 30th Anniversary Edition presents a pad. */
enum {
    RR_JOY_A = 1,
    RR_JOY_B = 2,
    RR_JOY_X = 3,
    RR_JOY_Y = 4,
    RR_JOY_LEFT_SHOULDER = 5,
    RR_JOY_RIGHT_SHOULDER = 6,
    RR_JOY_LEFT_TRIGGER = 7,
    RR_JOY_RIGHT_TRIGGER = 8,
    RR_JOY_BACK = 9,
    RR_JOY_START = 10,
    RR_JOY_LEFT_STICK = 11,
    RR_JOY_RIGHT_STICK = 12
};

enum { RR_JOY_STICK_UP = 0x25, RR_JOY_STICK_RIGHT = 0x26, RR_JOY_STICK_DOWN = 0x27, RR_JOY_STICK_LEFT = 0x28 };

#define RR_JOY_BIT(button) (1u << ((button) - 1))

typedef struct RRJoyReading {
    uint32_t x, y, z, r, u, v;
    uint32_t buttons;
    uint32_t pov;
} RRJoyReading;

uint32_t rr_joy_axis(int value, int deadzone);
uint32_t rr_joy_buttons(const RRPadState *pad);
uint32_t rr_joy_pov(const RRPadState *pad);
void rr_joy_from_pad(const RRPadState *pad, bool use_deadzone, RRJoyReading *out);

extern const uint8_t rr_pad_default_joystick[RR_CONTROL_SLOTS];
extern const uint8_t rr_stock_default_joystick[RR_CONTROL_SLOTS];

/* Writes the pad layout into the joystick half of each {joystick, key} slot when every
 * joystick half is unbound or exactly the game's own joystick defaults; keys are kept. */
bool rr_pad_apply_default_bindings(uint8_t controls[RR_CONTROL_BYTES]);

#endif
