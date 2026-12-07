#ifndef RR95_DISPLAY_OPTIONS_H
#define RR95_DISPLAY_OPTIONS_H

#include "../settings/display_settings.h"

bool rr95_apply_display(const RRDisplaySettings *settings);
bool rr95_select_monitor(uint32_t monitor);
bool rr95_select_scaling(bool integer_scaling);
/* Alt+Enter saves the mode; consume its repeats and key-up before legacy input. */
bool rr95_display_hotkey(const RREvent *event, bool alt_down);

#endif
