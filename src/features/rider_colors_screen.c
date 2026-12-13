#include <windows.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rider_colors_screen.h"
#include "feature_files.h"
#include "full_color_twin.h"
#include "paint.h"
#include "panel_kit.h"
#include "panel_input.h"
#include "rider_colors.h"
#include "widescreen.h"
#include "../app/display_strings.h"
#include "../shim/input_source.h"
#include "../shim/shim.h"
#include "../compat/text_entry_bridge.h"
#include "MENUINPUT.H"

int __fastcall BikeTypeToModelNameId(BYTE bType);
extern int g_anRacerNameLocaleIds[];

enum {
    ITEM_USE, ITEM_PRESET, ITEM_OUTFITS, ITEM_RIVAL, ITEM_PARTS, ITEM_STRIPE_SWITCH, ITEM_HUE, ITEM_SQUARE,
    ITEM_GRID, ITEM_SAVE, ITEM_DONE, ITEM_COUNT
};
enum { GRID_CELLS = 32 };
enum {
    HIT_NONE, HIT_ITEM, HIT_PART, HIT_CELL, HIT_LEFT, HIT_RIGHT, HIT_TURN, HIT_PREVIEW, HIT_BUTTON,
    HIT_ACCEPT, HIT_BACK, HIT_DELETE, HIT_SPIN, HIT_HUE, HIT_SQUARE
};
enum { ASK_NONE, ASK_DELETE, ASK_NAME, ASK_NOTE, ASK_LEAVE };
enum { CHOICE_SAVE, CHOICE_DELETE, CHOICE_CANCEL, CHOICE_LEAVE };
enum { PRESET_ORIGINAL, PRESET_SATURN, PRESET_FIXED, PRESET_BIKES, PRESET_RANDOM = PRESET_BIKES + RR_LIVERY_ROWS,
       PRESET_COUNT };
enum { RIVALS = RR_LIVERY_ROWS - 1, TURN_STEPS = RR95_SPIN_STEPS, FRAME_SLOTS = 326, MAX_HITS = 96 };
enum { GAME_WIDTH = 640, GAME_HEIGHT = 480, TURN_FIRST_MS = 250, TURN_NEXT_MS = 110 };
enum { GRAIN_MS = 140 };
enum { CHIP_ROWS = 2, GLIDE_DELAY_MS = 250, GLIDE_DEAD_ZONE = 6000 };
enum { HOLD_TURN_LEFT = 1, HOLD_TURN_RIGHT = 2, HOLD_HUE_DOWN = 4, HOLD_HUE_UP = 8 };
enum { EDIT_INK = 0xff141418u };

typedef struct Glide {
    float tap, start, rate, top, stick;
} Glide;

static const Glide hue_glide = {2.0f, 24.0f, 220.0f, 240.0f, 200.0f};
static const Glide square_glide = {0.01f, 0.10f, 0.9f, 0.75f, 0.6f};

typedef struct Hit {
    RECT rect;
    int kind, value;
} Hit;

typedef struct Frame {
    int width, height;
    const uint8_t *pixels;
} Frame;

static struct {
    bool tried, ok;
    uint8_t *body_file, *shadow_file;
    Frame body[FRAME_SLOTS], shadow[FRAME_SLOTS];
    double pivot[TURN_STEPS + 1];
} sprites;

static struct {
    bool running, done, dirty, pad_mode;
    RRLivery draft;
    int item, sub, column, open_part, top_column;
    bool editing;
    int preset, rival, outfit, naming;
    RRLivery base, opened;
    bool preset_live;
    RRLivery slots[RR95_LIVERY_SLOTS];
    bool slot_used[RR95_LIVERY_SLOTS];
    int angle, spin_direction;
    uint64_t next_spin;
    bool dragging;
    float drag_x;
    int drag_angle;
    int ask, ask_choice, ask_count, ask_ids[4];
    const char *ask_labels[4];
    char ask_title[128], ask_body[256], name[RR_LIVERY_NAME];
    bool name_selected;
    char status[160];
    uint32_t seed;
    uint8_t row[256];
    uint32_t ramps[RR_LIVERY_SWATCHES][3];
    Hit hits[MAX_HITS];
    int hit_count, pressed_kind, pressed_value, hover_kind, hover_value;
    RRRect rect;
    bool have_rect;
    uint32_t mouse_down;
    RRPadType pad_type;
    PanelInput input;
    PanelKeys keys;
    int turn_dir, turn_mouse, held, hue_dir;
    bool grabbed;
    uint64_t hue_since;
    uint32_t footer_keys;
    bool compact_keys, start_hint, footer_start;
    int footer_width, footer_room;
    bool left_trigger, right_trigger;
    uint64_t turn_next;
    uint64_t generation;
    uint32_t grain;
    uint64_t next_grain;
    bool full, have_true, key_repeat, glide_analog;
    float hsv[RR_LIVERY_PARTS][3];
    uint32_t hsv_rgb[RR_LIVERY_PARTS];
    bool hsv_known[RR_LIVERY_PARTS];
    uint32_t true_colors[256];
    RECT square_rect, hue_rect;
    int drag_kind, glide_item, glide_dx, glide_dy;
    uint64_t glide_since, glide_last;
    bool (*previous_event)(const RREvent *event);
    void (*previous_layer)(const RRRect *rect, RRPresentation *presentation);
} screen;

static int U(double value)
{
    return panel_u(value);
}

static const char *word(RRRiderColorsText text)
{
    return rr95_rider_colors_text(text);
}

static const char *locale(int id)
{
    return g_pLocaleStrings && g_pLocaleStrings[id] ? g_pLocaleStrings[id] : "";
}

static void changed(void)
{
    screen.dirty = true;
}

static void add_hit(int x0, int y0, int x1, int y1, int kind, int value)
{
    if (screen.hit_count >= MAX_HITS) return;
    screen.hits[screen.hit_count++] = (Hit){{x0, y0, x1, y1}, kind, value};
}

static uint8_t *read_all(const char *path, size_t *size)
{
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    uint8_t *data = NULL;
    if (!fseek(file, 0, SEEK_END)) {
        long length = ftell(file);
        if (length > 0 && !fseek(file, 0, SEEK_SET) && (data = malloc((size_t)length)) != NULL &&
            fread(data, 1, (size_t)length, file) != (size_t)length) {
            free(data);
            data = NULL;
        }
        *size = length > 0 ? (size_t)length : 0;
    }
    fclose(file);
    return data;
}

static bool parse_frames(const uint8_t *data, size_t size, Frame *frames)
{
    size_t offset = 0;
    for (int i = 0; i < FRAME_SLOTS; ++i) {
        if (offset + 2 > size) return false;
        int width = data[offset], height = data[offset + 1];
        offset += 2;
        if ((size_t)width * height > size - offset) return false;
        frames[i] = (Frame){width, height, data + offset};
        offset += (size_t)width * height;
    }
    return true;
}

static bool load_set(const char *body, const char *shadow)
{
    char path[MAX_PATH * 2];
    size_t size = 0;
    snprintf(path, sizeof path, "%s\\DATA\\BIKERS\\%s", g_shim.data_directory, body);
    sprites.body_file = read_all(path, &size);
    if (!sprites.body_file || !parse_frames(sprites.body_file, size, sprites.body)) return false;
    snprintf(path, sizeof path, "%s\\DATA\\BIKERS\\%s", g_shim.data_directory, shadow);
    sprites.shadow_file = read_all(path, &size);
    if (sprites.shadow_file && !parse_frames(sprites.shadow_file, size, sprites.shadow)) {
        free(sprites.shadow_file);
        sprites.shadow_file = NULL;
        memset(sprites.shadow, 0, sizeof sprites.shadow);
    }
    return true;
}

static void load_sprites(void)
{
    if (sprites.tried) return;
    sprites.tried = true;
    sprites.ok = load_set("HIBOB.DAT", "HISHADOW.DAT");
    if (!sprites.ok) {
        free(sprites.body_file);
        free(sprites.shadow_file);
        sprites.body_file = sprites.shadow_file = NULL;
        sprites.ok = load_set("LOBOB.DAT", "LOSHADOW.DAT");
    }
    if (!sprites.ok) {
        shim_log("rider colors: the rider sprites could not be read, so the preview is empty");
        return;
    }
    for (int step = 0; step <= TURN_STEPS; ++step) {
        const Frame *frame = &sprites.body[rr95_rider_colors_spin_frame(step, NULL)];
        double sum = 0;
        int count = 0;
        for (int i = 0; i < frame->width * frame->height; ++i) {
            int part = frame->pixels[i] % RR_LIVERY_SHADE_STEP;
            if (frame->pixels[i] > 1 && part >= 21 && part <= 30) {
                sum += i % frame->width;
                ++count;
            }
        }
        sprites.pivot[step] = count ? sum / count : frame->width / 2.0;
    }
}

static const char *bike_name(int row)
{
    return locale(BikeTypeToModelNameId((BYTE)row));
}

static const char *rival_name(int rival)
{
    static char label[48];
    int row = rival + 1, id = g_anRacerNameLocaleIds[row];
    if (row <= 8 && id > 0) return locale(id);
    snprintf(label, sizeof label, word(RR_RIDER_RIDER_N), row + 1);
    return label;
}

static const char *preset_name(int preset)
{
    if (preset == PRESET_ORIGINAL) return word(RR_RIDER_ORIGINAL);
    if (preset == PRESET_SATURN) return word(RR_RIDER_SATURN);
    if (preset == PRESET_FIXED) return word(RR_RIDER_FIXED);
    if (preset == PRESET_RANDOM) return word(RR_RIDER_RANDOM);
    return bike_name(preset - PRESET_BIKES);
}

static const RRRiderColorsText part_names[RR_LIVERY_PARTS] = {RR_RIDER_HELMET, RR_RIDER_STRIPE, RR_RIDER_SUIT,
                                                              RR_RIDER_BIKE};

static uint32_t part_color(const uint8_t row[256], int part)
{
    const RRLiveryContext *context = rr95_rider_colors_context();
    int first = rr95_livery_part_first[part], best = first;
    for (int shade = 1; shade < RR_LIVERY_SHADES; ++shade) {
        int cell = shade * RR_LIVERY_SHADE_STEP + first;
        if (fabsf(context->tone[cell] - 1.0f) < fabsf(context->tone[best] - 1.0f)) best = cell;
    }
    const uint8_t *rgb = context->rgb[row[best]];
    return 0xff000000u | (uint32_t)rgb[0] << 16 | (uint32_t)rgb[1] << 8 | rgb[2];
}

static uint32_t shown_color(int part)
{
    const RRPartPaint *paint = &screen.draft.parts[part];
    if (paint->source == RR_PAINT_COLOR)
        return paint->brightness ? rr95_livery_true_shade(paint->rgb, powf(1.25f, (float)paint->brightness)) :
                                   paint->rgb & 0xffffffu;
    RRLivery probe = screen.draft;
    probe.off = false;
    uint8_t row[256];
    rr95_rider_colors_preview(&probe, row);
    return part_color(row, part) & 0xffffffu;
}

static void sync_hsv(int part)
{
    uint32_t rgb = shown_color(part);
    if (screen.hsv_known[part] && rgb == screen.hsv_rgb[part]) return;
    float *hsv = screen.hsv[part], hue = hsv[0];
    rr95_livery_rgb_hsv(rgb, &hsv[0], &hsv[1], &hsv[2]);
    if (hsv[1] <= 0 && screen.hsv_known[part]) hsv[0] = hue;
    screen.hsv_rgb[part] = rgb;
    screen.hsv_known[part] = true;
}

static void rebuild(void)
{
    rr95_rider_colors_preview(&screen.draft, screen.row);
    sync_hsv(screen.open_part);
    screen.have_true = screen.full && !screen.draft.off &&
                       rr95_livery_true_colors(rr95_rider_colors_context(), &screen.draft, screen.true_colors);
    changed();
}

static void edited(void)
{
    screen.draft.off = false;
    screen.outfit = -1;
    rebuild();
}

static void apply_preset(int preset)
{
    screen.preset = preset;
    if (preset == PRESET_ORIGINAL) rr95_livery_original(&screen.draft);
    else if (preset == PRESET_SATURN) rr95_livery_scheme(&screen.draft, RR_PAINT_SATURN, RR_LIVERY_OWN_ROW);
    else if (preset == PRESET_FIXED) rr95_livery_scheme(&screen.draft, RR_PAINT_FIXED, RR_LIVERY_OWN_ROW);
    else if (preset == PRESET_RANDOM) rr95_livery_random(&screen.draft, &screen.seed);
    else rr95_livery_scheme(&screen.draft, RR_PAINT_CURRENT, (uint8_t)(preset - PRESET_BIKES));
    screen.preset_live = true;
    screen.status[0] = 0;
    edited();
}

static void apply_rival(int rival)
{
    screen.rival = rival;
    rr95_livery_scheme(&screen.draft, RR_PAINT_CURRENT, (uint8_t)(rival + 1));
    screen.preset_live = false;
    screen.status[0] = 0;
    edited();
}

static bool editable(void)
{
    return !(screen.open_part == RR_LIVERY_STRIPE && screen.draft.stripe_off);
}

static bool item_enabled(int item)
{
    if (item == ITEM_STRIPE_SWITCH) return screen.open_part == RR_LIVERY_STRIPE;
    if (item == ITEM_HUE || item == ITEM_SQUARE) return editable();
    if (item == ITEM_GRID) return editable();
    return true;
}

static int grid_columns(void)
{
    return GRID_CELLS / CHIP_ROWS;
}

static float unit(float value)
{
    return value < 0 ? 0 : value > 1 ? 1 : value;
}

static void set_hsv(float hue, float saturation, float value)
{
    int part = screen.open_part;
    if (!editable()) return;
    float *hsv = screen.hsv[part];
    hue = hue < 0 ? 0 : hue > 360 ? 360 : hue;
    saturation = unit(saturation);
    value = unit(value);
    if (screen.hsv_known[part] && hsv[0] == hue && hsv[1] == saturation && hsv[2] == value) return;
    hsv[0] = hue;
    hsv[1] = saturation;
    hsv[2] = value;
    uint32_t rgb = rr95_livery_hsv_rgb(hue, saturation, value);
    screen.hsv_rgb[part] = rgb;
    screen.hsv_known[part] = true;
    RRPartPaint *paint = &screen.draft.parts[part];
    if (paint->source == RR_PAINT_COLOR && paint->rgb == rgb && !paint->brightness && !screen.draft.off) {
        changed();
        return;
    }
    memset(paint, 0, sizeof *paint);
    paint->source = RR_PAINT_COLOR;
    paint->rgb = rgb;
    screen.preset_live = false;
    screen.status[0] = 0;
    edited();
}

static float tap_step(float value, int direction, int steps)
{
    if (!direction) return value;
    float at = value * steps;
    int step = direction > 0 ? (int)floorf(at + 1e-3f) + 1 : (int)ceilf(at - 1e-3f) - 1;
    if (step < 0) step = 0;
    if (step > steps) step = steps;
    return step / (float)steps;
}

static void nudge_hue(int dx)
{
    const float *hsv = screen.hsv[screen.open_part];
    float hue = hsv[0];
    if (dx < 0 && hue <= 0) hue = 360;
    else if (dx > 0 && hue >= 360) hue = 0;
    set_hsv(hue + dx * hue_glide.tap, hsv[1], hsv[2]);
}

static void nudge(int dx, int dy)
{
    const float *hsv = screen.hsv[screen.open_part];
    int steps = (int)lroundf(1 / square_glide.tap);
    if (screen.item == ITEM_HUE) nudge_hue(dx);
    else set_hsv(hsv[0], tap_step(hsv[1], dx, steps), tap_step(hsv[2], -dy, steps));
}

static bool glides(void)
{
    return screen.ask == ASK_NONE && screen.grabbed && (screen.item == ITEM_HUE || screen.item == ITEM_SQUARE);
}

static bool glide_owns(bool across)
{
    return glides() && (across || screen.item != ITEM_HUE);
}

static float glide_speed(const Glide *g, float held, float dt)
{
    float wait = GLIDE_DELAY_MS / 1000.0f;
    return held < wait ? 0 : fminf(g->top, g->start + g->rate * (held - wait)) * dt;
}

static int hold_direction(int bits, int negative, int positive)
{
    bool a = (bits & negative) != 0, b = (bits & positive) != 0;
    return a == b ? 0 : a ? -1 : 1;
}

static void hue_hold(uint64_t now, float dt)
{
    int dir = hold_direction(screen.held, HOLD_HUE_DOWN, HOLD_HUE_UP);
    const RRPadState *pad = &screen.input.pad;
    if (!dir && pad->connected)
        dir = panel_pad_direction(pad->axes[RR_PAD_LEFT_TRIGGER] > PANEL_STICK_THRESHOLD,
                                  pad->axes[RR_PAD_RIGHT_TRIGGER] > PANEL_STICK_THRESHOLD, 0);
    if (screen.ask != ASK_NONE || !editable()) dir = 0;
    if (dir != screen.hue_dir) {
        screen.hue_dir = dir;
        screen.hue_since = now;
        return;
    }
    float speed = dir ? glide_speed(&hue_glide, (now - screen.hue_since) / 1000.0f, dt) : 0;
    if (speed > 0) {
        const float *hsv = screen.hsv[screen.open_part];
        set_hsv(hsv[0] + dir * speed, hsv[1], hsv[2]);
    }
}

static void adjust(int step)
{
    if (screen.ask != ASK_NONE) return;
    nudge_hue(step);
    screen.hue_dir = step;
    screen.hue_since = rr95_now_ms();
}

static float stick(int axis)
{
    int size = abs(axis);
    if (size <= GLIDE_DEAD_ZONE) return 0;
    float t = unit((size - GLIDE_DEAD_ZONE) / (float)(32767 - GLIDE_DEAD_ZONE));
    return axis < 0 ? -t * t : t * t;
}

static void glide(uint64_t now)
{
    uint64_t last = screen.glide_last;
    screen.glide_last = now;
    hue_hold(now, last && now > last ? fminf((now - last) / 1000.0f, 0.05f) : 0);
    if (!glides() || !editable()) {
        screen.glide_item = -1;
        return;
    }
    int dx = 0, dy = 0;
    float ax = 0, ay = 0;
    for (int i = 0; !screen.keys.blocked && i < screen.keys.count; ++i) {
        switch (screen.keys.held[i]) {
        case VK_LEFT: case VK_NUMPAD4: dx = -1; break;
        case VK_RIGHT: case VK_NUMPAD6: dx = 1; break;
        case VK_UP: case VK_NUMPAD8: dy = -1; break;
        case VK_DOWN: case VK_NUMPAD2: dy = 1; break;
        default: break;
        }
    }
    const RRPadState *pad = &screen.input.pad;
    if (pad->connected) {
        uint32_t b = pad->buttons;
        int px = panel_pad_direction(b & (1u << RR_PAD_DPAD_LEFT), b & (1u << RR_PAD_DPAD_RIGHT), 0);
        int py = panel_pad_direction(b & (1u << RR_PAD_DPAD_UP), b & (1u << RR_PAD_DPAD_DOWN), 0);
        if (px) dx = px;
        if (py) dy = py;
        ax = stick(pad->axes[RR_PAD_LEFT_X]);
        ay = stick(pad->axes[RR_PAD_LEFT_Y]);
    }
    bool hue = screen.item == ITEM_HUE;
    if (hue) dy = 0, ay = 0;
    bool analog = ax != 0 || ay != 0;
    if (screen.item != screen.glide_item || dx != screen.glide_dx || dy != screen.glide_dy ||
        analog != screen.glide_analog)
        screen.glide_since = now;
    screen.glide_item = screen.item;
    screen.glide_dx = dx;
    screen.glide_dy = dy;
    screen.glide_analog = analog;
    if (!last || now <= last) return;
    float dt = (now - last) / 1000.0f, held = (now - screen.glide_since) / 1000.0f;
    if (dt > 0.05f) dt = 0.05f;
    const Glide *g = hue ? &hue_glide : &square_glide;
    float mx, my;
    if (dx || dy) {
        float speed = glide_speed(g, held, dt);
        if (speed <= 0) return;
        mx = dx * speed;
        my = dy * speed;
    } else if (analog) {
        float speed = g->stick * (0.35f + 0.65f * unit(held / 0.9f)) * dt;
        mx = ax * speed;
        my = ay * speed;
    } else {
        return;
    }
    const float *hsv = screen.hsv[screen.open_part];
    if (hue) set_hsv(hsv[0] + mx, hsv[1], hsv[2]);
    else set_hsv(hsv[0], hsv[1] + mx, hsv[2] - my);
}

static void pick_at(POINT p)
{
    const float *hsv = screen.hsv[screen.open_part];
    if (screen.drag_kind == HIT_SQUARE) {
        RECT r = screen.square_rect;
        float w = (float)(r.right - r.left - 1), h = (float)(r.bottom - r.top - 1);
        if (w > 0 && h > 0) set_hsv(hsv[0], (p.x - r.left) / w, 1 - (p.y - r.top) / h);
    } else if (screen.drag_kind == HIT_HUE) {
        RECT r = screen.hue_rect;
        float w = (float)(r.right - r.left - 1);
        if (w > 0) set_hsv(360.0f * unit((p.x - r.left) / w), hsv[1], hsv[2]);
    }
}

static int cell_of(const RRPartPaint *paint)
{
    if (paint->source == RR_PAINT_CURRENT && paint->row == RR_LIVERY_OWN_ROW) return 0;
    if (paint->source != RR_PAINT_COLOR) return -1;
    for (int i = 0; i < RR_LIVERY_SWATCHES; ++i)
        if (rr95_livery_swatches[i] == paint->rgb) return i + 1;
    return -1;
}

static void paint_cell(int part, int cell)
{
    RRPartPaint *paint = &screen.draft.parts[part];
    memset(paint, 0, sizeof *paint);
    if (cell <= 0) {
        paint->source = RR_PAINT_CURRENT;
        paint->row = RR_LIVERY_OWN_ROW;
    } else {
        paint->source = RR_PAINT_COLOR;
        paint->rgb = rr95_livery_swatches[cell - 1];
    }
    screen.preset_live = false;
    screen.status[0] = 0;
    edited();
}

static void toggle_stripe(void)
{
    screen.draft.stripe_off = !screen.draft.stripe_off;
    screen.preset_live = false;
    edited();
}

static void set_angle(int angle)
{
    if (rr95_rider_colors_auto_spin()) {
        if (!rr95_rider_colors_set_auto_spin(false))
            snprintf(screen.status, sizeof screen.status, "%s", word(RR_RIDER_SAVE_ERROR));
        changed();
    }
    if (angle < -TURN_STEPS) angle = -TURN_STEPS;
    if (angle > TURN_STEPS) angle = TURN_STEPS;
    if (angle != screen.angle) {
        screen.angle = angle;
        changed();
    }
}

static void turn(int step)
{
    set_angle(screen.angle + step);
}

static void turn_press(int step)
{
    turn(step);
    screen.turn_dir = step;
    screen.turn_next = rr95_now_ms() + TURN_FIRST_MS;
}

static void turn_hold(uint64_t now)
{
    const RRPadState *pad = &screen.input.pad;
    int dir = screen.turn_mouse ? screen.turn_mouse : hold_direction(screen.held, HOLD_TURN_LEFT, HOLD_TURN_RIGHT);
    if (!dir && pad->connected) {
        dir = panel_pad_direction((pad->buttons & (1u << RR_PAD_LEFT_SHOULDER)) != 0,
                                  (pad->buttons & (1u << RR_PAD_RIGHT_SHOULDER)) != 0, 0);
        if (!dir) dir = panel_pad_direction(false, false, pad->axes[RR_PAD_RIGHT_X]);
    }
    if (!dir) {
        screen.turn_dir = 0;
    } else if (dir != screen.turn_dir) {
        turn_press(dir);
    } else if (now >= screen.turn_next) {
        turn(dir);
        screen.turn_next = now + TURN_NEXT_MS;
    }
}

static void spin(uint64_t now)
{
    if (!rr95_rider_colors_auto_spin() || now < screen.next_spin) return;
    if (abs(screen.angle + screen.spin_direction) > TURN_STEPS) screen.spin_direction = -screen.spin_direction;
    screen.angle += screen.spin_direction;
    screen.next_spin = now + (uint64_t)rr95_rider_colors_spin_delay(screen.angle);
    changed();
}

static void toggle_spin(void)
{
    if (!rr95_rider_colors_set_auto_spin(!rr95_rider_colors_auto_spin()))
        snprintf(screen.status, sizeof screen.status, "%s", word(RR_RIDER_SAVE_ERROR));
    screen.next_spin = rr95_now_ms() + RR95_SPIN_STEP_MS;
    changed();
}

static uint32_t argb(const uint8_t rgb[3])
{
    return 0xff000000u | (uint32_t)rgb[0] << 16 | (uint32_t)rgb[1] << 8 | rgb[2];
}

static uint32_t part_chip(int part)
{
    if (part == RR_LIVERY_STRIPE && screen.draft.stripe_off) part = RR_LIVERY_SUIT;
    const RRPartPaint *paint = &screen.draft.parts[part];
    if (screen.full && !screen.draft.off && paint->source == RR_PAINT_COLOR)
        return 0xff000000u | rr95_livery_true_shade(paint->rgb, powf(1.25f, (float)paint->brightness));
    return part_color(screen.row, part);
}

static uint32_t own_chip(int part)
{
    uint8_t own[256];
    RRLivery original;
    rr95_livery_original(&original);
    rr95_rider_colors_preview(&original, own);
    return part_color(own, part);
}

static void draw_frame(const Frame *frame, bool mirror, int x0, int ground, double scale, bool shadow)
{
    if (!frame->width || !frame->height) return;
    const RRLiveryContext *context = rr95_rider_colors_context();
    int w = (int)lround(frame->width * scale), h = (int)lround(frame->height * scale), y0 = ground - h;
    for (int y = 0; y < h; ++y) {
        int ty = y0 + y;
        if (ty < 0 || ty >= panel_height) continue;
        int sy = (int)(y / scale);
        if (sy >= frame->height) sy = frame->height - 1;
        const uint8_t *source = frame->pixels + (size_t)sy * frame->width;
        uint32_t *row = panel_canvas + (size_t)ty * panel_width;
        for (int x = 0; x < w; ++x) {
            int tx = x0 + x;
            if (tx < 0 || tx >= panel_width) continue;
            int sx = (int)(x / scale);
            if (sx >= frame->width) sx = frame->width - 1;
            uint8_t value = source[mirror ? frame->width - 1 - sx : sx];
            if (!value) continue;
            if (shadow) rr95_blend(&row[tx], 0x8c000000u, 255);
            else if (screen.have_true && (screen.true_colors[value] & RR_LIVERY_TRUE))
                row[tx] = 0xff000000u | (screen.true_colors[value] & 0xffffffu);
            else row[tx] = argb(context->rgb[screen.row[value]]);
        }
    }
}

static uint32_t grain_hash(uint32_t x, uint32_t y, uint32_t seed)
{
    uint32_t h = x * 0x8da6b343u ^ y * 0xd8163841u ^ seed * 0xcb1ab31fu;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    return h ^ h >> 15;
}

static double falloff(double dx, double dy)
{
    double d = 1 - (dx * dx + dy * dy);
    return d > 0 ? d * d : 0;
}

static void draw_stage(int x, int y, int w, int h, int r, int cx, int ground)
{
    int cell = rr95_at_least_one(U(1));
    double light_y = y + h * 0.52, light_rx = w * 0.56, light_ry = h * 0.50;
    double pool_rx = w * 0.40, pool_ry = h * 0.075;
    for (int py = y < 0 ? 0 : y; py < y + h && py < panel_height; ++py) {
        uint32_t *row = panel_canvas + (size_t)py * panel_width;
        double ly = (py - light_y) / light_ry, gy = (py - ground) / pool_ry;
        for (int px = x < 0 ? 0 : x; px < x + w && px < panel_width; ++px) {
            double spot = falloff((px - cx) / light_rx, ly), pool = falloff((px - cx) / pool_rx, gy);
            double level = 12 + 86 * spot + 30 * pool;
            int grain = (int)(grain_hash((uint32_t)(px - x) / cell, (uint32_t)(py - y) / cell, screen.grain) & 15) - 8;
            int value = (int)lround(level) + grain / 2;
            if (value < 0) value = 0;
            unsigned v = (unsigned)value, b = v + 4 > 255 ? 255 : v + 4;
            uint32_t color = 0xff000000u | v << 16 | v << 8 | b;
            double c = panel_rounded_coverage(px, py, x, y, x + w, y + h, r);
            if (c >= 1) row[px] = color;
            else if (c > 0) rr95_blend(&row[px], color, (unsigned)lround(c * 255));
        }
    }
}

static void draw_preview(int x, int y, int w, int h, bool focused)
{
    int r = U(7), ground = y + h * 86 / 100, cx = x + w / 2;
    draw_stage(x, y, w, h, r, cx, ground);
    add_hit(x, y, x + w, y + h, HIT_PREVIEW, 0);
    if (sprites.ok) {
        bool mirror;
        int step = abs(screen.angle), index = rr95_rider_colors_spin_frame(screen.angle, &mirror);
        double scale = (h * 0.70) / 128.0;
        if (scale * 132 > w * 0.92) scale = w * 0.92 / 132;
        const Frame *body = &sprites.body[index], *shade = &sprites.shadow[index];
        double pivot = mirror ? body->width - 1 - sprites.pivot[step] : sprites.pivot[step];
        int left = cx - (int)lround((pivot + 0.5) * scale);
        int shadow_left = left + (int)lround((body->width - shade->width) * scale / 2);
        draw_frame(shade, mirror, shadow_left, ground + (int)lround(scale * 6), scale, true);
        draw_frame(body, mirror, left, ground, scale, false);
    }
    if (focused) panel_stroke_rounded(x, y, w, h, r, rr95_at_least_one(U(2)), PANEL_YELLOW, 0);
    else panel_stroke_rounded(x, y, w, h, r, rr95_at_least_one(U(1)), 0xff3c3c46u, 0);
    int ay = y + h - U(26), size = U(7);
    uint32_t left = screen.angle > -TURN_STEPS ? 0xb0ffffffu : 0x30ffffffu;
    uint32_t right = screen.angle < TURN_STEPS ? 0xb0ffffffu : 0x30ffffffu;
    panel_fill_triangle(x + U(14), ay + size, x + U(14) + size, ay, x + U(14) + size, ay + 2 * size, left);
    panel_fill_triangle(x + w - U(14), ay + size, x + w - U(14) - size, ay, x + w - U(14) - size, ay + 2 * size, right);
    add_hit(x, ay - U(6), x + U(34), ay + 2 * size + U(6), HIT_TURN, -1);
    add_hit(x + w - U(34), ay - U(6), x + w, ay + 2 * size + U(6), HIT_TURN, 1);
}

static bool editing(int item)
{
    return screen.editing && screen.item == item && screen.ask == ASK_NONE;
}

static void row_box(int x0, int y, int x1, int h, bool focused, bool enabled, int item)
{
    int r = U(6);
    if (editing(item)) {
        panel_fill_rounded(x0, y, x1 - x0, h, r, PANEL_YELLOW);
        add_hit(x0, y, x1, y + h, HIT_ITEM, item);
        return;
    }
    panel_fill_rounded(x0, y, x1 - x0, h, r, focused ? 0xff25252du : 0xff17171cu);
    if (focused) panel_stroke_rounded(x0, y, x1 - x0, h, r, rr95_at_least_one(U(2)), PANEL_YELLOW, 0);
    else panel_stroke_rounded(x0, y, x1 - x0, h, r, rr95_at_least_one(U(1)), enabled ? 0xff3c3c46u : 0xff26262cu, 0);
    add_hit(x0, y, x1, y + h, HIT_ITEM, item);
}

static void label(const char *text, int x0, int y, int x1, int h, bool enabled)
{
    panel_text(text, x0, y, x1, y + h, PANEL_BOLD, U(16), enabled ? PANEL_WHITE : 0xff60606au,
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static void arrows_around(int x0, int y, int x1, int h, bool focused, int item)
{
    int size = U(5), cy = y + h / 2;
    uint32_t ink = editing(item) ? EDIT_INK : focused ? PANEL_YELLOW : 0xff6a6a76u;
    panel_fill_triangle(x0, cy, x0 + size, cy - size, x0 + size, cy + size, ink);
    panel_fill_triangle(x1, cy, x1 - size, cy - size, x1 - size, cy + size, ink);
    add_hit(x0 - U(6), y, x0 + size + U(8), y + h, HIT_LEFT, item);
    add_hit(x1 - size - U(8), y, x1 + U(6), y + h, HIT_RIGHT, item);
}

static int label_width(void)
{
    int widest = 0;
    static const RRRiderColorsText labels[] = {RR_RIDER_PRESET, RR_RIDER_RIVAL, RR_RIDER_OUTFITS};
    for (size_t i = 0; i < sizeof labels / sizeof labels[0]; ++i) {
        int w = panel_text_width(word(labels[i]), PANEL_BOLD, U(16));
        if (w > widest) widest = w;
    }
    return widest + U(18);
}

static void chooser(int item, const char *name, const char *value, bool dim, int x0, int y, int x1, int h, int split)
{
    bool focused = screen.item == item && screen.ask == ASK_NONE, held = editing(item);
    row_box(x0, y, x1, h, focused, true, item);
    panel_text(name, x0 + U(10), y, x0 + split, y + h, PANEL_BOLD, U(16), held ? EDIT_INK : PANEL_WHITE,
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    int vx0 = x0 + split, vx1 = x1 - U(10);
    arrows_around(vx0, y, vx1, h, focused, item);
    panel_text(value, vx0 + U(10), y, vx1 - U(10), y + h, held ? PANEL_BOLD : PANEL_REGULAR, U(15),
               held ? EDIT_INK : dim ? 0xff8a8a96u : 0xffe0e0e8u, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static int outfit_count(void)
{
    int count = 0;
    for (int i = 0; i < RR95_LIVERY_SLOTS; ++i) count += screen.slot_used[i];
    return count;
}

static void draw_outfits(int x0, int y, int x1, int h, int split)
{
    bool focused = screen.item == ITEM_OUTFITS && screen.ask == ASK_NONE, any = outfit_count() > 0;
    bool held = editing(ITEM_OUTFITS);
    row_box(x0, y, x1, h, focused, true, ITEM_OUTFITS);
    panel_text(word(RR_RIDER_OUTFITS), x0 + U(10), y, x0 + split, y + h, PANEL_BOLD, U(16),
               held ? EDIT_INK : PANEL_WHITE, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    int vx0 = x0 + split, vx1 = x1 - U(10);
    const char *value = !any ? word(RR_RIDER_EMPTY) : screen.outfit < 0 ? word(RR_RIDER_YOUR_COLORS) :
                        screen.slots[screen.outfit].name;
    if (any) arrows_around(vx0, y, vx1, h, focused, ITEM_OUTFITS);
    panel_text(value, vx0 + U(10), y, vx1 - U(10), y + h, held ? PANEL_BOLD : PANEL_REGULAR, U(15),
               held ? EDIT_INK : screen.outfit >= 0 ? 0xffe0e0e8u : 0xff8a8a96u,
               DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static const char *paint_text(int part)
{
    const RRPartPaint *paint = &screen.draft.parts[part];
    if (part == RR_LIVERY_STRIPE && screen.draft.stripe_off) return word(RR_RIDER_OFF);
    if (paint->source == RR_PAINT_COLOR) return "";
    if (paint->row == RR_LIVERY_OWN_ROW) {
        if (paint->source == RR_PAINT_SATURN) return word(RR_RIDER_SATURN);
        if (paint->source == RR_PAINT_FIXED) return word(RR_RIDER_FIXED);
        return word(RR_RIDER_OWN);
    }
    return bike_name(paint->row);
}

static void swatch(int x, int y, int w, int h, const uint32_t ramp[3])
{
    int r = U(3);
    panel_fill_rounded(x, y, w, h, r, 0xff000000u | ramp[1]);
    int band = h / 4;
    for (int py = y; py < y + band && py < panel_height; ++py)
        for (int px = x; px < x + w && px < panel_width; ++px) {
            double c = panel_rounded_coverage(px, py, x, y, x + w, y + h, r);
            if (c > 0) rr95_blend(&panel_canvas[(size_t)py * panel_width + px], 0xff000000u | ramp[0],
                                  (unsigned)lround(c * 255));
        }
    for (int py = y + h - band; py < y + h && py < panel_height; ++py)
        for (int px = x; px < x + w && px < panel_width; ++px) {
            double c = panel_rounded_coverage(px, py, x, y, x + w, y + h, r);
            if (c > 0) rr95_blend(&panel_canvas[(size_t)py * panel_width + px], 0xff000000u | ramp[2],
                                  (unsigned)lround(c * 255));
        }
}

static void draw_toggle(int x, int y, int w, int h, bool on)
{
    panel_fill_rounded(x, y, w, h, h / 2, on ? 0xff2fa046u : 0xff3a3a44u);
    panel_fill_rounded(on ? x + w - h + U(2) : x + U(2), y + U(2), h - U(4), h - U(4), (h - U(4)) / 2, PANEL_WHITE);
}

static void switch_row(int item, const char *name, bool on, int x0, int y, int x1, int h)
{
    bool focused = screen.item == item && screen.ask == ASK_NONE;
    row_box(x0, y, x1, h, focused, true, item);
    label(name, x0 + U(10), y, x1 - U(70), h, true);
    int tw = U(36), th = U(16), tx = x1 - U(10) - tw;
    draw_toggle(tx, y + (h - th) / 2, tw, th, on);
    panel_text(word(on ? RR_RIDER_ON : RR_RIDER_OFF), x1 - U(150), y, tx - U(8), y + h, PANEL_REGULAR, U(14),
               0xffc8c8d2u, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
}

static void button(int item, const char *text, bool primary, int x0, int y, int x1, int h)
{
    bool focused = screen.item == item && screen.ask == ASK_NONE;
    bool hover = screen.hover_kind == HIT_ITEM && screen.hover_value == item;
    uint32_t fill = primary ? (focused || hover ? 0xffffdc46u : 0xffe6bc1au) :
                              (focused ? 0xff32323au : hover ? 0xff2a2a32u : 0xff202027u);
    if (focused)
        panel_stroke_rounded(x0 - U(3), y - U(3), x1 - x0 + U(6), h + U(6), U(8), rr95_at_least_one(U(2)),
                             primary ? PANEL_WHITE : PANEL_YELLOW, 0);
    panel_fill_rounded(x0, y, x1 - x0, h, U(6), fill);
    if (!primary) panel_stroke_rounded(x0, y, x1 - x0, h, U(6), rr95_at_least_one(U(1)), 0xff4a4a54u, 0);
    int px = U(17);
    while (px > U(12) && panel_text_width(text, PANEL_BOLD, px) > x1 - x0 - U(12)) --px;
    panel_text(text, x0 + U(4), y, x1 - U(4), y + h, PANEL_BOLD, px, primary ? 0xff141416u : PANEL_WHITE,
               DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    add_hit(x0, y, x1, y + h, HIT_ITEM, item);
}

static int bar_height(void)
{
    return 2 * U(24) + U(4) + 2 * U(5);
}

static void draw_bar(int x0, int y, int x1)
{
    int h = U(24), gap = U(4), pad = U(5), mid = (x0 + x1) / 2;
    panel_fill_rounded(x0, y, x1 - x0, bar_height(), U(8), 0xff121217u);
    panel_stroke_rounded(x0, y, x1 - x0, bar_height(), U(8), rr95_at_least_one(U(1)), 0xff26262eu, 0);
    int left0 = x0 + pad, left1 = mid - gap / 2, right0 = mid + gap / 2, right1 = x1 - pad, top = y + pad;
    int split = label_width();
    if (split > (left1 - left0) * 45 / 100) split = (left1 - left0) * 45 / 100;
    switch_row(ITEM_USE, word(RR_RIDER_USE), !screen.draft.off, left0, top, left1, h);
    draw_outfits(right0, top, right1, h, split);
    top += h + gap;
    chooser(ITEM_PRESET, word(RR_RIDER_PRESET), preset_name(screen.preset), !screen.preset_live, left0, top, left1, h,
            split);
    chooser(ITEM_RIVAL, word(RR_RIDER_RIVAL), rival_name(screen.rival), screen.preset_live, right0, top, right1, h,
            split);
}

static void draw_parts(int x0, int y, int x1, int h)
{
    int gap = U(6), w = (x1 - x0 - (RR_LIVERY_PARTS - 1) * gap) / RR_LIVERY_PARTS, r = U(6);
    for (int part = 0; part < RR_LIVERY_PARTS; ++part) {
        int tx = x0 + part * (w + gap);
        bool selected = part == screen.open_part;
        bool focused = selected && screen.item == ITEM_PARTS && screen.ask == ASK_NONE;
        bool hover = screen.hover_kind == HIT_PART && screen.hover_value == part;
        panel_fill_rounded(tx, y, w, h, r, selected ? 0xff26262eu : 0xff17171cu);
        int cx = tx + U(5), cy = y + U(5), cw = w - U(10), ch = h - U(23);
        if (part == RR_LIVERY_STRIPE && screen.draft.stripe_off) {
            panel_fill_rounded(cx, cy, cw, ch, U(4), 0xff1e1e24u);
            panel_stroke_rounded(cx, cy, cw, ch, U(4), rr95_at_least_one(U(1)), 0xff34343cu, 0);
            panel_text(word(RR_RIDER_OFF), cx, cy, cx + cw, cy + ch, PANEL_REGULAR, U(12), 0xff70707au,
                       DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        } else {
            panel_fill_rounded(cx, cy, cw, ch, U(4), part_chip(part));
            panel_stroke_rounded(cx, cy, cw, ch, U(4), rr95_at_least_one(U(1)), 0x40ffffffu, 0);
        }
        const char *name = word(part_names[part]);
        int px = U(14);
        while (px > U(10) && panel_text_width(name, PANEL_BOLD, px) > w - U(6)) --px;
        panel_text(name, tx + U(2), y + h - U(18), tx + w - U(2), y + h - U(2), PANEL_BOLD, px,
                   selected ? PANEL_WHITE : 0xff9a9aa4u, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (focused) panel_stroke_rounded(tx, y, w, h, r, rr95_at_least_one(U(2)), PANEL_YELLOW, 0);
        else if (selected) panel_stroke_rounded(tx, y, w, h, r, rr95_at_least_one(U(1.5)), 0xffc8c8d2u, 0);
        else panel_stroke_rounded(tx, y, w, h, r, rr95_at_least_one(U(1)), hover ? 0xa0ffffffu : 0xff2c2c34u, 0);
        add_hit(tx, y, tx + w, y + h, HIT_PART, part);
    }
}

static int draw_hex(int x1, int y, int h)
{
    uint32_t chip = part_chip(screen.open_part), rgb = shown_color(screen.open_part);
    char text[24];
    snprintf(text, sizeof text, "#%06X", (unsigned)(rgb & 0xffffffu));
    int tw = panel_text_width(text, PANEL_BOLD, U(14)), sw = U(12), bw = U(8) + sw + U(7) + tw + U(9), bx = x1 - bw;
    panel_fill_rounded(bx, y, bw, h, U(5), 0xff1a1a20u);
    panel_stroke_rounded(bx, y, bw, h, U(5), rr95_at_least_one(U(1)), 0xff34343cu, 0);
    panel_fill_rounded(bx + U(8), y + (h - sw) / 2, sw, sw, U(3), chip);
    panel_stroke_rounded(bx + U(8), y + (h - sw) / 2, sw, sw, U(3), rr95_at_least_one(U(1)), 0x40ffffffu, 0);
    panel_text(text, bx + U(8) + sw + U(7), y, x1 - U(4), y + h, PANEL_BOLD, U(14), 0xffe8e8eeu,
               DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    return bx;
}

static void draw_caption(int x0, int y, int x1, int h)
{
    int part = screen.open_part, right = x1;
    if (part == RR_LIVERY_STRIPE) {
        bool focused = screen.item == ITEM_STRIPE_SWITCH && screen.ask == ASK_NONE;
        bool hover = screen.hover_kind == HIT_ITEM && screen.hover_value == ITEM_STRIPE_SWITCH;
        const char *text = word(RR_RIDER_SHOW_STRIPE);
        int tw = U(30), th = U(14), lw = panel_text_width(text, PANEL_REGULAR, U(14)), bw = lw + tw + U(24);
        int bx = x1 - bw;
        panel_fill_rounded(bx, y, bw, h, U(5), focused || hover ? 0xff26262eu : 0xff1a1a20u);
        panel_stroke_rounded(bx, y, bw, h, U(5), rr95_at_least_one(U(focused ? 2 : 1)),
                             focused ? PANEL_YELLOW : 0xff34343cu, 0);
        panel_text(text, bx + U(8), y, bx + U(10) + lw, y + h, PANEL_REGULAR, U(14), 0xffd8d8e0u,
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        draw_toggle(x1 - U(8) - tw, y + (h - th) / 2, tw, th, !screen.draft.stripe_off);
        add_hit(bx, y, x1, y + h, HIT_ITEM, ITEM_STRIPE_SWITCH);
        right = bx - U(8);
    }
    if (editable()) right = draw_hex(right, y, h) - U(8);
    const char *name = word(part_names[part]), *source = paint_text(part);
    int nw = panel_text_width(name, PANEL_BOLD, U(17));
    panel_text(name, x0 + U(2), y, right, y + h, PANEL_BOLD, U(17), PANEL_WHITE,
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (*source && x0 + nw + U(30) < right)
        panel_text(source, x0 + nw + U(12), y, right, y + h, PANEL_REGULAR, U(14), 0xff8a8a96u,
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static float track_unit(int at, int first, int span)
{
    return span > 0 ? unit((at - first) / (float)span) : 0;
}

static void fill_field(int x, int y, int w, int h, int r, const uint32_t *columns, const float *pure, int inset)
{
    for (int py = y < 0 ? 0 : y; py < y + h && py < panel_height; ++py) {
        float value = pure ? 1 - track_unit(py, y + inset, h - 1 - 2 * inset) : 0;
        uint32_t *row = panel_canvas + (size_t)py * panel_width;
        for (int px = x < 0 ? 0 : x; px < x + w && px < panel_width; ++px) {
            double c = panel_rounded_coverage(px, py, x, y, x + w, y + h, r);
            if (c <= 0) continue;
            uint32_t color;
            if (pure) {
                float s = track_unit(px, x + inset, w - 1 - 2 * inset), k = value * (1 - s);
                color = 0xff000000u | (uint32_t)lroundf((k + value * s * pure[0]) * 255) << 16 |
                        (uint32_t)lroundf((k + value * s * pure[1]) * 255) << 8 |
                        (uint32_t)lroundf((k + value * s * pure[2]) * 255);
            } else {
                color = columns[px - x];
            }
            if (c >= 1) row[px] = color;
            else rr95_blend(&row[px], color, (unsigned)lround(c * 255));
        }
    }
}

static int hue_inset(void)
{
    return U(8) / 2 + U(3);
}

static int dot_size(void)
{
    return U(10);
}

static int square_inset(void)
{
    return dot_size() / 2 + U(3) + U(2) + rr95_at_least_one(U(1));
}

static int track_point(int first, int end, float t)
{
    return first + (int)lroundf(unit(t) * (end - first - 1));
}

static void dot_center(int *x, int *y)
{
    const float *hsv = screen.hsv[screen.open_part];
    RECT r = screen.square_rect;
    *x = track_point(r.left, r.right, hsv[1]);
    *y = track_point(r.top, r.bottom, 1 - hsv[2]);
}

static void draw_hue(int x0, int y, int x1, int h, bool enabled)
{
    const char *text = word(RR_RIDER_HUE);
    int lw = panel_text_width(text, PANEL_REGULAR, U(14)) + U(12), limit = (x1 - x0) * 30 / 100;
    if (lw > limit) lw = limit;
    panel_text(text, x0 + U(2), y, x0 + lw - U(4), y + h, PANEL_REGULAR, U(14), 0xff8a8a96u,
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    int bx = x0 + lw, by = y + U(3), bw = x1 - bx, bh = h - U(6), r = U(4);
    if (bw < 2 || bh < 2) return;
    static uint32_t columns[8192];
    if (bw > 8192) bw = 8192;
    int tw = U(8), inset = hue_inset(), span = bw - 1 - 2 * inset;
    for (int i = 0; i < bw; ++i)
        columns[i] = enabled ? 0xff000000u | rr95_livery_hsv_rgb(360.0f * track_unit(bx + i, bx + inset, span), 1, 1)
                             : 0xff2a2a30u;
    fill_field(bx, by, bw, bh, r, columns, NULL, 0);
    panel_stroke_rounded(bx, by, bw, bh, r, rr95_at_least_one(U(1)), 0x30ffffffu, 0);
    screen.hue_rect = (RECT){bx + inset, by, bx + bw - inset, by + bh};
    if (!enabled) return;
    if (screen.item == ITEM_HUE && screen.ask == ASK_NONE)
        panel_stroke_rounded(bx - U(3), by - U(3), bw + U(6), bh + U(6), r + U(2), rr95_at_least_one(U(2)),
                             PANEL_YELLOW, 0);
    float hue = screen.hsv[screen.open_part][0];
    bool grabbed = screen.item == ITEM_HUE && screen.grabbed && screen.ask == ASK_NONE;
    int tx = track_point(screen.hue_rect.left, screen.hue_rect.right, hue / 360.0f) - tw / 2;
    panel_fill_rounded(tx, by - U(2), tw, bh + U(4), U(3), 0xff000000u | rr95_livery_hsv_rgb(hue, 1, 1));
    panel_stroke_rounded(tx - U(1), by - U(3), tw + U(2), bh + U(6), U(4), rr95_at_least_one(U(2)),
                         grabbed ? PANEL_YELLOW : PANEL_WHITE, 0);
    panel_stroke_rounded(tx - U(3), by - U(5), tw + U(6), bh + U(10), U(5), rr95_at_least_one(U(grabbed ? 2 : 1)),
                         grabbed ? PANEL_YELLOW : 0x80000000u, 0);
    add_hit(bx - U(6), y - U(2), x1 + U(6), y + h + U(2), HIT_HUE, 0);
}

static void draw_square(int x0, int y, int x1, int h, bool enabled)
{
    int w = x1 - x0, r = U(6);
    if (w < 2 || h < 2) return;
    const float *hsv = screen.hsv[screen.open_part];
    uint32_t pure = rr95_livery_hsv_rgb(hsv[0], 1, 1);
    float tint[3] = {((pure >> 16) & 255) / 255.0f, ((pure >> 8) & 255) / 255.0f, (pure & 255) / 255.0f};
    int inset = square_inset();
    if (enabled) fill_field(x0, y, w, h, r, NULL, tint, inset);
    else panel_fill_rounded(x0, y, w, h, r, 0xff2a2a30u);
    panel_stroke_rounded(x0, y, w, h, r, rr95_at_least_one(U(1)), 0x30ffffffu, 0);
    screen.square_rect = (RECT){x0 + inset, y + inset, x1 - inset, y + h - inset};
    if (!enabled) return;
    bool focused = screen.item == ITEM_SQUARE && screen.ask == ASK_NONE, grabbed = focused && screen.grabbed;
    if (focused)
        panel_stroke_rounded(x0 - U(3), y - U(3), w + U(6), h + U(6), U(8), rr95_at_least_one(U(2)), PANEL_YELLOW, 0);
    int d = dot_size(), mx, my;
    dot_center(&mx, &my);
    panel_fill_rounded(mx - d / 2, my - d / 2, d, d, d / 2, 0xff000000u | rr95_livery_hsv_rgb(hsv[0], hsv[1], hsv[2]));
    int r1 = d / 2 + U(1), r3 = d / 2 + U(3);
    panel_stroke_rounded(mx - r1, my - r1, 2 * r1, 2 * r1, r1, rr95_at_least_one(U(2)), PANEL_WHITE, 0);
    if (grabbed) {
        int r4 = d / 2 + U(3);
        panel_stroke_rounded(mx - r4, my - r4, 2 * r4, 2 * r4, r4, rr95_at_least_one(U(2)), PANEL_YELLOW, 0);
        r3 = r4 + U(2);
    }
    panel_stroke_rounded(mx - r3, my - r3, 2 * r3, 2 * r3, r3, rr95_at_least_one(U(1)), 0x80000000u, 0);
    add_hit(x0, y, x1, y + h, HIT_SQUARE, 0);
}

static void draw_chips(int x0, int y, int x1, int h, int gap, bool enabled)
{
    int part = screen.open_part, columns = grid_columns(), chip_h = (h - (CHIP_ROWS - 1) * gap) / CHIP_ROWS;
    int chip_w = (x1 - x0 - (columns - 1) * gap) / columns, chosen = cell_of(&screen.draft.parts[part]);
    bool focused = screen.item == ITEM_GRID && screen.ask == ASK_NONE;
    for (int cell = 0; cell < GRID_CELLS; ++cell) {
        int cx = x0 + (cell % columns) * (chip_w + gap), cy = y + (cell / columns) * (chip_h + gap);
        if (cell == 0) panel_fill_rounded(cx, cy, chip_w, chip_h, U(3), own_chip(part));
        else swatch(cx, cy, chip_w, chip_h, screen.ramps[cell - 1]);
        if (!enabled) continue;
        if (cell == chosen)
            panel_stroke_rounded(cx - U(2), cy - U(2), chip_w + U(4), chip_h + U(4), U(4), rr95_at_least_one(U(2)),
                                 PANEL_WHITE, 0);
        if (focused && screen.sub == cell)
            panel_stroke_rounded(cx - U(3), cy - U(3), chip_w + U(6), chip_h + U(6), U(5), rr95_at_least_one(U(2)),
                                 PANEL_YELLOW, 0);
        else if (screen.hover_kind == HIT_CELL && screen.hover_value == cell)
            panel_stroke_rounded(cx - U(1), cy - U(1), chip_w + U(2), chip_h + U(2), U(4), rr95_at_least_one(U(1)),
                                 0xa0ffffffu, 0);
        add_hit(cx - gap / 2, cy - gap / 2, cx + chip_w + gap / 2, cy + chip_h + gap / 2, HIT_CELL, cell);
    }
}

static void draw_picker(int x0, int y, int x1, int bottom)
{
    int tiles = U(44), caption = U(22), hue = U(22), bh = U(25), chip_h = U(12), chip_gap = U(4);
    int cy = y + tiles + U(8), sy = cy + caption + U(6), gy = sy + hue + U(10), by = bottom - bh;
    int chips = CHIP_ROWS * chip_h + (CHIP_ROWS - 1) * chip_gap, ch = by - U(10) - gy - chips - U(10);
    bool open = editable();
    draw_parts(x0, y, x1, tiles);
    draw_caption(x0, cy, x1, caption);
    draw_hue(x0, sy, x1, hue, open);
    draw_square(x0, gy, x1, ch, open);
    draw_chips(x0, gy + ch + U(10), x1, chips, chip_gap, open);
    int end = gy + ch + U(10) + chips;
    if (!open) panel_fill_rect(x0 - U(3), sy - U(3), x1 + U(3), end + U(3), 0xa6080809u);
    if (screen.draft.off) panel_fill_rect(x0 - U(3), y - U(3), x1 + U(3), end + U(3), 0x99080809u);
    int mid = x0 + (x1 - x0) / 2, space = U(5);
    button(ITEM_SAVE, word(RR_RIDER_SAVE_OUTFIT), false, x0, by, mid - space, bh);
    button(ITEM_DONE, word(RR_RIDER_DONE), true, mid + space, by, x1, bh);
}

static void draw_editor(int x0, int y, int x1, int bottom)
{
    draw_picker(x0, y, x1, bottom);
}

static int hint(int x, int y, PanelKey key, const char *text, int kind, bool draw)
{
    int start = x;
    if (draw) screen.footer_keys |= 1u << key;
    if (key == PANEL_KEY_MOVE && screen.compact_keys && !screen.pad_mode) x += panel_arrows(x, y, draw) + U(7);
    else x += panel_key(x, y, key, screen.pad_mode, screen.pad_type, draw) + U(7);
    int w = panel_text_width(text, PANEL_REGULAR, U(16));
    if (draw) panel_text(text, x, y, x + w + U(2), y + U(22), PANEL_REGULAR, U(16), 0xffd8d8e0u,
                         DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    x += w;
    if (draw && kind) add_hit(start - U(4), y - U(4), x + U(4), y + U(26), kind, 0);
    return x - start;
}

static int hint_pair(int x, int y, const char *text, bool draw)
{
    int start = x, slash = panel_text_width("/", PANEL_REGULAR, U(16));
    if (draw) screen.footer_keys |= 1u << PANEL_KEY_ACCEPT | 1u << PANEL_KEY_BACK;
    x += panel_key(x, y, PANEL_KEY_ACCEPT, screen.pad_mode, screen.pad_type, draw) + U(3);
    if (draw) panel_text("/", x, y, x + slash + U(2), y + U(22), PANEL_REGULAR, U(16), 0xffd8d8e0u,
                         DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    x += slash + U(3);
    x += panel_key(x, y, PANEL_KEY_BACK, screen.pad_mode, screen.pad_type, draw) + U(7);
    int w = panel_text_width(text, PANEL_REGULAR, U(16));
    if (draw) panel_text(text, x, y, x + w + U(2), y + U(22), PANEL_REGULAR, U(16), 0xffd8d8e0u,
                         DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    x += w;
    if (draw) add_hit(start - U(4), y - U(4), x + U(4), y + U(26), HIT_ACCEPT, 0);
    return x - start;
}

static int start_hint(int x, int y, bool draw)
{
    bool ps = screen.pad_type >= RR_PAD_TYPE_PS3 && screen.pad_type <= RR_PAD_TYPE_PS5;
    const char *name = screen.pad_type == RR_PAD_TYPE_PS5 ? "ps5/PS5_Options" : ps ? "ps4/PS4_Options" :
                                                                                    "xbox/XboxSeriesX_Menu";
    int start = x, w = panel_glyph(name, x, y, U(22), draw);
    if (!w) w = panel_keycap(x, y, ps ? "Options" : "Menu", draw);
    if (draw) screen.footer_start = true;
    x += w + U(7);
    const char *text = word(RR_RIDER_DONE);
    int tw = panel_text_width(text, PANEL_REGULAR, U(16));
    if (draw) panel_text(text, x, y, x + tw + U(2), y + U(22), PANEL_REGULAR, U(16), 0xffd8d8e0u,
                         DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    return x + tw - start;
}

static int hints(int x, int y, int gap, bool spin_hint, bool draw)
{
    int start = x;
    bool part = screen.item >= ITEM_PARTS && screen.item <= ITEM_GRID, outfits = screen.item == ITEM_OUTFITS;
    bool used = outfits && screen.outfit >= 0, square = screen.item == ITEM_SQUARE || screen.item == ITEM_HUE;
    bool chooser = screen.item == ITEM_PRESET || screen.item == ITEM_RIVAL || (outfits && outfit_count() > 0);
    bool grabbed = (square && screen.grabbed) || screen.editing;
    x += hint(x, y, PANEL_KEY_MOVE, word(screen.editing ? RR_RIDER_CHANGE : RR_RIDER_MOVE), 0, draw) + gap;
    if (grabbed) x += hint_pair(x, y, word(RR_RIDER_DONE), draw) + gap;
    else if (!outfits || chooser)
        x += hint(x, y, PANEL_KEY_ACCEPT,
                  word(square ? RR_RIDER_MOVE_COLOR : chooser ? RR_RIDER_CHANGE : RR_RIDER_SELECT), HIT_ACCEPT, draw) +
             gap;
    if (used) x += hint(x, y, PANEL_KEY_DELETE, word(RR_RIDER_DELETE), HIT_DELETE, draw) + gap;
    x += hint(x, y, PANEL_KEY_TURN, word(RR_RIDER_TURN), 0, draw) + gap;
    if (part)
        x += hint(x, y, PANEL_KEY_ADJUST, word(RR_RIDER_HUE), 0, draw) + gap;
    if (spin_hint) x += hint(x, y, PANEL_KEY_SPIN, word(RR_RIDER_SPIN), HIT_SPIN, draw) + gap;
    if (!grabbed) x += hint(x, y, PANEL_KEY_BACK, locale(204), HIT_BACK, draw) + gap;
    if (screen.start_hint) x += start_hint(x, y, draw) + gap;
    return x - gap - start;
}

static void draw_footer(int x0, int x1, int y)
{
    int room = x1 - x0, gap = U(22);
    bool spin_hint = true;
    screen.compact_keys = false;
    screen.start_hint = screen.pad_mode && screen.item != ITEM_DONE;
    int width = hints(0, y, gap, spin_hint, false);
    if (width > room && screen.start_hint) width = hints(0, y, gap = U(12), spin_hint, false);
    if (width > room && screen.start_hint) {
        screen.start_hint = false;
        width = hints(0, y, gap = U(22), spin_hint, false);
    }
    if (width > room) width = hints(0, y, gap = U(12), spin_hint, false);
    if (width > room) width = hints(0, y, gap = U(8), spin_hint, false);
    if (width > room) width = hints(0, y, gap = U(5), spin_hint, false);
    screen.compact_keys = width > room;
    if (screen.compact_keys) width = hints(0, y, gap, spin_hint, false);
    if (width > room) width = hints(0, y, gap, spin_hint = false, false);
    screen.footer_keys = 0;
    screen.footer_start = false;
    screen.footer_width = width;
    screen.footer_room = room;
    hints(x0 + (room - width) / 2, y, gap, spin_hint, true);
}

static void draw_ask(void)
{
    int w = U(400), pad = U(22), body_px = U(17);
    if (w > panel_width - U(20)) w = panel_width - U(20);
    int title_h = U(32), body_h = panel_text_height(screen.ask_body, w - 2 * pad, PANEL_REGULAR, body_px);
    int field_h = screen.ask == ASK_NAME ? U(34) + U(14) : 0;
    int button_h = U(34), h = pad + title_h + body_h + field_h + U(20) + button_h + pad;
    int x = (panel_width - w) / 2, y = (panel_height - h) / 2;
    panel_fill_rounded(x, y, w, h, U(9), 0xfa121216u);
    panel_stroke_rounded(x, y, w, h, U(9), rr95_at_least_one(U(1.5)), 0xff55555fu, 0);
    int line = y + pad;
    panel_text(screen.ask_title, x + pad, line, x + w - pad, line + title_h, PANEL_BOLD, U(24), PANEL_WHITE,
               DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    line += title_h;
    panel_text(screen.ask_body, x + pad, line, x + w - pad, line + body_h, PANEL_REGULAR, body_px, 0xffc8c8d2u,
               DT_CENTER | DT_WORDBREAK);
    line += body_h;
    if (screen.ask == ASK_NAME) {
        line += U(14);
        panel_fill_rounded(x + pad, line, w - 2 * pad, U(34), U(5), 0xff202027u);
        panel_stroke_rounded(x + pad, line, w - 2 * pad, U(34), U(5), rr95_at_least_one(U(2)), PANEL_YELLOW, 0);
        char shown[RR_LIVERY_NAME + 2];
        snprintf(shown, sizeof shown, screen.name_selected ? "%s" : "%s_", screen.name);
        if (screen.name_selected && screen.name[0]) {
            int tw = panel_text_width(screen.name, PANEL_BOLD, U(19)), limit = w - 2 * pad - U(16);
            panel_fill_rounded(x + pad + U(7), line + U(6), (tw < limit ? tw : limit) + U(6), U(22), U(3), 0xff2f5d9cu);
        }
        panel_text(shown, x + pad + U(10), line, x + w - pad - U(10), line + U(34), PANEL_BOLD, U(19), PANEL_WHITE,
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        line += U(34);
    }
    line += U(20);
    int gap = U(10), bw = (w - 2 * pad - (screen.ask_count - 1) * gap) / screen.ask_count;
    if (bw > U(110)) bw = U(110);
    int total = screen.ask_count * bw + (screen.ask_count - 1) * gap, bx = x + (w - total) / 2;
    for (int i = 0; i < screen.ask_count; ++i) {
        bool chosen = i == screen.ask_choice;
        panel_fill_rounded(bx, line, bw, button_h, U(6), chosen ? 0xff32323au : 0xff202027u);
        panel_stroke_rounded(bx, line, bw, button_h, U(6), rr95_at_least_one(U(chosen ? 2 : 1)),
                             chosen ? PANEL_YELLOW : 0xff4a4a54u, 0);
        panel_text(screen.ask_labels[i], bx + U(4), line, bx + bw - U(4), line + button_h, PANEL_BOLD, U(17),
                   chosen ? PANEL_WHITE : 0xffc0c0c8u, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        add_hit(bx, line, bx + bw, line + button_h, HIT_BUTTON, i);
        bx += bw + gap;
    }
}

static void draw(void)
{
    panel_unit = panel_height / (double)GAME_HEIGHT;
    screen.hit_count = 0;
    panel_fill_rect(0, 0, panel_width, panel_height, 0x9c000000u);
    int margin = U(14), pw = panel_width - 2 * margin, ph = panel_height - 2 * margin;
    if (pw > U(820)) pw = U(820);
    int px = (panel_width - pw) / 2, py = margin, inner = U(18);
    panel_fill_rounded(px, py, pw, ph, U(10), 0xfa0d0d11u);
    panel_stroke_rounded(px, py, pw, ph, U(10), rr95_at_least_one(U(1)), 0xff34343cu, 0);
    int title_room = pw * 55 / 100 - inner, title_px = U(36);
    while (title_px > U(24) && panel_text_width(word(RR_RIDER_TITLE), PANEL_TITLE, title_px) > title_room) --title_px;
    panel_text(word(RR_RIDER_TITLE), px + inner, py + U(4), px + pw * 55 / 100, py + U(48), PANEL_TITLE, title_px,
               PANEL_YELLOW, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (screen.status[0])
        panel_text(screen.status, px + pw * 40 / 100, py + U(4), px + pw - inner, py + U(48), PANEL_REGULAR, U(16),
                   0xffff7a66u, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    else
        panel_text(word(rr95_rider_colors_for_career() ? RR_RIDER_FOR_CAREER : RR_RIDER_FOR_ALL), px + pw * 40 / 100,
                   py + U(4), px + pw - inner, py + U(48), PANEL_REGULAR, U(16), PANEL_DIM,
                   DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    panel_fill_rect(px + inner, py + U(50), px + pw - inner, py + U(50) + rr95_at_least_one(U(1)), 0xff2c2c34u);
    int footer = py + ph - U(40);
    panel_fill_rect(px + inner, footer, px + pw - inner, footer + rr95_at_least_one(U(1)), 0xff2c2c34u);
    draw_footer(px + inner, px + pw - inner, footer + U(9));
    int top = py + U(60), bottom = footer - U(10), x0 = px + inner, x1 = px + pw - inner;
    draw_bar(x0, top, x1);
    int body = top + bar_height() + U(10), preview_w = (x1 - x0) * 42 / 100;
    draw_preview(x0, body, preview_w, bottom - body, false);
    draw_editor(x0 + preview_w + U(16), body, x1, bottom);
    if (screen.ask != ASK_NONE) {
        screen.hit_count = 0;
        panel_fill_rect(0, 0, panel_width, panel_height, 0x8c000000u);
        draw_ask();
    }
}

static void layer(const RRRect *rect, RRPresentation *presentation)
{
    if (!screen.running) {
        if (screen.previous_layer) screen.previous_layer(rect, presentation);
        return;
    }
    if (!rect || !presentation || rect->width < GAME_WIDTH / 2 || rect->height < GAME_HEIGHT / 2 ||
        rect->width > 8192 || rect->height > 8192)
        return;
    if (!panel_ensure_canvas((int)rect->width, (int)rect->height)) return;
    screen.rect = *rect;
    screen.have_rect = true;
    memset(panel_canvas, 0, (size_t)panel_width * panel_height * 4);
    draw();
    presentation->text_pixels = panel_canvas;
    presentation->text_width = rect->width;
    presentation->text_height = rect->height;
    presentation->text_native = false;
    presentation->text_generation = ((uint64_t)2 << 48) + ++screen.generation;
}

static void finish(bool keep);

static void ask(int kind, const char *title, const char *body, int count, const int *ids, const char *const *labels,
                int choice)
{
    screen.ask = kind;
    snprintf(screen.ask_title, sizeof screen.ask_title, "%s", title);
    snprintf(screen.ask_body, sizeof screen.ask_body, "%s", body);
    screen.ask_count = count;
    for (int i = 0; i < count; ++i) {
        screen.ask_ids[i] = ids[i];
        screen.ask_labels[i] = labels[i];
    }
    screen.ask_choice = choice;
    changed();
}

static int matching_preset(const RRLivery *livery);

static void reload_slots(void)
{
    for (int i = 0; i < RR95_LIVERY_SLOTS; ++i) screen.slot_used[i] = rr95_rider_colors_slot(i, &screen.slots[i]);
}

static int matching_outfit(const RRLivery *livery)
{
    for (int i = 0; i < RR95_LIVERY_SLOTS; ++i)
        if (screen.slot_used[i] && rr95_livery_same(&screen.slots[i], livery)) return i;
    return -1;
}

static void wear(int outfit)
{
    if (outfit == screen.outfit) return;
    if (screen.outfit < 0) screen.base = screen.draft;
    screen.outfit = outfit;
    if (outfit < 0) {
        screen.draft = screen.base;
    } else {
        screen.draft = screen.slots[outfit];
        screen.draft.name[0] = 0;
        screen.draft.off = false;
    }
    int preset = matching_preset(&screen.draft);
    if (preset >= 0) screen.preset = preset;
    screen.preset_live = preset >= 0;
    screen.status[0] = 0;
    rebuild();
}

static void step_outfit(int direction)
{
    if (!outfit_count()) return;
    int at = screen.outfit;
    do {
        at += direction;
        if (at >= RR95_LIVERY_SLOTS) at = -1;
        if (at < -1) at = RR95_LIVERY_SLOTS - 1;
    } while (at >= 0 && !screen.slot_used[at]);
    wear(at);
}

static void save_outfit(void)
{
    int slot = matching_outfit(&screen.draft);
    for (int i = 0; slot < 0 && i < RR95_LIVERY_SLOTS; ++i)
        if (!screen.slot_used[i]) slot = i;
    if (slot < 0) {
        static const int note[1] = {CHOICE_CANCEL};
        const char *ok[1] = {rr_display_text(RR_TEXT_SAVE_OK)};
        ask(ASK_NOTE, word(RR_RIDER_SAVE_OUTFIT), word(RR_RIDER_FULL), 1, note, ok, 0);
        return;
    }
    screen.naming = slot;
    if (screen.slot_used[slot]) snprintf(screen.name, sizeof screen.name, "%s", screen.slots[slot].name);
    else snprintf(screen.name, sizeof screen.name, word(RR_RIDER_OUTFIT_N), slot + 1);
    screen.name_selected = true;
    static const int ids[2] = {CHOICE_SAVE, CHOICE_CANCEL};
    const char *labels[2] = {word(RR_RIDER_SAVE), rr_display_text(RR_TEXT_CANCEL)};
    ask(ASK_NAME, word(RR_RIDER_NAME_TITLE), word(RR_RIDER_NAME_HELP), 2, ids, labels, 0);
}

static void store_outfit(void)
{
    RRLivery named = screen.draft;
    named.off = false;
    snprintf(named.name, sizeof named.name, "%s", screen.name);
    rr95_livery_clean_name(named.name);
    if (!named.name[0]) snprintf(named.name, sizeof named.name, word(RR_RIDER_OUTFIT_N), screen.naming + 1);
    if (!rr95_rider_colors_store_slot(screen.naming, &named)) {
        snprintf(screen.status, sizeof screen.status, "%s", word(RR_RIDER_SAVE_ERROR));
        reload_slots();
        return;
    }
    reload_slots();
    screen.outfit = screen.naming;
    screen.base = screen.draft;
}

static void ask_delete(void)
{
    if (screen.outfit < 0 || !screen.slot_used[screen.outfit]) return;
    static const int ids[2] = {CHOICE_DELETE, CHOICE_CANCEL};
    const char *labels[2] = {locale(386), locale(387)};
    char body[128];
    snprintf(body, sizeof body, word(RR_RIDER_DELETE_ASK), screen.slots[screen.outfit].name);
    ask(ASK_DELETE, word(RR_RIDER_DELETE), body, 2, ids, labels, 1);
}

static void answer(int choice)
{
    int id = screen.ask_ids[choice], kind = screen.ask;
    screen.ask = ASK_NONE;
    changed();
    if (id == CHOICE_CANCEL) return;
    if (id == CHOICE_LEAVE) {
        finish(false);
        return;
    }
    if (id == CHOICE_SAVE && kind == ASK_NAME) {
        store_outfit();
    } else if (id == CHOICE_DELETE && screen.outfit >= 0) {
        if (!rr95_rider_colors_clear_slot(screen.outfit))
            snprintf(screen.status, sizeof screen.status, "%s", word(RR_RIDER_SAVE_ERROR));
        reload_slots();
        if (!screen.slot_used[screen.outfit]) {
            screen.outfit = -1;
            screen.base = screen.draft;
        }
    }
}

static bool edits_pending(void)
{
    return screen.draft.off != screen.opened.off || !rr95_livery_same(&screen.draft, &screen.opened);
}

static void finish(bool keep)
{
    if (keep && !rr95_rider_colors_choose(&screen.draft)) {
        snprintf(screen.status, sizeof screen.status, "%s", word(RR_RIDER_SAVE_ERROR));
        changed();
        return;
    }
    screen.done = true;
}

static void select_part(int part)
{
    if (part < 0 || part >= RR_LIVERY_PARTS || part == screen.open_part) return;
    screen.open_part = part;
    int cell = cell_of(&screen.draft.parts[part]);
    if (cell >= 0) screen.column = cell % grid_columns();
    rebuild();
}

static void focus(int item, int sub)
{
    if (item == ITEM_PARTS) select_part(sub);
    if (item != screen.item && screen.grabbed) {
        screen.grabbed = false;
        shim_trace("rider colors: square released");
    }
    if (item != screen.item) screen.editing = false;
    if (item == ITEM_USE || item == ITEM_PRESET) screen.top_column = 0;
    if (item == ITEM_OUTFITS || item == ITEM_RIVAL) screen.top_column = 1;
    screen.item = item;
    screen.sub = sub;
    changed();
}

static void enter(int item)
{
    if (item == ITEM_PARTS) {
        focus(item, screen.open_part);
    } else if (item == ITEM_GRID) {
        int cell = cell_of(&screen.draft.parts[screen.open_part]);
        if (cell < 0) cell = screen.column;
        screen.column = cell % grid_columns();
        focus(item, cell);
    } else {
        focus(item, 0);
    }
}

static void step_item(int direction)
{
    int item = screen.item;
    do item = (item + direction + ITEM_COUNT) % ITEM_COUNT;
    while (!item_enabled(item));
    enter(item);
}

static void enter_below_parts(void)
{
    if (item_enabled(ITEM_STRIPE_SWITCH)) enter(ITEM_STRIPE_SWITCH);
    else enter(editable() ? ITEM_HUE : ITEM_SAVE);
}

static int grid_horizontal(int cell, int dx)
{
    int columns = grid_columns(), column = (cell % columns + dx + columns) % columns;
    return cell - cell % columns + column;
}

static void move_grid(int cell)
{
    screen.column = cell % grid_columns();
    focus(ITEM_GRID, cell);
    shim_trace("rider colors: grid cell %d", cell);
}

static void enter_grid(bool from_below)
{
    int columns = grid_columns();
    move_grid((from_below ? (CHIP_ROWS - 1) * columns : 0) + screen.column % columns);
}

static void enter_above_buttons(void)
{
    if (editable()) enter_grid(true);
    else enter(item_enabled(ITEM_STRIPE_SWITCH) ? ITEM_STRIPE_SWITCH : ITEM_PARTS);
}

static void move_vertical(int dy)
{
    int sub = screen.sub, columns = grid_columns();
    if (screen.editing || (screen.item == ITEM_HUE && screen.grabbed)) return;
    if (dy < 0) {
        switch (screen.item) {
        case ITEM_USE: enter(ITEM_SAVE); break;
        case ITEM_OUTFITS: enter(ITEM_DONE); break;
        case ITEM_PRESET: enter(ITEM_USE); break;
        case ITEM_RIVAL: enter(ITEM_OUTFITS); break;
        case ITEM_PARTS: enter(screen.top_column ? ITEM_RIVAL : ITEM_PRESET); break;
        case ITEM_STRIPE_SWITCH: enter(ITEM_PARTS); break;
        case ITEM_HUE: enter(item_enabled(ITEM_STRIPE_SWITCH) ? ITEM_STRIPE_SWITCH : ITEM_PARTS); break;
        case ITEM_SQUARE:
            if (screen.grabbed) nudge(0, -1);
            else enter(ITEM_HUE);
            break;
        case ITEM_GRID:
            if (sub >= columns) move_grid(sub - columns);
            else enter(ITEM_SQUARE);
            break;
        default: enter_above_buttons(); break;
        }
        return;
    }
    switch (screen.item) {
    case ITEM_USE: enter(ITEM_PRESET); break;
    case ITEM_OUTFITS: enter(ITEM_RIVAL); break;
    case ITEM_PRESET: case ITEM_RIVAL: enter(ITEM_PARTS); break;
    case ITEM_PARTS: enter_below_parts(); break;
    case ITEM_STRIPE_SWITCH: enter(editable() ? ITEM_HUE : ITEM_SAVE); break;
    case ITEM_HUE: enter(ITEM_SQUARE); break;
    case ITEM_SQUARE:
        if (screen.grabbed) nudge(0, 1);
        else enter_grid(false);
        break;
    case ITEM_GRID:
        if (sub + columns < GRID_CELLS) move_grid(sub + columns);
        else enter(sub % columns < columns / 2 ? ITEM_SAVE : ITEM_DONE);
        break;
    case ITEM_SAVE: enter(ITEM_USE); break;
    default: enter(ITEM_OUTFITS); break;
    }
}

static void change(int item, int dx)
{
    switch (item) {
    case ITEM_OUTFITS: step_outfit(dx); break;
    case ITEM_PRESET: apply_preset((screen.preset + dx + PRESET_COUNT) % PRESET_COUNT); break;
    case ITEM_RIVAL: apply_rival((screen.rival + dx + RIVALS) % RIVALS); break;
    default: break;
    }
}

static void move_horizontal(int dx)
{
    if (screen.editing) {
        change(screen.item, dx);
        return;
    }
    switch (screen.item) {
    case ITEM_USE: if (dx > 0) enter(ITEM_OUTFITS); break;
    case ITEM_PRESET: if (dx > 0) enter(ITEM_RIVAL); break;
    case ITEM_OUTFITS: if (dx < 0) enter(ITEM_USE); break;
    case ITEM_RIVAL: if (dx < 0) enter(ITEM_PRESET); break;
    case ITEM_PARTS:
        if (screen.sub + dx >= 0 && screen.sub + dx < RR_LIVERY_PARTS) focus(ITEM_PARTS, screen.sub + dx);
        break;
    case ITEM_HUE: case ITEM_SQUARE: if (screen.grabbed) nudge(dx, 0); break;
    case ITEM_GRID: move_grid(grid_horizontal(screen.sub, dx)); break;
    case ITEM_SAVE: case ITEM_DONE: focus(screen.item == ITEM_SAVE ? ITEM_DONE : ITEM_SAVE, 0); break;
    default: break;
    }
}

static void edit(bool on)
{
    screen.editing = on;
    shim_trace("rider colors: %s item %d", on ? "editing" : "done editing", screen.item);
    changed();
}

static void grab(bool on)
{
    if (on && !editable()) return;
    screen.grabbed = on;
    screen.glide_item = -1;
    shim_trace("rider colors: %s %s", screen.item == ITEM_HUE ? "hue" : "square", on ? "grabbed" : "released");
    changed();
}

static void activate(void)
{
    if (screen.ask != ASK_NONE) {
        answer(screen.ask_choice);
        return;
    }
    switch (screen.item) {
    case ITEM_USE:
        screen.draft.off = !screen.draft.off;
        rebuild();
        break;
    case ITEM_STRIPE_SWITCH: toggle_stripe(); break;
    case ITEM_PRESET: case ITEM_RIVAL: edit(!screen.editing); break;
    case ITEM_OUTFITS: if (screen.editing || outfit_count()) edit(!screen.editing); break;
    case ITEM_PARTS:
        if (editable()) enter(ITEM_SQUARE);
        else enter_below_parts();
        break;
    case ITEM_HUE: case ITEM_SQUARE: grab(!screen.grabbed); break;
    case ITEM_GRID:
        if (cell_of(&screen.draft.parts[screen.open_part]) != screen.sub) paint_cell(screen.open_part, screen.sub);
        break;
    case ITEM_SAVE: save_outfit(); break;
    case ITEM_DONE: finish(true); break;
    default: break;
    }
}

static void cancel(void)
{
    if (screen.ask != ASK_NONE) {
        screen.ask = ASK_NONE;
        changed();
        return;
    }
    if ((screen.item == ITEM_SQUARE || screen.item == ITEM_HUE) && screen.grabbed) {
        grab(false);
        return;
    }
    if (screen.editing) {
        edit(false);
        return;
    }
    if (edits_pending()) {
        static const int ids[2] = {CHOICE_CANCEL, CHOICE_LEAVE};
        const char *labels[2] = {word(RR_RIDER_KEEP_EDITING), word(RR_RIDER_LEAVE)};
        ask(ASK_LEAVE, word(RR_RIDER_LEAVE_TITLE), word(RR_RIDER_LEAVE_BODY), 2, ids, labels, 0);
        return;
    }
    finish(false);
}

static void type_char(unsigned char c)
{
    if (screen.ask != ASK_NAME || c < 32 || c == 127) return;
    if (c == ':' || c == ',' || c == ';' || c == '#' || c == '"' || c == '\\') return;
    if (screen.name_selected) screen.name[0] = 0;
    screen.name_selected = false;
    size_t length = strlen(screen.name);
    if (length + 1 >= sizeof screen.name) return;
    screen.name[length] = (char)c;
    screen.name[length + 1] = 0;
    changed();
}

static void key(WPARAM vk)
{
    if (screen.ask == ASK_NAME && vk == VK_BACK) {
        size_t length = strlen(screen.name);
        if (screen.name_selected) screen.name[0] = 0;
        else if (length) screen.name[length - 1] = 0;
        screen.name_selected = false;
        changed();
        return;
    }
    if (screen.ask != ASK_NONE) {
        int count = screen.ask_count;
        if (vk == VK_LEFT || vk == VK_UP) screen.ask_choice = (screen.ask_choice + count - 1) % count;
        else if (vk == VK_RIGHT || vk == VK_DOWN || vk == VK_TAB) screen.ask_choice = (screen.ask_choice + 1) % count;
        else if (vk == VK_RETURN) activate();
        else if (vk == VK_ESCAPE || (vk == VK_BACK && screen.ask != ASK_NAME)) cancel();
        changed();
        return;
    }
    bool arrow = vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT || vk == VK_NUMPAD8 ||
                 vk == VK_NUMPAD2 || vk == VK_NUMPAD4 || vk == VK_NUMPAD6;
    bool across = vk == VK_LEFT || vk == VK_RIGHT || vk == VK_NUMPAD4 || vk == VK_NUMPAD6;
    if (arrow && screen.key_repeat && glide_owns(across)) return;
    switch (vk) {
    case VK_UP: case VK_NUMPAD8: move_vertical(-1); break;
    case VK_DOWN: case VK_NUMPAD2: move_vertical(1); break;
    case VK_LEFT: case VK_NUMPAD4: move_horizontal(-1); break;
    case VK_RIGHT: case VK_NUMPAD6: move_horizontal(1); break;
    case VK_TAB: step_item(1); break;
    case VK_RETURN: case VK_SPACE: activate(); break;
    case VK_ESCAPE: case VK_BACK: cancel(); break;
    case VK_DELETE: if (screen.item == ITEM_OUTFITS) ask_delete(); break;
    case VK_OEM_4: turn_press(-1); break;
    case VK_OEM_6: turn_press(1); break;
    case 'S': toggle_spin(); break;
    case VK_OEM_MINUS: case VK_SUBTRACT: adjust(-1); break;
    case VK_OEM_PLUS: case VK_ADD: adjust(1); break;
    default: break;
    }
}

static int held_bit(WPARAM vk)
{
    switch (vk) {
    case VK_OEM_4: return HOLD_TURN_LEFT;
    case VK_OEM_6: return HOLD_TURN_RIGHT;
    case VK_OEM_MINUS: case VK_SUBTRACT: return HOLD_HUE_DOWN;
    case VK_OEM_PLUS: case VK_ADD: return HOLD_HUE_UP;
    default: return 0;
    }
}

static bool held_key(unsigned message, WPARAM vk, LPARAM lparam)
{
    int bit = held_bit(vk);
    if (!bit) return false;
    if (message == WM_KEYUP || message == WM_SYSKEYUP) {
        screen.held &= ~bit;
        return true;
    }
    if (message != WM_KEYDOWN && message != WM_SYSKEYDOWN) return true;
    if (screen.ask != ASK_NONE) return false;
    if ((lparam & ((LPARAM)1 << 30)) || (screen.held & bit)) return true;
    screen.held |= bit;
    key(vk);
    return true;
}

static void read_pad(RRPadState *pad)
{
    memset(pad, 0, sizeof *pad);
    shim_joystick_state(pad);
    screen.pad_type = pad->type;
}

static void apply_pad(PanelPadStep step, uint64_t now, bool repeats)
{
    const RRPadState *pad = &screen.input.pad;
    bool mode = rr_input_source_controller();
    if (mode != screen.pad_mode) {
        screen.pad_mode = mode;
        changed();
    }
    if (screen.ask != ASK_NONE && (step.dx || step.dy)) {
        int count = screen.ask_count, d = step.dx ? step.dx : step.dy;
        if (!step.repeated && count > 0) screen.ask_choice = (screen.ask_choice + count + (d < 0 ? -1 : 1)) % count;
        changed();
    } else if ((!step.repeated || screen.ask == ASK_NONE) && !(step.repeated && glide_owns(step.dx != 0))) {
        if (step.dx) move_horizontal(step.dx);
        else if (step.dy) move_vertical(step.dy);
    }
    (void)now;
    (void)repeats;
    bool left = pad->axes[RR_PAD_LEFT_TRIGGER] > PANEL_STICK_THRESHOLD;
    bool right = pad->axes[RR_PAD_RIGHT_TRIGGER] > PANEL_STICK_THRESHOLD;
    if (left && !screen.left_trigger && screen.ask == ASK_NONE) adjust(-1);
    if (right && !screen.right_trigger && screen.ask == ASK_NONE) adjust(1);
    screen.left_trigger = left;
    screen.right_trigger = right;
    uint32_t pressed = step.pressed;
    if (!pressed) return;
    if (pressed & (1u << RR_PAD_SOUTH)) activate();
    else if (pressed & ((1u << RR_PAD_EAST) | (1u << RR_PAD_BACK))) cancel();
    else if ((pressed & (1u << RR_PAD_WEST)) && screen.ask == ASK_NONE && screen.item == ITEM_OUTFITS) ask_delete();
    else if (pressed & (1u << RR_PAD_START) && screen.ask == ASK_NONE) enter(ITEM_DONE);
    else if (pressed & (1u << RR_PAD_LEFT_SHOULDER)) turn_press(-1);
    else if (pressed & (1u << RR_PAD_RIGHT_SHOULDER)) turn_press(1);
    else if ((pressed & (1u << RR_PAD_RIGHT_STICK)) && screen.ask == ASK_NONE) toggle_spin();
}

static void poll_pad(void)
{
    RRPadState pad;
    read_pad(&pad);
    uint64_t now = rr95_now_ms();
    apply_pad(panel_input_poll(&screen.input, &pad, now), now, true);
}

static const Hit *hit_at(float x, float y, POINT *point)
{
    float ox = 0, oy = 0;
    if (!screen.have_rect || !g_shim.renderer || !g_shim.renderer_api->window_to_output ||
        g_shim.renderer_api->window_to_output(g_shim.renderer, x, y, &ox, &oy) != RR_OK)
        return NULL;
    POINT p = {(LONG)floorf(ox) - screen.rect.x, (LONG)floorf(oy) - screen.rect.y};
    if (point) *point = p;
    for (int i = screen.hit_count - 1; i >= 0; --i)
        if (PtInRect(&screen.hits[i].rect, p)) return &screen.hits[i];
    return NULL;
}

static void perform(int kind, int value)
{
    switch (kind) {
    case HIT_ITEM:
        enter(value);
        if (value == ITEM_DONE || value == ITEM_SAVE || value == ITEM_STRIPE_SWITCH || value == ITEM_USE) activate();
        break;
    case HIT_PART: focus(ITEM_PARTS, value); break;
    case HIT_CELL:
        move_grid(value);
        paint_cell(screen.open_part, value);
        break;
    case HIT_LEFT:
    case HIT_RIGHT:
        enter(value);
        change(value, kind == HIT_LEFT ? -1 : 1);
        break;
    case HIT_TURN: turn_press(value); break;
    case HIT_BUTTON: answer(value); break;
    case HIT_ACCEPT: activate(); break;
    case HIT_BACK: cancel(); break;
    case HIT_DELETE: enter(ITEM_OUTFITS); ask_delete(); break;
    case HIT_SPIN: toggle_spin(); break;
    default: break;
    }
}

static bool instant(int kind)
{
    return kind == HIT_PART || kind == HIT_CELL || kind == HIT_LEFT || kind == HIT_RIGHT ||
           kind == HIT_TURN;
}

static bool on_event(const RREvent *event)
{
    if (!screen.running) return screen.previous_event ? screen.previous_event(event) : false;
    const Hit *hit;
    POINT point;
    switch (event->type) {
    case RR_EVENT_FOCUS_LOST:
    case RR_EVENT_FOCUS_GAINED:
        panel_key_focus(&screen.keys, event->type == RR_EVENT_FOCUS_GAINED);
        screen.held = 0;
        screen.turn_mouse = 0;
        return false;
    case RR_EVENT_PAD_INPUT:
        if (!screen.done) {
            RRPadState pad;
            read_pad(&pad);
            uint64_t now = rr95_now_ms();
            apply_pad(panel_input_event(&screen.input, event, &pad, now), now, false);
        }
        return false; /* Keep capture's input state current; modal policy blocks its messages. */
    case RR_EVENT_MOUSE_MOVE:
        point.x = INT32_MIN;
        hit = hit_at(event->data.motion.x, event->data.motion.y, &point);
        if (screen.drag_kind) {
            if (point.x != INT32_MIN) pick_at(point);
            return true;
        }
        if (screen.turn_mouse && !(hit && hit->kind == HIT_TURN && hit->value == screen.turn_mouse))
            screen.turn_mouse = 0;
        if (screen.dragging) {
            int steps = (int)((point.x - screen.drag_x) / rr95_at_least_one(U(16)));
            set_angle(screen.drag_angle + steps);
            return true;
        }
        if (hit && hit->kind == HIT_BUTTON && hit->value != screen.ask_choice) {
            screen.ask_choice = hit->value;
            changed();
        }
        if ((hit ? hit->kind : HIT_NONE) != screen.hover_kind || (hit ? hit->value : 0) != screen.hover_value) {
            screen.hover_kind = hit ? hit->kind : HIT_NONE;
            screen.hover_value = hit ? hit->value : 0;
            changed();
        }
        return true;
    case RR_EVENT_MOUSE_DOWN:
        if (event->data.button.button < 8) screen.mouse_down |= 1u << event->data.button.button;
        if (event->data.button.button == RR_MOUSE_LEFT) {
            hit = hit_at(event->data.button.x, event->data.button.y, &point);
            screen.pressed_kind = hit ? hit->kind : HIT_NONE;
            screen.pressed_value = hit ? hit->value : 0;
            if (hit && (hit->kind == HIT_SQUARE || hit->kind == HIT_HUE) && screen.ask == ASK_NONE) {
                screen.pressed_kind = HIT_NONE;
                screen.drag_kind = hit->kind;
                focus(hit->kind == HIT_SQUARE ? ITEM_SQUARE : ITEM_HUE, 0);
                pick_at(point);
            } else if (hit && hit->kind == HIT_PREVIEW && screen.ask == ASK_NONE) {
                screen.dragging = true;
                screen.drag_x = (float)point.x;
                screen.drag_angle = screen.angle;
            } else if (hit && screen.ask == ASK_NONE && instant(hit->kind)) {
                screen.pressed_kind = HIT_NONE;
                if (hit->kind == HIT_TURN) screen.turn_mouse = hit->value;
                perform(hit->kind, hit->value);
            }
        }
        return true;
    case RR_EVENT_MOUSE_UP:
        if (event->data.button.button >= 8 || !(screen.mouse_down & (1u << event->data.button.button))) return false;
        screen.mouse_down &= ~(1u << event->data.button.button);
        if (event->data.button.button == RR_MOUSE_LEFT) screen.turn_mouse = 0;
        if (event->data.button.button == RR_MOUSE_RIGHT) {
            cancel();
        } else if (event->data.button.button == RR_MOUSE_LEFT && screen.drag_kind) {
            screen.drag_kind = HIT_NONE;
        } else if (event->data.button.button == RR_MOUSE_LEFT) {
            bool dragged = screen.dragging;
            screen.dragging = false;
            hit = hit_at(event->data.button.x, event->data.button.y, NULL);
            int kind = screen.pressed_kind, value = screen.pressed_value;
            screen.pressed_kind = HIT_NONE;
            if (!dragged && hit && hit->kind == kind && hit->value == value) perform(kind, value);
        }
        return true;
    case RR_EVENT_MOUSE_WHEEL:
        if (screen.ask != ASK_NONE || !event->data.wheel.y) return true;
        if (screen.hover_kind == HIT_PREVIEW) turn(event->data.wheel.y > 0 ? -1 : 1);
        else move_vertical(event->data.wheel.y > 0 ? -1 : 1);
        return true;
    default:
        return false;
    }
}

static int matching_preset(const RRLivery *livery)
{
    RRLivery probe;
    for (int preset = 0; preset < PRESET_RANDOM; ++preset) {
        if (preset == PRESET_ORIGINAL) rr95_livery_original(&probe);
        else if (preset == PRESET_SATURN) rr95_livery_scheme(&probe, RR_PAINT_SATURN, RR_LIVERY_OWN_ROW);
        else if (preset == PRESET_FIXED) rr95_livery_scheme(&probe, RR_PAINT_FIXED, RR_LIVERY_OWN_ROW);
        else rr95_livery_scheme(&probe, RR_PAINT_CURRENT, (uint8_t)(preset - PRESET_BIKES));
        if (rr95_livery_same(&probe, livery)) return preset;
    }
    return -1;
}

static void prepare(void)
{
    const RRLiveryContext *context = rr95_rider_colors_context();
    rr95_rider_colors_current(&screen.draft);
    int preset = matching_preset(&screen.draft);
    screen.preset = preset >= 0 ? preset : PRESET_ORIGINAL;
    screen.preset_live = preset >= 0;
    screen.rival = 0;
    screen.item = ITEM_PARTS;
    screen.sub = RR_LIVERY_HELMET;
    screen.open_part = RR_LIVERY_HELMET;
    int cell = cell_of(&screen.draft.parts[RR_LIVERY_HELMET]);
    screen.column = cell >= 0 ? cell % grid_columns() : 1;
    screen.top_column = 1;
    screen.editing = false;
    screen.ask = ASK_NONE;
    screen.status[0] = 0;
    reload_slots();
    screen.outfit = matching_outfit(&screen.draft);
    screen.base = screen.draft;
    screen.opened = screen.draft;
    screen.angle = RR95_SPIN_OPENING;
    screen.spin_direction = 1;
    screen.next_spin = rr95_now_ms() + RR95_SPIN_HOLD_MS;
    screen.dragging = false;
    screen.hover_kind = HIT_NONE;
    screen.seed = (uint32_t)rr95_now_ms() * 2654435761u + 1;
    static const float tones[3] = {1.55f, 1.0f, 0.6f};
    for (int i = 0; i < RR_LIVERY_SWATCHES; ++i)
        for (int k = 0; k < 3; ++k) screen.ramps[i][k] = rr95_livery_shade(context, rr95_livery_swatches[i], tones[k]);
    load_sprites();
    screen.full = rr95_twin_enabled();
    screen.have_true = false;
    memset(screen.hsv_known, 0, sizeof screen.hsv_known);
    screen.drag_kind = HIT_NONE;
    screen.glide_item = -1;
    screen.glide_last = 0;
    screen.grabbed = false;
    screen.held = 0;
    screen.turn_mouse = 0;
    screen.hue_dir = 0;
    rebuild();
}

bool rr95_rider_colors_screen_run(void)
{
    if (screen.running || !rr95_rider_colors_available() || !g_shim.renderer) return false;
    prepare();
    screen.running = true;
    g_shim.modal_panel = true;
    screen.done = false;
    screen.have_rect = false;
    screen.pressed_kind = HIT_NONE;
    screen.mouse_down = 0;
    panel_key_focus(&screen.keys, true);
    RRPadState pad;
    read_pad(&pad);
    uint64_t opened = rr95_now_ms();
    panel_input_start(&screen.input, &pad, opened, g_shim.platform_api->pad_input_events, false);
    screen.turn_dir = panel_pad_direction(false, false, pad.axes[RR_PAD_RIGHT_X]);
    screen.turn_next = opened + TURN_FIRST_MS;
    screen.left_trigger = pad.axes[RR_PAD_LEFT_TRIGGER] > PANEL_STICK_THRESHOLD;
    screen.right_trigger = pad.axes[RR_PAD_RIGHT_TRIGGER] > PANEL_STICK_THRESHOLD;
    screen.pad_mode = rr_input_source_controller();
    shim_log("rider colors: picker opened with the hue and shade picker%s", screen.full ? " in full color" : "");
    changed();
    bool close = false;
    MSG close_message = {0};
    while (!screen.done) {
        rr95_text_entry(screen.ask == ASK_NAME);
        shim_pump_platform_events();
        MSG msg;
        while (!screen.done && PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                PostQuitMessage((int)msg.wParam);
                screen.done = true;
                break;
            }
            if (msg.message == WM_CLOSE) {
                close = true;
                close_message = msg;
                screen.done = true;
                break;
            }
            if (msg.message == WM_CHAR) {
                type_char((unsigned char)msg.wParam);
                continue;
            }
            if (msg.message >= WM_KEYFIRST && msg.message <= WM_KEYLAST) {
                if (msg.message == WM_KEYDOWN && screen.ask == ASK_NAME) TranslateMessage(&msg);
                uintptr_t vk = msg.wParam;
                bool up = msg.message == WM_KEYUP || msg.message == WM_SYSKEYUP;
                if ((screen.ask != ASK_NAME || up) && held_key(msg.message, msg.wParam, msg.lParam)) {
                } else if (screen.ask != ASK_NAME &&
                           panel_key_event(&screen.keys, msg.message, &vk, msg.lParam, rr95_now_ms())) {
                    if (vk) key(vk);
                } else if (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) key(msg.wParam);
                if (msg.message == WM_KEYUP || msg.message == WM_SYSKEYUP) DispatchMessageA(&msg);
                continue;
            }
            if (msg.message >= WM_MOUSEFIRST && msg.message <= WM_MOUSELAST) {
                if (msg.message == WM_LBUTTONUP || msg.message == WM_RBUTTONUP || msg.message == WM_MBUTTONUP)
                    DispatchMessageA(&msg);
                continue;
            }
            DispatchMessageA(&msg);
        }
        if (!screen.done) {
            if (screen.ask == ASK_NAME) panel_key_reset(&screen.keys);
            else {
                uintptr_t vk = panel_key_poll(&screen.keys, rr95_now_ms());
                screen.key_repeat = true;
                if (vk) key(vk);
                screen.key_repeat = false;
            }
            poll_pad();
            uint64_t now = rr95_now_ms();
            turn_hold(now);
            glide(now);
            spin(now);
            if (now >= screen.next_grain) {
                ++screen.grain;
                screen.next_grain = now + GRAIN_MS;
                changed();
            }
        }
        if (screen.dirty) {
            screen.dirty = false;
            shim_mark_display_dirty();
        }
        shim_present_if_dirty();
        if (!screen.done && g_shim.platform) g_shim.platform_api->sleep_ms(g_shim.platform, 8);
    }
    uint64_t release_by = rr95_now_ms() + 1500;
    while (!close && g_shim.platform && rr95_now_ms() < release_by) {
        shim_pump_platform_events();
        read_pad(&pad);
        if (!pad.buttons) break;
        g_shim.platform_api->sleep_ms(g_shim.platform, 8);
    }
    screen.running = false;
    rr95_text_entry(0);
    g_shim.modal_panel = false;
    shim_mark_display_dirty();
    shim_present_if_dirty();
    shim_log("rider colors: picker closed");
    if (close) PostMessageA(close_message.hwnd, WM_CLOSE, close_message.wParam, close_message.lParam);
    return true;
}

void rr95_rider_colors_screen_startup(void)
{
    if (g_shim.event_hook != on_event) {
        screen.previous_event = g_shim.event_hook;
        g_shim.event_hook = on_event;
    }
    if (g_shim.layer_hook != layer) {
        screen.previous_layer = g_shim.layer_hook;
        g_shim.layer_hook = layer;
    }
}
