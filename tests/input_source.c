#include "../src/shim/input_source.h"
#include "../src/shim/pad_map.h"

#include <stdio.h>

static int failures;
#define CHECK(condition) do { if (!(condition)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); } } while (0)

static RRPadState pad = {.connected = true, .id = 7, .type = RR_PAD_TYPE_XBOX};

static void key(RRKey value, bool repeat, bool from_pad)
{
    RREvent event = {.type = RR_EVENT_KEY_DOWN, .data.key = {.key = value, .repeat = repeat, .from_pad = from_pad}};
    rr_input_source_event(&event);
}

static void button(uint32_t id, unsigned index, int value)
{
    RREvent event = {.type = RR_EVENT_PAD_INPUT, .data.pad = {id, index, (int16_t)value, false}};
    rr_input_source_event(&event);
}

static void axis(unsigned index, int value)
{
    RREvent event = {.type = RR_EVENT_PAD_INPUT, .data.pad = {pad.id, index, (int16_t)value, true}};
    rr_input_source_event(&event);
}

static void mouse(RREventType type)
{
    RREvent event = {.type = type};
    rr_input_source_event(&event);
}

static void first_display(void)
{
    rr_input_source_reset();
    CHECK(!rr_input_source_controller());
    rr_input_source_pad(&pad);
    CHECK(rr_input_source_controller());
    key(RR_KEY_A, false, false);
    CHECK(!rr_input_source_controller());
}

static void pad_keys(void)
{
    rr_input_source_reset();
    rr_input_source_pad(&pad);
    key(RR_KEY_RETURN, false, false);
    button(pad.id, RR_PAD_EAST, 1);
    CHECK(rr_input_source_controller());
    key(RR_KEY_ESCAPE, false, true);
    CHECK(rr_input_source_controller());
    button(pad.id, RR_PAD_EAST, 0);
    CHECK(rr_input_source_controller());
    key(RR_KEY_ESCAPE, false, false);
    CHECK(!rr_input_source_controller());
    button(pad.id, RR_PAD_SOUTH, 1);
    CHECK(rr_input_source_controller());
    key(RR_KEY_DOWN, true, false);
    CHECK(rr_input_source_controller());
    button(pad.id + 1, RR_PAD_SOUTH, 1);
    key(RR_KEY_DOWN, false, false);
    button(pad.id + 1, RR_PAD_SOUTH, 1);
    CHECK(!rr_input_source_controller());
}

static void mouse_and_axes(void)
{
    rr_input_source_reset();
    rr_input_source_pad(&pad);
    mouse(RR_EVENT_MOUSE_MOVE);
    CHECK(rr_input_source_controller());
    mouse(RR_EVENT_MOUSE_DOWN);
    CHECK(!rr_input_source_controller());
    axis(RR_PAD_LEFT_X, RR_PAD_LEFT_DEADZONE);
    axis(RR_PAD_LEFT_TRIGGER, RR_PAD_TRIGGER_PRESSED);
    CHECK(!rr_input_source_controller());
    axis(RR_PAD_LEFT_Y, -RR_PAD_LEFT_DEADZONE - 1);
    CHECK(rr_input_source_controller());
    mouse(RR_EVENT_MOUSE_WHEEL);
    CHECK(!rr_input_source_controller());
    axis(RR_PAD_RIGHT_TRIGGER, RR_PAD_TRIGGER_PRESSED + 1);
    CHECK(rr_input_source_controller());
}

static void polled(void)
{
    rr_input_source_reset();
    RRPadState state = pad;
    state.buttons = 1u << RR_PAD_SOUTH;
    rr_input_source_pad(&state);
    key(RR_KEY_A, false, false);
    rr_input_source_pad(&state);
    CHECK(!rr_input_source_controller());
    state.buttons |= 1u << RR_PAD_EAST;
    rr_input_source_pad(&state);
    CHECK(rr_input_source_controller());
    key(RR_KEY_A, false, false);
    state.axes[RR_PAD_LEFT_X] = 20000;
    rr_input_source_pad(&state);
    CHECK(rr_input_source_controller());
    key(RR_KEY_A, false, false);
    rr_input_source_pad(&state);
    CHECK(!rr_input_source_controller());
    state.axes[RR_PAD_LEFT_X] = 0;
    rr_input_source_pad(&state);
    state.axes[RR_PAD_LEFT_X] = -20000;
    rr_input_source_pad(&state);
    CHECK(rr_input_source_controller());
    RRPadState gone = {0};
    rr_input_source_pad(&gone);
    CHECK(!rr_input_source_controller());
    rr_input_source_pad(&state);
    CHECK(rr_input_source_controller());
}

int main(void)
{
    first_display();
    pad_keys();
    mouse_and_axes();
    polled();
    if (!failures) puts("Input source: first display, pad keys, mouse, axes, polling and disconnect checked.");
    return failures ? 1 : 0;
}
