#ifndef RR95_RIDER_COLORS_H
#define RR95_RIDER_COLORS_H

#include <stdbool.h>
#include <stdint.h>
#include "rider_livery.h"
#include "rr95/settings.h"

enum { RR95_LIVERY_SLOTS = 8 };
enum { RR95_SPIN_STEPS = 3, RR95_SPIN_OPENING = 3, RR95_SPIN_STEP_MS = 350, RR95_SPIN_EASE_MS = 470,
       RR95_SPIN_HOLD_MS = 800 };

typedef enum RRRiderColorsText {
    RR_RIDER_ROW, RR_RIDER_HELP, RR_RIDER_TITLE, RR_RIDER_FOR_CAREER, RR_RIDER_FOR_ALL, RR_RIDER_PRESET,
    RR_RIDER_RIVAL, RR_RIDER_HELMET, RR_RIDER_STRIPE, RR_RIDER_SUIT, RR_RIDER_BIKE, RR_RIDER_ON,
    RR_RIDER_OFF, RR_RIDER_OUTFITS, RR_RIDER_DONE, RR_RIDER_ORIGINAL, RR_RIDER_SATURN, RR_RIDER_FIXED, RR_RIDER_RANDOM,
    RR_RIDER_OWN, RR_RIDER_BRIGHTNESS, RR_RIDER_EMPTY, RR_RIDER_OUTFIT_N, RR_RIDER_SAVE_OUTFIT, RR_RIDER_SAVE,
    RR_RIDER_DELETE, RR_RIDER_NAME_TITLE, RR_RIDER_NAME_HELP, RR_RIDER_MOVE, RR_RIDER_SELECT, RR_RIDER_TURN,
    RR_RIDER_RIDER_N, RR_RIDER_SAVE_ERROR, RR_RIDER_DELETE_ASK, RR_RIDER_SHOW_STRIPE, RR_RIDER_AUTO_SPIN,
    RR_RIDER_USE, RR_RIDER_YOUR_COLORS, RR_RIDER_FULL, RR_RIDER_HUE, RR_RIDER_MOVE_COLOR, RR_RIDER_SPIN, RR_RIDER_LEAVE_TITLE, RR_RIDER_LEAVE_BODY,
    RR_RIDER_KEEP_EDITING, RR_RIDER_LEAVE, RR_RIDER_CHANGE,
    RR_RIDER_TEXT_COUNT
} RRRiderColorsText;

bool rr95_rider_colors_startup(RRSettings *settings, const char *data_directory);
bool rr95_rider_colors_available(void);
bool rr95_rider_colors_auto_spin(void);
bool rr95_rider_colors_set_auto_spin(bool on);
int rr95_rider_colors_spin_frame(int angle, bool *mirror);
int rr95_rider_colors_spin_delay(int angle);
const RRLiveryContext *rr95_rider_colors_context(void);
const char *rr95_rider_colors_text(RRRiderColorsText text);
const char *rr95_rider_colors_row_text(void);

bool rr95_rider_colors_for_career(void);
void rr95_rider_colors_current(RRLivery *out);
bool rr95_rider_colors_choose(const RRLivery *livery);
int rr95_rider_colors_preview_row(void);
void rr95_rider_colors_preview(const RRLivery *livery, uint8_t out[256]);

bool rr95_rider_colors_slot(int slot, RRLivery *out);
bool rr95_rider_colors_store_slot(int slot, const RRLivery *livery);
bool rr95_rider_colors_clear_slot(int slot);

bool rr95_rider_colors_apply_row(int row);
void rr95_rider_colors_restore_row(void);
/* The paint row the player's free colors are in this race and their rr95_livery_true_colors, or -1. */
int rr95_rider_colors_true_row(const uint32_t **colors);

#endif
