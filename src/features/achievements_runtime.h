#ifndef RR95_ACHIEVEMENTS_RUNTIME_H
#define RR95_ACHIEVEMENTS_RUNTIME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum RRAchievementText {
    RR_ACH_TEXT_ROW, RR_ACH_TEXT_HELP, RR_ACH_TEXT_TITLE, RR_ACH_TEXT_UNLOCKED_HEADER, RR_ACH_TEXT_MORE,
    RR_ACH_TEXT_COUNT, RR_ACH_TEXT_UNLOCKED_ON, RR_ACH_TEXT_UNLOCKED, RR_ACH_TEXT_LOCKED, RR_ACH_TEXT_SITTING,
    RR_ACH_TEXT_SWITCH, RR_ACH_TEXT_ON, RR_ACH_TEXT_QUIET, RR_ACH_TEXT_OFF, RR_ACH_TEXT_SWITCH_HELP_ON,
    RR_ACH_TEXT_SWITCH_HELP_QUIET, RR_ACH_TEXT_SWITCH_HELP_OFF, RR_ACH_TEXT_SCROLL, RR_ACH_TEXT_CHANGE,
    RR_ACH_TEXT_SAVE_ERROR, RR_ACH_TEXT_ENTRIES
} RRAchievementText;

bool rr95_achievements_add_event(const char *spec);
void rr95_achievements_runtime_startup(void);
void rr95_achievements_runtime_tick(void);
const char *rr95_achievements_text(RRAchievementText text);
void rr95_achievements_trophy(int x, int y, int size, bool gold);
void rr95_achievements_padlock(int x, int y, int size);
void rr95_achievements_date(const char *stored, char *out, size_t size);

#endif
