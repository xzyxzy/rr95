#include "panel_input.h"
#include "../shim/shim.h"
#include <string.h>

static uintptr_t arrow(uintptr_t key)
{
    switch (key) {
    case VK_LEFT: case VK_NUMPAD4: return VK_LEFT;
    case VK_RIGHT: case VK_NUMPAD6: return VK_RIGHT;
    case VK_UP: case VK_NUMPAD8: return VK_UP;
    case VK_DOWN: case VK_NUMPAD2: return VK_DOWN;
    default: return 0;
    }
}

void panel_key_reset(PanelKeys *keys)
{
    keys->count = 0;
    keys->navigation = (RRMenuRepeat){0};
}

void panel_key_focus(PanelKeys *keys, bool focused)
{
    panel_key_reset(keys);
    keys->blocked = !focused;
}

static uintptr_t key_step(PanelKeys *keys, uint64_t now, bool repeats)
{
    if (keys->blocked) return 0;
    uintptr_t key = keys->count ? arrow(keys->held[keys->count - 1]) : 0;
    bool held = key && key == (uintptr_t)keys->navigation.direction;
    if ((!held || repeats) && rr95_menu_nav_repeat_at(&keys->navigation, (int)key, now)) {
        shim_trace("key panel: key %lu%s at %llu ms", (unsigned long)key, held ? " held" : " fresh",
                   (unsigned long long)now);
        return key;
    }
    return 0;
}

bool panel_key_event(PanelKeys *keys, unsigned message, uintptr_t *key, intptr_t lparam, uint64_t now)
{
    bool down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
    if ((!down && message != WM_KEYUP && message != WM_SYSKEYUP) || !arrow(*key)) return false;
    uintptr_t vk = *key;
    *key = 0;
    if (keys->blocked) return true;
    int at = 0;
    while (at < keys->count && keys->held[at] != vk) ++at;
    if (down) {
        /* Ignore OS repeats, including a key held before the panel opened. */
        if (at < keys->count || (lparam & ((intptr_t)1 << 30)) || keys->count == 8) return true;
        keys->held[keys->count++] = vk;
        keys->navigation = (RRMenuRepeat){0};
    } else if (at < keys->count) {
        memmove(keys->held + at, keys->held + at + 1, (size_t)(keys->count - at - 1) * sizeof keys->held[0]);
        --keys->count;
    }
    *key = key_step(keys, now, false);
    return true;
}

uintptr_t panel_key_poll(PanelKeys *keys, uint64_t now)
{
    return key_step(keys, now, true);
}

int panel_pad_direction(bool negative, bool positive, int axis)
{
    if (negative && !positive) return -1;
    if (positive && !negative) return 1;
    if (axis <= -PANEL_STICK_THRESHOLD) return -1;
    if (axis >= PANEL_STICK_THRESHOLD) return 1;
    return 0;
}

static int navigation(const PanelInput *input)
{
    const RRPadState *pad = &input->pad;
    if (!pad->connected) return 0;
    int dx = panel_pad_direction(pad->buttons & (1u << RR_PAD_DPAD_LEFT),
                                 pad->buttons & (1u << RR_PAD_DPAD_RIGHT), pad->axes[RR_PAD_LEFT_X]);
    int dy = panel_pad_direction(pad->buttons & (1u << RR_PAD_DPAD_UP),
                                 pad->buttons & (1u << RR_PAD_DPAD_DOWN), pad->axes[RR_PAD_LEFT_Y]);
    return input->vertical_first ? (dy ? 2 * dy : dx) : (dx ? dx : 2 * dy);
}

static PanelPadStep sample(PanelInput *input, uint32_t before, uint64_t now, bool repeats)
{
    PanelPadStep step = {0};
    step.pressed = input->pad.connected ? input->pad.buttons & ~before : 0;
    int direction = navigation(input);
    step.repeated = direction && direction == input->navigation.direction;
    if ((!step.repeated || repeats) && rr95_menu_nav_repeat_at(&input->navigation, direction, now)) {
        if (direction == -1 || direction == 1) step.dx = direction;
        else step.dy = direction / 2;
    }
    if (step.dx || step.dy || step.pressed)
        shim_trace("pad panel: move %d,%d buttons %x%s at %llu ms", step.dx, step.dy, (unsigned)step.pressed,
                   step.repeated ? " held" : " fresh", (unsigned long long)now);
    return step;
}

void panel_input_start(PanelInput *input, const RRPadState *pad, uint64_t now, bool events, bool vertical_first)
{
    memset(input, 0, sizeof *input);
    input->pad = *pad;
    input->opened = now;
    input->events = events;
    input->vertical_first = vertical_first;
    /* Opening buttons are already held, not fresh presses. */
    rr95_menu_nav_repeat_at(&input->navigation, navigation(input), now);
}

PanelPadStep panel_input_event(PanelInput *input, const RREvent *event, const RRPadState *current, uint64_t now)
{
    PanelPadStep empty = {0};
    if (!input->events || event->type != RR_EVENT_PAD_INPUT || event->timestamp_ms < input->opened ||
        !current->connected || current->id != event->data.pad.id ||
        event->data.pad.index >= (unsigned)(event->data.pad.axis ? RR_PAD_AXIS_COUNT : RR_PAD_BUTTON_COUNT)) return empty;
    if (!input->pad.connected || input->pad.id != current->id) {
        input->pad = *current;
        input->pad.buttons = 0;
        memset(input->pad.axes, 0, sizeof input->pad.axes);
        input->navigation = (RRMenuRepeat){0};
    }
    uint32_t before = input->pad.buttons;
    input->pad.type = current->type;
    if (event->data.pad.axis) input->pad.axes[event->data.pad.index] = event->data.pad.value;
    else if (event->data.pad.value) input->pad.buttons |= 1u << event->data.pad.index;
    else input->pad.buttons &= ~(1u << event->data.pad.index);
    return sample(input, before, now, false);
}

PanelPadStep panel_input_poll(PanelInput *input, const RRPadState *current, uint64_t now)
{
    if (input->pad.id != current->id || input->pad.connected != current->connected) {
        panel_input_start(input, current, now, input->events, input->vertical_first);
        return (PanelPadStep){0};
    }
    uint32_t before = input->pad.buttons;
    if (input->events && current->connected) {
        /* Poll metadata without replacing the ordered input with the queue's final state. */
        RRPadState ordered = input->pad;
        input->pad = *current;
        input->pad.buttons = ordered.buttons;
        memcpy(input->pad.axes, ordered.axes, sizeof ordered.axes);
    } else input->pad = *current;
    return sample(input, before, now, true);
}
