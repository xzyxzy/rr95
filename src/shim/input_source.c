#include "input_source.h"

#include <stdint.h>

#include "pad_map.h"

enum { SOURCE_NONE, SOURCE_KEYBOARD, SOURCE_CONTROLLER };

static int source;
static bool connected;
static uint32_t device, previous_buttons;
/* A poll can see a movement before its queued SDL event is delivered. */
static int polled_axes[RR_PAD_AXIS_COUNT], event_axes[RR_PAD_AXIS_COUNT];

void rr_input_source_reset(void)
{
    source = SOURCE_NONE;
    connected = false;
    device = previous_buttons = 0;
}

static bool axis_engaged(int *previous, unsigned axis, int value)
{
    if (axis >= RR_PAD_AXIS_COUNT) return false;
    int direction;
    if (axis >= RR_PAD_LEFT_TRIGGER) {
        direction = value > RR_PAD_TRIGGER_PRESSED;
    } else {
        int deadzone = axis >= RR_PAD_RIGHT_X ? RR_PAD_RIGHT_DEADZONE : RR_PAD_LEFT_DEADZONE;
        direction = (value > deadzone) - (value < -deadzone);
    }
    bool engaged = direction && direction != previous[axis];
    previous[axis] = direction;
    return engaged;
}

void rr_input_source_event(const RREvent *event)
{
    if (!event) return;
    switch (event->type) {
    case RR_EVENT_KEY_DOWN:
        if (!event->data.key.repeat && !event->data.key.from_pad) source = SOURCE_KEYBOARD;
        break;
    case RR_EVENT_MOUSE_DOWN:
    case RR_EVENT_MOUSE_WHEEL:
        source = SOURCE_KEYBOARD;
        break;
    case RR_EVENT_PAD_INPUT:
        if (!connected || event->data.pad.id != device) break;
        if (event->data.pad.axis ? axis_engaged(event_axes, event->data.pad.index, event->data.pad.value) : event->data.pad.value != 0)
            source = SOURCE_CONTROLLER;
        break;
    default:
        break;
    }
}

void rr_input_source_pad(const RRPadState *pad)
{
    if (!pad || !pad->connected) {
        connected = false;
        return;
    }
    bool new_pad = !connected || pad->id != device;
    bool pressed = (pad->buttons & ~previous_buttons) != 0;
    for (unsigned axis = 0; axis < RR_PAD_AXIS_COUNT; ++axis) {
        if (axis_engaged(polled_axes, axis, pad->axes[axis])) pressed = true;
        if (new_pad) event_axes[axis] = polled_axes[axis];
    }
    if (new_pad) {
        if (source == SOURCE_CONTROLLER) source = SOURCE_NONE;
    } else if (pressed) {
        source = SOURCE_CONTROLLER;
    }
    connected = true;
    device = pad->id;
    previous_buttons = pad->buttons;
}

bool rr_input_source_controller(void)
{
    return connected && source != SOURCE_KEYBOARD;
}

uint32_t rr_input_source_active_pad(void)
{
    return connected && source == SOURCE_CONTROLLER ? device : 0;
}
