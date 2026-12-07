#ifndef RR95_PANEL_INPUT_H
#define RR95_PANEL_INPUT_H

#include "menu_navigation.h"
#include "rr95/platform.h"

enum { PANEL_STICK_THRESHOLD = 16000 };

typedef struct PanelInput {
    RRPadState pad;
    RRMenuRepeat navigation;
    uint64_t opened;
    bool events, vertical_first;
} PanelInput;

typedef struct PanelPadStep {
    uint32_t pressed;
    int dx, dy;
    bool repeated;
} PanelPadStep;

typedef struct PanelKeys {
    RRMenuRepeat navigation;
    uintptr_t held[8];
    int count;
    bool blocked;
} PanelKeys;

void panel_key_reset(PanelKeys *keys);
void panel_key_focus(PanelKeys *keys, bool focused);
bool panel_key_event(PanelKeys *keys, unsigned message, uintptr_t *key, intptr_t lparam, uint64_t now);
uintptr_t panel_key_poll(PanelKeys *keys, uint64_t now);

int panel_pad_direction(bool negative, bool positive, int axis);
void panel_input_start(PanelInput *input, const RRPadState *pad, uint64_t now, bool events, bool vertical_first);
PanelPadStep panel_input_event(PanelInput *input, const RREvent *event, const RRPadState *current, uint64_t now);
PanelPadStep panel_input_poll(PanelInput *input, const RRPadState *current, uint64_t now);

#endif
