#include "../src/features/panel_input.h"
#include "../src/settings/feature_flags.h"
#include <stdio.h>
#include <windows.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
#define PAD(x) (1u << RR_PAD_##x)

static int failures;
void shim_log(const char *format, ...) { (void)format; }
void shim_trace(const char *format, ...) { (void)format; }

static PanelPadStep button(PanelInput *input, const RRPadState *current, RRPadButton index, bool down,
                           uint64_t timestamp, uint64_t now)
{
    RREvent event = {.type = RR_EVENT_PAD_INPUT, .timestamp_ms = timestamp};
    event.data.pad.id = current->id;
    event.data.pad.index = index;
    event.data.pad.value = down;
    return panel_input_event(input, &event, current, now);
}

static PanelPadStep axis(PanelInput *input, const RRPadState *current, RRPadAxis index, int value, uint64_t now)
{
    RREvent event = {.type = RR_EVENT_PAD_INPUT, .timestamp_ms = now};
    event.data.pad.id = current->id;
    event.data.pad.index = index;
    event.data.pad.value = (int16_t)value;
    event.data.pad.axis = true;
    return panel_input_event(input, &event, current, now);
}

static void ordered_taps(void)
{
    PanelInput input;
    RRPadState current = {.connected = true, .id = 7, .type = RR_PAD_TYPE_XBOX};
    panel_input_start(&input, &current, 1000, true, false);
    /* Polling sees only neutral after all three taps have already finished. */
    int moves = 0;
    for (int i = 0; i < 3; ++i) {
        PanelPadStep down = button(&input, &current, RR_PAD_DPAD_DOWN, true, 1010 + i * 2, 1100);
        CHECK(down.dy == 1 && !down.dx && !down.repeated);
        moves += down.dy;
        PanelPadStep up = button(&input, &current, RR_PAD_DPAD_DOWN, false, 1011 + i * 2, 1100);
        CHECK(!up.dx && !up.dy && !up.pressed);
    }
    CHECK(moves == 3);
    PanelPadStep poll = panel_input_poll(&input, &current, 1100);
    CHECK(!poll.dx && !poll.dy && !poll.pressed);
    for (int i = 0; i < 3; ++i) {
        CHECK(button(&input, &current, RR_PAD_SOUTH, true, 1110, 1110).pressed == PAD(SOUTH));
        CHECK(!button(&input, &current, RR_PAD_SOUTH, false, 1111, 1111).pressed);
    }
    for (int index = RR_PAD_EAST; index <= RR_PAD_BACK; ++index) {
        CHECK(button(&input, &current, (RRPadButton)index, true, 1120, 1120).pressed == (1u << index));
        CHECK(!button(&input, &current, (RRPadButton)index, false, 1121, 1121).pressed);
    }
    CHECK(!panel_input_poll(&input, &current, 1200).pressed);
}

static void repeat_pace(void)
{
    PanelInput input;
    RRPadState current = {.connected = true, .id = 7};
    panel_input_start(&input, &current, 1000, true, false);
    current.buttons = PAD(DPAD_DOWN);
    CHECK(button(&input, &current, RR_PAD_DPAD_DOWN, true, 1100, 1100).dy == 1);
    CHECK(!panel_input_poll(&input, &current, 1100).dy);
    CHECK(!panel_input_poll(&input, &current, 1349).dy);
    PanelPadStep repeat = panel_input_poll(&input, &current, 1350);
    CHECK(repeat.dy == 1 && repeat.repeated);
    CHECK(!panel_input_poll(&input, &current, 1419).dy);
    CHECK(panel_input_poll(&input, &current, 1420).dy == 1);
    CHECK(!panel_input_poll(&input, &current, 1420).dy);
    CHECK(panel_input_poll(&input, &current, 10000).dy == 1);
    CHECK(!panel_input_poll(&input, &current, 10000).dy);
    CHECK(!panel_input_poll(&input, &current, 10069).dy);
    CHECK(panel_input_poll(&input, &current, 10070).dy == 1);
    CHECK(!button(&input, &current, RR_PAD_DPAD_DOWN, false, 10071, 10071).dy);
    CHECK(button(&input, &current, RR_PAD_DPAD_UP, true, 10072, 10072).dy == -1);
    CHECK(!button(&input, &current, RR_PAD_DPAD_UP, false, 10073, 10073).dy);
    CHECK(button(&input, &current, RR_PAD_DPAD_DOWN, true, 10074, 10074).dy == 1);

    panel_input_start(&input, &(RRPadState){.connected = true, .id = 7}, 20000, true, false);
    CHECK(button(&input, &current, RR_PAD_DPAD_DOWN, true, 20000, 20000).dy == 1);
    int moves = 1;
    for (uint64_t t = 20010; t < 22000; t += 10) moves += panel_input_poll(&input, &current, t).dy;
    CHECK(moves == 26);
}

static void entry_and_devices(void)
{
    PanelInput input;
    RRPadState current = {.connected = true, .id = 7, .buttons = PAD(SOUTH) | PAD(DPAD_DOWN)};
    panel_input_start(&input, &current, 1000, true, false);
    PanelPadStep step = panel_input_poll(&input, &current, 1000);
    CHECK(!step.pressed && !step.dy);
    CHECK(!button(&input, &current, RR_PAD_SOUTH, true, 999, 1100).pressed);
    CHECK(!button(&input, &current, RR_PAD_DPAD_UP, true, 999, 1100).dy);
    CHECK(input.pad.buttons == current.buttons);
    RRPadState other = current;
    other.id = 8;
    RREvent event = {.type = RR_EVENT_PAD_INPUT, .timestamp_ms = 1100,
                     .data.pad = {.id = 8, .index = RR_PAD_DPAD_UP, .value = 1}};
    CHECK(!panel_input_event(&input, &event, &current, 1100).dy);
    event.data.pad.id = 7;
    event.data.pad.index = RR_PAD_BUTTON_COUNT;
    CHECK(!panel_input_event(&input, &event, &current, 1100).dy);
    event.data.pad.axis = true;
    event.data.pad.index = RR_PAD_AXIS_COUNT;
    CHECK(!panel_input_event(&input, &event, &current, 1100).dy);
    CHECK(!panel_input_poll(&input, &current, 1249).dy);
    CHECK(panel_input_poll(&input, &current, 1250).dy == 1);
    CHECK(!button(&input, &current, RR_PAD_SOUTH, false, 1260, 1260).pressed);
    CHECK(button(&input, &current, RR_PAD_SOUTH, true, 1261, 1261).pressed == PAD(SOUTH));

    step = panel_input_poll(&input, &(RRPadState){0}, 1300);
    CHECK(!step.dy && !step.pressed && !input.pad.connected);
    CHECK(!button(&input, &(RRPadState){0}, RR_PAD_DPAD_DOWN, true, 1301, 1301).dy);
    step = panel_input_poll(&input, &other, 1400);
    CHECK(!step.dy && !step.pressed && input.pad.id == 8);
    CHECK(!button(&input, &other, RR_PAD_DPAD_DOWN, false, 1401, 1401).dy);
    CHECK(button(&input, &other, RR_PAD_DPAD_DOWN, true, 1402, 1402).dy == 1);
    event.data.pad.axis = false;
    event.data.pad.id = 7;
    event.data.pad.index = RR_PAD_DPAD_DOWN;
    event.data.pad.value = 1;
    event.timestamp_ms = 1403;
    CHECK(!panel_input_event(&input, &event, &other, 1403).dy);
    CHECK(input.pad.id == 8);
}

static void sticks_and_priority(void)
{
    PanelInput input;
    RRPadState current = {.connected = true, .id = 7};
    panel_input_start(&input, &current, 1000, true, false);
    CHECK(!axis(&input, &current, RR_PAD_LEFT_X, 15999, 1100).dx);
    CHECK(axis(&input, &current, RR_PAD_LEFT_X, 16000, 1101).dx == 1);
    CHECK(axis(&input, &current, RR_PAD_LEFT_X, -16000, 1102).dx == -1);
    CHECK(button(&input, &current, RR_PAD_DPAD_RIGHT, true, 1103, 1103).dx == 1);
    CHECK(!axis(&input, &current, RR_PAD_LEFT_Y, 20000, 1104).dy);
    CHECK(button(&input, &current, RR_PAD_DPAD_RIGHT, false, 1105, 1105).dx == -1);
    CHECK(axis(&input, &current, RR_PAD_LEFT_X, 0, 1106).dy == 1);
    CHECK(!axis(&input, &current, RR_PAD_LEFT_Y, 0, 1107).dy);
    CHECK(!panel_input_poll(&input, &current, 1500).dy);

    panel_input_start(&input, &current, 2000, true, true);
    CHECK(axis(&input, &current, RR_PAD_LEFT_X, 20000, 2100).dx == 1);
    CHECK(button(&input, &current, RR_PAD_DPAD_DOWN, true, 2101, 2101).dy == 1);
    CHECK(!axis(&input, &current, RR_PAD_LEFT_X, -20000, 2102).dx);
    CHECK(button(&input, &current, RR_PAD_DPAD_DOWN, false, 2103, 2103).dx == -1);
}

static void poll_only(void)
{
    PanelInput input;
    RRPadState current = {.connected = true, .id = 7};
    panel_input_start(&input, &current, 1000, false, false);
    CHECK(!button(&input, &current, RR_PAD_DPAD_DOWN, true, 1100, 1100).dy);
    current.buttons = PAD(DPAD_DOWN) | PAD(SOUTH);
    PanelPadStep step = panel_input_poll(&input, &current, 1100);
    CHECK(step.dy == 1 && step.pressed == current.buttons && !step.repeated);
    step = panel_input_poll(&input, &current, 1101);
    CHECK(!step.dy && !step.pressed);
    CHECK(panel_input_poll(&input, &current, 1350).dy == 1);
    current.buttons = 0;
    CHECK(!panel_input_poll(&input, &current, 1351).dy);
    current.buttons = PAD(DPAD_DOWN);
    CHECK(panel_input_poll(&input, &current, 1352).dy == 1);
    current.buttons = PAD(DPAD_UP);
    CHECK(panel_input_poll(&input, &current, 1353).dy == -1);
}

static uintptr_t keyboard(PanelKeys *keys, unsigned message, uintptr_t vk, intptr_t lparam, uint64_t now)
{
    CHECK(panel_key_event(keys, message, &vk, lparam, now));
    return vk;
}

static void keyboard_pace(void)
{
    PanelKeys keys = {0};
    const intptr_t repeat = (intptr_t)1 << 30;
    CHECK(keyboard(&keys, WM_KEYDOWN, VK_RIGHT, 0, 1000) == VK_RIGHT);
    CHECK(!panel_key_poll(&keys, 1000));
    CHECK(!panel_key_poll(&keys, 1249));
    CHECK(panel_key_poll(&keys, 1250) == VK_RIGHT);
    CHECK(!panel_key_poll(&keys, 1319));
    CHECK(!keyboard(&keys, WM_KEYDOWN, VK_RIGHT, repeat, 1320));
    CHECK(panel_key_poll(&keys, 1320) == VK_RIGHT);
    CHECK(!panel_key_poll(&keys, 1320));
    CHECK(panel_key_poll(&keys, 10000) == VK_RIGHT);
    CHECK(!panel_key_poll(&keys, 10000));
    CHECK(!panel_key_poll(&keys, 10069));
    CHECK(panel_key_poll(&keys, 10070) == VK_RIGHT);
    CHECK(!keyboard(&keys, WM_KEYUP, VK_RIGHT, 0, 10071));
    CHECK(!panel_key_poll(&keys, 20000));
    for (int rate = 0; rate < 2; ++rate) {
        int steps = keyboard(&keys, WM_KEYDOWN, VK_DOWN, 0, 20000) == VK_DOWN;
        for (uint64_t t = 20010; t < 22000; t += 10) {
            if (rate) CHECK(!keyboard(&keys, WM_KEYDOWN, VK_DOWN, repeat, t));
            steps += panel_key_poll(&keys, t) == VK_DOWN;
        }
        CHECK(steps == 26);
        CHECK(!keyboard(&keys, WM_KEYUP, VK_DOWN, 0, 22000));
    }
    for (int i = 0; i < 3; ++i) {
        CHECK(keyboard(&keys, WM_KEYDOWN, VK_DOWN, 0, 23000) == VK_DOWN);
        CHECK(!keyboard(&keys, WM_KEYUP, VK_DOWN, 0, 23000));
    }
    CHECK(!panel_key_poll(&keys, 23000));
}

static void keyboard_edges(void)
{
    PanelKeys keys = {0};
    const intptr_t repeat = (intptr_t)1 << 30;
    CHECK(!keyboard(&keys, WM_KEYDOWN, VK_DOWN, repeat, 1000));
    CHECK(!panel_key_poll(&keys, 2000));
    CHECK(keyboard(&keys, WM_KEYDOWN, VK_RIGHT, 0, 2100) == VK_RIGHT);
    CHECK(keyboard(&keys, WM_KEYDOWN, VK_LEFT, 0, 2101) == VK_LEFT);
    CHECK(keyboard(&keys, WM_KEYUP, VK_LEFT, 0, 2102) == VK_RIGHT);
    CHECK(!panel_key_poll(&keys, 2351));
    CHECK(panel_key_poll(&keys, 2352) == VK_RIGHT);
    CHECK(keyboard(&keys, WM_SYSKEYDOWN, VK_UP, 0, 2353) == VK_UP);
    CHECK(!keyboard(&keys, WM_KEYUP, VK_RIGHT, 0, 2354));
    CHECK(!keyboard(&keys, WM_SYSKEYUP, VK_UP, 0, 2355));
    CHECK(keyboard(&keys, WM_KEYDOWN, VK_NUMPAD8, 0, 2400) == VK_UP);
    CHECK(keyboard(&keys, WM_KEYDOWN, VK_UP, 0, 2401) == VK_UP);
    CHECK(!keyboard(&keys, WM_KEYUP, VK_NUMPAD8, 0, 2402));
    CHECK(panel_key_poll(&keys, 2651) == VK_UP);
    CHECK(!keyboard(&keys, WM_KEYUP, VK_UP, 0, 2652));

    panel_key_focus(&keys, false);
    CHECK(!keyboard(&keys, WM_KEYDOWN, VK_DOWN, 0, 2700));
    CHECK(!panel_key_poll(&keys, 3000));
    panel_key_reset(&keys);
    CHECK(!keyboard(&keys, WM_KEYDOWN, VK_DOWN, 0, 3001));
    panel_key_focus(&keys, true);
    CHECK(!keyboard(&keys, WM_KEYDOWN, VK_DOWN, repeat, 3002));
    CHECK(keyboard(&keys, WM_KEYDOWN, VK_DOWN, 0, 3003) == VK_DOWN);
    panel_key_reset(&keys);
    CHECK(!panel_key_poll(&keys, 5000));

    uintptr_t vk = VK_RETURN;
    CHECK(!panel_key_event(&keys, WM_KEYDOWN, &vk, repeat, 5001) && vk == VK_RETURN);
    vk = VK_LEFT;
    CHECK(!panel_key_event(&keys, WM_CHAR, &vk, 0, 5002) && vk == VK_LEFT);
    static const uintptr_t arrows[] = {VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, VK_NUMPAD4, VK_NUMPAD6, VK_NUMPAD8, VK_NUMPAD2};
    for (int i = 0; i < 8; ++i) CHECK(keyboard(&keys, WM_KEYDOWN, arrows[i], 0, 6000 + i));
    CHECK(keys.count == 8);
    CHECK(!keyboard(&keys, WM_KEYDOWN, VK_LEFT, repeat, 6008) && keys.count == 8);
    for (int i = 0; i < 8; ++i) keyboard(&keys, WM_KEYUP, arrows[i], 0, 6010 + i);
    CHECK(!keys.count && !panel_key_poll(&keys, 7000));
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "panel-input-test.ini";
    remove(path);
    RRSettings *settings = NULL;
    CHECK(rr_settings_open(path, &settings) == RR_OK);
    CHECK(rr95_menu_nav_startup(settings));
    for (int enabled = 0; enabled < 2; ++enabled) {
        CHECK(rr_feature_flag_save(settings, "RR95MenuNavigation", enabled != 0));
        CHECK(rr95_menu_nav_startup(settings));
        ordered_taps();
        repeat_pace();
        entry_and_devices();
        sticks_and_priority();
        poll_only();
        keyboard_pace();
        keyboard_edges();
    }
    CHECK(rr_settings_close(settings) == RR_OK);
    remove(path);
    puts("Modal input: ordered pad taps, shared keyboard/pad repeats, fresh presses, entry, focus and device changes checked.");
    return failures ? 1 : 0;
}
