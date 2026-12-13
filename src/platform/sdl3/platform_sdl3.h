#ifndef RR95_PLATFORM_SDL3_H
#define RR95_PLATFORM_SDL3_H

#include "rr95/audio.h"
#include "rr95/platform.h"
#include "rr95/renderer.h"

#ifdef __cplusplus
extern "C" {
#endif

const RRPlatformApi *rr_platform_sdl3(void);
const RRRendererApi *rr_renderer_sdl3(void);
const RRAudioApi *rr_audio_sdl3(void);

void *rr_platform_sdl3_window_handle(RRWindow *window);

#ifndef _WIN32
/* Typed text: on while a text field is open, which also shows a handheld's on-screen keyboard. */
RRStatus rr_platform_sdl3_text_input(RRWindow *window, bool on);
#endif

/* Debug input: queues a key event in SDL's own event queue, never the desktop. */
RRStatus rr_platform_sdl3_inject_key(RRPlatform *platform, RRWindow *window, RRKey key, bool down, bool from_pad);

/* Debug input: a virtual game controller in SDL, which pad_state prefers while it is attached.
 * Stick values run -32768 to 32767 and trigger values 0 to 32767. */
RRStatus rr_platform_sdl3_attach_virtual_pad(RRPlatform *platform);
RRStatus rr_platform_sdl3_detach_virtual_pad(RRPlatform *platform);
RRStatus rr_platform_sdl3_set_virtual_pad_button(RRPlatform *platform, RRPadButton button, bool down);
RRStatus rr_platform_sdl3_set_virtual_pad_axis(RRPlatform *platform, RRPadAxis axis, int value);

/* Debug capture: each presented frame whose pixels differ from the previous
 * one is read back from the SDL renderer and saved as DIR/frame_NNNN.png. */
RRStatus rr_renderer_sdl3_set_capture(RRRenderer *renderer, const char *directory,
                                      uint32_t max_frames);
/* Saves at most one frame per interval; 0 keeps every changed frame. */
RRStatus rr_renderer_sdl3_set_capture_interval(RRRenderer *renderer, uint32_t interval_ms);
uint32_t rr_renderer_sdl3_captured_frames(const RRRenderer *renderer);
uint64_t rr_renderer_sdl3_present_count(const RRRenderer *renderer);

#ifdef __cplusplus
}
#endif

#endif
