#ifndef RR95_CD_PLAYER_LOGIC_H
#define RR95_CD_PLAYER_LOGIC_H

#include <stdbool.h>
#include <stdint.h>
#include <rr95/settings.h>

enum { RR95_CD_KEYBOARD, RR95_CD_STANDARD, RR95_CD_CLASSIC, RR95_CD_SLOTS };
enum { RR95_CD_DEFAULT_KEY = 0x86 }; /* Delete in the game's key map. */
uint8_t rr95_cd_binding(unsigned slot);
RRStatus rr95_cd_load_bindings(RRSettingsKey *key);
RRStatus rr95_cd_save_binding(RRSettings *store, unsigned slot, uint8_t code);

/* Disc numbers follow RR_RACE_MUSIC_*; order follows RRMusicOrder. */
enum {
    RR95_CD_ORDERS = 3, RR95_CD_BAND_DISC = 2, RR95_CD_CUSTOM_DISC = 4, RR95_CD_BAND_TRACKS = 14,
    RR95_CD_PC_TRACKS = 6, RR95_CD_COURSE_TRACKS = 5, RR95_CD_POSITION_MAX = 3600000
};

typedef struct RRCdMemory {
    bool settings, song;
    int order;
    bool repeat;
    int disc, track;
    uint32_t position_ms;
} RRCdMemory;
/* Missing switches are written with their defaults; damaged values read as defaults and no song. */
RRStatus rr95_cd_load_memory(RRSettingsKey *key, RRCdMemory *out);
RRStatus rr95_cd_save_order(RRSettings *store, int order, bool repeat);
RRStatus rr95_cd_save_song(RRSettings *store, int disc, int track, uint32_t position_ms);
bool rr95_cd_resume(const RRCdMemory *memory, int choice, int *track, uint32_t *position_ms);

enum {
    RR95_CD_SHOW_MS = 260, RR95_CD_HOLD_MS = 5000, RR95_CD_HIDE_MS = 320,
    RR95_CD_SWAP_MS = 1100, RR95_CD_SKIP_MS = 260, RR95_CD_SCROLL_MS = 240, RR95_CD_DISCS = 5
};

enum { RR_CD_LEFT = 1, RR_CD_RIGHT = 2, RR_CD_UP = 4, RR_CD_DOWN = 8,
       RR_CD_LEAN_LEFT = 16, RR_CD_LEAN_RIGHT = 32, RR_CD_SHOW_HOLD_MS = 300, RR_CD_RESTART_MS = 5000 };
typedef struct RRCdChord {
    uint64_t pressed_at;
    unsigned previous, consumed;
    bool held, used, blocked;
} RRCdChord;
typedef struct RRCdPress {
    unsigned commands;
    bool fallback;
} RRCdPress;
RRCdPress rr95_cd_chord(RRCdChord *chord, bool live, bool held, unsigned directions, uint64_t now);
/* Pad chord: d-pad left/right track, up/down shuffle and repeat, the Lean buttons disc. Sticks only steer. */
enum { RR_CD_PAD_DIRECTIONS = 6 };
extern const unsigned rr95_cd_pad_actions[RR_CD_PAD_DIRECTIONS];
void rr95_cd_pad_codes(uint8_t lean_left, uint8_t lean_right, uint8_t codes[RR_CD_PAD_DIRECTIONS]);

typedef enum { RR95_CD_IDLE, RR95_CD_SHOWING, RR95_CD_HOLDING, RR95_CD_HIDING } RRCdSlide;

typedef struct RRCdFrame {
    bool visible, title;
    float slide;
    float angle, rpm;
    float lid_open;
    int disc;
    float disc_dx, disc_dy, disc_alpha;
    bool title_new;
    bool flicker;
} RRCdFrame;

/* Cue points measured from the first sample of CDSEARCH.WAV. */
enum { RR_CD_LATCH_MS = 267, RR_CD_SEARCH_MS = 338, RR_CD_LOCK_MS = 1600,
       RR_CD_CRUISE_MS = 2000, RR_CD_MUSIC_MS = 2300 };
/* The recording leads the mechanical cues by 50 ms; the swap and spindle keep their own timing. */
enum { RR_CD_CLOSE_MS = 900, RR_CD_SPIN_ORIGIN_MS = RR_CD_CLOSE_MS - RR_CD_LATCH_MS,
       RR_CD_SOUND_AT_MS = RR_CD_SPIN_ORIGIN_MS - 50 };
typedef enum { RR_CD_MOTOR_OFF, RR_CD_MOTOR_START, RR_CD_MOTOR_SEEK, RR_CD_MOTOR_SWAP, RR_CD_MOTOR_SEARCH } RRCdMotorMode;
typedef struct RRCdMotor {
    uint64_t since;
    double angle;
    float rpm;
    RRCdMotorMode mode;
} RRCdMotor;

typedef struct RRCdAnim {
    uint64_t shown_at, hide_at, swap_at, skip_at, title_until;
    int disc, old_disc;
    RRCdMotor motor;
    bool active, swapping, pinned;
} RRCdAnim;

int rr95_cd_cycle(int current, int direction, const bool available[RR95_CD_DISCS], const int order[RR95_CD_DISCS]);
int rr95_cd_song_step(int current, int direction, const bool *present, int count);
enum { RR_CD_LCD_COLS = 77, RR_CD_LCD_ROWS = 26, RR_CD_LCD_UNLIT = 22, RR_CD_LCD_LIT = 246 };
/* Dot opacity over the glass. A NULL readout shows just the unenergized matrix. */
typedef uint8_t RRCdMatrix[RR_CD_LCD_ROWS][RR_CD_LCD_COLS];
typedef struct RRCdReadout {
    const char *title, *detail;
    unsigned track, seconds, scroll_tick;
    int shuffle;
    bool repeat;
} RRCdReadout;
void rr95_cd_lcd(RRCdMatrix dots, int cols, int rows, const RRCdReadout *state);

void rr95_cd_anim_reset(RRCdAnim *anim, int disc);
void rr95_cd_anim_show(RRCdAnim *anim, uint64_t now);
void rr95_cd_anim_skip(RRCdAnim *anim, uint64_t now);
void rr95_cd_anim_swap(RRCdAnim *anim, int disc, uint64_t now);
void rr95_cd_anim_search(RRCdAnim *anim, int disc, uint64_t now);
void rr95_cd_anim_hide(RRCdAnim *anim);
void rr95_cd_anim_pin(RRCdAnim *anim, bool pinned, uint64_t now);
bool rr95_cd_anim_frame(RRCdAnim *anim, uint64_t now, RRCdFrame *out);

#endif
