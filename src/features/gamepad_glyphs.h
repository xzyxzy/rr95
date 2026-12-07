#ifndef RR95_GAMEPAD_GLYPHS_H
#define RR95_GAMEPAD_GLYPHS_H

#include <stddef.h>
#include <stdint.h>
#include <rr95/pad.h>
#include <rr95/renderer.h>
#include <rr95/settings.h>

struct MenuControl;
struct RRJoyReading;
enum { RR95_GAMEPAD_GLYPH_DPAD = 0x30 };

typedef bool (*RRGamepadPromptPainter)(void *dc, int action_row, const RRPadState *pad, RRRect cell);
typedef struct RRGamepadBindings {
    void (*read)(uint8_t *bindings);
    bool (*save)(const uint8_t *bindings);
    bool (*defaults)(void);
} RRGamepadBindings;
void rr95_gamepad_glyphs_bindings(const RRGamepadBindings *bindings);
void rr95_gamepad_glyphs_pad_painter(RRGamepadPromptPainter painter);
void rr95_gamepad_glyphs_startup(RRSettings *settings);
void rr95_gamepad_glyphs_shutdown(void);
bool rr95_gamepad_glyphs_busy(void);
void rr95_gamepad_glyphs_prepare(int screen);
void rr95_gamepad_glyphs_pad(const RRPadState *pad);
void rr95_gamepad_glyphs_read(const RRPadState *pad, struct RRJoyReading *reading);
void rr95_gamepad_glyphs_allow_pad_bindings(bool allow);
void rr95_gamepad_glyphs_focus(bool focused);
int rr95_gamepad_glyphs_begin(struct MenuControl *control);
int rr95_gamepad_glyphs_defaults(struct MenuControl *control);
int rr95_gamepad_glyphs_message(struct MenuControl *control, unsigned message, uintptr_t key, intptr_t param);
int rr95_gamepad_glyphs_width(uint8_t code, bool keyboard, RRPadType type, uint32_t height);
bool rr95_gamepad_glyphs_pixels(uint8_t code, bool keyboard, RRPadType type, const uint32_t **pixels,
                                 uint32_t *width, uint32_t *height);
void rr95_gamepad_glyphs_badge(void *dc, uint8_t code, bool keyboard, RRPadType type, RRRect rect, bool selected);
void rr95_gamepad_glyphs_waiting(void *window, void *dc);
int rr95_gamepad_glyphs_draw(void *window, void *dc, uint32_t color);
void rr95_gamepad_glyphs_format(uint8_t code, bool keyboard, RRPadType type, char *out, size_t size);

#endif
