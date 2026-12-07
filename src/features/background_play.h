#ifndef RR95_BACKGROUND_PLAY_H
#define RR95_BACKGROUND_PLAY_H

#include "rr95/settings.h"
#include <stdbool.h>

typedef struct RRBackgroundRace {
    bool racing, network, demo, active, paused, countdown_held;
} RRBackgroundRace;

bool rr95_background_play_startup(RRSettings *settings);
bool rr95_background_game_enabled(void);
bool rr95_background_game_select(bool enabled);

bool rr95_background_play_runs(bool focused);
bool rr95_background_play_pause_wanted(bool focused, const RRBackgroundRace *race);
void rr95_background_play_race_state(RRBackgroundRace *race);
bool rr95_background_play_focus(bool focused);

#endif
