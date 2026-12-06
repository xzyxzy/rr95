#include "distance_haze.h"
#include "../compat/distance_haze_bridge.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void shim_log(const char *format, ...);

extern unsigned char g_abFullBrightPalette[1024];

enum { EVENT_LIMIT = 256, HAZE_SLOTS = 3, MAX_SIDE = 4096, RAMP_LIMIT = 512, WORD_LIMIT = 64, DEPTHS = 32 };

typedef struct HazeSlot {
    const void *surface;
    bool used, shown;
    uint64_t serial;
    RRHazeRecord record;
    size_t capacity;
    uint8_t *cells;
    RRRaceHaze haze;
} HazeSlot;

typedef struct QuadRamp {
    const void *queue;
    int depth, low;
    bool hazed;
    double x[4], y[4], near_alpha, far_alpha;
    RRHazeRamp ramp;
} QuadRamp;

typedef struct WordSteps {
    uint32_t pixc;
    uint8_t step[DEPTHS];
} WordSteps;

static const char *const words[RR_DISTANCE_HAZE_COUNT] = {"off", "3do"};
static RRSettings *store;
static RRDistanceHaze choice = RR_DISTANCE_HAZE_OFF;
static RRHazeTables tables;
static uint8_t table_palette[1024];
static bool table_ready;
static struct { const char *at; int depth; } events[EVENT_LIMIT];
static int event_count, depth_now = RR_HAZE_NO_DEPTH;
static HazeSlot slots[HAZE_SLOTS];
static uint64_t slot_serial;
static RRColor reference[256];
static bool smooth;
static bool (*twin_query)(double *unit);
static QuadRamp ramps[RAMP_LIMIT], earlier[RAMP_LIMIT];
static int ramp_count, earlier_count, ramp_cursor;
static bool ramps_ready;
static const void *ramp_last;
static WordSteps word_steps[WORD_LIMIT];
static int word_count;
static long origin_x, origin_y;
static double corner_unit = 1.0 / 65536;

const char *rr95_distance_haze_word(RRDistanceHaze value)
{
    return value >= 0 && value < RR_DISTANCE_HAZE_COUNT ? words[value] : "";
}

static RRStatus put(RRSettingsKey *key, RRDistanceHaze value)
{
    return rr_feature_value_put(key, "RR95DistanceHaze", (uint32_t)value, false);
}

static void forget_slots(void)
{
    for (int i = 0; i < HAZE_SLOTS; ++i) slots[i].used = slots[i].shown = false;
}

bool rr95_distance_haze_startup(RRSettings *settings)
{
    store = settings;
    choice = RR_DISTANCE_HAZE_OFF;
    forget_slots();
    if (!settings) return false;
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key);
    if (status != RR_OK) return false;
    uint32_t stored = 0;
    RRStatus found = rr_feature_choice_get(key, "RR95DistanceHaze", RR_DISTANCE_HAZE_COUNT, &stored);
    if (found == RR_ERROR_NOT_FOUND) status = put(key, choice);
    else if (found == RR_OK) choice = (RRDistanceHaze)stored;
    else shim_log("distance haze: unreadable setting, using off");
    rr_settings_close_key(key);
    if (status == RR_OK) status = rr_settings_flush(settings);
    shim_log("distance haze: %s", words[choice]);
    return status == RR_OK;
}

RRDistanceHaze rr95_distance_haze_choice(void)
{
    return choice;
}

bool rr95_distance_haze_select(RRDistanceHaze value)
{
    if (!store || value < 0 || value >= RR_DISTANCE_HAZE_COUNT) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = put(key, value);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) put(key, choice);
    rr_settings_close_key(key);
    if (status != RR_OK) return false;
    choice = value;
    forget_slots();
    shim_log("distance haze: %s", words[choice]);
    return true;
}

enum { LIT_BASE = 35, NEUTRAL_COLUMN = 18, FADE_ROWS = 8, END_FACE = 0x06, CROSS_STREET = 0x08 };

typedef struct HazeLevel {
    double scale, add;
} HazeLevel;

static HazeLevel levels[RR_HAZE_STEPS];
static int level_count;

static int base_of(uint32_t pixc)
{
    return pixc == END_FACE || pixc == CROSS_STREET ? (int)pixc + 4 : LIT_BASE;
}

static void entry_for(int base, int mode, int *row, int *column)
{
    int light = (31 - base) / 2, near_column = (base * 3 + 16) >> 5;
    if (mode <= 0) {
        *row = light;
        *column = near_column;
        return;
    }
    *row = (light * (8 - mode) + mode * mode) / 8;
    *column = (near_column * (8 - mode) + mode * NEUTRAL_COLUMN) / 8;
}

static bool blend_of(int row, int column, double *multiply, double *add, double *loss)
{
    static const struct { uint8_t multiply, shift, halve, column_scale, column_shift; } rows[] = {
        {8, 3, 0, 0, 0}, {7, 2, 1, 1, 2}, {7, 2, 1, 1, 2}, {6, 2, 1, 1, 1}, {6, 2, 1, 1, 1}, {5, 3, 0, 3, 3},
        {5, 3, 0, 3, 3}, {8, 3, 1, 1, 0}, {8, 3, 1, 1, 0}, {7, 4, 0, 9, 4}, {3, 3, 0, 5, 3}};
    if (row < 0 || row >= (int)(sizeof rows / sizeof rows[0])) return false;
    int value = (column * rows[row].column_scale) >> rows[row].column_shift, total = 0;
    double exact = 0;
    for (int source = 0; source < 32; ++source) {
        total += (((source * rows[row].multiply) >> rows[row].shift) + value) >> rows[row].halve;
        exact += ((double)source * rows[row].multiply / (1 << rows[row].shift) + value) / (1 << rows[row].halve);
    }
    *multiply = (double)rows[row].multiply / (1 << rows[row].shift) / (1 << rows[row].halve);
    *add = (double)value / (1 << rows[row].halve);
    *loss = (exact - total) / 32 * 255 / 31;
    return true;
}

int rr95_distance_haze_entry(uint32_t pixc, int depth, int *row, int *column)
{
    int r = 0, c = NEUTRAL_COLUMN, mode = 8 - depth;
    if (depth >= 0) {
        if (pixc & UINT32_C(0xffff0000)) {
            if (pixc == RR_HAZE_CLIFF_WORD && mode > 0) r = mode;
        } else if (pixc & UINT32_C(0x8000)) {
            r = (int)(pixc & 0x7f) + (19 - depth) / 4;
        } else if (pixc && mode > 0) {
            entry_for(base_of(pixc), mode, &r, &c);
        }
    }
    if (r < 0 || r > FADE_ROWS) r = 0;
    *row = r;
    *column = c;
    return r > 0;
}

static bool level_for(uint32_t pixc, int depth, HazeLevel *level)
{
    int row, column, near_row, near_column;
    double multiply, add, loss, near_multiply, near_add, near_loss;
    if (!rr95_distance_haze_entry(pixc, depth, &row, &column) || !blend_of(row, column, &multiply, &add, &loss))
        return false;
    near_row = 0;
    near_column = NEUTRAL_COLUMN;
    if (!(pixc & UINT32_C(0xffff8000))) entry_for(base_of(pixc), 0, &near_row, &near_column);
    if (near_row < 0) near_row = 0;
    if (!blend_of(near_row, near_column, &near_multiply, &near_add, &near_loss)) return false;
    level->scale = multiply / near_multiply;
    level->add = (add - near_add * level->scale) * 255 / 31 - loss;
    return true;
}

static int find_level(const HazeLevel *level)
{
    for (int i = 0; i < level_count; ++i)
        if (fabs(levels[i].scale - level->scale) < 1e-9 && fabs(levels[i].add - level->add) < 1e-9) return i + 1;
    return 0;
}

static void build_levels(void)
{
    static const uint32_t words[] = {RR_HAZE_CLIFF_WORD, 0x8000, 0x8001, 0x8002, 0x8003, 0x1f, END_FACE, CROSS_STREET};
    if (level_count) return;
    for (unsigned w = 0; w < sizeof words / sizeof words[0]; ++w)
        for (int depth = 0; depth < 32; ++depth) {
            HazeLevel level;
            if (level_for(words[w], depth, &level) && !find_level(&level) && level_count < RR_HAZE_STEPS)
                levels[level_count++] = level;
        }
}

int rr95_distance_haze_step(uint32_t pixc, int depth)
{
    HazeLevel level;
    build_levels();
    return level_for(pixc, depth, &level) ? find_level(&level) : 0;
}

bool rr95_distance_haze_level(int step, double *scale, double *add)
{
    build_levels();
    *scale = 1;
    *add = 0;
    if (step < 1 || step > level_count) return false;
    *scale = levels[step - 1].scale;
    *add = levels[step - 1].add;
    return true;
}

static long luma(const uint8_t *color)
{
    return 299L * color[0] + 587L * color[1] + 114L * color[2];
}

static void hazed_color(const uint8_t *under, int step, double out[3])
{
    double scale, add;
    rr95_distance_haze_level(step, &scale, &add);
    for (int k = 0; k < 3; ++k) {
        out[k] = under[k] * scale + add;
        if (out[k] < 0) out[k] = 0;
        if (out[k] > 255) out[k] = 255;
    }
}

static int nearest(const uint8_t palette[1024], int index, int step)
{
    const uint8_t *under = palette + index * 4;
    double target[3], best = -1;
    uint8_t goal[3];
    int pick = index;
    hazed_color(under, step, target);
    for (int k = 0; k < 3; ++k) goal[k] = (uint8_t)(target[k] + 0.5);
    long low = luma(under), high = luma(goal);
    if (low > high) {
        long swap = low;
        low = high;
        high = swap;
    }
    for (int j = 1; j < 256; ++j) {
        const uint8_t *entry = palette + j * 4;
        long level = luma(entry);
        if (j == RR_HAZE_SKY || level < low || level > high) continue;
        double d = 0;
        for (int k = 0; k < 3; ++k) d += (entry[k] - target[k]) * (entry[k] - target[k]);
        if (best < 0 || d < best) {
            best = d;
            pick = j;
        }
    }
    return pick;
}

void rr95_distance_haze_build(const uint8_t palette[1024], RRHazeTables out)
{
    for (int step = 1; step <= RR_HAZE_STEPS; ++step)
        for (int index = 0; index < 256; ++index)
            out[step - 1][index] = (uint8_t)(index == 0 || index == RR_HAZE_SKY ? index : nearest(palette, index, step));
}

static void report_tables(void)
{
    double error = 0;
    for (int step = 1; step <= RR_HAZE_STEPS; ++step) {
        for (int i = 1; i < 256; ++i) {
            if (i == RR_HAZE_SKY) continue;
            double target[3];
            hazed_color(table_palette + i * 4, step, target);
            for (int c = 0; c < 3; ++c) {
                double got = table_palette[tables[step - 1][i] * 4 + c];
                error += (got - target[c]) * (got - target[c]);
            }
        }
    }
    shim_log("distance haze: nearest-color tables built, mean RGB error %.1f", sqrt(error / (254.0 * RR_HAZE_STEPS)));
}

int rr95_distance_haze_active(void)
{
    if (choice != RR_DISTANCE_HAZE_3DO) return 0;
    smooth = twin_query && twin_query(&corner_unit);
    if (!table_ready || memcmp(table_palette, g_abFullBrightPalette, sizeof table_palette)) {
        memcpy(table_palette, g_abFullBrightPalette, sizeof table_palette);
        rr95_distance_haze_build(table_palette, tables);
        table_ready = true;
        report_tables();
    }
    return 1;
}

void rr95_distance_haze_depth(const void *cursor, int depth)
{
    /* Extended views have extra near slots beyond the haze ramp. */
    if (depth >= DEPTHS) depth = RR_HAZE_NO_DEPTH;
    depth_now = depth;
    if (choice != RR_DISTANCE_HAZE_3DO) return;
    if (event_count && events[event_count - 1].at == (const char *)cursor) {
        events[event_count - 1].depth = depth;
        return;
    }
    if (event_count == EVENT_LIMIT) --event_count;
    events[event_count].at = cursor;
    events[event_count].depth = depth;
    ++event_count;
}

static int depth_of(const void *node)
{
    int depth = RR_HAZE_NO_DEPTH;
    for (int i = 0; i < event_count && events[i].at <= (const char *)node; ++i) depth = events[i].depth;
    return depth;
}

unsigned rr95_distance_haze_node(const void *node, unsigned long pixc)
{
    return (unsigned)rr95_distance_haze_step((uint32_t)pixc, depth_of(node));
}

static const uint8_t *steps_of(uint32_t pixc)
{
    for (int i = 0; i < word_count; ++i)
        if (word_steps[i].pixc == pixc) return word_steps[i].step;
    WordSteps *entry = &word_steps[word_count < WORD_LIMIT ? word_count++ : WORD_LIMIT - 1];
    entry->pixc = pixc;
    for (int depth = 0; depth < DEPTHS; ++depth) entry->step[depth] = (uint8_t)rr95_distance_haze_step(pixc, depth);
    return entry->step;
}

bool rr95_distance_haze_span(uint32_t pixc, int depth, int *low, double *near_alpha, double *far_alpha)
{
    const uint8_t *steps = steps_of(pixc);
    *low = 0;
    *near_alpha = *far_alpha = 1;
    if (depth < 0 || depth >= DEPTHS || !steps[depth]) return false;
    if ((pixc & UINT32_C(0xffff8000)) == UINT32_C(0x8000) && pixc != 0x8000) return true;
    int nearest = depth, farthest = depth;
    while (nearest + 1 < DEPTHS && steps[nearest + 1] == steps[depth]) ++nearest;
    while (farthest > 0 && steps[farthest - 1] == steps[depth]) --farthest;
    double slots = nearest - farthest + 1;
    *low = nearest + 1 < DEPTHS ? steps[nearest + 1] : 0;
    *near_alpha = (nearest - depth) / slots;
    *far_alpha = (nearest - depth + 1) / slots;
    return true;
}

static const int quad_ends[2][2][2] = {{{0, 1}, {3, 2}}, {{0, 3}, {1, 2}}};

static double cross(double ax, double ay, double bx, double by)
{
    return ax * by - ay * bx;
}

/*
 * How well edge pair `pair` fits one slot seen in perspective: the other two edges meet at a
 * vanishing point that shrinks the near edge onto the far one by one factor for both ends and for
 * the edge's own length. Returns the misfit, or a negative number if the pair cannot be a slot's
 * two ends; *far_end tells which edge of the pair is farther and *stretch the log of the factor.
 */
static double slot_fit(const double x[4], const double y[4], int pair, int *far_end, double *stretch)
{
    const int *e = quad_ends[pair][0], *f = quad_ends[pair][1];
    double d0x = x[f[0]] - x[e[0]], d0y = y[f[0]] - y[e[0]], d1x = x[f[1]] - x[e[1]], d1y = y[f[1]] - y[e[1]];
    double wx = x[e[1]] - x[e[0]], wy = y[e[1]] - y[e[0]], den = cross(d0x, d0y, d1x, d1y);
    double el = hypot(wx, wy), fl = hypot(x[f[1]] - x[f[0]], y[f[1]] - y[f[0]]);
    *far_end = 1;
    *stretch = 0;
    if (el < 1.0 / 64 || fl < 1.0 / 64 || fabs(den) <= 1e-6 * hypot(d0x, d0y) * hypot(d1x, d1y)) return -1;
    double s0 = cross(wx, wy, d1x, d1y) / den, s1 = cross(wx, wy, d0x, d0y) / den, k0, k1;
    if (s0 > 1 && s1 > 1) {
        k0 = log(s0 / (s0 - 1));
        k1 = log(s1 / (s1 - 1));
        *stretch = log(el / fl);
    } else if (s0 < 0 && s1 < 0) {
        *far_end = 0;
        k0 = log((1 - s0) / -s0);
        k1 = log((1 - s1) / -s1);
        *stretch = log(fl / el);
    } else {
        return -1;
    }
    double k = (k0 + k1) / 2;
    return (fabs(k0 - k1) + fabs(*stretch - k)) / k;
}

static RRHazeShape across(const double x[4], const double y[4], int near_edge, double *start, double *dx, double *dy)
{
    int a = near_edge, b = (near_edge + 1) % 4, c = (near_edge + 3) % 4, d = (near_edge + 2) % 4;
    double ux = x[b] - x[a], uy = y[b] - y[a], vx = x[d] - x[c], vy = y[d] - y[c];
    double ul = hypot(ux, uy), vl = hypot(vx, vy);
    *start = *dx = *dy = 0;
    if (ul < 1.0 / 64 || vl < 1.0 / 64 || ux * vx + uy * vy <= 0) return RR_HAZE_SHAPE_OTHER;
    if (fabs(cross(ux, uy, vx, vy)) <= ul * vl / 512 && fabs(log(ul / vl)) < 1.0 / 256) return RR_HAZE_SHAPE_LEVEL;
    double sx = ux / ul + vx / vl, sy = uy / ul + vy / vl, sl = hypot(sx, sy);
    double nx = -sy / sl, ny = sx / sl;
    double at_near = nx * (x[a] + x[b]) / 2 + ny * (y[a] + y[b]) / 2;
    double at_far = nx * (x[c] + x[d]) / 2 + ny * (y[c] + y[d]) / 2;
    if (fabs(at_far - at_near) < 0.25) return RR_HAZE_SHAPE_LEVEL;
    *dx = nx / (at_far - at_near);
    *dy = ny / (at_far - at_near);
    *start = -at_near / (at_far - at_near);
    return RR_HAZE_SHAPE_ACROSS;
}

RRHazeShape rr95_distance_haze_shape(const double x[4], const double y[4], double *start, double *dx, double *dy)
{
    static const int near_edges[2][2] = {{2, 0}, {1, 3}};
    int ends[2], pair;
    double fit[2], stretch[2];
    *start = *dx = *dy = 0;
    for (pair = 0; pair < 2; ++pair) fit[pair] = slot_fit(x, y, pair, &ends[pair], &stretch[pair]);
    if (fit[0] < 0 && fit[1] < 0) {
        bool level = true;
        for (pair = 0; pair < 2; ++pair) {
            const int *e = quad_ends[pair][0], *f = quad_ends[pair][1];
            double el = hypot(x[e[1]] - x[e[0]], y[e[1]] - y[e[0]]), fl = hypot(x[f[1]] - x[f[0]], y[f[1]] - y[f[0]]);
            if (fabs(cross(x[e[1]] - x[e[0]], y[e[1]] - y[e[0]], x[f[1]] - x[f[0]], y[f[1]] - y[f[0]])) > el * fl / 512 ||
                fabs(el - fl) > (el > fl ? el : fl) / 256)
                level = false;
        }
        return level ? RR_HAZE_SHAPE_LEVEL : RR_HAZE_SHAPE_OTHER;
    }
    pair = fit[0] < 0 ? 1 : fit[1] < 0 ? 0 : fit[1] < fit[0];
    if (fit[pair] > 0.25) return RR_HAZE_SHAPE_OTHER;
    if (fabs(stretch[pair]) < 1.0 / 256) return RR_HAZE_SHAPE_LEVEL;
    return across(x, y, near_edges[pair][ends[pair]], start, dx, dy);
}

static bool close_to(const QuadRamp *a, int i, const QuadRamp *b, int j)
{
    const double slack = 2.5;
    return fabs(a->x[i] - b->x[j]) <= slack && fabs(a->y[i] - b->y[j]) <= slack;
}

/* Which edge of quad q, if any, a quad at depth shares: -1 for none, -2 for more than one. */
static int shared_edge(const QuadRamp *q, int depth)
{
    int found = -1;
    for (int list = 0; list < 2; ++list) {
        const QuadRamp *others = list ? earlier : ramps;
        int count = list ? earlier_count : ramp_count;
        for (int k = 0; k < count; ++k) {
            const QuadRamp *o = &others[k];
            if (o->depth != depth || o == q) continue;
            for (int i = 0; i < 4; ++i) {
                int i1 = (i + 1) % 4;
                if (hypot(q->x[i1] - q->x[i], q->y[i1] - q->y[i]) < 1) continue;
                for (int j = 0; j < 4; ++j) {
                    int j1 = (j + 1) % 4;
                    if (!(close_to(q, i, o, j) && close_to(q, i1, o, j1)) && !(close_to(q, i, o, j1) && close_to(q, i1, o, j)))
                        continue;
                    if (found >= 0 && found != i) return -2;
                    found = i;
                }
            }
        }
    }
    return found;
}

static void resolve(QuadRamp *q)
{
    double start, dx, dy;
    RRHazeShape shape = RR_HAZE_SHAPE_LEVEL;
    if (q->near_alpha != q->far_alpha) {
        int far_edge = shared_edge(q, q->depth - 1), near_edge = shared_edge(q, q->depth + 1);
        if (near_edge >= 0 && (far_edge < 0 || far_edge == (near_edge + 2) % 4))
            shape = across(q->x, q->y, near_edge, &start, &dx, &dy);
        else if (far_edge >= 0 && near_edge == -1)
            shape = across(q->x, q->y, (far_edge + 2) % 4, &start, &dx, &dy);
        else
            shape = rr95_distance_haze_shape(q->x, q->y, &start, &dx, &dy);
    }
    q->ramp.low = (unsigned char)q->low;
    if (shape == RR_HAZE_SHAPE_ACROSS) {
        double span = (q->far_alpha - q->near_alpha) * 255;
        q->ramp.at = (float)((q->near_alpha * 255 + start * span) + 0.5 * (dx + dy) * span);
        q->ramp.dx = (float)(dx * span);
        q->ramp.dy = (float)(dy * span);
    } else {
        q->ramp.at = (float)((shape == RR_HAZE_SHAPE_LEVEL ? q->far_alpha : (q->near_alpha + q->far_alpha) / 2) * 255);
        q->ramp.dx = q->ramp.dy = 0;
    }
}

void rr95_distance_haze_ramp(const void *node, unsigned long pixc, const void *queue, const int corners[8])
{
    if (!smooth || choice != RR_DISTANCE_HAZE_3DO || !queue || !corners) {
        ramp_count = earlier_count = ramp_cursor = 0;
        ramp_last = NULL;
        return;
    }
    if (!ramp_last || (const char *)node <= (const char *)ramp_last) {
        memcpy(earlier, ramps, sizeof ramps[0] * (size_t)ramp_count);
        earlier_count = ramp_count;
        ramp_count = ramp_cursor = 0;
    }
    ramp_last = node;
    int depth = depth_of(node);
    if (depth < 0 || depth >= DEPTHS || ramp_count >= RAMP_LIMIT) return;
    QuadRamp *entry = &ramps[ramp_count++];
    entry->queue = queue;
    entry->depth = depth;
    entry->hazed = rr95_distance_haze_span((uint32_t)pixc, depth, &entry->low, &entry->near_alpha, &entry->far_alpha);
    for (int i = 0; i < 4; ++i) {
        entry->x[i] = corners[i * 2] * corner_unit;
        entry->y[i] = corners[i * 2 + 1] * corner_unit;
    }
    ramps_ready = false;
}

void rr95_distance_haze_at(const void *queue)
{
    RRHazeRamp *ramp = &rr95_haze_ramp;
    const QuadRamp *found = NULL;
    if (!ramps_ready) {
        for (int i = 0; i < ramp_count; ++i)
            if (ramps[i].hazed) resolve(&ramps[i]);
        ramps_ready = true;
    }
    if (ramp_cursor < ramp_count && ramps[ramp_cursor].queue == queue) found = &ramps[ramp_cursor];
    for (int i = 0; !found && i < ramp_count; ++i)
        if (ramps[i].queue == queue) found = &ramps[i];
    if (found && found->hazed) {
        ramp_cursor = (int)(found - ramps) + 1;
        *ramp = found->ramp;
        ramp->at -= ramp->dx * (float)origin_x + ramp->dy * (float)origin_y;
    } else {
        ramp->low = 0;
        ramp->at = 255;
        ramp->dx = ramp->dy = 0;
    }
}

void rr95_distance_haze_full_color(bool (*query)(double *unit))
{
    twin_query = query;
}

void rr95_distance_haze_flushed(const void *base)
{
    events[0].at = base;
    events[0].depth = depth_now;
    event_count = 1;
}

void rr95_distance_haze_quad(unsigned step)
{
    bool on = choice == RR_DISTANCE_HAZE_3DO && step >= 1 && step <= RR_HAZE_STEPS;
    rr95_haze_mark = on && rr95_haze_record ? (unsigned char)step : 0;
    rr95_haze_lut = on && !rr95_haze_record && table_ready ? tables[step - 1] : NULL;
}

void rr95_distance_haze_end(void)
{
    rr95_haze_record = NULL;
    rr95_haze_mark = 0;
    rr95_haze_lut = NULL;
}

static HazeSlot *slot_for(const void *surface)
{
    HazeSlot *oldest = &slots[0];
    for (int i = 0; i < HAZE_SLOTS; ++i)
        if (slots[i].used && slots[i].surface == surface) return &slots[i];
    for (int i = 0; i < HAZE_SLOTS; ++i) {
        if (!slots[i].used) return &slots[i];
        if (slots[i].serial < oldest->serial) oldest = &slots[i];
    }
    return oldest;
}

bool rr95_distance_haze_begin(const void *surface, uint8_t *origin, long pitch, long width, long rows)
{
    return rr95_distance_haze_begin_at(surface, origin, pitch, width, rows, 0, 0);
}

bool rr95_distance_haze_begin_at(const void *surface, uint8_t *origin, long pitch, long width, long rows, long x, long y)
{
    rr95_distance_haze_end();
    if (choice != RR_DISTANCE_HAZE_3DO || !surface || !origin || pitch <= 0 || width <= 0 || rows <= 0 ||
        width > pitch || width > MAX_SIDE || rows > MAX_SIDE)
        return false;
    HazeSlot *slot = slot_for(surface);
    RRHazeRecord *record = &slot->record;
    size_t need = (size_t)width * (size_t)rows;
    bool fresh = !slot->used || slot->surface != surface || record->width != width || record->rows != rows;
    if (slot->capacity < need) {
        uint8_t *grown = realloc(slot->cells, need * 4);
        if (!grown) {
            slot->used = slot->shown = false;
            return false;
        }
        slot->cells = grown;
        slot->capacity = need;
        fresh = true;
    }
    record->step = slot->cells;
    record->written = slot->cells + slot->capacity;
    record->low = smooth ? slot->cells + slot->capacity * 2 : NULL;
    record->fraction = smooth ? slot->cells + slot->capacity * 3 : NULL;
    origin_x = x;
    origin_y = y;
    if (fresh) {
        memset(record->step, 0, need);
        record->top = rows;
        record->bottom = 0;
    } else if (slot->shown) {
        if (record->bottom > record->top)
            memset(record->step + (size_t)record->top * (size_t)width, 0,
                   (size_t)(record->bottom - record->top) * (size_t)width);
        record->top = rows;
        record->bottom = 0;
    }
    record->frame = origin;
    record->pitch = pitch;
    record->width = width;
    record->rows = rows;
    slot->surface = surface;
    slot->used = true;
    slot->shown = false;
    slot->serial = ++slot_serial;
    rr95_haze_record = record;
    return true;
}

const RRRaceHaze *rr95_distance_haze_presented(const void *surface)
{
    if (choice != RR_DISTANCE_HAZE_3DO || !surface) return NULL;
    HazeSlot *slot = NULL;
    for (int i = 0; i < HAZE_SLOTS; ++i)
        if (slots[i].used && slots[i].surface == surface) slot = &slots[i];
    if (!slot) return NULL;
    slot->shown = true;
    for (int i = 0; i < 256; ++i)
        reference[i] = (RRColor){g_abFullBrightPalette[i * 4], g_abFullBrightPalette[i * 4 + 1],
                                 g_abFullBrightPalette[i * 4 + 2], 255};
    const RRHazeRecord *record = &slot->record;
    RRRaceHaze *haze = &slot->haze;
    memset(haze, 0, sizeof *haze);
    haze->width = (uint32_t)record->width;
    haze->rows = (uint32_t)record->rows;
    haze->top = (uint32_t)record->top;
    haze->bottom = (uint32_t)(record->bottom > record->top ? record->bottom : record->top);
    haze->step = record->step;
    haze->written = record->written;
    haze->low = record->low;
    haze->fraction = record->fraction;
    haze->reference = reference;
    for (int step = 1; step <= RR_HAZE_STEPS; ++step) {
        double scale, add;
        rr95_distance_haze_level(step, &scale, &add);
        haze->scale[step - 1] = (uint16_t)(scale * RR_RACE_HAZE_ONE + 0.5);
        haze->offset[step - 1] = (int16_t)floor(add * RR_RACE_HAZE_OFFSET_ONE + 0.5);
    }
    return haze;
}
