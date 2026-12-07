#include "shim.h"
#include "keymap.h"
#include "input_source.h"
#include "../app/display_options.h"
#include "../features/background_audio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_CLASSES = 32, MAX_WINDOWS = 256, MAX_TIMERS = 64, MAX_QUEUES = 32, QUEUE_SIZE = 1024 };
enum { HANDLE_BASE = 0x00410000, HANDLE_STEP = 4 };

typedef struct ShimClass {
    bool used;
    ATOM atom;
    char name[64];
    WNDPROC proc;
    UINT style;
    int window_extra;
} ShimClass;

typedef struct ShimWindowObject {
    bool used;
    HWND handle;
    ShimClass *cls;
    WNDPROC proc;
    struct ShimWindowObject *parent;
    DWORD style;
    DWORD ex_style;
    RECT rect;
    int id;
    DWORD thread;
    char text[256];
    BYTE extra[64];
    HRGN update;
    bool needs_paint;
    bool destroying;
    RRWindow *platform_window;
} ShimWindowObject;

typedef struct ShimTimer {
    bool used;
    HWND hwnd;
    UINT_PTR id;
    UINT elapse;
    TIMERPROC proc;
    DWORD thread;
    DWORD due;
} ShimTimer;

typedef struct ShimMessage {
    MSG msg;
    bool mouse;
    float x, y;
} ShimMessage;

typedef struct ShimQueue {
    bool used;
    DWORD thread;
    HANDLE owner;
    ShimMessage messages[QUEUE_SIZE];
    unsigned head, count;
    bool quit;
    int quit_code;
    HANDLE event;
} ShimQueue;

static CRITICAL_SECTION lock;
static bool lock_ready;
static ShimClass classes[MAX_CLASSES];
static ShimWindowObject windows[MAX_WINDOWS];
static ShimTimer timers[MAX_TIMERS];
static ShimQueue queues[MAX_QUEUES];
static ATOM next_atom = 0xc000;
static UINT_PTR next_timer_id = 0x7f00;
static HWND focus_window, capture_window;
static int cursor_count;
static POINT cursor_position;
static DWORD mouse_buttons;
static HOOKPROC keyboard_hook;

static void ensure_lock(void)
{
    if (!lock_ready) {
        InitializeCriticalSection(&lock);
        lock_ready = true;
    }
}

static ShimWindowObject *window_from_handle(HWND hwnd)
{
    uintptr_t value = (uintptr_t)hwnd;
    if (value < HANDLE_BASE || (value - HANDLE_BASE) % HANDLE_STEP) {
        return NULL;
    }
    size_t index = (value - HANDLE_BASE) / HANDLE_STEP;
    if (index >= MAX_WINDOWS || !windows[index].used) {
        return NULL;
    }
    return &windows[index];
}

static void release_queue(ShimQueue *queue)
{
    if (queue->event) {
        CloseHandle(queue->event);
    }
    if (queue->owner) {
        CloseHandle(queue->owner);
    }
    memset(queue, 0, sizeof *queue);
}

static ShimQueue *queue_for(DWORD thread, bool create)
{
    for (int i = 0; i < MAX_QUEUES; ++i) {
        if (queues[i].used && queues[i].thread == thread) {
            return &queues[i];
        }
    }
    if (!create) {
        return NULL;
    }
    ShimQueue *free_slot = NULL;
    for (int i = 0; i < MAX_QUEUES; ++i) {
        if (queues[i].used && WaitForSingleObject(queues[i].owner, 0) == WAIT_OBJECT_0) {
            release_queue(&queues[i]);
        }
        if (!queues[i].used && !free_slot) {
            free_slot = &queues[i];
        }
    }
    if (!free_slot) {
        static bool reported;
        if (!reported) {
            reported = true;
            shim_log("all %d message queues belong to running threads; thread %lu gets none", MAX_QUEUES, thread);
        }
        return NULL;
    }
    HANDLE owner = OpenThread(SYNCHRONIZE, FALSE, thread);
    if (!owner) {
        return NULL;
    }
    memset(free_slot, 0, sizeof *free_slot);
    free_slot->used = true;
    free_slot->thread = thread;
    free_slot->owner = owner;
    free_slot->event = CreateEventA(NULL, FALSE, FALSE, NULL);
    return free_slot;
}

static BOOL post_to_queue(DWORD thread, HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    ensure_lock();
    EnterCriticalSection(&lock);
    ShimQueue *queue = queue_for(thread, true);
    BOOL ok = FALSE;
    if (queue && queue->count < QUEUE_SIZE) {
        ShimMessage *entry = &queue->messages[(queue->head + queue->count) % QUEUE_SIZE];
        entry->mouse = false;
        MSG *msg = &entry->msg;
        msg->hwnd = hwnd;
        msg->message = message;
        msg->wParam = wparam;
        msg->lParam = lparam;
        msg->time = GetTickCount();
        msg->pt = cursor_position;
        ++queue->count;
        SetEvent(queue->event);
        ok = TRUE;
    } else if (queue) {
        shim_log("message queue of thread %lu is full; message 0x%x dropped", thread, message);
        SetLastError(ERROR_NOT_ENOUGH_QUOTA);
    } else {
        SetLastError(ERROR_INVALID_THREAD_ID);
    }
    LeaveCriticalSection(&lock);
    return ok;
}

static void post_mouse(HWND hwnd, UINT message, WPARAM buttons, LPARAM position, float x, float y)
{
    ensure_lock();
    EnterCriticalSection(&lock);
    if (post_to_queue(g_shim.main_thread, hwnd, message, buttons, position)) {
        ShimQueue *queue = queue_for(g_shim.main_thread, false);
        ShimMessage *entry = &queue->messages[(queue->head + queue->count - 1) % QUEUE_SIZE];
        entry->mouse = true;
        entry->x = x;
        entry->y = y;
    }
    LeaveCriticalSection(&lock);
}

static LRESULT send_message(ShimWindowObject *window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (!window || !window->proc) {
        return 0;
    }
    if (window->thread != GetCurrentThreadId()) {
        shim_not_implemented("SendMessageA", "cross-thread delivery");
        return 0;
    }
    return window->proc(window->handle, message, wparam, lparam);
}

HWND shim_window_captured(void) { return capture_window; }

HWND shim_window_capture(HWND hwnd)
{
    if (hwnd && !window_from_handle(hwnd)) return NULL;
    HWND previous = capture_window;
    capture_window = hwnd;
    if (previous && previous != hwnd)
        send_message(window_from_handle(previous), WM_CAPTURECHANGED, 0, (LPARAM)hwnd);
    return previous;
}

static ShimWindowObject *top_level(ShimWindowObject *window)
{
    while (window && window->parent && (window->style & WS_CHILD)) {
        window = window->parent;
    }
    return window;
}

static void screen_origin(ShimWindowObject *window, POINT *origin)
{
    origin->x = origin->y = 0;
    for (; window; window = (window->style & WS_CHILD) ? window->parent : NULL) {
        origin->x += window->rect.left;
        origin->y += window->rect.top;
    }
}

static bool is_visible(ShimWindowObject *window)
{
    for (; window; window = (window->style & WS_CHILD) ? window->parent : NULL) {
        if (!(window->style & WS_VISIBLE)) {
            return false;
        }
    }
    return true;
}

static void invalidate(ShimWindowObject *window, const RECT *rect)
{
    RECT area = {0, 0, window->rect.right - window->rect.left, window->rect.bottom - window->rect.top};
    if (rect) {
        IntersectRect(&area, &area, rect);
    }
    if (IsRectEmpty(&area)) {
        return;
    }
    HRGN region = CreateRectRgnIndirect(&area);
    CombineRgn(window->update, window->update, region, RGN_OR);
    DeleteObject(region);
    window->needs_paint = true;
}

static void validate(ShimWindowObject *window)
{
    SetRectRgn(window->update, 0, 0, 0, 0);
    window->needs_paint = false;
}

RRWindow *shim_platform_window_for(HWND hwnd)
{
    ShimWindowObject *window = top_level(window_from_handle(hwnd));
    if (window && window->platform_window) {
        return window->platform_window;
    }
    return g_shim.window;
}

static HWND active_root(void)
{
    HWND best = NULL;
    for (int i = 0; i < MAX_WINDOWS; ++i) {
        ShimWindowObject *window = &windows[i];
        if (window->used && !window->destroying && !(window->style & WS_CHILD) &&
            (window->style & WS_VISIBLE) && window->thread == g_shim.main_thread) {
            best = window->handle;
        }
    }
    return best;
}

static HWND window_at(POINT point, POINT *client)
{
    HWND root = active_root();
    ShimWindowObject *found = window_from_handle(root);
    if (!found) {
        return NULL;
    }
    bool descended = true;
    while (descended) {
        descended = false;
        for (int i = MAX_WINDOWS - 1; i >= 0; --i) {
            ShimWindowObject *child = &windows[i];
            if (!child->used || child->parent != found || !(child->style & WS_CHILD) ||
                !(child->style & WS_VISIBLE) || (child->style & WS_DISABLED)) {
                continue;
            }
            POINT origin;
            screen_origin(child, &origin);
            RECT box = {origin.x, origin.y, origin.x + child->rect.right - child->rect.left,
                        origin.y + child->rect.bottom - child->rect.top};
            if (PtInRect(&box, point)) {
                found = child;
                descended = true;
                break;
            }
        }
    }
    POINT origin;
    screen_origin(found, &origin);
    client->x = point.x - origin.x;
    client->y = point.y - origin.y;
    return found->handle;
}

static uint8_t message_vk(uint8_t vk)
{
    switch (vk) {
    case 0xa0: case 0xa1: return VK_SHIFT;
    case 0xa2: case 0xa3: return VK_CONTROL;
    case 0xa4: case 0xa5: return VK_MENU;
    default: return vk;
    }
}

static bool alt_down;
static uint8_t key_down_state[256];
static bool key_pressed[RR_KEY_COUNT];
static bool close_pending;
static uint64_t close_posted_ms;

static bool current_vk_state(BYTE state[256])
{
    RRKeyboardState keys;
    if (!g_shim.platform || g_shim.platform_api->keyboard_state(g_shim.platform, &keys) != RR_OK) {
        return false;
    }
    memcpy(keys.pressed, key_pressed, sizeof keys.pressed);
    rr_keyboard_to_vk_state(&keys, state);
    return true;
}

static void deliver_key(const RREvent *event)
{
    bool down = event->type == RR_EVENT_KEY_DOWN;
    if (rr95_display_hotkey(event, alt_down)) {
        key_pressed[event->data.key.key] = false;
        key_down_state[VK_RETURN] = 0;
        return;
    }
    if (event->data.key.key > RR_KEY_UNKNOWN && event->data.key.key < RR_KEY_COUNT) {
        key_pressed[event->data.key.key] = down;
    }
    uint8_t vk = message_vk(rr_key_to_vk(event->data.key.key));
    uint16_t scan = rr_key_to_scancode(event->data.key.key);
    if (!vk) {
        return;
    }
    if (vk == VK_MENU) {
        alt_down = down;
    }
    bool was_down = key_down_state[vk] != 0;
    key_down_state[vk] = down;
    LPARAM lparam = 1 | ((LPARAM)(scan & 0xff) << 16);
    if (scan & 0x100) lparam |= 1 << 24;
    if (alt_down) lparam |= 1 << 29;
    if (was_down || !down) lparam |= 1 << 30;
    if (!down) lparam |= (LPARAM)1u << 31;
    if (keyboard_hook && keyboard_hook(HC_ACTION, vk, lparam)) {
        return;
    }
    bool system = alt_down || vk == VK_F10 || vk == VK_MENU;
    UINT message = down ? (system ? WM_SYSKEYDOWN : WM_KEYDOWN) : (system ? WM_SYSKEYUP : WM_KEYUP);
    HWND target = focus_window && window_from_handle(focus_window) ? focus_window : active_root();
    if (target) {
        post_to_queue(g_shim.main_thread, target, message, vk, lparam);
    }
}

static bool mouse_position(float x, float y, float *logical_x, float *logical_y)
{
    if (!g_shim.renderer) {
        *logical_x = x;
        *logical_y = y;
        return true;
    }
    ShimWindowObject *captured = window_from_handle(capture_window);
    if (captured && g_shim.renderer_api->window_to_control) {
        POINT origin;
        screen_origin(captured, &origin);
        RRRect rect = {origin.x, origin.y, (uint32_t)(captured->rect.right - captured->rect.left),
                       (uint32_t)(captured->rect.bottom - captured->rect.top)};
        return g_shim.renderer_api->window_to_control(g_shim.renderer, &rect, x, y,
                                                      logical_x, logical_y) == RR_OK;
    }
    return g_shim.renderer_api->window_to_logical(g_shim.renderer, x, y, logical_x, logical_y) == RR_OK;
}

static void route_mouse(ShimMessage *entry)
{
    if (!entry->mouse) return;
    float x, y;
    if (!mouse_position(entry->x, entry->y, &x, &y)) {
        entry->msg.hwnd = NULL;
        return;
    }
    cursor_position = (POINT){(LONG)x, (LONG)y};
    POINT client = {0};
    ShimWindowObject *captured = window_from_handle(capture_window);
    if (captured) {
        POINT origin;
        screen_origin(captured, &origin);
        client = (POINT){cursor_position.x - origin.x, cursor_position.y - origin.y};
        entry->msg.hwnd = capture_window;
    } else entry->msg.hwnd = window_at(cursor_position, &client);
    entry->msg.pt = cursor_position;
    entry->msg.lParam = MAKELPARAM((WORD)(short)client.x, (WORD)(short)client.y);
}

static void deliver_mouse(const RREvent *event)
{
    float logical_x = 0, logical_y = 0;
    float x = event->type == RR_EVENT_MOUSE_MOVE ? event->data.motion.x : event->data.button.x;
    float y = event->type == RR_EVENT_MOUSE_MOVE ? event->data.motion.y : event->data.button.y;
    if (!mouse_position(x, y, &logical_x, &logical_y)) return;
    cursor_position.x = (LONG)logical_x;
    cursor_position.y = (LONG)logical_y;
    UINT message = WM_MOUSEMOVE;
    if (event->type != RR_EVENT_MOUSE_MOVE) {
        bool down = event->type == RR_EVENT_MOUSE_DOWN;
        DWORD flag = 0;
        switch (event->data.button.button) {
        case RR_MOUSE_LEFT: flag = MK_LBUTTON; message = down ? WM_LBUTTONDOWN : WM_LBUTTONUP; break;
        case RR_MOUSE_RIGHT: flag = MK_RBUTTON; message = down ? WM_RBUTTONDOWN : WM_RBUTTONUP; break;
        case RR_MOUSE_MIDDLE: flag = MK_MBUTTON; message = down ? WM_MBUTTONDOWN : WM_MBUTTONUP; break;
        default: return;
        }
        mouse_buttons = down ? (mouse_buttons | flag) : (mouse_buttons & ~flag);
    }
    POINT client;
    HWND target = window_at(cursor_position, &client);
    if (target) {
        post_mouse(target, message, mouse_buttons,
                   MAKELPARAM((WORD)(short)client.x, (WORD)(short)client.y), x, y);
    }
}

static HWND close_target(void)
{
    HWND root = active_root();
    for (int i = 0; i < MAX_WINDOWS; ++i) {
        if (windows[i].used && windows[i].platform_window) {
            root = windows[i].handle;
            break;
        }
    }
    return root;
}

static void post_close(void)
{
    HWND root = close_target();
    if (root) {
        close_posted_ms = g_shim.platform_api->ticks_ms(g_shim.platform);
        post_to_queue(g_shim.main_thread, root, WM_CLOSE, 0, 0);
    }
}

static void request_close(void)
{
    shim_window_capture(NULL);
    close_pending = true;
    post_close();
}

static void retry_pending_close(void)
{
    if (!close_pending) {
        return;
    }
    if (g_shim.close_hook && g_shim.close_hook() == SHIM_CLOSE_LATER) {
        return;
    }
    if (g_shim.platform_api->ticks_ms(g_shim.platform) - close_posted_ms >= 250) {
        post_close();
    }
}

static void handle_event(const RREvent *event)
{
    if (event->type == RR_EVENT_PAD_INPUT && g_shim.pad_blocked) return;
    rr_input_source_event(event);
    if (g_shim.input_hook) g_shim.input_hook(event);
    if (g_shim.event_hook && g_shim.event_hook(event)) return;
    switch (event->type) {
    case RR_EVENT_PAD_INPUT:
        shim_joystick_event(event);
        break;
    case RR_EVENT_QUIT:
    case RR_EVENT_WINDOW_CLOSE:
        shim_log("window close requested");
        request_close();
        break;
    case RR_EVENT_WINDOW_EXPOSE:
    case RR_EVENT_WINDOW_RESIZE:
        shim_mark_display_dirty();
        break;
    case RR_EVENT_FOCUS_GAINED:
        rr95_background_audio_focus(true);
        if (g_shim.focus_hook) g_shim.focus_hook(true);
        break;
    case RR_EVENT_FOCUS_LOST:
        shim_window_capture(NULL);
        mouse_buttons = 0;
        rr95_background_audio_focus(false);
        if (g_shim.focus_hook) g_shim.focus_hook(false);
        memset(key_down_state, 0, sizeof key_down_state);
        memset(key_pressed, 0, sizeof key_pressed);
        alt_down = false;
        break;
    case RR_EVENT_KEY_DOWN:
    case RR_EVENT_KEY_UP:
        deliver_key(event);
        break;
    case RR_EVENT_MOUSE_MOVE:
    case RR_EVENT_MOUSE_DOWN:
    case RR_EVENT_MOUSE_UP:
        deliver_mouse(event);
        break;
    default:
        break;
    }
}

void shim_pump_platform_events(void)
{
    if (GetCurrentThreadId() != g_shim.main_thread || !g_shim.platform) {
        return;
    }
    shim_joystick_pump();
    uint64_t elapsed = g_shim.platform_api->ticks_ms(g_shim.platform) - g_shim.start_ms;
    for (int i = 0; i < g_shim.config.focus_change_count; ++i) {
        ShimFocusChange *change = &g_shim.config.focus_changes[i];
        if (change->sent || elapsed < change->at_ms) continue;
        change->sent = true;
        shim_log("--focus: window %s focus", change->focused ? "gains" : "loses");
        RREvent focus = {.type = change->focused ? RR_EVENT_FOCUS_GAINED : RR_EVENT_FOCUS_LOST};
        handle_event(&focus);
    }
    RREvent event;
    bool has_event = false;
    while (g_shim.platform_api->poll_event(g_shim.platform, &event, &has_event) == RR_OK && has_event) {
        handle_event(&event);
    }
    if (g_shim.window_hook && g_shim.window) g_shim.window_hook(false);
    elapsed = g_shim.platform_api->ticks_ms(g_shim.platform) - g_shim.start_ms;
    for (int i = 0; i < g_shim.config.key_press_count; ++i) {
        ShimKeyPress *press = &g_shim.config.key_presses[i];
        if (!g_shim.inject_key || !g_shim.window) {
            break;
        }
        if (!press->sent && elapsed >= press->at_ms) {
            press->sent = true;
            if (press->hold_ms) {
                shim_log("--hold: key %d down in the SDL event queue for %u ms", (int)press->key,
                         (unsigned)press->hold_ms);
            } else {
                shim_log("--press: queueing key %d in the SDL event queue", (int)press->key);
            }
            g_shim.inject_key(g_shim.platform, g_shim.window, press->key, true, false);
            if (!press->hold_ms) {
                press->released = true;
                g_shim.inject_key(g_shim.platform, g_shim.window, press->key, false, false);
            }
        } else if (press->sent && !press->released && elapsed >= (uint64_t)press->at_ms + press->hold_ms) {
            press->released = true;
            shim_log("--hold: key %d up in the SDL event queue", (int)press->key);
            g_shim.inject_key(g_shim.platform, g_shim.window, press->key, false, false);
        }
    }
    shim_mci_pump();
    if (g_shim.pump_hook) {
        g_shim.pump_hook();
    }
    static uint64_t last_capture_refresh;
    if (g_shim.config.capture_interval_ms && elapsed - last_capture_refresh >= g_shim.config.capture_interval_ms) {
        last_capture_refresh = elapsed;
        shim_mark_display_dirty();
    }
    retry_pending_close();
    if (g_shim.config.quit_after_ms && !g_shim.quit_posted &&
        g_shim.platform_api->ticks_ms(g_shim.platform) - g_shim.start_ms >= g_shim.config.quit_after_ms) {
        g_shim.quit_posted = true;
        shim_log("--quit-after-ms elapsed; closing the window the way its close button does");
        request_close();
    }
}

static bool message_matches(const MSG *msg, HWND hwnd, UINT first, UINT last)
{
    if (hwnd && msg->hwnd != hwnd) {
        return false;
    }
    if (first || last) {
        return msg->message >= first && msg->message <= last;
    }
    return true;
}

static bool take_posted(ShimQueue *queue, MSG *out, HWND hwnd, UINT first, UINT last, bool remove)
{
    for (unsigned i = 0; i < queue->count; ++i) {
        ShimMessage entry = queue->messages[(queue->head + i) % QUEUE_SIZE];
        if (!message_matches(&entry.msg, hwnd, first, last)) {
            continue;
        }
        /* Capture can begin after the native down/move/up batch was queued. */
        route_mouse(&entry);
        *out = entry.msg;
        if (remove) {
            for (unsigned j = i; j + 1 < queue->count; ++j) {
                queue->messages[(queue->head + j) % QUEUE_SIZE] =
                    queue->messages[(queue->head + j + 1) % QUEUE_SIZE];
            }
            --queue->count;
        }
        return true;
    }
    return false;
}

static bool take_paint(DWORD thread, MSG *out, HWND hwnd, UINT first, UINT last)
{
    if ((first || last) && (WM_PAINT < first || WM_PAINT > last)) {
        return false;
    }
    for (int i = 0; i < MAX_WINDOWS; ++i) {
        ShimWindowObject *window = &windows[i];
        if (window->used && window->needs_paint && window->thread == thread &&
            !window->destroying && is_visible(window) && (!hwnd || window->handle == hwnd)) {
            memset(out, 0, sizeof *out);
            out->hwnd = window->handle;
            out->message = WM_PAINT;
            out->time = GetTickCount();
            out->pt = cursor_position;
            return true;
        }
    }
    return false;
}

static bool take_timer(DWORD thread, MSG *out, HWND hwnd, UINT first, UINT last, bool remove,
                       DWORD *next_due)
{
    DWORD now = GetTickCount();
    if ((first || last) && (WM_TIMER < first || WM_TIMER > last)) {
        return false;
    }
    for (int i = 0; i < MAX_TIMERS; ++i) {
        ShimTimer *timer = &timers[i];
        if (!timer->used || timer->thread != thread || (hwnd && timer->hwnd != hwnd)) {
            continue;
        }
        if ((int)(timer->due - now) <= 0) {
            memset(out, 0, sizeof *out);
            out->hwnd = timer->hwnd;
            out->message = WM_TIMER;
            out->wParam = timer->id;
            out->lParam = (LPARAM)timer->proc;
            out->time = now;
            out->pt = cursor_position;
            if (remove) {
                timer->due = now + timer->elapse;
            }
            return true;
        }
        DWORD wait = timer->due - now;
        if (wait < *next_due) {
            *next_due = wait;
        }
    }
    return false;
}

static bool retrieve(MSG *out, HWND hwnd, UINT first, UINT last, bool remove, DWORD *next_due)
{
    DWORD thread = GetCurrentThreadId();
    ensure_lock();
    EnterCriticalSection(&lock);
    ShimQueue *queue = queue_for(thread, true);
    bool found = false;
    if (queue && take_posted(queue, out, hwnd, first, last, remove)) {
        found = true;
    } else if (queue && queue->quit) {
        memset(out, 0, sizeof *out);
        out->message = WM_QUIT;
        out->wParam = (WPARAM)queue->quit_code;
        out->time = GetTickCount();
        if (remove) {
            queue->quit = false;
        }
        found = true;
    } else if (take_paint(thread, out, hwnd, first, last)) {
        found = true;
    } else if (take_timer(thread, out, hwnd, first, last, remove, next_due)) {
        found = true;
    }
    LeaveCriticalSection(&lock);
    return found;
}

static BOOL WINAPI shim_PeekMessageA(LPMSG msg, HWND hwnd, UINT first, UINT last, UINT flags)
{
    DWORD next_due = INFINITE;
    if (GetCurrentThreadId() == g_shim.main_thread) {
        shim_present_if_dirty();
        shim_pump_platform_events();
    }
    return retrieve(msg, hwnd, first, last, (flags & PM_REMOVE) != 0, &next_due);
}
SHIM_IMPORT(PeekMessageA, 20);

static BOOL WINAPI shim_GetMessageA(LPMSG msg, HWND hwnd, UINT first, UINT last)
{
    bool main = GetCurrentThreadId() == g_shim.main_thread;
    for (;;) {
        DWORD next_due = INFINITE;
        if (main) {
            shim_present_if_dirty();
            shim_pump_platform_events();
        }
        if (retrieve(msg, hwnd, first, last, true, &next_due)) {
            return msg->message != WM_QUIT;
        }
        if (main) {
            SleepEx(next_due < 5 ? next_due : 5, FALSE);
        } else {
            ensure_lock();
            EnterCriticalSection(&lock);
            ShimQueue *queue = queue_for(GetCurrentThreadId(), true);
            HANDLE wake = queue ? queue->event : NULL;
            LeaveCriticalSection(&lock);
            if (wake) {
                WaitForSingleObject(wake, next_due);
            } else {
                SleepEx(next_due < 5 ? next_due : 5, FALSE);
            }
        }
    }
}
SHIM_IMPORT(GetMessageA, 16);

static BOOL WINAPI shim_TranslateMessage(const MSG *msg)
{
    if (!msg || (msg->message != WM_KEYDOWN && msg->message != WM_SYSKEYDOWN)) {
        return FALSE;
    }
    BYTE state[256];
    if (!current_vk_state(state)) {
        return FALSE;
    }
    WORD chars[2];
    int count = ToAscii((UINT)msg->wParam, (UINT)((msg->lParam >> 16) & 0xff), state, chars, 0);
    if (count == 1) {
        post_to_queue(GetCurrentThreadId(), msg->hwnd,
                      msg->message == WM_SYSKEYDOWN ? WM_SYSCHAR : WM_CHAR,
                      (BYTE)chars[0], msg->lParam);
        return TRUE;
    }
    return FALSE;
}
SHIM_IMPORT(TranslateMessage, 4);

static LRESULT WINAPI shim_DispatchMessageA(const MSG *msg)
{
    if (!msg) {
        return 0;
    }
    if (msg->message == WM_TIMER && msg->lParam) {
        ((TIMERPROC)msg->lParam)(msg->hwnd, WM_TIMER, msg->wParam, GetTickCount());
        return 0;
    }
    ShimWindowObject *window = window_from_handle(msg->hwnd);
    if (!window) {
        return 0;
    }
    LPARAM lparam = msg->lParam;
    ShimWindowObject *captured = window_from_handle(capture_window);
    /* Route at dispatch time too: a down/move/up batch may already be queued when capture starts. */
    if (captured && msg->message >= WM_MOUSEMOVE && msg->message <= WM_MBUTTONDBLCLK) {
        POINT from, to;
        screen_origin(window, &from);
        screen_origin(captured, &to);
        lparam = MAKELPARAM((WORD)((short)LOWORD(lparam) + from.x - to.x),
                           (WORD)((short)HIWORD(lparam) + from.y - to.y));
        window = captured;
    }
    return send_message(window, msg->message, msg->wParam, lparam);
}
SHIM_IMPORT(DispatchMessageA, 4);

static BOOL WINAPI shim_PostMessageA(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (!hwnd) {
        return post_to_queue(GetCurrentThreadId(), NULL, message, wparam, lparam);
    }
    ShimWindowObject *window = window_from_handle(hwnd);
    if (!window) {
        SetLastError(ERROR_INVALID_WINDOW_HANDLE);
        return FALSE;
    }
    return post_to_queue(window->thread, hwnd, message, wparam, lparam);
}
SHIM_IMPORT(PostMessageA, 16);

static BOOL WINAPI shim_PostThreadMessageA(DWORD thread, UINT message, WPARAM wparam, LPARAM lparam)
{
    return post_to_queue(thread, NULL, message, wparam, lparam);
}
SHIM_IMPORT(PostThreadMessageA, 16);

static void WINAPI shim_PostQuitMessage(int code)
{
    ensure_lock();
    EnterCriticalSection(&lock);
    ShimQueue *queue = queue_for(GetCurrentThreadId(), true);
    if (queue) {
        queue->quit = true;
        queue->quit_code = code;
        SetEvent(queue->event);
    }
    LeaveCriticalSection(&lock);
}
SHIM_IMPORT(PostQuitMessage, 4);

static LRESULT WINAPI shim_SendMessageA(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    ShimWindowObject *window = window_from_handle(hwnd);
    if (!window) {
        if (hwnd) {
            shim_not_implemented("SendMessageA", "target is not a shim window");
        }
        return 0;
    }
    return send_message(window, message, wparam, lparam);
}
SHIM_IMPORT(SendMessageA, 16);

static ATOM WINAPI shim_RegisterClassA(const WNDCLASSA *wc)
{
    if (!wc || !wc->lpszClassName || !wc->lpfnWndProc) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (wc->cbWndExtra > (int)sizeof windows[0].extra) {
        shim_not_implemented("RegisterClassA", "more than 64 bytes of window extra data");
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    for (int i = 0; i < MAX_CLASSES; ++i) {
        if (classes[i].used && !_stricmp(classes[i].name, wc->lpszClassName)) {
            SetLastError(ERROR_CLASS_ALREADY_EXISTS);
            return 0;
        }
    }
    for (int i = 0; i < MAX_CLASSES; ++i) {
        if (!classes[i].used) {
            classes[i].used = true;
            classes[i].atom = next_atom++;
            snprintf(classes[i].name, sizeof classes[i].name, "%s", wc->lpszClassName);
            classes[i].proc = wc->lpfnWndProc;
            classes[i].style = wc->style;
            classes[i].window_extra = wc->cbWndExtra;
            shim_trace("RegisterClassA %s -> 0x%04x", classes[i].name, classes[i].atom);
            return classes[i].atom;
        }
    }
    SetLastError(ERROR_NOT_ENOUGH_MEMORY);
    return 0;
}
SHIM_IMPORT(RegisterClassA, 4);

static ShimClass *find_class(LPCSTR name)
{
    for (int i = 0; i < MAX_CLASSES; ++i) {
        if (!classes[i].used) continue;
        if (IS_INTRESOURCE(name) ? classes[i].atom == (ATOM)(uintptr_t)name
                                 : !_stricmp(classes[i].name, name)) {
            return &classes[i];
        }
    }
    return NULL;
}

static void purge_posted(HWND hwnd)
{
    ensure_lock();
    EnterCriticalSection(&lock);
    for (int q = 0; q < MAX_QUEUES; ++q) {
        ShimQueue *queue = &queues[q];
        if (!queue->used) {
            continue;
        }
        unsigned kept = 0;
        for (unsigned i = 0; i < queue->count; ++i) {
            ShimMessage msg = queue->messages[(queue->head + i) % QUEUE_SIZE];
            if (msg.msg.hwnd != hwnd) {
                queue->messages[(queue->head + kept++) % QUEUE_SIZE] = msg;
            }
        }
        queue->count = kept;
    }
    LeaveCriticalSection(&lock);
}

static void release_window(ShimWindowObject *window)
{
    for (int i = 0; i < MAX_TIMERS; ++i) {
        if (timers[i].used && timers[i].hwnd == window->handle) {
            timers[i].used = false;
        }
    }
    purge_posted(window->handle);
    if (focus_window == window->handle) {
        focus_window = NULL;
    }
    if (window->update) {
        DeleteObject(window->update);
    }
    window->used = false;
}

static HWND WINAPI shim_CreateWindowExA(DWORD ex_style, LPCSTR class_name, LPCSTR title, DWORD style,
                                        int x, int y, int width, int height, HWND parent_handle,
                                        HMENU menu, HINSTANCE instance, LPVOID param)
{
    ShimClass *cls = find_class(class_name);
    if (!cls) {
        shim_not_implemented("CreateWindowExA", IS_INTRESOURCE(class_name) ? "unknown class atom" : class_name);
        SetLastError(ERROR_CANNOT_FIND_WND_CLASS);
        return NULL;
    }
    ShimWindowObject *parent = window_from_handle(parent_handle);
    if (parent_handle && !parent) {
        SetLastError(ERROR_INVALID_WINDOW_HANDLE);
        return NULL;
    }
    if ((style & WS_CHILD) && !parent) {
        SetLastError(ERROR_TLW_WITH_WSCHILD);
        return NULL;
    }
    ensure_lock();
    ShimWindowObject *window = NULL;
    for (int i = 0; i < MAX_WINDOWS; ++i) {
        if (!windows[i].used) {
            window = &windows[i];
            memset(window, 0, sizeof *window);
            window->handle = (HWND)(uintptr_t)(HANDLE_BASE + i * HANDLE_STEP);
            break;
        }
    }
    if (!window) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return NULL;
    }
    window->used = true;
    window->cls = cls;
    window->proc = cls->proc;
    window->parent = parent;
    window->style = style & ~WS_VISIBLE;
    window->ex_style = ex_style;
    if (x == (int)CW_USEDEFAULT) x = 0;
    if (y == (int)CW_USEDEFAULT) y = 0;
    if (width == (int)CW_USEDEFAULT) width = 640;
    if (height == (int)CW_USEDEFAULT) height = 480;
    SetRect(&window->rect, x, y, x + width, y + height);
    window->id = (style & WS_CHILD) ? (int)(uintptr_t)menu : 0;
    window->thread = GetCurrentThreadId();
    window->update = CreateRectRgn(0, 0, 0, 0);
    snprintf(window->text, sizeof window->text, "%s", title ? title : "");

    if (!(style & WS_CHILD) && !g_shim.window) {
        bool placed = g_shim.platform_api->window_show && g_shim.platform_api->window_set_placement;
        bool default_size = g_shim.default_window_size && !(g_shim.config.display_override_mask & RR_DISPLAY_SIZE);
        RRWindowDesc desc = {RR95_WINDOW_TITLE, g_shim.display.window.width,
                             g_shim.display.window.height, RR_WINDOW_RESIZABLE | (placed ? RR_WINDOW_HIDDEN : 0) |
                             (default_size ? RR_WINDOW_DEFAULT_SIZE : 0)};
        RRStatus status = g_shim.platform_api->window_create(g_shim.platform, &desc, &g_shim.window);
        if (status == RR_OK && default_size) {
            RRWindowSettings normal;
            status = g_shim.platform_api->window_query(g_shim.window, &normal);
            if (status == RR_OK) {
                g_shim.display.window.width = normal.width;
                g_shim.display.window.height = normal.height;
                RRDisplaySettings saved;
                if (rr_display_load(g_shim.settings, &saved) == RR_OK) {
                    saved.window.width = normal.width;
                    saved.window.height = normal.height;
                    if (rr_display_save(g_shim.settings, &saved) != RR_OK)
                        shim_log("window: could not save the initial size");
                }
                shim_log("window: initial windowed size %ux%u", (unsigned)normal.width, (unsigned)normal.height);
            }
        }
        RRWindowPlacement spot = g_shim.saved_placement;
        if (default_size) spot.width = g_shim.display.window.width, spot.height = g_shim.display.window.height;
        spot.maximized = false;
        if (status == RR_OK && placed && g_shim.has_saved_placement)
            status = g_shim.platform_api->window_set_placement(g_shim.window, &spot);
        if (status == RR_OK)
            status = g_shim.platform_api->window_configure(g_shim.window, &g_shim.display.window);
        if (status == RR_OK && placed && g_shim.has_saved_placement && g_shim.saved_placement.maximized &&
            !g_shim.display.window.fullscreen)
            status = g_shim.platform_api->window_set_maximized(g_shim.window, true);
        if (status == RR_OK && placed) status = g_shim.platform_api->window_show(g_shim.window);
        if (status == RR_OK)
            status = g_shim.platform_api->window_query(g_shim.window, &g_shim.display.window);
        if (status != RR_OK) {
            shim_log("platform window creation failed: %s",
                     g_shim.platform_api->last_error(g_shim.platform));
            if (g_shim.window) {
                g_shim.platform_api->window_destroy(g_shim.window);
                g_shim.window = NULL;
            }
            release_window(window);
            SetLastError(ERROR_NOT_ENOUGH_MEMORY);
            return NULL;
        }
        window->platform_window = g_shim.window;
        shim_log("created the SDL3 window for \"%s\" (%dx%d logical)", window->text, width, height);
    }

    CREATESTRUCTA create = {param, instance, menu, parent_handle, height, width, y, x,
                            (LONG)style, title, class_name, ex_style};
    if (!send_message(window, WM_NCCREATE, 0, (LPARAM)&create)) {
        shim_log("CreateWindowExA %s: WM_NCCREATE refused the window", cls->name);
        release_window(window);
        return NULL;
    }
    if (send_message(window, WM_CREATE, 0, (LPARAM)&create) == -1) {
        shim_log("CreateWindowExA %s: WM_CREATE refused the window", cls->name);
        release_window(window);
        return NULL;
    }
    if (style & WS_VISIBLE) {
        window->style |= WS_VISIBLE;
        invalidate(window, NULL);
    }
    shim_trace("CreateWindowExA %s \"%s\" -> %p", cls->name, window->text, window->handle);
    return window->handle;
}
SHIM_IMPORT(CreateWindowExA, 48);

static void destroy_tree(ShimWindowObject *window)
{
    if (capture_window == window->handle) shim_window_capture(NULL);
    window->destroying = true;
    send_message(window, WM_DESTROY, 0, 0);
    for (int i = 0; i < MAX_WINDOWS; ++i) {
        if (windows[i].used && windows[i].parent == window && !windows[i].destroying) {
            destroy_tree(&windows[i]);
        }
    }
    send_message(window, WM_NCDESTROY, 0, 0);
    release_window(window);
}

static BOOL WINAPI shim_DestroyWindow(HWND hwnd)
{
    ShimWindowObject *window = window_from_handle(hwnd);
    if (!window || window->destroying) {
        SetLastError(ERROR_INVALID_WINDOW_HANDLE);
        return FALSE;
    }
    if (window->parent && (window->style & WS_CHILD) && (window->style & WS_VISIBLE)) {
        RECT area = window->rect;
        invalidate(window->parent, &area);
    }
    shim_trace("DestroyWindow %p", hwnd);
    destroy_tree(window);
    return TRUE;
}
SHIM_IMPORT(DestroyWindow, 4);

static LRESULT WINAPI shim_DefWindowProcA(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    ShimWindowObject *window = window_from_handle(hwnd);
    switch (message) {
    case WM_NCCREATE:
        return TRUE;
    case WM_CLOSE:
        if (window && !(window->style & WS_CHILD) && g_shim.close_hook &&
            g_shim.close_hook() == SHIM_CLOSE_LATER) {
            if (!close_pending) {
                shim_log("WM_CLOSE during a race: the window closes once the game is back in its menus");
            }
            close_pending = true;
            return 0;
        }
        if (window && window->platform_window) {
            close_pending = false;
        }
        shim_DestroyWindow(hwnd);
        return 0;
    case WM_SYSCOMMAND:
        if ((wparam & 0xfff0) == SC_CLOSE) {
            shim_PostMessageA(hwnd, WM_CLOSE, 0, 0);
        }
        return 0;
    case WM_SYSKEYDOWN:
        if (wparam == VK_F4 && (lparam & (1 << 29)) && window) {
            ShimWindowObject *root = top_level(window);
            shim_PostMessageA(root->handle, WM_SYSCOMMAND, SC_CLOSE, 0);
        }
        return 0;
    case WM_PAINT:
        if (window) {
            validate(window);
        }
        return 0;
    case WM_SETTEXT:
        if (window) {
            snprintf(window->text, sizeof window->text, "%s", lparam ? (const char *)lparam : "");
            if (window->platform_window) {
                g_shim.platform_api->window_set_title(window->platform_window, RR95_WINDOW_TITLE);
            }
        }
        return TRUE;
    case WM_GETTEXT:
        if (window && wparam) {
            snprintf((char *)lparam, wparam, "%s", window->text);
            return (LRESULT)strlen((char *)lparam);
        }
        return 0;
    case WM_GETTEXTLENGTH:
        return window ? (LRESULT)strlen(window->text) : 0;
    case WM_ERASEBKGND:
        return 1;
    default:
        return 0;
    }
}
SHIM_IMPORT(DefWindowProcA, 16);

static BOOL WINAPI shim_ShowWindow(HWND hwnd, int command)
{
    ShimWindowObject *window = window_from_handle(hwnd);
    if (!window) {
        return FALSE;
    }
    BOOL was_visible = (window->style & WS_VISIBLE) != 0;
    bool show = command != SW_HIDE;
    if (show == (bool)was_visible) {
        return was_visible;
    }
    send_message(window, WM_SHOWWINDOW, show, 0);
    if (show) {
        window->style |= WS_VISIBLE;
        invalidate(window, NULL);
    } else {
        window->style &= ~WS_VISIBLE;
        if (window->parent && (window->style & WS_CHILD)) {
            invalidate(window->parent, &window->rect);
        }
    }
    shim_trace("ShowWindow %p %d", hwnd, command);
    return was_visible;
}
SHIM_IMPORT(ShowWindow, 8);

static BOOL WINAPI shim_UpdateWindow(HWND hwnd)
{
    ShimWindowObject *window = window_from_handle(hwnd);
    if (!window) {
        return FALSE;
    }
    if (window->needs_paint && is_visible(window)) {
        send_message(window, WM_PAINT, 0, 0);
    }
    return TRUE;
}
SHIM_IMPORT(UpdateWindow, 4);

static BOOL WINAPI shim_InvalidateRect(HWND hwnd, const RECT *rect, BOOL erase)
{
    (void)erase;
    if (!hwnd) {
        for (int i = 0; i < MAX_WINDOWS; ++i) {
            if (windows[i].used && !(windows[i].style & WS_CHILD)) {
                invalidate(&windows[i], NULL);
            }
        }
        return TRUE;
    }
    ShimWindowObject *window = window_from_handle(hwnd);
    if (!window) {
        SetLastError(ERROR_INVALID_WINDOW_HANDLE);
        return FALSE;
    }
    invalidate(window, rect);
    return TRUE;
}
SHIM_IMPORT(InvalidateRect, 12);

static int WINAPI shim_GetUpdateRgn(HWND hwnd, HRGN region, BOOL erase)
{
    (void)erase;
    ShimWindowObject *window = window_from_handle(hwnd);
    if (!window) {
        return ERROR;
    }
    return CombineRgn(region, window->update, NULL, RGN_COPY);
}
SHIM_IMPORT(GetUpdateRgn, 12);

static HDC WINAPI shim_BeginPaint(HWND hwnd, LPPAINTSTRUCT paint)
{
    ShimWindowObject *window = window_from_handle(hwnd);
    if (!window || !paint) {
        return NULL;
    }
    memset(paint, 0, sizeof *paint);
    GetRgnBox(window->update, &paint->rcPaint);
    paint->fErase = FALSE;
    paint->hdc = NULL;
    validate(window);
    static bool reported;
    if (!reported) {
        reported = true;
        shim_not_implemented("BeginPaint", "window device contexts: windows have no GDI surface, so the paint DC is NULL");
    }
    return NULL;
}
SHIM_IMPORT(BeginPaint, 8);

static BOOL WINAPI shim_EndPaint(HWND hwnd, const PAINTSTRUCT *paint)
{
    (void)paint;
    return window_from_handle(hwnd) != NULL;
}
SHIM_IMPORT(EndPaint, 8);

static BOOL WINAPI shim_MoveWindow(HWND hwnd, int x, int y, int width, int height, BOOL repaint)
{
    ShimWindowObject *window = window_from_handle(hwnd);
    if (!window) {
        return FALSE;
    }
    RECT old = window->rect;
    SetRect(&window->rect, x, y, x + width, y + height);
    if (repaint) {
        if (window->parent && (window->style & WS_CHILD)) {
            invalidate(window->parent, &old);
        }
        invalidate(window, NULL);
    }
    send_message(window, WM_MOVE, 0, MAKELPARAM(x, y));
    send_message(window, WM_SIZE, SIZE_RESTORED, MAKELPARAM(width, height));
    return TRUE;
}
SHIM_IMPORT(MoveWindow, 24);

static BOOL WINAPI shim_GetWindowRect(HWND hwnd, LPRECT rect)
{
    ShimWindowObject *window = window_from_handle(hwnd);
    if (!window || !rect) {
        return FALSE;
    }
    POINT origin;
    screen_origin(window, &origin);
    SetRect(rect, origin.x, origin.y, origin.x + window->rect.right - window->rect.left,
            origin.y + window->rect.bottom - window->rect.top);
    return TRUE;
}
SHIM_IMPORT(GetWindowRect, 8);

static HWND WINAPI shim_GetParent(HWND hwnd)
{
    ShimWindowObject *window = window_from_handle(hwnd);
    return window && window->parent ? window->parent->handle : NULL;
}
SHIM_IMPORT(GetParent, 4);

static BOOL WINAPI shim_EnableWindow(HWND hwnd, BOOL enable)
{
    ShimWindowObject *window = window_from_handle(hwnd);
    if (!window) {
        return FALSE;
    }
    BOOL was_disabled = (window->style & WS_DISABLED) != 0;
    if (enable) {
        window->style &= ~WS_DISABLED;
    } else {
        window->style |= WS_DISABLED;
        if (focus_window == hwnd) {
            focus_window = NULL;
        }
    }
    if ((bool)was_disabled == (bool)enable) {
        send_message(window, WM_ENABLE, enable, 0);
    }
    return was_disabled;
}
SHIM_IMPORT(EnableWindow, 8);

static HWND WINAPI shim_SetFocus(HWND hwnd)
{
    HWND previous = focus_window;
    ShimWindowObject *target = hwnd ? window_from_handle(hwnd) : NULL;
    if (hwnd && !target) {
        SetLastError(ERROR_INVALID_WINDOW_HANDLE);
        return NULL;
    }
    for (ShimWindowObject *window = target; window;
         window = (window->style & WS_CHILD) ? window->parent : NULL) {
        if (window->style & WS_DISABLED) {
            SetLastError(ERROR_INVALID_PARAMETER);
            return NULL;
        }
    }
    if (hwnd == previous) {
        return previous;
    }
    ShimWindowObject *old = window_from_handle(previous);
    focus_window = hwnd;
    if (old) {
        send_message(old, WM_KILLFOCUS, (WPARAM)hwnd, 0);
    }
    ShimWindowObject *now = window_from_handle(hwnd);
    if (now && focus_window == hwnd) {
        send_message(now, WM_SETFOCUS, (WPARAM)previous, 0);
    }
    return previous;
}
SHIM_IMPORT(SetFocus, 4);

static HWND WINAPI shim_GetFocus(void)
{
    return window_from_handle(focus_window) ? focus_window : NULL;
}
SHIM_IMPORT(GetFocus, 0);

static BOOL WINAPI shim_SetWindowTextA(HWND hwnd, LPCSTR text)
{
    ShimWindowObject *window = window_from_handle(hwnd);
    if (!window) {
        return FALSE;
    }
    return (BOOL)send_message(window, WM_SETTEXT, 0, (LPARAM)text);
}
SHIM_IMPORT(SetWindowTextA, 8);

static WORD WINAPI shim_GetWindowWord(HWND hwnd, int index)
{
    ShimWindowObject *window = window_from_handle(hwnd);
    if (!window || index < 0 || index + 2 > window->cls->window_extra) {
        SetLastError(ERROR_INVALID_INDEX);
        return 0;
    }
    WORD value;
    memcpy(&value, window->extra + index, 2);
    return value;
}
SHIM_IMPORT(GetWindowWord, 8);

static WORD WINAPI shim_SetWindowWord(HWND hwnd, int index, WORD value)
{
    ShimWindowObject *window = window_from_handle(hwnd);
    if (!window || index < 0 || index + 2 > window->cls->window_extra) {
        SetLastError(ERROR_INVALID_INDEX);
        return 0;
    }
    WORD previous;
    memcpy(&previous, window->extra + index, 2);
    memcpy(window->extra + index, &value, 2);
    return previous;
}
SHIM_IMPORT(SetWindowWord, 12);

static HWND WINAPI shim_GetDlgItem(HWND hwnd, int id)
{
    ShimWindowObject *parent = window_from_handle(hwnd);
    if (!parent) {
        return NULL;
    }
    for (int i = 0; i < MAX_WINDOWS; ++i) {
        if (windows[i].used && windows[i].parent == parent && (windows[i].style & WS_CHILD) &&
            windows[i].id == id) {
            return windows[i].handle;
        }
    }
    SetLastError(ERROR_CONTROL_ID_NOT_FOUND);
    return NULL;
}
SHIM_IMPORT(GetDlgItem, 8);

static LRESULT WINAPI shim_SendDlgItemMessageA(HWND hwnd, int id, UINT message, WPARAM wparam, LPARAM lparam)
{
    HWND item = shim_GetDlgItem(hwnd, id);
    if (!item) {
        shim_not_implemented("SendDlgItemMessageA", "dialog controls (dialog templates are not implemented)");
        return 0;
    }
    return shim_SendMessageA(item, message, wparam, lparam);
}
SHIM_IMPORT(SendDlgItemMessageA, 20);

static BOOL WINAPI shim_CheckDlgButton(HWND hwnd, int id, UINT check)
{
    (void)hwnd; (void)id; (void)check;
    shim_not_implemented("CheckDlgButton", "standard button controls");
    return FALSE;
}
SHIM_IMPORT(CheckDlgButton, 12);

static BOOL WINAPI shim_CheckRadioButton(HWND hwnd, int first, int last, int check)
{
    (void)hwnd; (void)first; (void)last; (void)check;
    shim_not_implemented("CheckRadioButton", "standard button controls");
    return FALSE;
}
SHIM_IMPORT(CheckRadioButton, 16);

static UINT WINAPI shim_IsDlgButtonChecked(HWND hwnd, int id)
{
    (void)hwnd; (void)id;
    shim_not_implemented("IsDlgButtonChecked", "standard button controls");
    return 0;
}
SHIM_IMPORT(IsDlgButtonChecked, 8);

static UINT WINAPI shim_GetDlgItemInt(HWND hwnd, int id, BOOL *translated, BOOL is_signed)
{
    (void)hwnd; (void)id; (void)is_signed;
    shim_not_implemented("GetDlgItemInt", "standard edit controls");
    if (translated) *translated = FALSE;
    return 0;
}
SHIM_IMPORT(GetDlgItemInt, 16);

static BOOL WINAPI shim_SetDlgItemInt(HWND hwnd, int id, UINT value, BOOL is_signed)
{
    (void)hwnd; (void)id; (void)value; (void)is_signed;
    shim_not_implemented("SetDlgItemInt", "standard edit controls");
    return FALSE;
}
SHIM_IMPORT(SetDlgItemInt, 16);

static INT_PTR WINAPI shim_DialogBoxParamA(HINSTANCE instance, LPCSTR name, HWND parent, DLGPROC proc, LPARAM param)
{
    (void)instance; (void)parent; (void)proc; (void)param;
    char detail[96];
    snprintf(detail, sizeof detail, "dialog templates (resource %u)", (unsigned)(uintptr_t)name);
    shim_not_implemented("DialogBoxParamA", detail);
    SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
    return -1;
}
SHIM_IMPORT(DialogBoxParamA, 20);

static BOOL WINAPI shim_EndDialog(HWND hwnd, INT_PTR result)
{
    (void)hwnd; (void)result;
    shim_not_implemented("EndDialog", "dialog templates");
    return FALSE;
}
SHIM_IMPORT(EndDialog, 8);

static UINT_PTR WINAPI shim_SetTimer(HWND hwnd, UINT_PTR id, UINT elapse, TIMERPROC proc)
{
    ShimWindowObject *window = window_from_handle(hwnd);
    if (hwnd && !window) {
        SetLastError(ERROR_INVALID_WINDOW_HANDLE);
        return 0;
    }
    ensure_lock();
    EnterCriticalSection(&lock);
    ShimTimer *slot = NULL;
    if (!hwnd) {
        id = next_timer_id++;
    }
    for (int i = 0; i < MAX_TIMERS; ++i) {
        if (timers[i].used && timers[i].hwnd == hwnd && timers[i].id == id) {
            slot = &timers[i];
            break;
        }
    }
    for (int i = 0; !slot && i < MAX_TIMERS; ++i) {
        if (!timers[i].used) {
            slot = &timers[i];
        }
    }
    UINT_PTR result = 0;
    if (slot) {
        slot->used = true;
        slot->hwnd = hwnd;
        slot->id = id;
        slot->elapse = elapse < 10 ? 10 : elapse;
        slot->proc = proc;
        slot->thread = window ? window->thread : GetCurrentThreadId();
        slot->due = GetTickCount() + slot->elapse;
        result = hwnd && !id ? 1 : id;
    }
    LeaveCriticalSection(&lock);
    return result;
}
SHIM_IMPORT(SetTimer, 16);

static BOOL WINAPI shim_KillTimer(HWND hwnd, UINT_PTR id)
{
    ensure_lock();
    EnterCriticalSection(&lock);
    BOOL found = FALSE;
    for (int i = 0; i < MAX_TIMERS; ++i) {
        if (timers[i].used && timers[i].hwnd == hwnd && timers[i].id == id) {
            timers[i].used = false;
            found = TRUE;
        }
    }
    ShimQueue *queue = queue_for(GetCurrentThreadId(), false);
    if (queue) {
        for (unsigned i = 0; i < queue->count;) {
            MSG *msg = &queue->messages[(queue->head + i) % QUEUE_SIZE].msg;
            if (msg->message == WM_TIMER && msg->hwnd == hwnd && msg->wParam == id) {
                for (unsigned j = i; j + 1 < queue->count; ++j) {
                    queue->messages[(queue->head + j) % QUEUE_SIZE] =
                        queue->messages[(queue->head + j + 1) % QUEUE_SIZE];
                }
                --queue->count;
            } else {
                ++i;
            }
        }
    }
    LeaveCriticalSection(&lock);
    return found;
}
SHIM_IMPORT(KillTimer, 8);

static int WINAPI shim_ShowCursor(BOOL show)
{
    cursor_count += show ? 1 : -1;
    if (g_shim.platform) {
        g_shim.platform_api->cursor_set_visible(g_shim.platform, cursor_count >= 0);
    }
    return cursor_count;
}
SHIM_IMPORT(ShowCursor, 4);

static HCURSOR current_cursor;

static HCURSOR WINAPI shim_SetCursor(HCURSOR cursor)
{
    HCURSOR previous = current_cursor;
    current_cursor = cursor;
    static bool reported;
    if (!reported && cursor) {
        reported = true;
        shim_not_implemented("SetCursor", "cursor shapes (the platform contract only shows or hides the cursor)");
    }
    return previous;
}
SHIM_IMPORT(SetCursor, 4);

static BOOL WINAPI shim_GetCursorPos(LPPOINT point)
{
    if (!point) {
        return FALSE;
    }
    *point = cursor_position;
    return TRUE;
}
SHIM_IMPORT(GetCursorPos, 4);

static BOOL WINAPI shim_GetKeyboardState(PBYTE state)
{
    return state && current_vk_state(state);
}
SHIM_IMPORT(GetKeyboardState, 4);

static HHOOK WINAPI shim_SetWindowsHookExA(int id, HOOKPROC proc, HINSTANCE instance, DWORD thread)
{
    (void)instance; (void)thread;
    if (id != WH_KEYBOARD || !proc) {
        shim_not_implemented("SetWindowsHookExA", "hooks other than WH_KEYBOARD");
        SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
        return NULL;
    }
    if (keyboard_hook) {
        shim_not_implemented("SetWindowsHookExA", "more than one keyboard hook");
        SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
        return NULL;
    }
    keyboard_hook = proc;
    return (HHOOK)(uintptr_t)0x484f4f4b;
}
SHIM_IMPORT(SetWindowsHookExA, 16);

static BOOL WINAPI shim_UnhookWindowsHookEx(HHOOK hook)
{
    if (hook != (HHOOK)(uintptr_t)0x484f4f4b || !keyboard_hook) {
        SetLastError(ERROR_INVALID_HOOK_HANDLE);
        return FALSE;
    }
    keyboard_hook = NULL;
    return TRUE;
}
SHIM_IMPORT(UnhookWindowsHookEx, 4);

static LRESULT WINAPI shim_CallNextHookEx(HHOOK hook, int code, WPARAM wparam, LPARAM lparam)
{
    (void)hook; (void)code; (void)wparam; (void)lparam;
    return 0;
}
SHIM_IMPORT(CallNextHookEx, 16);

static int WINAPI shim_MessageBoxA(HWND hwnd, LPCSTR text, LPCSTR caption, UINT type)
{
    shim_log("MessageBox \"%s\": %s", caption ? caption : "", text ? text : "");
    if ((type & MB_TYPEMASK) != MB_OK && !g_shim.config.log_dialogs && g_shim.message_hook) {
        int answer = g_shim.message_hook(caption, text, type);
        if (answer) return answer;
    }
    if ((type & MB_TYPEMASK) != MB_OK) {
        shim_not_implemented("MessageBoxA", "button sets other than OK");
        SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
        return 0;
    }
    if (g_shim.config.log_dialogs) {
        return IDOK;
    }
    if (g_shim.platform_api->show_error(g_shim.platform, shim_platform_window_for(hwnd),
                                        caption, text) != RR_OK) {
        shim_log("message box failed: %s", g_shim.platform_api->last_error(g_shim.platform));
        return 0;
    }
    return IDOK;
}
SHIM_IMPORT(MessageBoxA, 16);

static BOOL WINAPI shim_SystemParametersInfoA(UINT action, UINT param, PVOID data, UINT flags)
{
    if (action == SPI_GETSCREENSAVEACTIVE) {
        return SystemParametersInfoW(action, param, data, flags);
    }
    if (action == SPI_SETSCREENSAVEACTIVE) {
        shim_not_implemented("SystemParametersInfoA",
            "SPI_SETSCREENSAVEACTIVE: the system setting is left alone; SDL keeps the screen saver off while the window is open");
        SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
        return FALSE;
    }
    shim_not_implemented("SystemParametersInfoA", "actions other than the screen saver flag");
    SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
    return FALSE;
}
SHIM_IMPORT(SystemParametersInfoA, 16);

HWND shim_window_from_word(WORD low_word)
{
    for (int i = 0; i < MAX_WINDOWS; ++i) {
        if (windows[i].used && !windows[i].destroying && ((uintptr_t)windows[i].handle & 0xffff) == low_word) {
            return windows[i].handle;
        }
    }
    return NULL;
}

bool shim_window_screen_origin(HWND hwnd, POINT *origin)
{
    ShimWindowObject *window = window_from_handle(hwnd);
    if (!window || window->destroying || !is_visible(window)) {
        return false;
    }
    screen_origin(window, origin);
    return true;
}

BOOL shim_window_show(HWND hwnd, int command)
{
    return shim_ShowWindow(hwnd, command);
}

BOOL shim_window_post(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    return shim_PostMessageA(hwnd, message, wparam, lparam);
}

bool shim_window_close_pending(void)
{
    return close_pending;
}

void shim_window_shutdown(void)
{
    if (g_shim.window) {
        if (g_shim.window_hook) g_shim.window_hook(true);
        if (g_shim.renderer) {
            g_shim.renderer_api->shutdown(g_shim.renderer);
            g_shim.renderer = NULL;
        }
        g_shim.platform_api->window_destroy(g_shim.window);
        g_shim.window = NULL;
    }
}
