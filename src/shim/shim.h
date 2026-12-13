#ifndef RR95_SHIM_H
#define RR95_SHIM_H

#include <stdbool.h>
#include <stdint.h>
#include <windows.h>

#include "rr95/platform.h"
#include "rr95/renderer.h"
#include "rr95/settings.h"
#include "../audio/mixer.h"
#include "../settings/display_settings.h"

#define RR95_WINDOW_TITLE "RR95"

#if !defined(_WIN32)
/* No import slots here: the shim function is the Win32 entry point itself. */
#define SHIM_IMPORT(name, bytes) \
    extern __typeof__(shim_##name) name __attribute__((alias("shim_" #name)))
#else
#if defined(__i386__)
#define RR95_IMPORT_SYMBOL(name, bytes) "__imp__" #name "@" #bytes
#elif defined(__x86_64__)
#define RR95_IMPORT_SYMBOL(name, bytes) "__imp_" #name
#else
#error Unsupported Windows import ABI
#endif
#define SHIM_IMPORT(name, bytes) \
    void *rr95_import_##name __asm__(RR95_IMPORT_SYMBOL(name, bytes)) = (void *)shim_##name
#endif

typedef struct ShimKeyPress {
    uint32_t at_ms;
    uint32_t hold_ms;
    RRKey key;
    bool sent;
    bool released;
} ShimKeyPress;

enum { SHIM_MAX_KEY_PRESSES = 128 };
#define SHIM_KEY_UP_LPARAM ((LPARAM)0xc0010001)

typedef struct ShimPadPress {
    uint32_t at_ms;
    uint32_t hold_ms;
    bool is_axis;
    int index;
    int value;
    bool sent;
    bool released;
} ShimPadPress;

enum { SHIM_MAX_PAD_PRESSES = 128 };

typedef struct ShimFocusChange {
    uint32_t at_ms;
    bool focused;
    bool sent;
} ShimFocusChange;

enum { SHIM_MAX_FOCUS_CHANGES = 16 };

typedef struct ShimPadView {
    uint32_t game_buttons;
    uint32_t capture_buttons;
} ShimPadView;

typedef enum ShimCloseAction {
    SHIM_CLOSE_NOW,
    SHIM_CLOSE_LATER
} ShimCloseAction;

typedef struct ShimConfig {
    const char *data_directory;
    const char *settings_path;
    const char *capture_directory;
    const char *audio_tap_path;
    uint32_t capture_max;
    uint32_t capture_interval_ms;
    uint32_t quit_after_ms;
    uint32_t race_speed;
    uint32_t render_fps;
    bool log_dialogs;
    bool trace;
    bool twin_check;
    RRDisplaySettings display_overrides;
    unsigned display_override_mask;
    ShimKeyPress key_presses[SHIM_MAX_KEY_PRESSES];
    int key_press_count;
    bool virtual_pad;
    ShimPadPress pad_presses[SHIM_MAX_PAD_PRESSES];
    int pad_press_count;
    ShimFocusChange focus_changes[SHIM_MAX_FOCUS_CHANGES];
    int focus_change_count;
} ShimConfig;

typedef enum ShimSurfaceEvent {
    SHIM_SURFACE_BLIT,
    SHIM_SURFACE_LOCK,
    SHIM_SURFACE_FLIP,
    SHIM_SURFACE_DESTROY
} ShimSurfaceEvent;

/* Successful writes, with clipped, exclusive rectangles. written is an optional row-major
 * coverage mask for a keyed menu blit; pointers are borrowed only during the callback. */
typedef struct ShimSurfaceChange {
    ShimSurfaceEvent event;
    void *surface;
    RECT rect;
    void *source;
    RECT source_rect;
    uint32_t flags;
    const uint8_t *written;
} ShimSurfaceChange;

struct RRJoyReading;

typedef struct ShimState {
    ShimConfig config;
    const RRPlatformApi *platform_api;
    RRPlatform *platform;
    const RRRendererApi *renderer_api;
    RRRenderer *renderer;
    RRWindow *window;
    RRSettings *settings;
    RRDisplaySettings display;
    bool vsync;
    bool default_window_size;
    DWORD main_thread;
    char data_directory[MAX_PATH];
    uint64_t start_ms;
    bool quit_posted;
    bool modal_panel;
    bool pad_blocked;
    void (*renderer_ready)(RRRenderer *renderer);
    RRStatus (*inject_key)(RRPlatform *platform, RRWindow *window, RRKey key, bool down, bool from_pad);
    ShimCloseAction (*close_hook)(void);
    void (*pump_hook)(void);
    void (*pad_filter)(RRPadState *pad);
    ShimPadView (*pad_hook)(const RRPadState *pad, uint32_t joystick_buttons);
    void (*pad_pump_hook)(const RRPadState *pad);
    void (*pad_read_hook)(const RRPadState *pad, struct RRJoyReading *reading);
    void (*focus_hook)(bool focused);
    void (*input_hook)(const RREvent *event);
    RRStatus (*attach_virtual_pad)(RRPlatform *platform);
    RRStatus (*set_pad_button)(RRPlatform *platform, RRPadButton button, bool down);
    RRStatus (*set_pad_axis)(RRPlatform *platform, RRPadAxis axis, int value);
    void (*present_hook)(void);
    void (*presentation_hook)(RRPresentation *presentation);
    void (*surface_hook)(const ShimSurfaceChange *change);
    RRWindowPlacement saved_placement;
    bool has_saved_placement;
    void (*window_hook)(bool closing);
    bool (*event_hook)(const RREvent *event);
    BOOL (*file_dialog_hook)(void *dialog, bool save);
    int (*message_hook)(const char *caption, const char *text, UINT type);
    void (*layer_hook)(const RRRect *rect, RRPresentation *presentation);
    const RRRaceSky *(*race_sky_hook)(void);
    bool twin_enabled;
    bool twin_check;
    const uint8_t *(*twin_reference_hook)(void);
    uint8_t (*twin_source_tag)(void *source);
    const RRRaceHaze *(*race_haze_hook)(void);
} ShimState;

/* Running totals of the full-color twin, for tests and the race log. */
typedef struct ShimTwinStats {
    uint64_t twin_frames, toned_frames, fallback_frames, checked_frames, mismatched_frames;
    RRTwinCheck check;
} ShimTwinStats;

extern ShimState g_shim;

bool shim_startup(const ShimConfig *config, bool create_settings_parent, const char *settings_fallback);
void shim_shutdown(void);

void shim_log(const char *format, ...);
void shim_trace(const char *format, ...);
void shim_not_implemented(const char *function, const char *detail);
LONGLONG shim_native_performance_counter(void);

void shim_registry_startup(void);
void shim_registry_shutdown(void);

void shim_pump_platform_events(void);
void shim_present_if_dirty(void);
void shim_mark_display_dirty(void);
RRSurface *shim_ddraw_surface_backend(void *iface);
void shim_twin_sync(void *surface, const RECT *rect, uint8_t tag);
void shim_twin_stats(ShimTwinStats *out);
RRSurface *shim_ddraw_presented(void);
const void *shim_ddraw_surface_identity(void *iface);
HDC shim_ddraw_surface_dc(void *iface);
RRWindow *shim_platform_window_for(HWND hwnd);
void shim_window_shutdown(void);
HWND shim_window_from_word(WORD low_word);
bool shim_window_screen_origin(HWND hwnd, POINT *origin);
BOOL shim_window_show(HWND hwnd, int command);
BOOL shim_window_post(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
bool shim_window_close_pending(void);
HWND shim_window_capture(HWND hwnd);
HWND shim_window_captured(void);

void shim_mci_pump(void);
void shim_mci_shutdown(void);
bool shim_mci_display_aspect(unsigned int device, uint32_t *width, uint32_t *height);
bool shim_mci_showroom(unsigned int device);
bool shim_mci_clip_playing(void);

void shim_joystick_pump(void);
void shim_joystick_event(const RREvent *event);
bool shim_joystick_state(RRPadState *out);

RRMixer *shim_audio_mixer(void);
void shim_audio_count_midi_note(void);
void shim_audio_shutdown(void);
void shim_midi_refresh_volumes(void);
bool shim_midi_clock(void *handle, uint32_t *elapsed_ms, uint32_t *laps);
/* New streams opened on this thread wait at tick zero until ready returns true. */
void shim_midi_start_gate(bool (*ready)(void));
/* The next stream opened on this thread starts ms into its song, silently skipping the notes before. */
void shim_midi_start_at(uint32_t ms);
void shim_midi_shutdown(void);

#endif
