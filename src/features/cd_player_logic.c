#include "cd_player_logic.h"
#include "../settings/settings_schema.h"
#include "../shim/pad_map.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

enum { STOP_END = 200, OPEN_END = 350, OUT_END = 550, IN_END = 750 };
enum { CD_RPM = 325 };
#define DEG_PER_MS_PER_RPM (360.0 / 60000.0)
#define OUT_X (-0.35f)
#define OUT_Y (-1.25f)

static uint8_t bindings[RR95_CD_SLOTS];

static bool valid_pad(uint8_t code) { return code <= RR_JOY_BUTTON_COUNT || (code >= 0x21 && code <= 0x2a); }

uint8_t rr95_cd_binding(unsigned slot) { return slot < RR95_CD_SLOTS ? bindings[slot] : 0; }

RRStatus rr95_cd_load_bindings(RRSettingsKey *key)
{
    static const uint8_t defaults[RR95_CD_SLOTS] = {RR95_CD_DEFAULT_KEY, RR_JOY_START, RR_JOY_START};
    uint8_t value[sizeof bindings];
    size_t size = sizeof value;
    RRSettingType type;
    memcpy(bindings, defaults, sizeof bindings);
    RRStatus result = rr_settings_get(key, "RR95MusicControls", &type, value, &size);
    if (result == RR_OK) {
        if (type != RR_SETTING_BINARY || size != sizeof value ||
            !valid_pad(value[RR95_CD_STANDARD]) || !valid_pad(value[RR95_CD_CLASSIC])) return RR_ERROR_CORRUPT_DATA;
        memcpy(bindings, value, sizeof bindings);
        if (bindings[RR95_CD_KEYBOARD]) return RR_OK;
        /* Older saves used zero to follow Dismount. Keep their two controller bindings. */
        bindings[RR95_CD_KEYBOARD] = RR95_CD_DEFAULT_KEY;
    } else if (result != RR_ERROR_NOT_FOUND) {
        return result == RR_ERROR_BUFFER_SIZE ? RR_ERROR_CORRUPT_DATA : result;
    }
    return rr_settings_set(key, "RR95MusicControls", RR_SETTING_BINARY, bindings, sizeof bindings);
}

RRStatus rr95_cd_save_binding(RRSettings *store, unsigned slot, uint8_t code)
{
    if (slot >= RR95_CD_SLOTS || (slot == RR95_CD_KEYBOARD ? !code : !valid_pad(code))) return RR_ERROR_ARGUMENT;
    RRSettingsKey *key = NULL;
    RRStatus result = rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key);
    if (result != RR_OK) return result;
    uint8_t value[sizeof bindings];
    memcpy(value, bindings, sizeof value);
    value[slot] = code;
    result = rr_settings_set(key, "RR95MusicControls", RR_SETTING_BINARY, value, sizeof value);
    if (result == RR_OK) {
        result = rr_settings_flush(store);
        if (result == RR_OK) memcpy(bindings, value, sizeof bindings);
        else rr_settings_set(key, "RR95MusicControls", RR_SETTING_BINARY, bindings, sizeof bindings);
    }
    rr_settings_close_key(key);
    return result;
}

static bool read_number(RRSettingsKey *key, const char *name, uint32_t bytes, uint32_t *value)
{
    uint8_t data[4] = {0};
    size_t size = sizeof data;
    RRSettingType type;
    if (rr_settings_get(key, name, &type, data, &size) != RR_OK || size != bytes ||
        (type != RR_SETTING_BINARY && type != RR_SETTING_UINT32)) return false;
    *value = data[0] | (uint32_t)data[1] << 8 | (uint32_t)data[2] << 16 | (uint32_t)data[3] << 24;
    return true;
}

static RRStatus put_number(RRSettingsKey *key, const char *name, uint32_t value, bool flag)
{
    uint8_t data[4] = {(uint8_t)value, (uint8_t)(value >> 8), (uint8_t)(value >> 16), (uint8_t)(value >> 24)};
    return rr_settings_set(key, name, flag ? RR_SETTING_BINARY : RR_SETTING_UINT32, data, flag ? 1 : 4);
}

static int track_count(int disc)
{
    return disc == RR95_CD_BAND_DISC || disc == RR95_CD_CUSTOM_DISC ? RR95_CD_BAND_TRACKS :
        !disc ? RR95_CD_PC_TRACKS :
        disc > 0 && disc < RR95_CD_DISCS ? RR95_CD_COURSE_TRACKS : 0;
}

RRStatus rr95_cd_load_memory(RRSettingsKey *key, RRCdMemory *out)
{
    *out = (RRCdMemory){.settings = true, .disc = -1};
    static const char *const switches[] = {"RR95CDRememberSettings", "RR95CDRememberSong"};
    bool *values[] = {&out->settings, &out->song};
    for (int i = 0; i < 2; ++i) {
        uint32_t flag;
        if (read_number(key, switches[i], 1, &flag) && flag <= 1) *values[i] = flag != 0;
        else {
            RRStatus status = put_number(key, switches[i], *values[i], true);
            if (status != RR_OK) return status;
        }
    }
    uint32_t order, repeat, disc, track, position;
    if (out->settings) {
        if (read_number(key, "RR95CDOrder", 4, &order) && order < RR95_CD_ORDERS) out->order = (int)order;
        if (read_number(key, "RR95CDRepeat", 1, &repeat) && repeat <= 1) out->repeat = repeat != 0;
    }
    if (out->song && read_number(key, "RR95CDDisc", 4, &disc) && disc < RR95_CD_DISCS &&
        read_number(key, "RR95CDTrack", 4, &track) && (int)track < track_count((int)disc) &&
        read_number(key, "RR95CDPosition", 4, &position) && position <= RR95_CD_POSITION_MAX) {
        out->disc = (int)disc;
        out->track = (int)track;
        out->position_ms = position;
    }
    return RR_OK;
}

static RRStatus save_values(RRSettings *store, const char *const *names, const uint32_t *values, const bool *flags,
                            int count)
{
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key);
    for (int i = 0; status == RR_OK && i < count; ++i) status = put_number(key, names[i], values[i], flags[i]);
    if (status == RR_OK) status = rr_settings_flush(store);
    rr_settings_close_key(key);
    return status;
}

RRStatus rr95_cd_save_order(RRSettings *store, int order, bool repeat)
{
    if (!store || order < 0 || order >= RR95_CD_ORDERS) return RR_ERROR_ARGUMENT;
    static const char *const names[] = {"RR95CDOrder", "RR95CDRepeat"};
    return save_values(store, names, (const uint32_t[]){(uint32_t)order, repeat}, (const bool[]){false, true}, 2);
}

RRStatus rr95_cd_save_song(RRSettings *store, int disc, int track, uint32_t position_ms)
{
    if (!store || disc < 0 || track < 0 || track >= track_count(disc)) return RR_ERROR_ARGUMENT;
    if (position_ms > RR95_CD_POSITION_MAX) position_ms = 0;
    static const char *const names[] = {"RR95CDDisc", "RR95CDTrack", "RR95CDPosition"};
    return save_values(store, names, (const uint32_t[]){(uint32_t)disc, (uint32_t)track, position_ms},
                       (const bool[]){false, false, false}, 3);
}

bool rr95_cd_resume(const RRCdMemory *memory, int choice, int *track, uint32_t *position_ms)
{
    if (!memory || !memory->song || memory->disc < 0 || memory->disc != choice ||
        memory->track < 0 || memory->track >= track_count(memory->disc) || memory->position_ms > RR95_CD_POSITION_MAX)
        return false;
    *track = memory->track;
    *position_ms = memory->position_ms;
    return true;
}

int rr95_cd_cycle(int current, int direction, const bool available[RR95_CD_DISCS], const int order[RR95_CD_DISCS])
{
    int at = -1;
    for (int i = 0; i < RR95_CD_DISCS; ++i) if (order[i] == current) at = i;
    if (at < 0) at = direction >= 0 ? RR95_CD_DISCS - 1 : 0;
    for (int step = 1; step <= RR95_CD_DISCS; ++step) {
        int i = ((at + (direction >= 0 ? step : -step)) % RR95_CD_DISCS + RR95_CD_DISCS) % RR95_CD_DISCS;
        if (available[order[i]]) return order[i] == current ? -1 : order[i];
    }
    return -1;
}

int rr95_cd_song_step(int current, int direction, const bool *present, int count)
{
    if (count <= 0) return -1;
    int at = current >= 0 && current < count ? current : (direction >= 0 ? count - 1 : 0);
    for (int step = 1; step <= count; ++step) {
        int i = ((at + (direction >= 0 ? step : -step)) % count + count) % count;
        if (!present || present[i]) return i;
    }
    return -1;
}

const unsigned rr95_cd_pad_actions[RR_CD_PAD_DIRECTIONS] = {RR_CD_LEFT, RR_CD_RIGHT, RR_CD_UP, RR_CD_DOWN,
                                                            RR_CD_LEAN_LEFT, RR_CD_LEAN_RIGHT};

void rr95_cd_pad_codes(uint8_t lean_left, uint8_t lean_right, uint8_t codes[RR_CD_PAD_DIRECTIONS])
{
    static const uint8_t dpad[] = {0x24, 0x22, 0x21, 0x23};
    memcpy(codes, dpad, sizeof dpad);
    codes[4] = lean_left <= RR_JOY_BUTTON_COUNT ? lean_left : 0;
    codes[5] = lean_right <= RR_JOY_BUTTON_COUNT ? lean_right : 0;
}

RRCdPress rr95_cd_chord(RRCdChord *chord, bool live, bool held, unsigned directions, uint64_t now)
{
    RRCdPress result = {0};
    unsigned fresh = directions & ~chord->previous;
    chord->previous = directions;
    chord->consumed &= directions;
    if (!live || chord->blocked) {
        chord->blocked = held;
        chord->held = chord->used = false;
        chord->consumed = 0;
        return result;
    }
    if (held) {
        if (!chord->held) { chord->pressed_at = now; chord->used = false; }
        result.commands = fresh;
        chord->consumed |= fresh;
        chord->used |= fresh != 0;
    } else if (chord->held) {
        result.fallback = !chord->used && now - chord->pressed_at < RR_CD_SHOW_HOLD_MS;
    }
    chord->held = held;
    return result;
}

/* Columns of a 5 by 7 character cell, low bit at the top. */
static const uint8_t lcd_font[128][5] = {
    ['0']={62,81,73,69,62}, ['1']={0,66,127,64,0}, ['2']={98,81,73,73,70}, ['3']={34,65,73,73,54},
    ['4']={24,20,18,127,16}, ['5']={39,69,69,69,57}, ['6']={60,74,73,73,48}, ['7']={1,113,9,5,3},
    ['8']={54,73,73,73,54}, ['9']={6,73,73,41,30},
    ['A']={126,9,9,9,126}, ['B']={127,73,73,73,54}, ['C']={62,65,65,65,34}, ['D']={127,65,65,34,28},
    ['E']={127,73,73,73,65}, ['F']={127,9,9,9,1}, ['G']={62,65,73,73,58}, ['H']={127,8,8,8,127},
    ['I']={0,65,127,65,0}, ['J']={32,64,65,63,1}, ['K']={127,8,20,34,65}, ['L']={127,64,64,64,64},
    ['M']={127,2,12,2,127}, ['N']={127,4,8,16,127}, ['O']={62,65,65,65,62}, ['P']={127,9,9,9,6},
    ['Q']={62,65,81,33,94}, ['R']={127,9,25,41,70}, ['S']={38,73,73,73,50}, ['T']={1,1,127,1,1},
    ['U']={63,64,64,64,63}, ['V']={31,32,64,32,31}, ['W']={127,32,24,32,127}, ['X']={99,20,8,20,99},
    ['Y']={7,8,112,8,7}, ['Z']={97,81,73,69,67},
    ['a']={32,84,84,84,120}, ['b']={127,68,68,68,56}, ['c']={56,68,68,68,32}, ['d']={56,68,68,68,127},
    ['e']={56,84,84,84,24}, ['f']={8,126,9,1,2}, ['g']={12,82,82,82,62}, ['h']={127,8,4,4,120},
    ['i']={0,68,125,64,0}, ['j']={32,64,68,61,0}, ['k']={127,16,40,68,0}, ['l']={0,65,127,64,0},
    ['m']={124,4,120,4,120}, ['n']={124,8,4,4,120}, ['o']={56,68,68,68,56}, ['p']={126,18,18,18,12},
    ['q']={12,18,18,18,126}, ['r']={124,8,4,4,8}, ['s']={72,84,84,84,32}, ['t']={4,63,68,64,32},
    ['u']={60,64,64,32,124}, ['v']={28,32,64,32,28}, ['w']={60,64,48,64,60}, ['x']={68,40,16,40,68},
    ['y']={12,80,80,80,60}, ['z']={68,100,84,76,68},
    ['?']={2,1,89,5,2}, ['!']={0,0,95,0,0}, ['&']={54,73,85,34,80}, ['/']={32,16,8,4,2},
    ['-']={8,8,8,8,8}, [':']={0,0,54,0,0}, ['.']={0,0,64,0,0}, [',']={0,64,32,0,0},
    ['\'']={0,0,3,0,0}, ['(']={0,28,34,65,0}, [')']={0,65,34,28,0}, ['+']={8,8,62,8,8}
};

static void lcd_glyph(RRCdMatrix dots, int x, int y, const uint8_t *bits, int width, uint8_t ink)
{
    for (int i = 0; i < width; ++i)
        for (int j = 0; j < 7; ++j)
            if (bits[i] & (1 << j)) dots[y + j][x + i] = ink;
}

const uint8_t* rr95_cd_font_glyph(unsigned c)
{
    static const char latin[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
    if (c >= 192) c = (uint8_t)latin[c - 192];
    if (c < 32 || c >= 127) c = '?';
    return lcd_font[c];
}

enum { LCD_FIRST_HOLD = 4, LCD_LAST_HOLD = 4, LCD_WRAP_SPACES = 3, LCD_PAGE_TICKS = 12 };

static unsigned lcd_page_ticks(const char *text, int cols)
{
    int extra = (int)strlen(text) - (cols + 1) / 6;
    int read_ticks = LCD_FIRST_HOLD + extra + LCD_LAST_HOLD + 1;
    return (unsigned)(read_ticks > LCD_PAGE_TICKS ? read_ticks : LCD_PAGE_TICKS);
}

static void lcd_line(RRCdMatrix dots, int x, int y, int width, const char *text, unsigned tick)
{
    int cells = (width + 1) / 6, length = (int)strlen(text), extra = length - cells;
    int tape = length + LCD_WRAP_SPACES, first = 0;
    if (extra > 0) {
        int step = (int)(tick % (unsigned)(tape + LCD_FIRST_HOLD + LCD_LAST_HOLD)) - LCD_FIRST_HOLD;
        if (step > extra) step = step > extra + LCD_LAST_HOLD ? step - LCD_LAST_HOLD : extra;
        if (step > 0) first = step;
    }
    for (int i = 0; i < cells; ++i) {
        int at = extra > 0 ? (first + i) % tape : i;
        if (at >= length) continue;
        unsigned c = (uint8_t)text[at];
        /* Original song metadata is ANSI. Fold Latin accents to the display's base alphabet. */
        static const char latin[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
        if (c >= 192) c = latin[c - 192];
        if (c < 32 || c >= 127) c = '?';
        lcd_glyph(dots, x + 6 * i, y, lcd_font[c], 5, RR_CD_LCD_LIT);
    }
}

void rr95_cd_lcd(RRCdMatrix dots, int cols, int rows, const RRCdReadout *state)
{
    static const uint8_t play[] = {127, 62, 28, 8};
    static const uint8_t mix[] = {34, 34, 20, 8, 20, 34, 34, 119, 34};
    static const uint8_t loop[] = {28, 34, 34, 114, 34, 39, 34, 34, 28};
    memset(dots, 0, sizeof(RRCdMatrix));
    if (cols > RR_CD_LCD_COLS) cols = RR_CD_LCD_COLS;
    if (rows > RR_CD_LCD_ROWS) rows = RR_CD_LCD_ROWS;
    if (cols < 5 || rows < 7) return;
    int lines = rows >= 23 ? 3 : rows >= 15 ? 2 : 1;
    int top = lines == 1 ? (rows - 7) / 2 : 0;
    /* The status symbols can span columns. The text rows have a clear gutter between character cells. */
    for (int line = 0; line < lines; ++line) {
        int y = lines == 1 ? top : line * (rows - 7) / (lines - 1);
        for (int dy = 0; dy < 7; ++dy)
            for (int x = 0; x < cols; ++x)
                if (!line || (x % 6 < 5 && x / 6 < (cols + 1) / 6)) dots[y + dy][x] = RR_CD_LCD_UNLIT;
    }
    if (!state) return;
    unsigned tick = state->scroll_tick;
    if (lines >= 2) lcd_line(dots, 0, rows - 7, cols, state->title, tick);
    if (lines == 3) lcd_line(dots, 0, (rows - 7) / 2, cols, state->detail, tick);
    else {
        unsigned detail = state->detail[0] ? lcd_page_ticks(state->detail, cols) : 0;
        unsigned title = lines == 1 ? lcd_page_ticks(state->title, cols) : 0;
        tick %= LCD_PAGE_TICKS + detail + title;
        if (tick >= LCD_PAGE_TICKS) {
            tick -= LCD_PAGE_TICKS;
            if (tick < detail) lcd_line(dots, 0, top, cols, state->detail, tick);
            else lcd_line(dots, 0, top, cols, state->title, tick - detail);
            return;
        }
    }
    int right = cols, x = 0;
    if (cols >= 36) {
        if (cols >= 70 || state->repeat) {
            lcd_glyph(dots, right - 9, top, loop, 9, state->repeat ? RR_CD_LCD_LIT : 42);
            right -= 11;
        }
        if (cols >= 70 || state->shuffle) {
            if (state->shuffle == 2 && right >= 36) {
                lcd_glyph(dots, right - 5, top, lcd_font['A'], 5, RR_CD_LCD_LIT);
                right -= 6;
            }
            lcd_glyph(dots, right - 9, top, mix, 9, state->shuffle ? RR_CD_LCD_LIT : 42);
            right -= 11;
        }
    }
    if (right >= 17) { lcd_glyph(dots, 0, top, play, 4, RR_CD_LCD_LIT); x = 6; }
    char number[16];
    snprintf(number, sizeof number, "%02u", state->track % 100);
    lcd_line(dots, x, top, right - x, number, 0);
    char minutes[12], seconds[4];
    snprintf(minutes, sizeof minutes, "%02u", state->seconds / 60);
    snprintf(seconds, sizeof seconds, "%02u", state->seconds % 60);
    int minute_width = (int)strlen(minutes) * 6, clock_width = minute_width + 13;
    int clock_x = x + 18; /* One empty character cell between track number and elapsed time. */
    if (clock_x + clock_width > right) clock_x = x + 14;
    if (clock_x + clock_width <= right) {
        lcd_line(dots, clock_x, top, minute_width, minutes, 0);
        lcd_glyph(dots, clock_x + minute_width, top, lcd_font[':'] + 2, 1, RR_CD_LCD_LIT);
        lcd_line(dots, clock_x + minute_width + 2, top, 11, seconds, 0);
    }
}

static float ease_out(float t)
{
    if (t <= 0) return 0;
    if (t >= 1) return 1;
    float u = 1 - t;
    return 1 - u * u * u;
}

static float ease_in_out(float t)
{
    if (t <= 0) return 0;
    if (t >= 1) return 1;
    return t * t * (3 - 2 * t);
}

typedef struct MotorKey { unsigned ms; float rpm; } MotorKey;

/* Integrate the speed ramps from their event time, even if the popup was hidden or a frame was missed. */
static void motor_pose(const RRCdMotor *motor, uint64_t now, double *angle, float *rpm)
{
    static const MotorKey startup[] = {{110, 76}, {205, 22}, {390, 183}, {490, 121}, {760, 275}, {1090, CD_RPM}};
    static const MotorKey search[] = {{RR_CD_SEARCH_MS, 0}, {465, 87}, {575, 0}, {642, 0}, {825, 169},
                                      {942, 31}, {1120, 144}, {1250, 0}, {1325, 0}, {1470, 110},
                                      {RR_CD_LOCK_MS, 48}, {RR_CD_CRUISE_MS, CD_RPM}};
    bool timed = motor->mode == RR_CD_MOTOR_SEARCH;
    static const MotorKey brake[] = {{STOP_END, 0}};
    const MotorKey seek[] = {{110, motor->rpm * 0.82f}, {430, CD_RPM}};
    const MotorKey *keys = startup;
    size_t count = sizeof startup / sizeof startup[0];
    uint64_t ms = now > motor->since ? now - motor->since : 0;
    double phase = motor->angle;
    float rate = motor->rpm;
    if (motor->mode == RR_CD_MOTOR_OFF) { *angle = phase; *rpm = 0; return; }
    if (motor->mode == RR_CD_MOTOR_SEEK) {
        keys = seek;
        count = sizeof seek / sizeof seek[0];
    } else if (motor->mode == RR_CD_MOTOR_SWAP || timed) {
        if (ms < OUT_END) { keys = brake; count = 1; }
        else {
            phase = rate = 0;
            unsigned origin = timed ? RR_CD_SPIN_ORIGIN_MS : RR_CD_CLOSE_MS;
            ms = ms > origin ? ms - origin : 0;
            if (timed) { keys = search; count = sizeof search / sizeof search[0]; }
        }
    }
    unsigned prev = 0;
    for (size_t i = 0; ms && i < count; ++i) {
        unsigned span = keys[i].ms - prev;
        unsigned t = ms < span ? (unsigned)ms : span;
        float next = t == span ? keys[i].rpm : rate + (keys[i].rpm - rate) * t / span;
        phase += (rate + next) * 0.5 * t * DEG_PER_MS_PER_RPM;
        rate = next;
        ms -= t;
        prev = keys[i].ms;
    }
    /* Both terminal rates (stopped and 325 RPM) make whole turns per minute. */
    phase += (ms % 60000) * DEG_PER_MS_PER_RPM * rate;
    *angle = fmod(phase, 360.0);
    *rpm = rate;
}

static void motor_event(RRCdAnim *anim, RRCdMotorMode mode, uint64_t now)
{
    RRCdMotor next = {.since = now, .mode = mode};
    motor_pose(&anim->motor, now, &next.angle, &next.rpm);
    anim->motor = next;
}

void rr95_cd_anim_reset(RRCdAnim *anim, int disc)
{
    memset(anim, 0, sizeof *anim);
    anim->disc = anim->old_disc = disc;
}

static float slide_at(const RRCdAnim *anim, uint64_t now)
{
    if (!anim->active) return 0;
    if (now >= anim->hide_at) return 1 - ease_out((float)(now - anim->hide_at) / RR95_CD_HIDE_MS);
    return ease_out((float)(now - anim->shown_at) / RR95_CD_SHOW_MS);
}

void rr95_cd_anim_show(RRCdAnim *anim, uint64_t now)
{
    float slide = slide_at(anim, now);
    if (!anim->active || now >= anim->hide_at) {
        float p = slide >= 1 ? 1 : 1 - cbrtf(1 - slide);
        anim->shown_at = now - (uint64_t)(p * RR95_CD_SHOW_MS);
    }
    if (anim->motor.mode == RR_CD_MOTOR_OFF) motor_event(anim, RR_CD_MOTOR_START, now);
    anim->active = true;
    uint64_t hide = now + RR95_CD_HOLD_MS;
    if (anim->shown_at + RR95_CD_SHOW_MS > now) hide = anim->shown_at + RR95_CD_SHOW_MS + RR95_CD_HOLD_MS;
    if (anim->swapping && anim->swap_at + RR95_CD_SWAP_MS + RR95_CD_HOLD_MS / 2 > hide)
        hide = anim->swap_at + RR95_CD_SWAP_MS + RR95_CD_HOLD_MS / 2;
    if (anim->pinned) {
        if (hide > anim->title_until || now >= anim->title_until) anim->title_until = hide;
        anim->hide_at = UINT64_MAX / 2;
    } else if (hide > anim->hide_at || now >= anim->hide_at) {
        anim->hide_at = anim->title_until = hide;
    }
}

void rr95_cd_anim_pin(RRCdAnim *anim, bool pinned, uint64_t now)
{
    anim->pinned = pinned;
    if (pinned) rr95_cd_anim_show(anim, now);
    else if (anim->active) anim->hide_at = anim->title_until > now ? anim->title_until : now;
}

void rr95_cd_anim_skip(RRCdAnim *anim, uint64_t now)
{
    anim->skip_at = now;
    rr95_cd_anim_show(anim, now);
    if ((anim->motor.mode != RR_CD_MOTOR_SWAP || now - anim->motor.since >= RR_CD_CLOSE_MS) &&
        (anim->motor.mode != RR_CD_MOTOR_SEARCH || now - anim->motor.since >= RR_CD_SOUND_AT_MS + RR_CD_MUSIC_MS))
        motor_event(anim, RR_CD_MOTOR_SEEK, now);
}

void rr95_cd_anim_swap(RRCdAnim *anim, int disc, uint64_t now)
{
    if (anim->swapping && now - anim->swap_at < OUT_END) {
        anim->disc = disc;
    } else {
        anim->old_disc = anim->disc;
        anim->disc = disc;
        motor_event(anim, RR_CD_MOTOR_SWAP, now);
        anim->swap_at = now;
        anim->swapping = true;
    }
    rr95_cd_anim_show(anim, now);
}

void rr95_cd_anim_search(RRCdAnim *anim, int disc, uint64_t now)
{
    if (!anim->swapping || now - anim->swap_at >= OUT_END) anim->old_disc = anim->disc;
    motor_event(anim, RR_CD_MOTOR_SEARCH, now);
    anim->disc = disc;
    anim->swap_at = now;
    anim->skip_at = 0;
    anim->swapping = true;
    rr95_cd_anim_show(anim, now);
}

void rr95_cd_anim_hide(RRCdAnim *anim)
{
    anim->active = anim->swapping = false;
    anim->motor = (RRCdMotor){0};
    anim->skip_at = 0;
}

bool rr95_cd_anim_frame(RRCdAnim *anim, uint64_t now, RRCdFrame *out)
{
    memset(out, 0, sizeof *out);
    out->disc = anim->disc;
    out->disc_alpha = 1;
    out->title_new = true;
    if (!anim->active) return false;
    if (now >= anim->hide_at + RR95_CD_HIDE_MS && !anim->swapping) {
        anim->active = false;
        return false;
    }
    if (anim->swapping) {
        uint64_t t = now - anim->swap_at;
        if (t >= RR95_CD_SWAP_MS) {
            anim->swapping = false;
        } else {
            if (t >= STOP_END && t < OPEN_END) out->lid_open = ease_in_out((float)(t - STOP_END) / (OPEN_END - STOP_END));
            else if (t >= OPEN_END && t < IN_END) out->lid_open = 1;
            else if (t >= IN_END && t < RR_CD_CLOSE_MS)
                out->lid_open = 1 - ease_in_out((float)(t - IN_END) / (RR_CD_CLOSE_MS - IN_END));
            if (t < OUT_END) {
                out->disc = anim->old_disc;
                out->title_new = false;
                if (t >= OPEN_END) {
                    float k = ease_in_out((float)(t - OPEN_END) / (OUT_END - OPEN_END));
                    out->disc_dx = OUT_X * k;
                    out->disc_dy = OUT_Y * k;
                    out->disc_alpha = 1 - 0.6f * k;
                }
            } else if (t < IN_END) {
                float k = 1 - ease_in_out((float)(t - OUT_END) / (IN_END - OUT_END));
                out->disc_dx = OUT_X * k;
                out->disc_dy = OUT_Y * k;
                out->disc_alpha = 1 - 0.6f * k;
            }
        }
    }
    double angle;
    motor_pose(&anim->motor, now, &angle, &out->rpm);
    out->angle = (float)angle;
    out->slide = slide_at(anim, now);
    out->visible = out->slide > 0 || anim->swapping;
    out->title = !anim->pinned || now < anim->title_until + RR95_CD_HIDE_MS;
    out->flicker = anim->skip_at && now - anim->skip_at < RR95_CD_SKIP_MS && ((now - anim->skip_at) / 65) % 2 == 0;
    return out->visible;
}
