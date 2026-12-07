#include "pad_map.h"

#include <string.h>

const uint8_t rr_pad_default_joystick[RR_CONTROL_SLOTS] = {
    RR_JOY_RIGHT_TRIGGER, RR_JOY_LEFT_TRIGGER, RR_JOY_STICK_LEFT, RR_JOY_LEFT_SHOULDER, RR_JOY_A, RR_JOY_X,
    RR_JOY_B, RR_JOY_Y, RR_JOY_RIGHT_STICK, RR_JOY_STICK_RIGHT, RR_JOY_RIGHT_SHOULDER,
};

const uint8_t rr_stock_default_joystick[RR_CONTROL_SLOTS] = {
    RR_JOY_STICK_UP, RR_JOY_STICK_DOWN, RR_JOY_STICK_LEFT, 0, 0, 1, 2, 0, 0, RR_JOY_STICK_RIGHT, 0,
};

uint32_t rr_joy_axis(int value, int deadzone)
{
    if (value > 32767) value = 32767;
    if (value < -32768) value = -32768;
    if (value < deadzone && value > -deadzone) {
        return RR_JOY_AXIS_CENTER;
    }
    if (value >= 0) {
        return (uint32_t)(RR_JOY_AXIS_CENTER + (value * 32768 + 16383) / 32767);
    }
    return (uint32_t)(RR_JOY_AXIS_CENTER + (value * 32767) / 32768);
}

static bool held(const RRPadState *pad, RRPadButton button)
{
    return (pad->buttons >> button) & 1u;
}

uint32_t rr_joy_buttons(const RRPadState *pad)
{
    static const struct { RRPadButton pad; int joy; } map[] = {
        {RR_PAD_SOUTH, RR_JOY_A}, {RR_PAD_EAST, RR_JOY_B}, {RR_PAD_WEST, RR_JOY_X},
        {RR_PAD_NORTH, RR_JOY_Y}, {RR_PAD_LEFT_SHOULDER, RR_JOY_LEFT_SHOULDER},
        {RR_PAD_RIGHT_SHOULDER, RR_JOY_RIGHT_SHOULDER}, {RR_PAD_BACK, RR_JOY_BACK},
        {RR_PAD_START, RR_JOY_START}, {RR_PAD_LEFT_STICK, RR_JOY_LEFT_STICK},
        {RR_PAD_RIGHT_STICK, RR_JOY_RIGHT_STICK},
    };
    if (!pad->connected) {
        return 0;
    }
    uint32_t bits = 0;
    for (size_t i = 0; i < sizeof map / sizeof map[0]; ++i) {
        if (held(pad, map[i].pad)) {
            bits |= RR_JOY_BIT(map[i].joy);
        }
    }
    if (pad->axes[RR_PAD_LEFT_TRIGGER] > RR_PAD_TRIGGER_PRESSED) bits |= RR_JOY_BIT(RR_JOY_LEFT_TRIGGER);
    if (pad->axes[RR_PAD_RIGHT_TRIGGER] > RR_PAD_TRIGGER_PRESSED) bits |= RR_JOY_BIT(RR_JOY_RIGHT_TRIGGER);
    return bits;
}

uint32_t rr_joy_pov(const RRPadState *pad)
{
    if (!pad->connected) return RR_JOY_POV_CENTERED;
    if (held(pad, RR_PAD_DPAD_UP)) return 0;
    if (held(pad, RR_PAD_DPAD_RIGHT)) return 9000;
    if (held(pad, RR_PAD_DPAD_DOWN)) return 18000;
    if (held(pad, RR_PAD_DPAD_LEFT)) return 27000;
    return RR_JOY_POV_CENTERED;
}

void rr_joy_from_pad(const RRPadState *pad, bool use_deadzone, RRJoyReading *out)
{
    int left = use_deadzone ? RR_PAD_LEFT_DEADZONE : 0;
    int right = use_deadzone ? RR_PAD_RIGHT_DEADZONE : 0;
    memset(out, 0, sizeof *out);
    out->u = out->v = RR_JOY_AXIS_CENTER;
    if (!pad->connected) {
        out->x = out->y = out->z = out->r = RR_JOY_AXIS_CENTER;
        out->pov = RR_JOY_POV_CENTERED;
        return;
    }
    out->x = rr_joy_axis(pad->axes[RR_PAD_LEFT_X], left);
    out->y = rr_joy_axis(pad->axes[RR_PAD_LEFT_Y], left);
    out->z = rr_joy_axis(pad->axes[RR_PAD_RIGHT_X], right);
    out->r = rr_joy_axis(pad->axes[RR_PAD_RIGHT_Y], right);
    out->buttons = rr_joy_buttons(pad);
    out->pov = rr_joy_pov(pad);
}

bool rr_pad_apply_default_bindings(uint8_t controls[RR_CONTROL_BYTES])
{
    bool unbound = true, stock = true, ours = true;
    for (int slot = 0; slot < RR_CONTROL_SLOTS; ++slot) {
        uint8_t joystick = controls[slot * 2];
        unbound = unbound && !joystick;
        stock = stock && joystick == rr_stock_default_joystick[slot];
        ours = ours && joystick == rr_pad_default_joystick[slot];
    }
    if (ours || (!unbound && !stock)) {
        return false;
    }
    for (int slot = 0; slot < RR_CONTROL_SLOTS; ++slot) {
        controls[slot * 2] = rr_pad_default_joystick[slot];
    }
    return true;
}
