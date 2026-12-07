#ifndef RR95_PLATFORM_H
#define RR95_PLATFORM_H

#include <stdbool.h>
#include <stdint.h>
#include "rr95/keycodes.h"
#include "rr95/pad.h"
#include "rr95/status.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RRPlatform RRPlatform;
typedef struct RRWindow RRWindow;

typedef enum RRWindowFlag {
    RR_WINDOW_RESIZABLE = 1,
    RR_WINDOW_FULLSCREEN = 2,
    RR_WINDOW_HIDDEN = 4, /* Created hidden; window_show reveals it once placed. */
    RR_WINDOW_DEFAULT_SIZE = 8 /* Fit whole 640x480 multiples before showing a new window. */
} RRWindowFlag;

typedef struct RRPlatformDesc {
    const char *data_directory; /* UTF-8; copied at initialization. */
} RRPlatformDesc;

typedef struct RRWindowDesc {
    const char *title;
    uint32_t width;
    uint32_t height;
    uint32_t flags;
} RRWindowDesc;

typedef struct RRWindowSettings {
    uint32_t width, height;
    uint32_t monitor; /* 0 follows the primary display; 1..count select a display. */
    bool fullscreen; /* Borderless desktop fullscreen, never exclusive. */
} RRWindowSettings;

/* The windowed (normal) client rectangle in desktop coordinates, kept while the window is maximized or
 * fullscreen, and whether it is maximized or fullscreen now. */
typedef struct RRWindowPlacement {
    int32_t x, y;
    uint32_t width, height;
    bool maximized;
    bool fullscreen;
} RRWindowPlacement;

typedef struct RRDisplayInfo {
    char name[256];
    uint32_t width, height;
    bool primary;
} RRDisplayInfo;

typedef enum RREventType {
    RR_EVENT_NONE = 0,
    RR_EVENT_QUIT,
    RR_EVENT_WINDOW_CLOSE,
    RR_EVENT_WINDOW_RESIZE,
    RR_EVENT_WINDOW_EXPOSE,
    RR_EVENT_FOCUS_GAINED,
    RR_EVENT_FOCUS_LOST,
    RR_EVENT_KEY_DOWN,
    RR_EVENT_KEY_UP,
    RR_EVENT_TEXT,
    RR_EVENT_MOUSE_MOVE,
    RR_EVENT_MOUSE_DOWN,
    RR_EVENT_MOUSE_UP,
    RR_EVENT_MOUSE_WHEEL,
    RR_EVENT_PAD_INPUT
} RREventType;

typedef enum RRMouseButton {
    RR_MOUSE_LEFT = 1,
    RR_MOUSE_MIDDLE,
    RR_MOUSE_RIGHT,
    RR_MOUSE_EXTRA_1,
    RR_MOUSE_EXTRA_2
} RRMouseButton;

typedef struct RREvent {
    RREventType type;
    RRWindow *window; /* NULL for application-wide events. */
    uint64_t timestamp_ms;
    union {
        struct { uint32_t width, height; } resize;
        struct { RRKey key; uint32_t modifiers; bool repeat, from_pad; } key;
        struct { const char *utf8; } text;
        struct { float x, y, delta_x, delta_y; } motion;
        struct { RRMouseButton button; float x, y; } button;
        struct { float x, y; } wheel;
        /* Positional RRPadAxis/RRPadButton index, with an axis value or button 0/1. */
        struct { uint32_t id, index; int16_t value; bool axis; } pad;
    } data;
} RREvent;

/*
 * The application owns platform/window lifetimes. Destroy renderers before
 * their borrowed windows. Window/event operations stay on the main thread.
 * poll/wait distinguish an empty queue from failure through has_event.
 * Text pointers remain valid only until the next poll/wait call.
 * Focus loss clears all pressed keys. Error text is owned by the context.
 */
typedef struct RRPlatformApi {
    RRStatus (*initialize)(const RRPlatformDesc *, RRPlatform **out);
    void (*shutdown)(RRPlatform *);
    const char *(*last_error)(const RRPlatform *);
    RRStatus (*window_create)(RRPlatform *, const RRWindowDesc *, RRWindow **out);
    void (*window_destroy)(RRWindow *);
    RRStatus (*window_set_title)(RRWindow *, const char *);
    RRStatus (*window_set_size)(RRWindow *, uint32_t width, uint32_t height);
    RRStatus (*window_set_fullscreen)(RRWindow *, bool enabled);
    RRStatus (*cursor_set_visible)(RRPlatform *, bool visible);
    RRStatus (*poll_event)(RRPlatform *, RREvent *out, bool *has_event);
    RRStatus (*wait_event)(RRPlatform *, uint32_t timeout_ms, RREvent *out,
                           bool *has_event);
    RRStatus (*keyboard_state)(RRPlatform *, RRKeyboardState *out);
    uint64_t (*ticks_ms)(RRPlatform *);
    uint64_t (*performance_counter)(RRPlatform *);
    uint64_t (*performance_frequency)(RRPlatform *);
    void (*sleep_ms)(RRPlatform *, uint32_t milliseconds);
    RRStatus (*show_error)(RRPlatform *, RRWindow *, const char *title,
                           const char *message);
    const char *(*executable_directory)(const RRPlatform *);
    const char *(*data_directory)(const RRPlatform *);
    /* The first connected game controller; connected is false when there is none. */
    RRStatus (*pad_state)(RRPlatform *, RRPadState *out);
    RRStatus (*display_count)(RRPlatform *, uint32_t *out);
    RRStatus (*display_info)(RRPlatform *, uint32_t monitor, RRDisplayInfo *out);
    RRStatus (*window_configure)(RRWindow *, const RRWindowSettings *);
    RRStatus (*window_query)(RRWindow *, RRWindowSettings *out);
    RRStatus (*window_is_maximized)(RRWindow *, bool *out);
    RRStatus (*window_set_maximized)(RRWindow *, bool enabled);
    RRStatus (*window_get_placement)(RRWindow *, RRWindowPlacement *out);
    /* Moves and sizes a windowed window; a rectangle whose title bar is on no monitor is brought back
     * onto the primary one, fully visible. fullscreen is ignored; maximized maximizes it. */
    RRStatus (*window_set_placement)(RRWindow *, const RRWindowPlacement *);
    RRStatus (*window_show)(RRWindow *);
    /* Decodes a PNG into tightly packed 8-bit RGBA rows; release the pixels with image_free. */
    RRStatus (*image_load_rgba)(RRPlatform *, const char *path, uint32_t *width, uint32_t *height,
                                uint8_t **pixels);
    void (*image_free)(uint8_t *pixels);
    /* poll/wait preserve each mapped controller button/axis transition as RR_EVENT_PAD_INPUT. */
    bool pad_input_events;
    /* Rumble the selected controller only; a changed/disconnected id is refused. Zero stops both motors. */
    RRStatus (*pad_rumble)(RRPlatform *, uint32_t id, uint16_t low, uint16_t high, uint32_t milliseconds);
} RRPlatformApi;

#ifdef __cplusplus
}
#endif

#endif
