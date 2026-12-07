#include "shim.h"

#include <stdio.h>
#include <string.h>
#include <mmsystem.h>

#include "input_source.h"
#include "pad_map.h"

enum { CAPTURE_TIMER_ID = 0x4a53 };

static CRITICAL_SECTION lock;
static INIT_ONCE lock_once = INIT_ONCE_STATIC_INIT;
static RRPadState pad;
static ShimPadView view = {0xffffffffu, 0xffffffffu};
static uint32_t announced_id;
static bool announced_none;

static struct {
    HWND hwnd;
    BOOL changed;
    bool active;
    bool have_last;
    uint32_t last_x, last_y, last_buttons, blocked_buttons;
    RRPadState input;
    uint64_t started_at;
} capture;

static void capture_sample(bool changed_only);

static BOOL CALLBACK init_lock(PINIT_ONCE once, PVOID parameter, PVOID *context)
{
    (void)once; (void)parameter; (void)context;
    InitializeCriticalSection(&lock);
    return TRUE;
}

static void enter(void)
{
    InitOnceExecuteOnce(&lock_once, init_lock, NULL, NULL);
    EnterCriticalSection(&lock);
}

static void announce(const RRPadState *now)
{
    if (now->connected && now->id != announced_id) {
        announced_id = now->id;
        announced_none = false;
        shim_log("joystick 0: game controller \"%s\" connected", now->name);
    } else if (!now->connected && announced_id) {
        announced_id = 0;
        announced_none = true;
        shim_log("joystick 0: game controller disconnected, reading as unplugged");
    } else if (!now->connected && !announced_none) {
        announced_none = true;
        shim_log("joystick 0: no game controller connected, reading as unplugged until one is");
    }
}

static void refresh(void)
{
    if (GetCurrentThreadId() != g_shim.main_thread || !g_shim.platform || !g_shim.platform_api ||
        !g_shim.platform_api->pad_state) {
        return;
    }
    RRPadState now;
    if (g_shim.platform_api->pad_state(g_shim.platform, &now) != RR_OK) {
        memset(&now, 0, sizeof now);
    }
    if (g_shim.pad_blocked) {
        now.buttons = 0;
        memset(now.axes, 0, sizeof now.axes);
    }
    ShimPadView next = {0xffffffffu, 0xffffffffu};
    rr_input_source_pad(&now);
    if (g_shim.pad_filter) g_shim.pad_filter(&now);
    if (g_shim.pad_hook) {
        next = g_shim.pad_hook(&now, rr_joy_buttons(&now));
    }
    enter();
    pad = now;
    view = next;
    LeaveCriticalSection(&lock);
    announce(&now);
}

static void snapshot(RRPadState *now, ShimPadView *seen)
{
    refresh();
    enter();
    *now = pad;
    *seen = view;
    LeaveCriticalSection(&lock);
}

bool shim_joystick_state(RRPadState *out)
{
    ShimPadView seen;
    snapshot(out, &seen);
    return out->connected;
}

static void run_pad_presses(void)
{
    if (!g_shim.set_pad_button || !g_shim.set_pad_axis || !g_shim.platform) {
        return;
    }
    uint64_t elapsed = g_shim.platform_api->ticks_ms(g_shim.platform) - g_shim.start_ms;
    for (int i = 0; i < g_shim.config.pad_press_count; ++i) {
        ShimPadPress *press = &g_shim.config.pad_presses[i];
        for (int edge = 0; edge < 2; ++edge) {
            bool start = edge == 0;
            bool due = start ? !press->sent && elapsed >= press->at_ms :
                press->sent && !press->released && elapsed >= (uint64_t)press->at_ms + press->hold_ms;
            if (!due) continue;
            if (start) press->sent = true;
            else press->released = true;
            RRStatus status = press->is_axis
                ? g_shim.set_pad_axis(g_shim.platform, (RRPadAxis)press->index, start ? press->value : 0)
                : g_shim.set_pad_button(g_shim.platform, (RRPadButton)press->index, start);
            shim_log("--pad: virtual pad %s %d %s%s", press->is_axis ? "axis" : "button", press->index,
                     start ? "pressed" : "released", status == RR_OK ? "" : " (failed)");
        }
    }
}

void shim_joystick_pump(void)
{
    static bool attached;
    if (g_shim.config.virtual_pad && !attached && g_shim.attach_virtual_pad && g_shim.platform) {
        attached = true;
        RRStatus status = g_shim.attach_virtual_pad(g_shim.platform);
        shim_log("--pad: virtual pad %s", status == RR_OK ? "attached" : "could not be attached");
    }
    run_pad_presses();
    refresh();
    if (g_shim.pad_pump_hook) {
        RRPadState now;
        enter();
        now = pad;
        LeaveCriticalSection(&lock);
        g_shim.pad_pump_hook(&now);
    }
    if (capture.active) capture_sample(true);
}

static void fill_caps(JOYCAPSA *caps)
{
    RRPadState now;
    ShimPadView seen;
    snapshot(&now, &seen);
    memset(caps, 0, sizeof *caps);
    const char *name = now.connected ? now.name : "Game controller";
    size_t length = strlen(name) < sizeof caps->szPname - 1 ? strlen(name) : sizeof caps->szPname - 1;
    memcpy(caps->szPname, name, length);
    caps->wXmax = caps->wYmax = caps->wZmax = caps->wRmax = caps->wUmax = caps->wVmax = RR_JOY_AXIS_MAX;
    caps->wNumButtons = RR_JOY_BUTTON_COUNT;
    caps->wPeriodMin = 10;
    caps->wPeriodMax = 1000;
    caps->wCaps = JOYCAPS_HASZ | JOYCAPS_HASR | JOYCAPS_HASPOV | JOYCAPS_POV4DIR;
    caps->wMaxAxes = 6;
    caps->wNumAxes = 4;
    caps->wMaxButtons = 32;
    snprintf(caps->szRegKey, sizeof caps->szRegKey, "rr95");
}

static MMRESULT WINAPI shim_joyGetDevCapsA(UINT_PTR id, LPJOYCAPSA caps, UINT size)
{
    if (!caps || !size) return MMSYSERR_INVALPARAM;
    if (id != 0) return JOYERR_PARMS;
    JOYCAPSA full;
    fill_caps(&full);
    memcpy(caps, &full, size < sizeof full ? size : sizeof full);
    return JOYERR_NOERROR;
}
SHIM_IMPORT(joyGetDevCapsA, 12);

static MMRESULT WINAPI shim_joyGetPosEx(UINT id, LPJOYINFOEX info)
{
    if (!info || info->dwSize < sizeof *info) return MMSYSERR_INVALPARAM;
    if (id != 0) return JOYERR_PARMS;
    RRPadState now;
    ShimPadView seen;
    snapshot(&now, &seen);
    if (!now.connected) {
        return JOYERR_UNPLUGGED;
    }
    RRJoyReading reading;
    rr_joy_from_pad(&now, (info->dwFlags & JOY_USEDEADZONE) != 0, &reading);
    if (g_shim.pad_read_hook) g_shim.pad_read_hook(&now,&reading);
    DWORD flags = info->dwFlags;
    if (flags & JOY_RETURNX) info->dwXpos = reading.x;
    if (flags & JOY_RETURNY) info->dwYpos = reading.y;
    if (flags & JOY_RETURNZ) info->dwZpos = reading.z;
    if (flags & JOY_RETURNR) info->dwRpos = reading.r;
    if (flags & JOY_RETURNU) info->dwUpos = reading.u;
    if (flags & JOY_RETURNV) info->dwVpos = reading.v;
    if (flags & (JOY_RETURNPOV | JOY_RETURNPOVCTS)) info->dwPOV = reading.pov;
    if (flags & JOY_RETURNBUTTONS) {
        info->dwButtons = reading.buttons & seen.game_buttons;
        info->dwButtonNumber = 0;
        for (uint32_t bits = info->dwButtons; bits; bits &= bits - 1) {
            ++info->dwButtonNumber;
        }
    }
    return JOYERR_NOERROR;
}
SHIM_IMPORT(joyGetPosEx, 8);

static uint32_t menu_axis(uint32_t value, bool low, bool high)
{
    return low ? 0 : high ? RR_JOY_AXIS_MAX : value;
}

static RRPadState capture_input(RRPadState now)
{
    if (!g_shim.platform_api || !g_shim.platform_api->pad_input_events) {
        capture.input = now;
        return now;
    }
    if (capture.input.id != now.id || !capture.input.connected) {
        capture.input = now;
        capture.input.buttons = 0;
        memset(capture.input.axes,0,sizeof capture.input.axes);
    }
    now.buttons = capture.input.buttons;
    memcpy(now.axes,capture.input.axes,sizeof now.axes);
    capture.input = now;
    return now;
}

static void capture_emit(RRPadState now, ShimPadView seen, bool changed_only)
{
    RRJoyReading reading;
    rr_joy_from_pad(&now, true, &reading);
    /* A suppressed press must be released before it can select the next menu. */
    capture.blocked_buttons &= reading.buttons;
    capture.blocked_buttons |= reading.buttons & ~seen.capture_buttons;
    if (!capture.active || !now.connected || !seen.capture_buttons) {
        capture.have_last = false;
        return;
    }
    HWND hwnd = capture.hwnd;
    uint32_t x = menu_axis(reading.x, now.buttons >> RR_PAD_DPAD_LEFT & 1, now.buttons >> RR_PAD_DPAD_RIGHT & 1);
    uint32_t y = menu_axis(reading.y, now.buttons >> RR_PAD_DPAD_UP & 1, now.buttons >> RR_PAD_DPAD_DOWN & 1);
    uint32_t buttons = reading.buttons & seen.capture_buttons & ~capture.blocked_buttons & 0xf;
    uint32_t before = capture.have_last ? capture.last_buttons : 0;
    uint32_t pressed = buttons & ~before, released = before & ~buttons;
    if (pressed) PostMessageA(hwnd, MM_JOY1BUTTONDOWN, (WPARAM)(pressed << 8 | buttons), MAKELPARAM(x, y));
    if (released) PostMessageA(hwnd, MM_JOY1BUTTONUP, (WPARAM)(released << 8 | buttons), MAKELPARAM(x, y));
    if ((!changed_only && !capture.changed) || !capture.have_last || x != capture.last_x || y != capture.last_y) {
        PostMessageA(hwnd, MM_JOY1MOVE, (WPARAM)buttons, MAKELPARAM(x, y));
    }
    capture.have_last = true;
    capture.last_x = x;
    capture.last_y = y;
    capture.last_buttons = buttons;
}

static void capture_sample(bool changed_only)
{
    RRPadState now;
    ShimPadView seen;
    snapshot(&now,&seen);
    capture_emit(capture_input(now),seen,changed_only);
}

void shim_joystick_event(const RREvent *event)
{
    if (!capture.active || !g_shim.platform_api || !g_shim.platform_api->pad_input_events ||
        !event || event->type != RR_EVENT_PAD_INPUT || event->timestamp_ms < capture.started_at) return;
    bool axis = event->data.pad.axis;
    uint32_t index = event->data.pad.index;
    if (index >= (axis ? RR_PAD_AXIS_COUNT : RR_PAD_BUTTON_COUNT)) return;
    RRPadState now;
    ShimPadView seen;
    snapshot(&now,&seen);
    if (!now.connected || now.id != event->data.pad.id) return;
    now = capture_input(now);
    if (axis) now.axes[index] = event->data.pad.value;
    else if (event->data.pad.value) now.buttons |= 1u << index;
    else now.buttons &= ~(1u << index);
    capture.input = now;
    capture_emit(now,seen,true);
}

static void CALLBACK capture_tick(HWND hwnd, UINT message, UINT_PTR id, DWORD time)
{
    (void)message; (void)id; (void)time;
    if (capture.active && hwnd == capture.hwnd) capture_sample(false);
}

static MMRESULT WINAPI shim_joySetCapture(HWND hwnd, UINT id, UINT period, BOOL changed)
{
    if (id != 0) return JOYERR_PARMS;
    if (!hwnd) return JOYERR_NOCANDO;
    if (period < 10) period = 10;
    if (period > 1000) period = 1000;
    if (!SetTimer(hwnd, CAPTURE_TIMER_ID, period, capture_tick)) {
        return JOYERR_NOCANDO;
    }
    if (capture.active && capture.hwnd != hwnd) {
        KillTimer(capture.hwnd, CAPTURE_TIMER_ID);
    }
    capture.hwnd = hwnd;
    capture.changed = changed;
    capture.active = true;
    capture.have_last = false;
    capture.started_at = g_shim.platform_api && g_shim.platform_api->ticks_ms ? g_shim.platform_api->ticks_ms(g_shim.platform) : 0;
    RRPadState now;
    ShimPadView seen;
    snapshot(&now,&seen);
    capture.input = now;
    capture.blocked_buttons = rr_joy_buttons(&now) & ~seen.capture_buttons;
    shim_trace("joySetCapture: joystick 0 to window %p every %u ms", (void *)hwnd, period);
    return JOYERR_NOERROR;
}
SHIM_IMPORT(joySetCapture, 16);

static MMRESULT WINAPI shim_joyReleaseCapture(UINT id)
{
    if (id != 0) return JOYERR_PARMS;
    if (capture.active) {
        KillTimer(capture.hwnd, CAPTURE_TIMER_ID);
        capture.active = false;
        capture.have_last = false;
        shim_trace("joyReleaseCapture: joystick 0");
    }
    return JOYERR_NOERROR;
}
SHIM_IMPORT(joyReleaseCapture, 4);
