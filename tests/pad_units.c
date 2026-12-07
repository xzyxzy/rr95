#include <stdio.h>
#include <string.h>

#include "../src/shim/pad_map.h"

static int failures;

#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                         \
        }                                                                       \
    } while (0)

/* The game's own thresholds: PollJoystickAxis @ 0x0040f6d0 (menus and Configure Input) and
 * ProcessJoystickInput @ 0x0044f880 (races; analog actions use the narrower band). */
enum {
    MENU_LOW = 15000, MENU_HIGH = 45000,
    RACE_DIGITAL_LOW = 0x3fff, RACE_DIGITAL_HIGH = 0xbffd,
    RACE_ANALOG_LOW = 0x6fff, RACE_ANALOG_HIGH = 0x8fff
};

static RRPadState connected_pad(void)
{
    RRPadState pad;
    memset(&pad, 0, sizeof pad);
    pad.connected = true;
    pad.id = 7;
    return pad;
}

static void test_axis_range(void)
{
    CHECK(rr_joy_axis(-32768, 0) == 0);
    CHECK(rr_joy_axis(0, 0) == RR_JOY_AXIS_CENTER);
    CHECK(rr_joy_axis(32767, 0) == RR_JOY_AXIS_MAX);
    CHECK(rr_joy_axis(-1, 0) == RR_JOY_AXIS_CENTER);
    CHECK(rr_joy_axis(1, 0) == RR_JOY_AXIS_CENTER + 1);
    CHECK(rr_joy_axis(-40000, 0) == 0);
    CHECK(rr_joy_axis(40000, 0) == RR_JOY_AXIS_MAX);
    uint32_t last = 0;
    for (int value = -32768; value <= 32767; value += 7) {
        uint32_t axis = rr_joy_axis(value, 0);
        CHECK(axis >= last && axis <= RR_JOY_AXIS_MAX);
        last = axis;
    }
    CHECK(rr_joy_axis(RR_PAD_LEFT_DEADZONE - 1, RR_PAD_LEFT_DEADZONE) == RR_JOY_AXIS_CENTER);
    CHECK(rr_joy_axis(-(RR_PAD_LEFT_DEADZONE - 1), RR_PAD_LEFT_DEADZONE) == RR_JOY_AXIS_CENTER);
    CHECK(rr_joy_axis(RR_PAD_LEFT_DEADZONE, RR_PAD_LEFT_DEADZONE) > RR_JOY_AXIS_CENTER);
    CHECK(rr_joy_axis(-RR_PAD_LEFT_DEADZONE, RR_PAD_LEFT_DEADZONE) < RR_JOY_AXIS_CENTER);
}

static void test_game_thresholds(void)
{
    RRPadState pad = connected_pad();
    RRJoyReading reading;
    rr_joy_from_pad(&pad, true, &reading);
    CHECK(reading.x > MENU_LOW && reading.x < MENU_HIGH && reading.y > MENU_LOW && reading.y < MENU_HIGH);
    CHECK(reading.x > RACE_ANALOG_LOW && reading.x < RACE_ANALOG_HIGH);
    CHECK(reading.r > RACE_ANALOG_LOW && reading.r < RACE_ANALOG_HIGH);

    pad.axes[RR_PAD_LEFT_X] = RR_PAD_LEFT_DEADZONE - 1;
    rr_joy_from_pad(&pad, true, &reading);
    CHECK(reading.x == RR_JOY_AXIS_CENTER);
    pad.axes[RR_PAD_LEFT_X] = RR_PAD_LEFT_DEADZONE;
    rr_joy_from_pad(&pad, true, &reading);
    CHECK(reading.x >= RACE_ANALOG_HIGH);

    pad.axes[RR_PAD_LEFT_X] = 32767;
    pad.axes[RR_PAD_LEFT_Y] = -32768;
    rr_joy_from_pad(&pad, true, &reading);
    CHECK(reading.x > MENU_HIGH && reading.x >= RACE_DIGITAL_HIGH);
    CHECK((reading.x - 0x7fff) / 800 == 40);
    CHECK(reading.y < MENU_LOW && reading.y <= RACE_DIGITAL_LOW);
    pad.axes[RR_PAD_LEFT_X] = -32768;
    pad.axes[RR_PAD_LEFT_Y] = 32767;
    rr_joy_from_pad(&pad, true, &reading);
    CHECK(reading.x < MENU_LOW && reading.x <= RACE_ANALOG_LOW);
    CHECK(reading.y > MENU_HIGH);

    pad.axes[RR_PAD_LEFT_X] = 0;
    pad.axes[RR_PAD_LEFT_Y] = 0;
    pad.axes[RR_PAD_RIGHT_X] = 32767;
    pad.axes[RR_PAD_RIGHT_Y] = -32768;
    rr_joy_from_pad(&pad, true, &reading);
    CHECK(reading.z == RR_JOY_AXIS_MAX && reading.r == 0);
    CHECK(reading.u == RR_JOY_AXIS_CENTER && reading.v == RR_JOY_AXIS_CENTER);
}

static void test_triggers(void)
{
    RRPadState pad = connected_pad();
    pad.axes[RR_PAD_RIGHT_TRIGGER] = RR_PAD_TRIGGER_PRESSED;
    pad.axes[RR_PAD_LEFT_TRIGGER] = RR_PAD_TRIGGER_PRESSED;
    CHECK(rr_joy_buttons(&pad) == 0);
    pad.axes[RR_PAD_RIGHT_TRIGGER] = RR_PAD_TRIGGER_PRESSED + 1;
    CHECK(rr_joy_buttons(&pad) == RR_JOY_BIT(RR_JOY_RIGHT_TRIGGER));
    pad.axes[RR_PAD_LEFT_TRIGGER] = 32767;
    CHECK(rr_joy_buttons(&pad) == (RR_JOY_BIT(RR_JOY_RIGHT_TRIGGER) | RR_JOY_BIT(RR_JOY_LEFT_TRIGGER)));
    CHECK(RR_PAD_TRIGGER_PRESSED == 3854);

    RRJoyReading reading;
    rr_joy_from_pad(&pad, true, &reading);
    CHECK(reading.r == RR_JOY_AXIS_CENTER && reading.z == RR_JOY_AXIS_CENTER);
    CHECK(rr_pad_default_joystick[0] == RR_JOY_RIGHT_TRIGGER && rr_pad_default_joystick[1] == RR_JOY_LEFT_TRIGGER);
    CHECK(reading.buttons & (1u << (rr_pad_default_joystick[0] - 1)));
    CHECK(reading.buttons & (1u << (rr_pad_default_joystick[1] - 1)));
}

static void test_buttons_and_pov(void)
{
    static const struct { RRPadButton pad; uint32_t bit; } map[] = {
        {RR_PAD_SOUTH, 0x001}, {RR_PAD_EAST, 0x002}, {RR_PAD_WEST, 0x004}, {RR_PAD_NORTH, 0x008},
        {RR_PAD_LEFT_SHOULDER, 0x010}, {RR_PAD_RIGHT_SHOULDER, 0x020}, {RR_PAD_BACK, 0x100},
        {RR_PAD_START, 0x200}, {RR_PAD_LEFT_STICK, 0x400}, {RR_PAD_RIGHT_STICK, 0x800},
        {RR_PAD_GUIDE, 0}, {RR_PAD_DPAD_UP, 0}, {RR_PAD_DPAD_DOWN, 0}, {RR_PAD_DPAD_LEFT, 0},
        {RR_PAD_DPAD_RIGHT, 0},
    };
    RRPadState pad = connected_pad();
    uint32_t all = 0;
    for (size_t i = 0; i < sizeof map / sizeof map[0]; ++i) {
        pad.buttons = 1u << map[i].pad;
        CHECK(rr_joy_buttons(&pad) == map[i].bit);
        all |= 1u << map[i].pad;
    }
    pad.buttons = all;
    CHECK(rr_joy_buttons(&pad) == 0xf3f);

    pad.buttons = 0;
    CHECK(rr_joy_pov(&pad) == RR_JOY_POV_CENTERED);
    pad.buttons = 1u << RR_PAD_DPAD_UP;
    CHECK(rr_joy_pov(&pad) == 0);
    pad.buttons = 1u << RR_PAD_DPAD_RIGHT;
    CHECK(rr_joy_pov(&pad) == 9000);
    pad.buttons = 1u << RR_PAD_DPAD_DOWN;
    CHECK(rr_joy_pov(&pad) == 18000);
    pad.buttons = 1u << RR_PAD_DPAD_LEFT;
    CHECK(rr_joy_pov(&pad) == 27000);
    pad.buttons = 1u << RR_PAD_DPAD_UP | 1u << RR_PAD_DPAD_RIGHT;
    CHECK(rr_joy_pov(&pad) == 0);
    pad.buttons = 1u << RR_PAD_DPAD_RIGHT | 1u << RR_PAD_DPAD_DOWN;
    CHECK(rr_joy_pov(&pad) == 9000);
    pad.buttons = 1u << RR_PAD_DPAD_DOWN | 1u << RR_PAD_DPAD_LEFT;
    CHECK(rr_joy_pov(&pad) == 18000);
}

static void test_no_pad(void)
{
    RRPadState pad;
    memset(&pad, 0xff, sizeof pad);
    pad.connected = false;
    CHECK(rr_joy_buttons(&pad) == 0);
    CHECK(rr_joy_pov(&pad) == RR_JOY_POV_CENTERED);
    RRJoyReading reading;
    rr_joy_from_pad(&pad, false, &reading);
    CHECK(reading.buttons == 0 && reading.pov == RR_JOY_POV_CENTERED);
    CHECK(reading.x == RR_JOY_AXIS_CENTER && reading.y == RR_JOY_AXIS_CENTER);
    CHECK(reading.z == RR_JOY_AXIS_CENTER && reading.r == RR_JOY_AXIS_CENTER);
}

static void with_joystick(uint8_t controls[RR_CONTROL_BYTES], const uint8_t joystick[RR_CONTROL_SLOTS],
                          uint8_t key_seed)
{
    for (int slot = 0; slot < RR_CONTROL_SLOTS; ++slot) {
        controls[slot * 2] = joystick ? joystick[slot] : 0;
        controls[slot * 2 + 1] = (uint8_t)(key_seed + slot);
    }
}

static bool has_joystick(const uint8_t controls[RR_CONTROL_BYTES], const uint8_t joystick[RR_CONTROL_SLOTS],
                         uint8_t key_seed)
{
    for (int slot = 0; slot < RR_CONTROL_SLOTS; ++slot) {
        if (controls[slot * 2] != joystick[slot] || controls[slot * 2 + 1] != (uint8_t)(key_seed + slot)) {
            return false;
        }
    }
    return true;
}

static void test_default_bindings(void)
{
    static const uint8_t anniversary[RR_CONTROL_SLOTS] = {8, 7, 0x28, 5, 1, 3, 2, 4, 12, 0x26, 6};
    CHECK(!memcmp(rr_pad_default_joystick, anniversary, sizeof anniversary));
    static const uint8_t stock[RR_CONTROL_SLOTS] = {0x25, 0x27, 0x28, 0, 0, 1, 2, 0, 0, 0x26, 0};
    CHECK(!memcmp(rr_stock_default_joystick, stock, sizeof stock));

    uint8_t controls[RR_CONTROL_BYTES];
    with_joystick(controls, NULL, 0x80);
    CHECK(rr_pad_apply_default_bindings(controls));
    CHECK(has_joystick(controls, anniversary, 0x80));
    CHECK(!rr_pad_apply_default_bindings(controls));
    CHECK(has_joystick(controls, anniversary, 0x80));

    with_joystick(controls, stock, 0x10);
    CHECK(rr_pad_apply_default_bindings(controls));
    CHECK(has_joystick(controls, anniversary, 0x10));

    uint8_t remap[RR_CONTROL_SLOTS];
    memcpy(remap, anniversary, sizeof remap);
    remap[6] = 12;
    remap[8] = 2;
    with_joystick(controls, remap, 0x40);
    CHECK(!rr_pad_apply_default_bindings(controls));
    CHECK(has_joystick(controls, remap, 0x40));

    memcpy(remap, stock, sizeof remap);
    remap[4] = 4;
    with_joystick(controls, remap, 0x40);
    CHECK(!rr_pad_apply_default_bindings(controls));
    CHECK(has_joystick(controls, remap, 0x40));

    uint8_t one[RR_CONTROL_SLOTS] = {0};
    one[10] = 0x21;
    with_joystick(controls, one, 0x20);
    CHECK(!rr_pad_apply_default_bindings(controls));
    CHECK(has_joystick(controls, one, 0x20));

    static const uint8_t rrr_layout[RR_CONTROL_SLOTS] = {0x29, 0x2a, 0x28, 5, 4, 1, 2, 3, 10, 0x26, 6};
    with_joystick(controls, rrr_layout, 0x20);
    CHECK(!rr_pad_apply_default_bindings(controls));
    CHECK(has_joystick(controls, rrr_layout, 0x20));
}

int main(void)
{
    test_axis_range();
    test_game_thresholds();
    test_triggers();
    test_buttons_and_pov();
    test_no_pad();
    test_default_bindings();
    if (failures) {
        fprintf(stderr, "%d pad check(s) failed\n", failures);
        return 1;
    }
    puts("Pad axis ranges, game thresholds, triggers, buttons, POV and default bindings passed.");
    return 0;
}
