#ifndef RR95_ACHIEVEMENTS_H
#define RR95_ACHIEVEMENTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "rr95/settings.h"

typedef enum RRAchievementSwitch {
    RR_ACH_ON, RR_ACH_QUIET, RR_ACH_OFF, RR_ACH_SWITCH_COUNT
} RRAchievementSwitch;

typedef enum RRAchievementId {
    RR_ACH_CITY_MASTER, RR_ACH_PENINSULA_MASTER, RR_ACH_NAPA_MASTER, RR_ACH_CROWD_CONTROL, RR_ACH_SIERRA_MASTER,
    RR_ACH_PACIFIC_COAST_MASTER, RR_ACH_THRASH_CHAMPION, RR_ACH_MOST_WANTED, RR_ACH_BIG_GAME_CHAMPION,
    RR_ACH_EVERY_FACE, RR_ACH_LEGEND, RR_ACH_COUNT
} RRAchievementId;

enum {
    RR_ACH_COURSES = 5, RR_ACH_LEVELS = 5, RR_ACH_CHARACTERS = 8, RR_ACH_CROWD = 250, RR_ACH_LAST_LEVEL = 4,
    RR_ACH_MODE_THRASH = 1, RR_ACH_MODE_BIG_GAME = 2, RR_ACH_MODE_NETWORK = 3,
    RR_ACH_OUTCOME_CLEAR = 2, RR_ACH_COP_LOTS = 2, RR_ACH_MEAN = 2,
    RR_ACH_QUEUE = 32, RR_ACH_FILE_LIMIT = 64 * 1024, RR_ACH_LINE_LIMIT = 512, RR_ACH_EXTRA_LINES = 128,
    RR_ACH_FADE_IN_MS = 300, RR_ACH_HOLD_MS = 4000, RR_ACH_FADE_OUT_MS = 600, RR_ACH_GAP_MS = 300
};

typedef struct RRAchievementDef {
    const char *id;
    const char *name;
    const char *line;
    const char *detail;
    int course;
    int target;
} RRAchievementDef;

/* Facts about one race, read when it starts. course 1 to 5 is The City, Sierra Nevada, The Peninsula, Napa Valley,
 * Pacific Coast Highway; level 0 to 4; character 1 to 8; riders is the computer riders on the grid, -1 when the
 * original field ran. cop_frequency, cop_aggression and rider_aggression are the values that shaped the race. */
typedef struct RRRaceFacts {
    int mode, course, level, character, riders;
    int cop_frequency, cop_aggression, rider_aggression;
    bool demo, cheats, network;
} RRRaceFacts;

typedef struct RRAchievementToast {
    int id;
    int more;
    uint8_t opacity;
    float slide;
    uint64_t serial;
} RRAchievementToast;

typedef struct RRToastRect {
    int32_t x, y, width, height;
} RRToastRect;

extern const RRAchievementDef rr_achievement_defs[RR_ACH_COUNT];

void rr_ach_reset(void);
bool rr_ach_open(const char *path);
const char *rr_ach_path(void);
bool rr_ach_file_was_bad(void);
bool rr_ach_save(void);

void rr_ach_set_switch(RRAchievementSwitch value);
RRAchievementSwitch rr_ach_switch(void);
void rr_ach_set_test(bool test_flag, bool test_switches);

bool rr_ach_unlocked(int id);
const char *rr_ach_date(int id);
int rr_ach_unlocked_count(void);
int rr_ach_progress(int id, int *target);
int rr_ach_streak(int course);
uint32_t rr_ach_champions(void);
int rr_ach_find(const char *id);
size_t rr_ach_extra_count(void);

bool rr_ach_counts(const RRRaceFacts *facts);
void rr_ach_race_begin(const RRRaceFacts *facts);
void rr_ach_race_cheated(void);
void rr_ach_race_end(int outcome, int place);
void rr_ach_game_beaten(int mode, int character, bool demo, bool cheats, bool network);
void rr_ach_mode_change(int mode);
bool rr_ach_force(const char *event);

int rr_ach_queue_length(void);
bool rr_ach_toast(uint64_t now_ms, bool paused, RRAchievementToast *out);
RRToastRect rr_ach_toast_rect(int32_t picture_x, int32_t picture_y, uint32_t picture_width, uint32_t picture_height);
bool rr_ach_toast_inside(RRToastRect toast, int32_t picture_x, int32_t picture_y, uint32_t picture_width,
                         uint32_t picture_height);

bool rr95_achievements_startup(RRSettings *settings, const char *settings_path, const char *file);
void rr95_achievements_shutdown(void);
bool rr95_achievements_select(RRAchievementSwitch value);
const char *rr95_achievements_switch_name(RRAchievementSwitch value);

#endif
