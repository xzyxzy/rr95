#include "platform_sdl3.h"
#include "../window_place.h"
#include "art_png_sdl3.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert((int)RR_KEY_A == (int)SDL_SCANCODE_A, "keys are USB HID usages");
_Static_assert((int)RR_KEY_RIGHT_GUI == (int)SDL_SCANCODE_RGUI, "keys are USB HID usages");
_Static_assert((int)RR_PAD_DPAD_RIGHT == (int)SDL_GAMEPAD_BUTTON_DPAD_RIGHT, "pad buttons are SDL's");
_Static_assert((int)RR_PAD_BUTTON_COUNT <= (int)SDL_GAMEPAD_BUTTON_MISC1, "pad buttons are SDL's");
_Static_assert((int)RR_PAD_RIGHT_TRIGGER == (int)SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, "pad axes are SDL's");

struct RRPlatform {
    char *data_directory;
    char *executable_directory;
    char error[512];
    char text[64];
    RRWindow *windows;
    SDL_Gamepad *pad;
    SDL_JoystickID pad_id;
    SDL_JoystickID virtual_id;
    SDL_Joystick *virtual_pad;
};

struct RRWindow {
    RRPlatform *platform;
    SDL_Window *window;
    RRWindowSettings settings;
    SDL_DisplayID display_id;
    int windowed_x, windowed_y;
    RRWindow *next;
};

enum { PAD_KEYBOARD_ID = 0x52523935 };

static RRStatus window_configure(RRWindow *, const RRWindowSettings *);

static RRStatus fail(RRPlatform *platform, RRStatus status, const char *what)
{
    snprintf(platform->error, sizeof platform->error, "%s: %s", what, SDL_GetError());
    return status;
}

static char *copy_text(const char *text)
{
    size_t length = strlen(text) + 1;
    char *copy = malloc(length);
    if (copy) {
        memcpy(copy, text, length);
    }
    return copy;
}

static RRStatus platform_initialize(const RRPlatformDesc *desc, RRPlatform **out)
{
    if (!desc || !out) {
        return RR_ERROR_ARGUMENT;
    }
    *out = NULL;
    RRPlatform *platform = calloc(1, sizeof *platform);
    if (!platform) {
        return RR_ERROR_MEMORY;
    }
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON, "1");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_GAMEPAD)) {
        fprintf(stderr, "rr95: SDL_Init failed: %s\n", SDL_GetError());
        free(platform);
        return RR_ERROR_BACKEND;
    }
    const char *base = SDL_GetBasePath();
    platform->executable_directory = copy_text(base ? base : "");
    platform->data_directory = copy_text(desc->data_directory ? desc->data_directory : "");
    if (!platform->executable_directory || !platform->data_directory) {
        free(platform->executable_directory);
        free(platform->data_directory);
        free(platform);
        SDL_Quit();
        return RR_ERROR_MEMORY;
    }
    *out = platform;
    return RR_OK;
}

static void platform_shutdown(RRPlatform *platform)
{
    if (!platform) {
        return;
    }
    if (platform->pad) {
        SDL_RumbleGamepad(platform->pad, 0, 0, 0);
        SDL_CloseGamepad(platform->pad);
    }
    if (platform->virtual_pad) {
        SDL_CloseJoystick(platform->virtual_pad);
        SDL_DetachVirtualJoystick(platform->virtual_id);
    }
    while (platform->windows) {
        RRWindow *window = platform->windows;
        platform->windows = window->next;
        SDL_DestroyWindow(window->window);
        free(window);
    }
    free(platform->executable_directory);
    free(platform->data_directory);
    free(platform);
    SDL_Quit();
}

static const char *platform_last_error(const RRPlatform *platform)
{
    return platform ? platform->error : "no platform";
}

static void settle(SDL_Window *window)
{
    if (!SDL_SyncWindow(window)) fprintf(stderr, "rr95: the window did not settle in time; carrying on\n");
}

static RRStatus window_create(RRPlatform *platform, const RRWindowDesc *desc, RRWindow **out)
{
    if (!platform || !desc || !out || !desc->width || !desc->height) {
        return RR_ERROR_ARGUMENT;
    }
    *out = NULL;
    RRWindow *window = calloc(1, sizeof *window);
    if (!window) {
        return RR_ERROR_MEMORY;
    }
    SDL_WindowFlags flags = 0;
    if (desc->flags & RR_WINDOW_RESIZABLE) flags |= SDL_WINDOW_RESIZABLE;
    if (desc->flags & RR_WINDOW_FULLSCREEN) flags |= SDL_WINDOW_FULLSCREEN;
    if (desc->flags & RR_WINDOW_HIDDEN) flags |= SDL_WINDOW_HIDDEN;
    window->window = SDL_CreateWindow(desc->title ? desc->title : "", (int)desc->width,
                                      (int)desc->height, flags);
    if (!window->window) {
        free(window);
        return fail(platform, RR_ERROR_BACKEND, "SDL_CreateWindow");
    }
    uint32_t width = desc->width, height = desc->height;
    if ((desc->flags & RR_WINDOW_DEFAULT_SIZE) && !(desc->flags & RR_WINDOW_FULLSCREEN)) {
        SDL_Rect bounds;
        SDL_DisplayID primary = SDL_GetPrimaryDisplay();
        if (SDL_GetDisplayUsableBounds(primary, &bounds) || SDL_GetDisplayBounds(primary, &bounds)) {
            int top = 0, left = 0, bottom = 0, right = 0;
            if (!SDL_GetWindowBordersSize(window->window, &top, &left, &bottom, &right) || top <= 0) {
                top = 31;
                left = 8;
            }
            RRPlaceRect preferred = {0, 0, (int32_t)width, (int32_t)height};
            RRPlaceRect area = {bounds.x, bounds.y, bounds.w, bounds.h};
            RRPlaceRect rect = rr_place_default_window(&preferred, top, left, &area);
            const char *operation = "SDL_SetWindowSize";
            bool ok = SDL_SetWindowSize(window->window, rect.width, rect.height);
            const char *driver = SDL_GetCurrentVideoDriver();
            /* Headless output has no desktop window to position. */
            if (ok && (!driver || strcmp(driver, "offscreen"))) {
                operation = "SDL_SetWindowPosition";
                ok = SDL_SetWindowPosition(window->window, rect.x, rect.y);
            }
            if (ok) settle(window->window);
            if (!ok) {
                SDL_DestroyWindow(window->window);
                free(window);
                return fail(platform, RR_ERROR_BACKEND, operation);
            }
            width = (uint32_t)rect.width;
            height = (uint32_t)rect.height;
        }
    }
    window->platform = platform;
    window->settings = (RRWindowSettings){width, height, 0, (desc->flags & RR_WINDOW_FULLSCREEN) != 0};
    window->display_id = SDL_GetDisplayForWindow(window->window);
    SDL_GetWindowPosition(window->window, &window->windowed_x, &window->windowed_y);
    window->next = platform->windows;
    platform->windows = window;
#ifdef _WIN32
    /* Elsewhere text input brings up a handheld's on-screen keyboard, so it waits for a text field. */
    SDL_StartTextInput(window->window);
#endif
    *out = window;
    return RR_OK;
}

static void window_destroy(RRWindow *window)
{
    if (!window) {
        return;
    }
    RRWindow **link = &window->platform->windows;
    while (*link && *link != window) {
        link = &(*link)->next;
    }
    if (*link) {
        *link = window->next;
    }
    SDL_DestroyWindow(window->window);
    free(window);
}

static RRStatus window_set_title(RRWindow *window, const char *title)
{
    if (!window || !title) return RR_ERROR_ARGUMENT;
    return SDL_SetWindowTitle(window->window, title) ? RR_OK
         : fail(window->platform, RR_ERROR_BACKEND, "SDL_SetWindowTitle");
}

static RRStatus window_set_size(RRWindow *window, uint32_t width, uint32_t height)
{
    if (!window || !width || !height || width > 16384 || height > 16384) return RR_ERROR_ARGUMENT;
    if (!SDL_SetWindowSize(window->window, (int)width, (int)height))
        return fail(window->platform, RR_ERROR_BACKEND, "SDL_SetWindowSize");
    window->settings.width = width;
    window->settings.height = height;
    return RR_OK;
}

static RRStatus window_set_fullscreen(RRWindow *window, bool enabled)
{
    if (!window) return RR_ERROR_ARGUMENT;
    RRWindowSettings settings = window->settings;
    settings.fullscreen = enabled;
    return window_configure(window, &settings);
}

static RRStatus cursor_set_visible(RRPlatform *platform, bool visible)
{
    if (!platform) return RR_ERROR_ARGUMENT;
    bool ok = visible ? SDL_ShowCursor() : SDL_HideCursor();
    return ok ? RR_OK : fail(platform, RR_ERROR_BACKEND, "SDL cursor visibility");
}

static RRWindow *lookup_window(RRPlatform *platform, SDL_WindowID id)
{
    for (RRWindow *window = platform->windows; window; window = window->next) {
        if (SDL_GetWindowID(window->window) == id) {
            return window;
        }
    }
    return NULL;
}

static uint32_t modifiers_from_sdl(SDL_Keymod mod)
{
    uint32_t result = 0;
    if (mod & SDL_KMOD_LSHIFT) result |= RR_MOD_LEFT_SHIFT;
    if (mod & SDL_KMOD_RSHIFT) result |= RR_MOD_RIGHT_SHIFT;
    if (mod & SDL_KMOD_LCTRL) result |= RR_MOD_LEFT_CTRL;
    if (mod & SDL_KMOD_RCTRL) result |= RR_MOD_RIGHT_CTRL;
    if (mod & SDL_KMOD_LALT) result |= RR_MOD_LEFT_ALT;
    if (mod & SDL_KMOD_RALT) result |= RR_MOD_RIGHT_ALT;
    if (mod & SDL_KMOD_LGUI) result |= RR_MOD_LEFT_GUI;
    if (mod & SDL_KMOD_RGUI) result |= RR_MOD_RIGHT_GUI;
    if (mod & SDL_KMOD_CAPS) result |= RR_MOD_CAPS_LOCK;
    if (mod & SDL_KMOD_NUM) result |= RR_MOD_NUM_LOCK;
    return result;
}

static RRMouseButton button_from_sdl(Uint8 button)
{
    switch (button) {
    case SDL_BUTTON_MIDDLE: return RR_MOUSE_MIDDLE;
    case SDL_BUTTON_RIGHT: return RR_MOUSE_RIGHT;
    case SDL_BUTTON_X1: return RR_MOUSE_EXTRA_1;
    case SDL_BUTTON_X2: return RR_MOUSE_EXTRA_2;
    default: return RR_MOUSE_LEFT;
    }
}

static bool translate(RRPlatform *platform, const SDL_Event *event, RREvent *out)
{
    memset(out, 0, sizeof *out);
    out->timestamp_ms = event->common.timestamp / 1000000u;
    switch (event->type) {
    case SDL_EVENT_DISPLAY_REMOVED:
        for (RRWindow *window = platform->windows; window; window = window->next) {
            if (window->settings.fullscreen && window->display_id == event->display.displayID) {
                RRWindowSettings settings = window->settings;
                settings.monitor = 0;
                fprintf(stderr, "rr95: fullscreen display disconnected; using the primary monitor\n");
                if (window_configure(window, &settings) != RR_OK)
                    fprintf(stderr, "rr95: %s\n", platform->error);
            }
        }
        out->type = RR_EVENT_WINDOW_EXPOSE;
        return true;
    case SDL_EVENT_QUIT:
        out->type = RR_EVENT_QUIT;
        return true;
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        out->type = RR_EVENT_WINDOW_CLOSE;
        out->window = lookup_window(platform, event->window.windowID);
        return true;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
    case SDL_EVENT_WINDOW_RESIZED:
        out->type = RR_EVENT_WINDOW_RESIZE;
        out->window = lookup_window(platform, event->window.windowID);
        if (out->window) {
            int width = 0, height = 0;
            SDL_GetWindowSize(out->window->window, &width, &height);
            out->data.resize.width = (uint32_t)width;
            out->data.resize.height = (uint32_t)height;
            SDL_WindowFlags flags = SDL_GetWindowFlags(out->window->window);
            if (!(flags & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED))) {
                out->window->settings.width = (uint32_t)width;
                out->window->settings.height = (uint32_t)height;
                SDL_GetWindowPosition(out->window->window, &out->window->windowed_x, &out->window->windowed_y);
            }
        }
        return true;
    case SDL_EVENT_WINDOW_MOVED:
        out->type = RR_EVENT_WINDOW_EXPOSE;
        out->window = lookup_window(platform, event->window.windowID);
        if (out->window &&
            !(SDL_GetWindowFlags(out->window->window) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED)))
            SDL_GetWindowPosition(out->window->window, &out->window->windowed_x, &out->window->windowed_y);
        return true;
    case SDL_EVENT_WINDOW_EXPOSED:
        out->type = RR_EVENT_WINDOW_EXPOSE;
        out->window = lookup_window(platform, event->window.windowID);
        return true;
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
        out->type = RR_EVENT_FOCUS_GAINED;
        out->window = lookup_window(platform, event->window.windowID);
        return true;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        out->type = RR_EVENT_FOCUS_LOST;
        out->window = lookup_window(platform, event->window.windowID);
        return true;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        if (event->key.scancode <= 0 || (int)event->key.scancode >= (int)RR_KEY_COUNT) {
            return false;
        }
        out->type = event->type == SDL_EVENT_KEY_DOWN ? RR_EVENT_KEY_DOWN : RR_EVENT_KEY_UP;
        out->window = lookup_window(platform, event->key.windowID);
        out->data.key.key = (RRKey)event->key.scancode;
        out->data.key.modifiers = modifiers_from_sdl(event->key.mod);
        out->data.key.repeat = event->key.repeat;
        out->data.key.from_pad = event->key.which == PAD_KEYBOARD_ID;
        return true;
    case SDL_EVENT_TEXT_INPUT:
        out->type = RR_EVENT_TEXT;
        out->window = lookup_window(platform, event->text.windowID);
        snprintf(platform->text, sizeof platform->text, "%s", event->text.text);
        out->data.text.utf8 = platform->text;
        return true;
    case SDL_EVENT_MOUSE_MOTION:
        out->type = RR_EVENT_MOUSE_MOVE;
        out->window = lookup_window(platform, event->motion.windowID);
        out->data.motion.x = event->motion.x;
        out->data.motion.y = event->motion.y;
        out->data.motion.delta_x = event->motion.xrel;
        out->data.motion.delta_y = event->motion.yrel;
        return true;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        out->type = event->type == SDL_EVENT_MOUSE_BUTTON_DOWN ? RR_EVENT_MOUSE_DOWN
                                                                : RR_EVENT_MOUSE_UP;
        out->window = lookup_window(platform, event->button.windowID);
        out->data.button.button = button_from_sdl(event->button.button);
        out->data.button.x = event->button.x;
        out->data.button.y = event->button.y;
        return true;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        if (event->gbutton.button >= RR_PAD_BUTTON_COUNT) return false;
        out->type = RR_EVENT_PAD_INPUT;
        out->data.pad.id = event->gbutton.which;
        out->data.pad.index = event->gbutton.button;
        out->data.pad.value = event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        return true;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (event->gaxis.axis >= RR_PAD_AXIS_COUNT) return false;
        out->type = RR_EVENT_PAD_INPUT;
        out->data.pad.id = event->gaxis.which;
        out->data.pad.index = event->gaxis.axis;
        out->data.pad.value = event->gaxis.value;
        out->data.pad.axis = true;
        return true;
    case SDL_EVENT_MOUSE_WHEEL:
        out->type = RR_EVENT_MOUSE_WHEEL;
        out->window = lookup_window(platform, event->wheel.windowID);
        out->data.wheel.x = event->wheel.x;
        out->data.wheel.y = event->wheel.y;
        return true;
    default:
        return false;
    }
}

static RRStatus poll_event(RRPlatform *platform, RREvent *out, bool *has_event)
{
    if (!platform || !out || !has_event) return RR_ERROR_ARGUMENT;
    SDL_Event event;
    *has_event = false;
    while (SDL_PollEvent(&event)) {
        if (translate(platform, &event, out)) {
            *has_event = true;
            return RR_OK;
        }
    }
    return RR_OK;
}

static RRStatus wait_event(RRPlatform *platform, uint32_t timeout_ms, RREvent *out, bool *has_event)
{
    if (!platform || !out || !has_event) return RR_ERROR_ARGUMENT;
    uint64_t deadline = SDL_GetTicks() + timeout_ms;
    SDL_Event event;
    *has_event = false;
    for (;;) {
        uint64_t now = SDL_GetTicks();
        Sint32 remaining = now >= deadline ? 0 : (Sint32)(deadline - now);
        if (!SDL_WaitEventTimeout(&event, remaining)) {
            return RR_OK;
        }
        if (translate(platform, &event, out)) {
            *has_event = true;
            return RR_OK;
        }
        if (!remaining) {
            return RR_OK;
        }
    }
}

static RRStatus keyboard_state(RRPlatform *platform, RRKeyboardState *out)
{
    if (!platform || !out) return RR_ERROR_ARGUMENT;
    int count = 0;
    const bool *state = SDL_GetKeyboardState(&count);
    memset(out, 0, sizeof *out);
    for (int i = 0; i < count && i < RR_KEY_COUNT; ++i) {
        out->pressed[i] = state[i];
    }
    out->modifiers = modifiers_from_sdl(SDL_GetModState());
    return RR_OK;
}

static uint64_t ticks_ms(RRPlatform *platform)
{
    (void)platform;
    return SDL_GetTicks();
}

static uint64_t performance_counter(RRPlatform *platform)
{
    (void)platform;
    return SDL_GetPerformanceCounter();
}

static uint64_t performance_frequency(RRPlatform *platform)
{
    (void)platform;
    return SDL_GetPerformanceFrequency();
}

static void sleep_ms(RRPlatform *platform, uint32_t milliseconds)
{
    (void)platform;
    SDL_Delay(milliseconds);
}

static RRStatus show_error(RRPlatform *platform, RRWindow *window, const char *title,
                           const char *message)
{
    if (!platform) return RR_ERROR_ARGUMENT;
    if (!SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title ? title : "", message ? message : "",
                                  window ? window->window : NULL)) {
        return fail(platform, RR_ERROR_BACKEND, "SDL_ShowSimpleMessageBox");
    }
    return RR_OK;
}

static const char *executable_directory(const RRPlatform *platform)
{
    return platform ? platform->executable_directory : "";
}

static const char *data_directory(const RRPlatform *platform)
{
    return platform ? platform->data_directory : "";
}

static SDL_JoystickID choose_pad(RRPlatform *platform)
{
    if (platform->virtual_id && SDL_IsGamepad(platform->virtual_id)) {
        return platform->virtual_id;
    }
    int count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    SDL_JoystickID chosen = ids && count > 0 ? ids[0] : 0;
    SDL_free(ids);
    return chosen;
}

static RRStatus pad_state(RRPlatform *platform, RRPadState *out)
{
    if (!platform || !out) return RR_ERROR_ARGUMENT;
    memset(out, 0, sizeof *out);
    if (platform->pad && !SDL_GamepadConnected(platform->pad)) {
        SDL_CloseGamepad(platform->pad);
        platform->pad = NULL;
        platform->pad_id = 0;
    }
    SDL_JoystickID wanted = choose_pad(platform);
    if (platform->pad && wanted && wanted != platform->pad_id) {
        SDL_RumbleGamepad(platform->pad, 0, 0, 0);
        SDL_CloseGamepad(platform->pad);
        platform->pad = NULL;
        platform->pad_id = 0;
    }
    if (!platform->pad && wanted) {
        platform->pad = SDL_OpenGamepad(wanted);
        platform->pad_id = platform->pad ? wanted : 0;
    }
    if (!platform->pad) {
        return RR_OK;
    }
    out->connected = true;
    switch (SDL_GetGamepadType(platform->pad)) {
    case SDL_GAMEPAD_TYPE_XBOX360:
    case SDL_GAMEPAD_TYPE_XBOXONE: out->type = RR_PAD_TYPE_XBOX; break;
    case SDL_GAMEPAD_TYPE_PS3: out->type = RR_PAD_TYPE_PS3; break;
    case SDL_GAMEPAD_TYPE_PS4: out->type = RR_PAD_TYPE_PS4; break;
    case SDL_GAMEPAD_TYPE_PS5: out->type = RR_PAD_TYPE_PS5; break;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: out->type = RR_PAD_TYPE_NINTENDO; break;
    default: break;
    }
    out->id = (uint32_t)platform->pad_id;
    out->capabilities_known = true;
    for (int i = 0; i < RR_PAD_BUTTON_COUNT; ++i) {
        if (SDL_GamepadHasButton(platform->pad, (SDL_GamepadButton)i)) out->available_buttons |= 1u << i;
        if (SDL_GetGamepadButton(platform->pad, (SDL_GamepadButton)i)) {
            out->buttons |= 1u << i;
        }
    }
    for (int i = 0; i < RR_PAD_AXIS_COUNT; ++i) {
        if (SDL_GamepadHasAxis(platform->pad, (SDL_GamepadAxis)i)) out->available_axes |= 1u << i;
        out->axes[i] = SDL_GetGamepadAxis(platform->pad, (SDL_GamepadAxis)i);
    }
    const char *name = SDL_GetGamepadName(platform->pad);
    snprintf(out->name, sizeof out->name, "%s", name ? name : "game controller");
    return RR_OK;
}

static RRStatus pad_rumble(RRPlatform *platform, uint32_t id, uint16_t low, uint16_t high, uint32_t milliseconds)
{
    if (!platform || !id) return RR_ERROR_ARGUMENT;
    if (!platform->pad || id != (uint32_t)platform->pad_id || !SDL_GamepadConnected(platform->pad))
        return RR_ERROR_NOT_FOUND;
    if (!SDL_GetBooleanProperty(SDL_GetGamepadProperties(platform->pad), SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false))
        return RR_ERROR_UNSUPPORTED;
    return SDL_RumbleGamepad(platform->pad, low, high, milliseconds) ? RR_OK :
        fail(platform, RR_ERROR_BACKEND, "SDL_RumbleGamepad");
}

static SDL_DisplayID display_at(uint32_t monitor)
{
    if (!monitor) return SDL_GetPrimaryDisplay();
    int count = 0;
    SDL_DisplayID *displays = SDL_GetDisplays(&count);
    SDL_DisplayID result = displays && monitor <= (uint32_t)count ? displays[monitor - 1] : 0;
    SDL_free(displays);
    return result;
}

static RRStatus display_count(RRPlatform *platform, uint32_t *out)
{
    if (!platform || !out) return RR_ERROR_ARGUMENT;
    int count = 0;
    SDL_DisplayID *displays = SDL_GetDisplays(&count);
    if (!displays) return fail(platform, RR_ERROR_BACKEND, "SDL_GetDisplays");
    *out = (uint32_t)count;
    SDL_free(displays);
    return RR_OK;
}

static RRStatus display_info(RRPlatform *platform, uint32_t monitor, RRDisplayInfo *out)
{
    if (!platform || !out) return RR_ERROR_ARGUMENT;
    SDL_DisplayID id = display_at(monitor);
    if (!id) return RR_ERROR_NOT_FOUND;
    const SDL_DisplayMode *mode = SDL_GetDesktopDisplayMode(id);
    if (!mode) return fail(platform, RR_ERROR_BACKEND, "SDL_GetDesktopDisplayMode");
    const char *name = SDL_GetDisplayName(id);
    snprintf(out->name, sizeof out->name, "%s", name ? name : "Display");
    out->width = (uint32_t)mode->w;
    out->height = (uint32_t)mode->h;
    out->primary = id == SDL_GetPrimaryDisplay();
    return RR_OK;
}

static RRStatus window_query(RRWindow *window, RRWindowSettings *out)
{
    if (!window || !out) return RR_ERROR_ARGUMENT;
    *out = window->settings;
    SDL_WindowFlags flags = SDL_GetWindowFlags(window->window);
    out->fullscreen = (flags & SDL_WINDOW_FULLSCREEN) != 0;
    if (!(flags & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED))) {
        int width, height;
        if (!SDL_GetWindowSize(window->window, &width, &height))
            return fail(window->platform, RR_ERROR_BACKEND, "SDL_GetWindowSize");
        out->width = (uint32_t)width;
        out->height = (uint32_t)height;
        window->settings.width = out->width;
        window->settings.height = out->height;
        SDL_GetWindowPosition(window->window, &window->windowed_x, &window->windowed_y);
    }
    return RR_OK;
}

static RRStatus window_is_maximized(RRWindow *window, bool *out)
{
    if (!window || !out) return RR_ERROR_ARGUMENT;
    *out = (SDL_GetWindowFlags(window->window) & SDL_WINDOW_MAXIMIZED) != 0;
    return RR_OK;
}

static RRStatus window_set_maximized(RRWindow *window, bool enabled)
{
    if (!window) return RR_ERROR_ARGUMENT;
    if (enabled) {
        RRWindowSettings settings;
        if (window_query(window, &settings) != RR_OK) return RR_ERROR_BACKEND;
    }
    bool ok = enabled ? SDL_MaximizeWindow(window->window) : SDL_RestoreWindow(window->window);
    if (ok) settle(window->window);
    return ok ? RR_OK : fail(window->platform, RR_ERROR_BACKEND, "window maximized state");
}

static RRStatus window_get_placement(RRWindow *window, RRWindowPlacement *out)
{
    if (!window || !out) return RR_ERROR_ARGUMENT;
    RRWindowSettings settings;
    if (window_query(window, &settings) != RR_OK) return RR_ERROR_BACKEND;
    SDL_WindowFlags flags = SDL_GetWindowFlags(window->window);
    *out = (RRWindowPlacement){window->windowed_x, window->windowed_y, window->settings.width,
                               window->settings.height, (flags & SDL_WINDOW_MAXIMIZED) != 0,
                               (flags & SDL_WINDOW_FULLSCREEN) != 0};
    return RR_OK;
}

static RRStatus window_set_placement(RRWindow *window, const RRWindowPlacement *placement)
{
    if (!window || !placement || !placement->width || !placement->height || placement->width > 16384 ||
        placement->height > 16384)
        return RR_ERROR_ARGUMENT;
    int count = 0;
    SDL_DisplayID *displays = SDL_GetDisplays(&count);
    if (!displays || count <= 0) {
        SDL_free(displays);
        return fail(window->platform, RR_ERROR_BACKEND, "SDL_GetDisplays");
    }
    RRPlaceRect areas[32];
    size_t used = 0, primary = 0;
    SDL_DisplayID primary_id = SDL_GetPrimaryDisplay();
    for (int i = 0; i < count && used < sizeof areas / sizeof areas[0]; ++i) {
        SDL_Rect bounds;
        if (!SDL_GetDisplayUsableBounds(displays[i], &bounds) && !SDL_GetDisplayBounds(displays[i], &bounds)) continue;
        if (displays[i] == primary_id) primary = used;
        areas[used++] = (RRPlaceRect){bounds.x, bounds.y, bounds.w, bounds.h};
    }
    SDL_free(displays);
    int top = 0, left = 0, bottom = 0, right = 0;
    if (!SDL_GetWindowBordersSize(window->window, &top, &left, &bottom, &right) || top <= 0) {
        top = 31;
        left = 8;
    }
    RRPlaceRect saved = {placement->x, placement->y, (int32_t)placement->width, (int32_t)placement->height};
    RRPlaceRect rect = rr_place_window(&saved, top, left, areas, used, primary);
    if (rect.x != saved.x || rect.y != saved.y || rect.width != saved.width || rect.height != saved.height)
        fprintf(stderr, "rr95: saved window spot %d,%d %dx%d is off every monitor; using %d,%d %dx%d\n",
                (int)saved.x, (int)saved.y, (int)saved.width, (int)saved.height, (int)rect.x, (int)rect.y,
                (int)rect.width, (int)rect.height);
    SDL_WindowFlags flags = SDL_GetWindowFlags(window->window);
    bool ok = true;
    if (flags & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED)) ok = SDL_RestoreWindow(window->window);
    if (ok) ok = SDL_SetWindowSize(window->window, rect.width, rect.height) &&
                 SDL_SetWindowPosition(window->window, rect.x, rect.y);
    if (ok) settle(window->window);
    if (!ok) return fail(window->platform, RR_ERROR_BACKEND, "window placement");
    window->settings.width = (uint32_t)rect.width;
    window->settings.height = (uint32_t)rect.height;
    window->windowed_x = rect.x;
    window->windowed_y = rect.y;
    if (placement->maximized && !SDL_MaximizeWindow(window->window))
        return fail(window->platform, RR_ERROR_BACKEND, "SDL_MaximizeWindow");
    return RR_OK;
}

static RRStatus window_show(RRWindow *window)
{
    if (!window) return RR_ERROR_ARGUMENT;
    if (!SDL_ShowWindow(window->window)) return fail(window->platform, RR_ERROR_BACKEND, "SDL_ShowWindow");
    settle(window->window);
    return RR_OK;
}

static RRStatus window_configure(RRWindow *window, const RRWindowSettings *settings)
{
    if (!window || !settings || !settings->width || !settings->height ||
        settings->width > 16384 || settings->height > 16384 || settings->monitor > 255)
        return RR_ERROR_ARGUMENT;
    RRWindowSettings next = *settings, old;
    SDL_WindowFlags old_flags = SDL_GetWindowFlags(window->window);
    if (window_query(window, &old) != RR_OK) return RR_ERROR_BACKEND;
    SDL_DisplayID id = display_at(next.monitor);
    if (!id) {
        fprintf(stderr, "rr95: monitor %u is unavailable; using the primary monitor\n", (unsigned)next.monitor);
        id = display_at(0);
    }
    if (!id) return fail(window->platform, RR_ERROR_BACKEND, "no display available");
    if (!old.fullscreen && !next.fullscreen && next.width == old.width && next.height == old.height &&
        settings->monitor != old.monitor) {
        /* Queue a fullscreen target without disturbing a window or its maximized state. */
        window->settings = next;
        window->display_id = id;
        return RR_OK;
    }
    int x, y;
    SDL_GetWindowPosition(window->window, &x, &y);
    int restore_x = x, restore_y = y;
    bool ok = true;
    if (old.fullscreen) ok = SDL_SetWindowFullscreen(window->window, false);
    if (ok && (old_flags & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED))) {
        ok = SDL_RestoreWindow(window->window);
        if (ok) {
            settle(window->window);
            SDL_GetWindowPosition(window->window, &restore_x, &restore_y);
        }
    }
    if (ok) ok = SDL_SetWindowFullscreenMode(window->window, NULL);
    if (ok) ok = SDL_SetWindowSize(window->window, (int)next.width, (int)next.height);
    if (ok && next.fullscreen) {
        int centered = (int)SDL_WINDOWPOS_CENTERED_DISPLAY(id);
        ok = SDL_SetWindowPosition(window->window, centered, centered);
        if (ok) ok = SDL_SetWindowFullscreen(window->window, true);
    } else if (ok && old.fullscreen) {
        ok = SDL_SetWindowPosition(window->window, window->windowed_x, window->windowed_y);
    }
    if (ok) settle(window->window);
    if (!ok) {
        char error[384];
        snprintf(error, sizeof error, "%s", SDL_GetError());
        SDL_SetWindowFullscreen(window->window, false);
        SDL_RestoreWindow(window->window);
        SDL_SyncWindow(window->window);
        SDL_SetWindowSize(window->window, (int)old.width, (int)old.height);
        SDL_SetWindowPosition(window->window, x, y);
        if (old.fullscreen) SDL_SetWindowFullscreen(window->window, true);
        else if (old_flags & SDL_WINDOW_MAXIMIZED) SDL_MaximizeWindow(window->window);
        else if (old_flags & SDL_WINDOW_MINIMIZED) SDL_MinimizeWindow(window->window);
        SDL_SyncWindow(window->window);
        snprintf(window->platform->error, sizeof window->platform->error, "display change: %s", error);
        return RR_ERROR_BACKEND;
    }
    if (!old.fullscreen && next.fullscreen) {
        window->windowed_x = restore_x;
        window->windowed_y = restore_y;
    }
    window->settings = next;
    window->display_id = id;
    return RR_OK;
}

static RRStatus image_load_rgba(RRPlatform *platform, const char *path, uint32_t *width, uint32_t *height,
                                uint8_t **pixels)
{
    if (!path || !width || !height || !pixels) return RR_ERROR_ARGUMENT;
    *pixels = NULL;
    SDL_Surface *loaded = rr_sdl3_load_art_png(path);
    SDL_Surface *rgba = loaded ? SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_ABGR8888) : NULL;
    if (loaded) SDL_DestroySurface(loaded);
    if (!rgba) {
        if (platform) snprintf(platform->error, sizeof platform->error, "%s: %s", path, SDL_GetError());
        return RR_ERROR_BACKEND;
    }
    size_t row = (size_t)rgba->w * 4;
    uint8_t *out = malloc(row * (size_t)rgba->h + 1);
    if (!out) {
        SDL_DestroySurface(rgba);
        return RR_ERROR_MEMORY;
    }
    for (int y = 0; y < rgba->h; ++y) memcpy(out + row * (size_t)y, (uint8_t *)rgba->pixels + (size_t)rgba->pitch * (size_t)y, row);
    *width = (uint32_t)rgba->w;
    *height = (uint32_t)rgba->h;
    *pixels = out;
    SDL_DestroySurface(rgba);
    return RR_OK;
}

static void image_free(uint8_t *pixels)
{
    free(pixels);
}

static const RRPlatformApi api = {
    platform_initialize, platform_shutdown, platform_last_error, window_create, window_destroy,
    window_set_title, window_set_size, window_set_fullscreen, cursor_set_visible, poll_event,
    wait_event, keyboard_state, ticks_ms, performance_counter, performance_frequency, sleep_ms,
    show_error, executable_directory, data_directory, pad_state,
    display_count, display_info, window_configure, window_query,
    window_is_maximized, window_set_maximized, window_get_placement, window_set_placement, window_show,
    image_load_rgba, image_free, true, pad_rumble,
};

const RRPlatformApi *rr_platform_sdl3(void)
{
    return &api;
}

void *rr_platform_sdl3_window_handle(RRWindow *window)
{
    return window ? window->window : NULL;
}

#ifndef _WIN32
RRStatus rr_platform_sdl3_text_input(RRWindow *window, bool on)
{
    if (!window) return RR_ERROR_ARGUMENT;
    if (SDL_TextInputActive(window->window) == on) return RR_OK;
    bool ok = on ? SDL_StartTextInput(window->window) : SDL_StopTextInput(window->window);
    return ok ? RR_OK : fail(window->platform, RR_ERROR_BACKEND, on ? "SDL_StartTextInput" : "SDL_StopTextInput");
}
#endif

RRStatus rr_platform_sdl3_inject_key(RRPlatform *platform, RRWindow *window, RRKey key, bool down, bool from_pad)
{
    if (!platform || key <= RR_KEY_UNKNOWN || key >= RR_KEY_COUNT) {
        return RR_ERROR_ARGUMENT;
    }
    SDL_Event event;
    SDL_zero(event);
    event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.timestamp = SDL_GetTicksNS();
    event.key.windowID = window ? SDL_GetWindowID(window->window) : 0;
    event.key.which = from_pad ? PAD_KEYBOARD_ID : 0;
    event.key.scancode = (SDL_Scancode)key;
    event.key.key = SDL_GetKeyFromScancode((SDL_Scancode)key, SDL_KMOD_NONE, false);
    event.key.down = down;
    return SDL_PushEvent(&event) ? RR_OK : fail(platform, RR_ERROR_BACKEND, "SDL_PushEvent");
}

/* The debug pad acknowledges rumble without touching a physical controller. */
static bool SDLCALL virtual_rumble(void *user, Uint16 low, Uint16 high)
{
    (void)user; (void)low; (void)high;
    return true;
}

RRStatus rr_platform_sdl3_attach_virtual_pad(RRPlatform *platform)
{
    if (!platform) return RR_ERROR_ARGUMENT;
    if (platform->virtual_pad) return RR_OK;
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_MISC1;
    desc.name = "rr95 virtual pad";
    desc.Rumble = virtual_rumble;
    SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    if (!id) return fail(platform, RR_ERROR_BACKEND, "SDL_AttachVirtualJoystick");
    platform->virtual_pad = SDL_OpenJoystick(id);
    if (!platform->virtual_pad) {
        SDL_DetachVirtualJoystick(id);
        return fail(platform, RR_ERROR_BACKEND, "SDL_OpenJoystick");
    }
    platform->virtual_id = id;
    SDL_SetJoystickVirtualAxis(platform->virtual_pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768);
    SDL_SetJoystickVirtualAxis(platform->virtual_pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768);
    SDL_UpdateJoysticks();
    return RR_OK;
}

RRStatus rr_platform_sdl3_detach_virtual_pad(RRPlatform *platform)
{
    if (!platform) return RR_ERROR_ARGUMENT;
    if (!platform->virtual_pad) return RR_OK;
    SDL_CloseJoystick(platform->virtual_pad);
    platform->virtual_pad = NULL;
    bool ok = SDL_DetachVirtualJoystick(platform->virtual_id);
    platform->virtual_id = 0;
    SDL_UpdateJoysticks();
    return ok ? RR_OK : fail(platform, RR_ERROR_BACKEND, "SDL_DetachVirtualJoystick");
}

RRStatus rr_platform_sdl3_set_virtual_pad_button(RRPlatform *platform, RRPadButton button, bool down)
{
    if (!platform || !platform->virtual_pad || button < 0 || button >= RR_PAD_BUTTON_COUNT) {
        return RR_ERROR_ARGUMENT;
    }
    if (!SDL_SetJoystickVirtualButton(platform->virtual_pad, (int)button, down)) {
        return fail(platform, RR_ERROR_BACKEND, "SDL_SetJoystickVirtualButton");
    }
    SDL_UpdateJoysticks();
    return RR_OK;
}

RRStatus rr_platform_sdl3_set_virtual_pad_axis(RRPlatform *platform, RRPadAxis axis, int value)
{
    if (!platform || !platform->virtual_pad || axis < 0 || axis >= RR_PAD_AXIS_COUNT) {
        return RR_ERROR_ARGUMENT;
    }
    if (axis == RR_PAD_LEFT_TRIGGER || axis == RR_PAD_RIGHT_TRIGGER) {
        value = value * 2 - 32768;
    }
    if (value > 32767) value = 32767;
    if (value < -32768) value = -32768;
    if (!SDL_SetJoystickVirtualAxis(platform->virtual_pad, (int)axis, (Sint16)value)) {
        return fail(platform, RR_ERROR_BACKEND, "SDL_SetJoystickVirtualAxis");
    }
    SDL_UpdateJoysticks();
    return RR_OK;
}
