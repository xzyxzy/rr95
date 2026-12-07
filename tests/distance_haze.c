#include "../src/features/distance_haze.h"
#include "../src/compat/distance_haze_bridge.h"
#include "../src/renderer/haze_layer.h"
#include "../src/settings/settings_schema.h"

#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

unsigned char g_abFullBrightPalette[1024];
const unsigned char *rr95_haze_lut;
unsigned char rr95_haze_mark;
RRHazeRecord *rr95_haze_record;
RRHazeRamp rr95_haze_ramp;
struct RenderNode *g_pRenderPoolFirstEmptySlot;

void shim_log(const char *format, ...)
{
    (void)format;
}

static bool file_has(const char *path, const char *text)
{
    char buffer[8192] = {0};
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    size_t bytes = fread(buffer, 1, sizeof buffer - 1, file);
    fclose(file);
    buffer[bytes] = 0;
    return strstr(buffer, text) != NULL;
}

static RRDistanceHaze start(const char *path, const char *text)
{
    FILE *file = fopen(path, "wb");
    if (file) { fputs(text, file); fclose(file); }
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_distance_haze_startup(store));
    CHECK(rr_settings_close(store) == RR_OK);
    return rr95_distance_haze_choice();
}

static void setting_tests(const char *path)
{
    remove(path);
    CHECK(!rr95_distance_haze_startup(NULL) && !rr95_distance_haze_select(RR_DISTANCE_HAZE_3DO));
    CHECK(start(path, "") == RR_DISTANCE_HAZE_OFF);
    CHECK(file_has(path, "[Display]") && file_has(path, "distance_haze = off"));
    CHECK(start(path, "[Display]\ndistance_haze = 3do\n") == RR_DISTANCE_HAZE_3DO);
    CHECK(start(path, "[Display]\ndistance_haze = 3DO ; mine\n") == RR_DISTANCE_HAZE_3DO && file_has(path, "; mine"));
    CHECK(start(path, "[Display]\ndistance_haze = 1\n") == RR_DISTANCE_HAZE_3DO);
    CHECK(start(path, "[Display]\ndistance_haze = fog\n") == RR_DISTANCE_HAZE_OFF);
    CHECK(!strcmp(rr95_distance_haze_word(RR_DISTANCE_HAZE_OFF), "off"));
    CHECK(!strcmp(rr95_distance_haze_word(RR_DISTANCE_HAZE_3DO), "3do"));
    CHECK(!strcmp(rr95_distance_haze_word(RR_DISTANCE_HAZE_COUNT), ""));

    RRSettings *store = NULL;
    remove(path);
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_distance_haze_startup(store) && rr95_distance_haze_choice() == RR_DISTANCE_HAZE_OFF);
    CHECK(rr95_distance_haze_select(RR_DISTANCE_HAZE_3DO) && file_has(path, "distance_haze = 3do"));
    CHECK(!rr95_distance_haze_select(RR_DISTANCE_HAZE_COUNT) && rr95_distance_haze_choice() == RR_DISTANCE_HAZE_3DO);
    CHECK(rr95_distance_haze_select(RR_DISTANCE_HAZE_OFF) && file_has(path, "distance_haze = off"));
    CHECK(rr_settings_close(store) == RR_OK);
    remove(path);
}

static int slot_of(int depth)
{
    return 31 - depth;
}

enum { WALL_STEP = 1, SEA_STEP = 2 };

static double toward(int step, double *gray)
{
    double scale, add;
    CHECK(rr95_distance_haze_level(step, &scale, &add));
    *gray = scale < 1 ? add / (1 - scale) : -1;
    return 1 - scale;
}

static void banding_tests(void)
{
    static const uint32_t never[] = {0x1f001f00, 0x23001f00, 0x05811f00, 0x3d813e00, 0x3e813f00, 0x89d11f00, 0,
                                     0x01000001, 0x1f008000, 0x0f001f01};
    static const uint32_t lit[] = {0x1f, 0x18, 0x10, 0x01, 0x1e};
    static const double wall_part[5] = {0.5, 0.375, 0.25, 0.125, 0.125};
    static const int wall_gray[5] = {144, 121, 102, 68, 41};
    static const double cliff_part[8] = {0.5, 0.5, 0.375, 0.375, 0.25, 0.25, 0.125, 0.125};
    static const int cliff_gray[8] = {146, 146, 121, 121, 136, 136, 104, 104};
    int seen[RR_HAZE_STEPS + 1] = {0};
    for (int depth = 0; depth < 32; ++depth) {
        int slot = slot_of(depth), row, column;
        double gray;
        for (unsigned i = 0; i < sizeof never / sizeof never[0]; ++i) {
            CHECK(rr95_distance_haze_step(never[i], depth) == 0);
            CHECK(!rr95_distance_haze_entry(never[i], depth, &row, &column) && row == 0);
        }
        int wall = rr95_distance_haze_step(0x1f, depth);
        for (unsigned i = 0; i < sizeof lit / sizeof lit[0]; ++i) CHECK(rr95_distance_haze_step(lit[i], depth) == wall);
        CHECK((wall != 0) == (slot >= 27));
        if (wall) {
            CHECK(fabs(toward(wall, &gray) - wall_part[depth]) < 1e-9 && fabs(gray - wall_gray[depth]) <= 4);
            ++seen[wall];
        }
        int cliff = rr95_distance_haze_step(RR_HAZE_CLIFF_WORD, depth);
        CHECK((cliff != 0) == (slot >= 24));
        CHECK(rr95_distance_haze_entry(RR_HAZE_CLIFF_WORD, depth, &row, &column) == (depth < 8));
        CHECK(depth >= 8 || (row == 8 - depth && column == 18));
        if (cliff) {
            CHECK(fabs(toward(cliff, &gray) - cliff_part[depth]) < 1e-9 && fabs(gray - cliff_gray[depth]) <= 4);
            ++seen[cliff];
        }
        int fill = rr95_distance_haze_step(0x8000, depth);
        CHECK((fill != 0) == (slot >= 16));
        if (fill) CHECK(fabs(toward(fill, &gray) - (depth >= 8 ? 0.125 : 0.25)) < 1e-9);
        for (int face = 0x06; face <= 0x08; face += 2) {
            int step = rr95_distance_haze_step((uint32_t)face, depth);
            CHECK((step != 0) == (slot >= 24));
            if (!step) continue;
            double scale, add;
            CHECK(rr95_distance_haze_level(step, &scale, &add) && scale > 1 && add > 0);
            ++seen[step];
        }
    }
    double scale, add, gray;
    CHECK(rr95_distance_haze_level(rr95_distance_haze_step(0x06, 7), &scale, &add));
    CHECK(fabs(scale - 4 / 3.0) < 1e-9 && fabs(add - (1.5 * 255 / 31 - 2.056)) < 0.01);
    CHECK(fabs(30 * scale + add - 50.4) < 1.5);
    CHECK(rr95_distance_haze_level(rr95_distance_haze_step(0x06, 3), &scale, &add) && fabs(scale - 5 / 3.0) < 1e-9);
    CHECK(rr95_distance_haze_level(rr95_distance_haze_step(0x08, 0), &scale, &add) && fabs(scale - 8 / 7.0) < 1e-9);
    CHECK(rr95_distance_haze_step(0x06, 8) == 0 && rr95_distance_haze_step(0x08, 8) == 0);
    CHECK(toward(rr95_distance_haze_step(0x8001, 0), &gray) == 0.375 && fabs(gray - 121) <= 2);
    CHECK(rr95_distance_haze_step(0x8002, 0) == rr95_distance_haze_step(0x8001, 0));
    CHECK(toward(rr95_distance_haze_step(0x8003, 0), &gray) == 0.5 && fabs(gray - 146) <= 4);
    CHECK(rr95_distance_haze_step(0x8001, 31) == 0 && rr95_distance_haze_step(0x8003, 31) == 0);
    CHECK(rr95_distance_haze_step(0x8010, 0) == 0);
    for (uint32_t pixc = 0; pixc < 0x10000; pixc += 0x101) CHECK(rr95_distance_haze_step(pixc, RR_HAZE_NO_DEPTH) == 0);
    for (int step = 1; step <= RR_HAZE_STEPS; ++step) {
        CHECK(rr95_distance_haze_level(step, &scale, &add));
        for (int other = 1; other < step; ++other) {
            double s2, a2;
            rr95_distance_haze_level(other, &s2, &a2);
            CHECK(s2 != scale || a2 != add);
        }
    }
    int used = 0;
    for (int step = 1; step <= RR_HAZE_STEPS; ++step) used += seen[step] > 0;
    CHECK(used == RR_HAZE_STEPS);
    CHECK(!rr95_distance_haze_level(0, &scale, &add) && scale == 1 && add == 0);
    CHECK(!rr95_distance_haze_level(RR_HAZE_STEPS + 1, &scale, &add));
}

static long luma(const uint8_t *color)
{
    return 299L * color[0] + 587L * color[1] + 114L * color[2];
}

static void fill_palette(uint8_t palette[1024], unsigned seed)
{
    srand(seed);
    for (int i = 0; i < 256; ++i) {
        palette[i * 4] = (uint8_t)(rand() & 255);
        palette[i * 4 + 1] = (uint8_t)(rand() & 255);
        palette[i * 4 + 2] = (uint8_t)(rand() & 255);
        palette[i * 4 + 3] = 0;
    }
    palette[3 * 4] = 120;
    palette[3 * 4 + 1] = 160;
    palette[3 * 4 + 2] = 230;
    for (int i = 0; i < 8; ++i) memset(palette + (16 + i) * 4, i * 36, 3);
}

static void hazed(const uint8_t *under, int step, double out[3])
{
    double scale, add;
    rr95_distance_haze_level(step, &scale, &add);
    for (int c = 0; c < 3; ++c) {
        out[c] = under[c] * scale + add;
        if (out[c] < 0) out[c] = 0;
        if (out[c] > 255) out[c] = 255;
    }
}

static void table_checks(const uint8_t palette[1024], const char *name)
{
    static RRHazeTables tables;
    int bad = 0;
    double error = 0;
    rr95_distance_haze_build(palette, tables);
    for (int step = 0; step < RR_HAZE_STEPS; ++step) {
        CHECK(tables[step][0] == 0 && tables[step][RR_HAZE_SKY] == RR_HAZE_SKY);
        for (int i = 1; i < 256; ++i) {
            if (i == RR_HAZE_SKY) continue;
            double want[3];
            uint8_t goal[3];
            hazed(palette + i * 4, step + 1, want);
            for (int c = 0; c < 3; ++c) goal[c] = (uint8_t)(want[c] + 0.5);
            int out = tables[step][i];
            long under = luma(palette + i * 4), got = luma(palette + out * 4), goal_luma = luma(goal);
            long low = under < goal_luma ? under : goal_luma, high = under < goal_luma ? goal_luma : under;
            if (out == 0 || out == RR_HAZE_SKY || got < low || got > high) ++bad;
            for (int c = 0; c < 3; ++c) error += (palette[out * 4 + c] - want[c]) * (palette[out * 4 + c] - want[c]);
        }
    }
    CHECK(bad == 0);
    if (name) printf("%s nearest: mean RGB error %.1f\n", name, sqrt(error / (254.0 * RR_HAZE_STEPS)));
}

static void table_tests(int argc, char **argv)
{
    static uint8_t palette[1024];
    for (unsigned seed = 1; seed <= 6; ++seed) {
        fill_palette(palette, seed);
        table_checks(palette, NULL);
    }
    memset(palette, 0, sizeof palette);
    for (int i = 0; i < 256; ++i) memset(palette + i * 4, i, 3);
    table_checks(palette, NULL);
    static RRHazeTables tables;
    rr95_distance_haze_build(palette, tables);
    int sea = rr95_distance_haze_step(0x8002, 0), wall = rr95_distance_haze_step(0x1f, 4);
    int face = rr95_distance_haze_step(0x06, 3);
    CHECK(tables[sea - 1][255] < 255 && tables[sea - 1][1] > 1);
    CHECK(tables[wall - 1][200] < 200 && tables[face - 1][30] > 40);
    for (int i = 4; i < 256; ++i) {
        for (int step = 1; step <= RR_HAZE_STEPS; ++step) {
            double want[3];
            uint8_t level = (uint8_t)i;
            uint8_t under[3] = {level, level, level};
            hazed(under, step, want);
            CHECK(abs(tables[step - 1][i] - (int)(want[0] + 0.5)) <= 1 || (want[0] < 4.5 && tables[step - 1][i] == 4));
        }
    }
    for (int a = 2; a < argc; ++a) {
        FILE *file = fopen(argv[a], "rb");
        if (!file) continue;
        size_t bytes = fread(palette, 1, sizeof palette, file);
        fclose(file);
        if (bytes == 768) {
            for (int i = 255; i >= 0; --i) {
                palette[i * 4 + 3] = 0;
                palette[i * 4 + 2] = palette[i * 3 + 2];
                palette[i * 4 + 1] = palette[i * 3 + 1];
                palette[i * 4] = palette[i * 3];
            }
        } else if (bytes != 1024) continue;
        table_checks(palette, argv[a]);
    }
}

static void event_tests(const char *path)
{
    static unsigned char pool[0xa8 * 8];
    start(path, "[Display]\ndistance_haze = 3do\n");
    memset(g_abFullBrightPalette, 0, sizeof g_abFullBrightPalette);
    for (int i = 0; i < 256; ++i) memset(g_abFullBrightPalette + i * 4, i, 3);
    CHECK(rr95_distance_haze_active());
    rr95_distance_haze_flushed(pool);
    rr95_distance_haze_depth(pool + 0xa8 * 1, 0);
    rr95_distance_haze_depth(pool + 0xa8 * 3, 1);
    rr95_distance_haze_depth(pool + 0xa8 * 3, 2);
    rr95_distance_haze_depth(pool + 0xa8 * 5, RR_HAZE_NO_DEPTH);
    CHECK(rr95_distance_haze_node(pool, 0x8000) == 0);
    CHECK(rr95_distance_haze_node(pool + 0xa8 * 1, 0x8000) == (unsigned)rr95_distance_haze_step(0x8000, 0));
    CHECK(rr95_distance_haze_node(pool + 0xa8 * 1, 0x1f001f00) == 0);
    CHECK(rr95_distance_haze_node(pool + 0xa8 * 1, RR_HAZE_CLIFF_WORD) == (unsigned)rr95_distance_haze_step(RR_HAZE_CLIFF_WORD, 0));
    CHECK(rr95_distance_haze_node(pool + 0xa8 * 2, 0x8001) == (unsigned)rr95_distance_haze_step(0x8001, 0));
    CHECK(rr95_distance_haze_node(pool + 0xa8 * 2, 0x8002) != 0);
    CHECK(rr95_distance_haze_node(pool + 0xa8 * 3, 0x8003) == (unsigned)rr95_distance_haze_step(0x8003, 2));
    CHECK(rr95_distance_haze_node(pool + 0xa8 * 3, 0x1f) == (unsigned)rr95_distance_haze_step(0x1f, 2));
    CHECK(rr95_distance_haze_node(pool + 0xa8 * 3, 0x1f) != rr95_distance_haze_node(pool + 0xa8 * 1, 0x1f));
    CHECK(rr95_distance_haze_node(pool + 0xa8 * 4, 0x8000) == (unsigned)rr95_distance_haze_step(0x8000, 2));
    CHECK(rr95_distance_haze_node(pool + 0xa8 * 5, 0x8000) == 0);
    rr95_distance_haze_flushed(pool);
    CHECK(rr95_distance_haze_node(pool + 0xa8 * 7, 0x8000) == 0);
    /* Beyond the original 32-slot ramp, even a shaded road has no distance haze. */
    rr95_distance_haze_depth(pool, 32);
    CHECK(rr95_distance_haze_node(pool, 0x8008) == 0);
    rr95_distance_haze_depth(pool, 63);
    rr95_distance_haze_flushed(pool);
    CHECK(rr95_distance_haze_node(pool + 0xa8, 0x800f) == 0);
    rr95_distance_haze_depth(pool, 20);
    rr95_distance_haze_flushed(pool);
    CHECK(rr95_distance_haze_node(pool + 0xa8 * 2, 0x8000) == 0);
    rr95_distance_haze_depth(pool, 15);
    rr95_distance_haze_flushed(pool);
    CHECK(rr95_distance_haze_node(pool + 0xa8 * 2, 0x8000) == (unsigned)rr95_distance_haze_step(0x8000, 15));
    CHECK(rr95_distance_haze_step(0x8000, 15) != rr95_distance_haze_step(0x8000, 0));
    CHECK(rr95_distance_haze_node(pool + 0xa8 * 2, 0x1f) == 0);

    rr95_distance_haze_quad(2);
    CHECK(rr95_haze_lut != NULL && rr95_haze_mark == 0 && rr95_haze_lut[0] == 0);
    rr95_distance_haze_quad(0);
    CHECK(rr95_haze_lut == NULL && rr95_haze_mark == 0);
    rr95_distance_haze_quad(RR_HAZE_STEPS);
    CHECK(rr95_haze_lut != NULL);
    rr95_distance_haze_quad(RR_HAZE_STEPS + 1);
    CHECK(rr95_haze_lut == NULL);

    start(path, "[Display]\ndistance_haze = off\n");
    CHECK(!rr95_distance_haze_active());
    rr95_distance_haze_quad(2);
    CHECK(rr95_haze_lut == NULL && rr95_haze_mark == 0);
    rr95_distance_haze_flushed(pool);
    rr95_distance_haze_depth(pool, 0);
    remove(path);
}

static void record_tests(const char *path)
{
    static uint8_t frame_a[64 * 48], frame_b[64 * 48];
    static int surface_a, surface_b, surface_c, surface_d;
    start(path, "[Display]\ndistance_haze = off\n");
    CHECK(!rr95_distance_haze_begin(&surface_a, frame_a, 64, 60, 48) && rr95_haze_record == NULL);
    CHECK(rr95_distance_haze_presented(&surface_a) == NULL);

    start(path, "[Display]\ndistance_haze = 3do\n");
    for (int i = 0; i < 256; ++i) memset(g_abFullBrightPalette + i * 4, i, 3);
    CHECK(rr95_distance_haze_active());
    CHECK(!rr95_distance_haze_begin(NULL, frame_a, 64, 60, 48));
    CHECK(!rr95_distance_haze_begin(&surface_a, frame_a, 0, 60, 48));
    CHECK(!rr95_distance_haze_begin(&surface_a, frame_a, 64, 65, 48));
    CHECK(!rr95_distance_haze_begin(&surface_a, frame_a, 64, 60, 0) && rr95_haze_record == NULL);

    CHECK(rr95_distance_haze_begin(&surface_a, frame_a, 64, 60, 48));
    RRHazeRecord *a = rr95_haze_record;
    CHECK(a && a->frame == frame_a && a->pitch == 64 && a->width == 60 && a->rows == 48 && a->top == 48 && a->bottom == 0);
    for (long i = 0; i < 60 * 48; ++i) CHECK(a->step[i] == 0);
    rr95_distance_haze_quad(SEA_STEP);
    CHECK(rr95_haze_mark == SEA_STEP && rr95_haze_lut == NULL);
    long room = 0, cell = rr95_haze_cell(frame_a + 64 * 10 + 50, 20, 1, &room);
    CHECK(cell == 10 * 60 + 50 && room == 10 && a->top == 10 && a->bottom == 11);
    CHECK(rr95_haze_cell(frame_a + 64 * 9, 4, 0, &room) == -1 && room == 0);
    CHECK(rr95_haze_cell(frame_a + 64 * 11, 4, 0, &room) == -1 && room == 0);
    CHECK(rr95_haze_cell(frame_a + 64 * 10 + 50, 20, 0, &room) == cell && room == 10);
    memset(a->step + cell, SEA_STEP, (size_t)room);
    memset(a->written + cell, 77, (size_t)room);
    CHECK(a->top == 10 && a->bottom == 11);
    CHECK(rr95_haze_cell(frame_a + 64 * 10 + 61, 3, 1, &room) == -1 && room == 0);
    CHECK(rr95_haze_cell(frame_a + 64 * 48, 3, 1, &room) == -1);
    CHECK(rr95_haze_cell(frame_a, 0, 1, &room) == -1);
    CHECK(rr95_haze_mark_for(0) == 0 && rr95_haze_mark_for(RR_HAZE_SKY) == 0 && rr95_haze_mark_for(9) == SEA_STEP);
    rr95_haze_cell(frame_a + 64 * 20, 4, 1, &room);
    a->step[20 * 60] = WALL_STEP;
    a->written[20 * 60] = 9;
    rr95_distance_haze_end();
    CHECK(rr95_haze_record == NULL && rr95_haze_mark == 0 && rr95_haze_lut == NULL);

    CHECK(rr95_distance_haze_begin(&surface_b, frame_b, 64, 60, 48));
    RRHazeRecord *b = rr95_haze_record;
    CHECK(b != a);
    rr95_distance_haze_end();

    const RRRaceHaze *haze = rr95_distance_haze_presented(&surface_a);
    CHECK(haze && haze->width == 60 && haze->rows == 48 && haze->top == 10 && haze->bottom == 21);
    CHECK(haze->step == a->step && haze->written == a->written && haze->reference);
    CHECK(haze->reference[200].red == 200 && haze->reference[200].blue == 200);
    for (int step = 1; step <= RR_HAZE_STEPS; ++step) {
        double scale, add;
        rr95_distance_haze_level(step, &scale, &add);
        CHECK(abs(haze->scale[step - 1] - (int)(scale * RR_RACE_HAZE_ONE + 0.5)) == 0);
        CHECK(fabs(haze->offset[step - 1] - add * RR_RACE_HAZE_OFFSET_ONE) <= 0.5);
    }
    CHECK(haze->scale[rr95_distance_haze_step(0x1f, 0) - 1] == 512);
    CHECK(rr95_distance_haze_presented(&surface_c) == NULL);

    CHECK(rr95_distance_haze_begin(&surface_a, frame_a, 64, 60, 48) && rr95_haze_record == a);
    CHECK(a->step[10 * 60 + 55] == 0 && a->step[20 * 60] == 0 && a->top == 48 && a->bottom == 0);
    rr95_haze_cell(frame_a + 64 * 5, 1, 1, &room);
    a->step[5 * 60] = WALL_STEP;
    rr95_distance_haze_end();
    CHECK(rr95_distance_haze_begin(&surface_a, frame_a, 64, 60, 48) && a->step[5 * 60] == WALL_STEP);
    rr95_distance_haze_end();

    CHECK(rr95_distance_haze_begin(&surface_c, frame_a, 64, 60, 48));
    CHECK(rr95_distance_haze_begin(&surface_d, frame_a, 64, 60, 48));
    rr95_distance_haze_end();
    CHECK(rr95_distance_haze_presented(&surface_b) == NULL);
    CHECK(rr95_distance_haze_presented(&surface_a) != NULL);

    CHECK(rr95_distance_haze_begin(&surface_a, frame_a, 32, 30, 20) && rr95_haze_record->width == 30);
    for (long i = 0; i < 30 * 20; ++i) CHECK(rr95_haze_record->step[i] == 0);
    rr95_distance_haze_end();

    RRSettings *settings = NULL;
    CHECK(rr_settings_open(path, &settings) == RR_OK);
    CHECK(rr95_distance_haze_startup(settings) && rr95_distance_haze_presented(&surface_a) == NULL);
    CHECK(rr95_distance_haze_begin(&surface_a, frame_a, 64, 60, 48));
    rr95_distance_haze_end();
    CHECK(rr95_distance_haze_presented(&surface_a) != NULL);
    CHECK(rr95_distance_haze_select(RR_DISTANCE_HAZE_OFF) && rr95_distance_haze_presented(&surface_a) == NULL);
    CHECK(rr95_distance_haze_select(RR_DISTANCE_HAZE_3DO) && rr95_distance_haze_presented(&surface_a) == NULL);
    CHECK(rr_settings_close(settings) == RR_OK);
    remove(path);
}

static void blend_tests(void)
{
    RRColor live[256], reference[256];
    uint32_t colors[RR_RACE_HAZE_STEPS][256];
    for (int i = 0; i < 256; ++i) {
        reference[i] = (RRColor){(uint8_t)i, (uint8_t)(255 - i), (uint8_t)(i / 2), 255};
        live[i] = reference[i];
    }
    RRRaceHaze haze = {0};
    haze.reference = reference;
    const double scale[3] = {0.875, 0.5, 4 / 3.0}, add[3] = {13.0, 70.5, 8.8};
    for (int s = 0; s < 3; ++s) {
        haze.scale[s] = (uint16_t)(scale[s] * RR_RACE_HAZE_ONE + 0.5);
        haze.offset[s] = (int16_t)(add[s] * RR_RACE_HAZE_OFFSET_ONE + 0.5);
    }
    haze.offset[3] = -3 * RR_RACE_HAZE_OFFSET_ONE;
    haze.scale[3] = RR_RACE_HAZE_ONE;
    rr_haze_colors(&haze, live, colors);
    int worst = 0;
    for (int i = 0; i < 256; ++i) {
        const int channels[3] = {live[i].red, live[i].green, live[i].blue};
        for (int s = 0; s < 4; ++s) {
            for (int c = 0; c < 3; ++c) {
                int got = (int)(colors[s][i] >> (16 - 8 * c) & 255);
                double v = s < 3 ? channels[c] * scale[s] + add[s] : channels[c] - 3.0;
                int want = v < 0 ? 0 : v > 255 ? 255 : (int)floor(v + 0.5);
                if (abs(got - want) > worst) worst = abs(got - want);
            }
        }
    }
    CHECK(worst <= 1);

    for (int i = 0; i < 256; ++i)
        live[i] = (RRColor){(uint8_t)(reference[i].red / 2), (uint8_t)(reference[i].green / 2),
                            (uint8_t)(reference[i].blue / 2), 255};
    rr_haze_colors(&haze, live, colors);
    int expected_red = (int)floor(100 * 0.5 + 70.5 / 2 + 0.5);
    CHECK(abs((int)(colors[1][200] >> 16) - expected_red) <= 2);
    for (int i = 0; i < 256; ++i) live[i] = (RRColor){0, 0, 0, 255};
    rr_haze_colors(&haze, live, colors);
    for (int i = 1; i < 256; ++i) CHECK(colors[0][i] == 0 && colors[1][i] == 0 && colors[2][i] == 0);
    haze.reference = NULL;
    rr_haze_colors(&haze, live, colors);
    CHECK(colors[1][9] == (71u << 16 | 71u << 8 | 71u) && colors[3][9] == 0);
    haze.scale[0] = 60000;
    for (int i = 0; i < 256; ++i) live[i] = (RRColor){200, 200, 200, 255};
    rr_haze_colors(&haze, live, colors);
    CHECK(colors[0][5] == 0xffffffu);

    enum { W = 9, H = 6, PITCH = 12, OUT = 10 };
    uint8_t frame[PITCH * H], step[W * H] = {0}, written[W * H];
    uint32_t xrgb[OUT * H], before[OUT * H];
    for (int i = 0; i < PITCH * H; ++i) frame[i] = (uint8_t)(i * 5 + 1);
    for (int i = 0; i < OUT * H; ++i) xrgb[i] = before[i] = 0x10203000u + (uint32_t)i;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            written[y * W + x] = frame[y * PITCH + x];
            step[y * W + x] = (uint8_t)((x + y) % 4 == 3 ? RR_RACE_HAZE_STEPS + 1 : (x + y) % 4);
        }
    written[2 * W + 2] ^= 1;
    step[0] = RR_RACE_HAZE_STEPS;
    for (int s = 0; s < RR_RACE_HAZE_STEPS; ++s)
        for (int i = 0; i < 256; ++i) colors[s][i] = 0xa00000u + (uint32_t)(s << 8) + (uint32_t)i;
    RRRaceHaze mask = {.width = W, .rows = H, .top = 0, .bottom = 5, .step = step, .written = written};
    uint32_t count = rr_haze_apply(&mask, (const uint32_t (*)[256])colors, frame, PITCH, W, H, xrgb, OUT);
    uint32_t expected = 0;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < OUT; ++x) {
            uint32_t want = before[y * OUT + x];
            int s = x < W ? step[y * W + x] : 0;
            if (y < 5 && s && s <= RR_RACE_HAZE_STEPS && written[y * W + x] == frame[y * PITCH + x]) {
                want = colors[s - 1][frame[y * PITCH + x]];
                ++expected;
            }
            CHECK(xrgb[y * OUT + x] == want);
        }
    CHECK(count == expected && expected > 10 && xrgb[0] == colors[RR_RACE_HAZE_STEPS - 1][frame[0]]);
    CHECK(rr_haze_apply(NULL, (const uint32_t (*)[256])colors, frame, PITCH, W, H, xrgb, OUT) == 0);
    mask.bottom = 100;
    memcpy(xrgb, before, sizeof xrgb);
    CHECK(rr_haze_apply(&mask, (const uint32_t (*)[256])colors, frame, PITCH, 4, 2, xrgb, OUT) > 0);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < OUT; ++x)
            if (y >= 2 || x >= 4) CHECK(xrgb[y * OUT + x] == before[y * OUT + x]);
}


static bool full_color_on(double *unit)
{
    *unit = 1.0 / 65536;
    return true;
}

static bool full_color_off(double *unit)
{
    *unit = 1.0 / 65536;
    return false;
}

/* The 32-bit picture's smooth haze: each piece fades across its slot between the levels the 3DO steps through. */
static void span_tests(void)
{
    static const uint32_t words[] = {RR_HAZE_CLIFF_WORD, 0x8000, 0x8001, 0x8003, 0x1f, 0x06, 0x08, 0x1f001f00, 0};
    for (unsigned w = 0; w < sizeof words / sizeof words[0]; ++w) {
        uint32_t word = words[w];
        bool horizon = word == 0x8001 || word == 0x8003;
        for (int depth = -1; depth <= 32; ++depth) {
            int low = -1, step = depth >= 0 && depth < 32 ? rr95_distance_haze_step(word, depth) : 0;
            double near = -1, far = -1;
            bool on = rr95_distance_haze_span(word, depth, &low, &near, &far);
            CHECK(on == (step != 0));
            if (!on) continue;
            if (horizon) {
                CHECK(low == 0 && near == 1 && far == 1);
                continue;
            }
            CHECK(near >= 0 && near < far && far <= 1);
            int nearer = depth + 1 < 32 ? rr95_distance_haze_step(word, depth + 1) : 0;
            if (nearer == step) {
                int next_low;
                double next_near, next_far;
                CHECK(rr95_distance_haze_span(word, depth + 1, &next_low, &next_near, &next_far));
                CHECK(next_low == low && fabs(next_far - near) < 1e-12);
            } else {
                CHECK(near == 0 && low == nearer);
            }
            CHECK((depth == 0 || rr95_distance_haze_step(word, depth - 1) != step) == (far == 1));
        }
    }
    int low;
    double near, far;
    int cliff = rr95_distance_haze_step(RR_HAZE_CLIFF_WORD, 6);
    CHECK(cliff && rr95_distance_haze_step(RR_HAZE_CLIFF_WORD, 7) == cliff && !rr95_distance_haze_step(RR_HAZE_CLIFF_WORD, 8));
    CHECK(rr95_distance_haze_span(RR_HAZE_CLIFF_WORD, 7, &low, &near, &far) && low == 0 && near == 0 && far == 0.5);
    CHECK(rr95_distance_haze_span(RR_HAZE_CLIFF_WORD, 6, &low, &near, &far) && low == 0 && near == 0.5 && far == 1);
    CHECK(rr95_distance_haze_span(RR_HAZE_CLIFF_WORD, 5, &low, &near, &far) && low == cliff && near == 0 && far == 0.5);
    CHECK(rr95_distance_haze_step(0x1f, 4) && !rr95_distance_haze_step(0x1f, 5));
    CHECK(rr95_distance_haze_span(0x1f, 4, &low, &near, &far) && low == 0 && near == 0 && far == 1);
    CHECK(rr95_distance_haze_span(0x1f, 0, &low, &near, &far) && low == rr95_distance_haze_step(0x1f, 1) && far == 1);
    CHECK(rr95_distance_haze_step(0x8000, 15) == rr95_distance_haze_step(0x8000, 8));
    CHECK(rr95_distance_haze_span(0x8000, 15, &low, &near, &far) && low == 0 && near == 0 && far == 0.125);
    CHECK(rr95_distance_haze_span(0x8000, 0, &low, &near, &far) && low == rr95_distance_haze_step(0x8000, 8) &&
          near == 0.875 && far == 1);
}

static void shape_tests(void)
{
    double start, dx, dy;
    const double left_x[4] = {10, 30, 30, 10}, left_y[4] = {0, 4, 16, 20};
    CHECK(rr95_distance_haze_shape(left_x, left_y, &start, &dx, &dy) == RR_HAZE_SHAPE_ACROSS);
    CHECK(fabs(start + dx * 10) < 1e-9 && fabs(start + dx * 30 - 1) < 1e-9 && dy == 0);
    const double right_x[4] = {300, 280, 280, 300}, right_y[4] = {5, 7, 15, 17};
    CHECK(rr95_distance_haze_shape(right_x, right_y, &start, &dx, &dy) == RR_HAZE_SHAPE_ACROSS);
    CHECK(fabs(start + dx * 300) < 1e-9 && fabs(start + dx * 280 - 1) < 1e-9);
    const double ground_x[4] = {0, 100, 110, -10}, ground_y[4] = {50, 50, 60, 60};
    CHECK(rr95_distance_haze_shape(ground_x, ground_y, &start, &dx, &dy) == RR_HAZE_SHAPE_ACROSS);
    CHECK(fabs(start + dy * 60) < 1e-9 && fabs(start + dy * 50 - 1) < 1e-9 && dx == 0);
    const double ground_up_x[4] = {-10, 110, 100, 0}, ground_up_y[4] = {60, 60, 50, 50};
    CHECK(rr95_distance_haze_shape(ground_up_x, ground_up_y, &start, &dx, &dy) == RR_HAZE_SHAPE_ACROSS);
    CHECK(fabs(start + dy * 60) < 1e-9 && fabs(start + dy * 50 - 1) < 1e-9);
    const double hill_x[4] = {18, 46, 40, 0}, hill_y[4] = {76, 48, 60, 100};
    CHECK(rr95_distance_haze_shape(hill_x, hill_y, &start, &dx, &dy) == RR_HAZE_SHAPE_ACROSS);
    CHECK(fabs(start + dx * 20 + dy * 80) < 1e-9 && fabs(start + dx * 32 + dy * 62 - 1) < 1e-9);
    const double thin_x[4] = {10, 30, 30, 10}, thin_y[4] = {0, 1, 18.92, 20};
    CHECK(rr95_distance_haze_shape(thin_x, thin_y, &start, &dx, &dy) == RR_HAZE_SHAPE_ACROSS);
    const double face_x[4] = {10, 40, 40, 10}, face_y[4] = {0, 0, 25, 25};
    CHECK(rr95_distance_haze_shape(face_x, face_y, &start, &dx, &dy) == RR_HAZE_SHAPE_LEVEL);
    const double odd_x[4] = {0, 20, 25, 3}, odd_y[4] = {0, 2, 19, 21};
    CHECK(rr95_distance_haze_shape(odd_x, odd_y, &start, &dx, &dy) == RR_HAZE_SHAPE_OTHER);
}

/*
 * Real slots, projected: a piece is a profile segment from a to b swept from the near end of a slot
 * to its far end (walls, ground, hillsides), on straight and curving road, in every corner order.
 */
static void projected_shape_tests(void)
{
    static const double profiles[][2][2] = {
        {{-6, 0}, {-6, 3}}, {{4, 0}, {4, 5}}, {{-9, -1.5}, {-3, -1.5}}, {{-5, 0.5}, {-8, 3}}, {{6, -1.5}, {9, 1}},
    };
    int checked = 0, edge_on = 0;
    for (int curve = 0; curve < 3; ++curve)
        for (int depth = 0; depth < 8; ++depth)
            for (unsigned p = 0; p < sizeof profiles / sizeof profiles[0]; ++p)
                for (int turn = 0; turn < 4; ++turn) {
                    double z[2] = {24.0 + depth, 25.0 + depth}, px[4], py[4], x[4], y[4];
                    static const int point[4] = {0, 0, 1, 1}, end[4] = {0, 1, 1, 0};
                    for (int c = 0; c < 4; ++c) {
                        double zz = z[end[c]], bend = (curve - 1) * 0.04 * zz * zz / 8;
                        px[c] = 320 + 300 * (profiles[p][point[c]][0] + bend) / zz;
                        py[c] = 120 - 300 * (profiles[p][point[c]][1] - 1) / zz;
                    }
                    for (int c = 0; c < 4; ++c) {
                        x[c] = px[(c + turn) % 4];
                        y[c] = py[(c + turn) % 4];
                    }
                    double start, dx, dy;
                    double near_mid[2] = {(px[0] + px[3]) / 2, (py[0] + py[3]) / 2};
                    double far_mid[2] = {(px[1] + px[2]) / 2, (py[1] + py[2]) / 2};
                    RRHazeShape shape = rr95_distance_haze_shape(x, y, &start, &dx, &dy);
                    double ux = px[3] - px[0], uy = py[3] - py[0];
                    double across = fabs(ux * (far_mid[1] - near_mid[1]) - uy * (far_mid[0] - near_mid[0])) / hypot(ux, uy);
                    if (across < 0.25) {
                        CHECK(shape == RR_HAZE_SHAPE_LEVEL);
                        ++edge_on;
                    } else {
                        CHECK(shape == RR_HAZE_SHAPE_ACROSS);
                        CHECK(fabs(start + dx * near_mid[0] + dy * near_mid[1]) < 0.02);
                        CHECK(fabs(start + dx * far_mid[0] + dy * far_mid[1] - 1) < 0.02);
                    }
                    ++checked;
                }
    CHECK(checked == 3 * 8 * 5 * 4 && edge_on < checked / 8);
}

static float ramp_at(long x, long y)
{
    return rr95_haze_ramp.at + rr95_haze_ramp.dx * (float)x + rr95_haze_ramp.dy * (float)y;
}

static void ramp_tests(const char *path)
{
    static unsigned char pool[0xa8 * 8];
    static uint8_t frame[64 * 48];
    static int surface, queue[4];
    const int wall[8] = {10 << 16, 2 << 16, 30 << 16, 6 << 16, 30 << 16, 18 << 16, 10 << 16, 22 << 16};
    const int ground[8] = {0, 20 << 16, 40 << 16, 20 << 16, 50 << 16, 30 << 16, -10 * 65536, 30 << 16};
    start(path, "[Display]\ndistance_haze = 3do\n");
    for (int i = 0; i < 256; ++i) memset(g_abFullBrightPalette + i * 4, i, 3);
    rr95_distance_haze_full_color(full_color_on);
    CHECK(rr95_distance_haze_active());
    rr95_distance_haze_flushed(pool);
    rr95_distance_haze_depth(pool, 6);
    rr95_distance_haze_depth(pool + 0xa8 * 2, 5);
    rr95_distance_haze_depth(pool + 0xa8 * 3, 15);
    rr95_distance_haze_ramp(pool, RR_HAZE_CLIFF_WORD, &queue[0], wall);
    rr95_distance_haze_ramp(pool + 0xa8, 0x1f001f00, &queue[1], wall);
    rr95_distance_haze_ramp(pool + 0xa8 * 2, RR_HAZE_CLIFF_WORD, &queue[2], wall);
    rr95_distance_haze_ramp(pool + 0xa8 * 3, 0x8000, &queue[3], ground);
    CHECK(rr95_distance_haze_begin_at(&surface, frame, 64, 60, 48, 5, 2));
    RRHazeRecord *record = rr95_haze_record;
    CHECK(record->low && record->fraction && record->low != record->step && record->fraction != record->written);

    rr95_distance_haze_at(&queue[0]);
    CHECK(rr95_haze_ramp.low == 0 && rr95_haze_ramp.dy == 0);
    CHECK(fabsf(ramp_at(15, 9) - (0.5f + 0.5f * 0.5f / 20) * 255) < 0.01f);
    CHECK(fabsf(ramp_at(34, 9) - (0.5f + 0.5f * 19.5f / 20) * 255) < 0.01f);
    rr95_distance_haze_at(&queue[2]);
    CHECK(rr95_haze_ramp.low == rr95_distance_haze_step(RR_HAZE_CLIFF_WORD, 6));
    CHECK(fabsf(ramp_at(15, 9) - 0.5f / 20 * 0.5f * 255) < 0.01f);
    rr95_distance_haze_at(&queue[1]);
    CHECK(rr95_haze_ramp.low == 0 && rr95_haze_ramp.at == 255 && rr95_haze_ramp.dx == 0);
    rr95_distance_haze_at(&queue[3]);
    CHECK(rr95_haze_ramp.low == 0 && rr95_haze_ramp.dx == 0);
    CHECK(fabsf(ramp_at(10, 31) - 0.5f / 10 * 0.125f * 255) < 0.01f);
    CHECK(fabsf(ramp_at(10, 22) - 9.5f / 10 * 0.125f * 255) < 0.01f);

    rr95_haze_mark = WALL_STEP;
    rr95_distance_haze_at(&queue[0]);
    long room, cell = rr95_haze_cell(frame + 64 * 9 + 15, 20, 1, &room);
    rr95_haze_blend(cell, room);
    CHECK(room == 20 && record->low[cell] == 0 && record->fraction[cell] == 131 && record->fraction[cell + 19] == 252);
    rr95_distance_haze_end();
    const RRRaceHaze *haze = rr95_distance_haze_presented(&surface);
    CHECK(haze && haze->low == record->low && haze->fraction == record->fraction);

    rr95_distance_haze_full_color(full_color_off);
    CHECK(rr95_distance_haze_active());
    rr95_distance_haze_flushed(pool);
    rr95_distance_haze_depth(pool, 3);
    rr95_distance_haze_ramp(pool, 0x1f, &queue[0], wall);
    CHECK(rr95_distance_haze_begin_at(&surface, frame, 64, 60, 48, 5, 2));
    CHECK(rr95_haze_record->low == NULL && rr95_haze_record->fraction == NULL);
    rr95_distance_haze_at(&queue[0]);
    CHECK(rr95_haze_ramp.at == 255 && rr95_haze_ramp.dx == 0);
    rr95_distance_haze_end();
    haze = rr95_distance_haze_presented(&surface);
    CHECK(haze && haze->low == NULL && haze->fraction == NULL);
    rr95_distance_haze_full_color(NULL);
    remove(path);
}

static float ramp_point(double x, double y)
{
    return rr95_haze_ramp.at + rr95_haze_ramp.dx * (float)(x - 0.5) + rr95_haze_ramp.dy * (float)(y - 0.5);
}

/*
 * A cliff that grows taller with distance: the far end of a slot is longer than its near end, so
 * only the edge it shares with the next nearer slot (drawn nudged by up to 2 pixels) tells them apart.
 */
static void neighbor_tests(const char *path)
{
    static unsigned char pool[0xa8 * 4];
    static uint8_t frame[256 * 160];
    static int surface, queue[2];
    const int far_slot[8] = {95 << 16, 40 << 16, 100 << 16, 50 << 16, 140 << 16, 130 << 16, 138 << 16, 135 << 16};
    const int near_slot[8] = {102 << 16, 50 << 16, 110 << 16, 60 << 16, 145 << 16, 128 << 16, 142 << 16, 130 << 16};
    start(path, "[Display]\ndistance_haze = 3do\n");
    for (int i = 0; i < 256; ++i) memset(g_abFullBrightPalette + i * 4, i, 3);
    rr95_distance_haze_full_color(full_color_on);
    CHECK(rr95_distance_haze_active());
    rr95_distance_haze_flushed(pool);
    rr95_distance_haze_depth(pool, 0);
    rr95_distance_haze_depth(pool + 0xa8, 1);
    rr95_distance_haze_ramp(pool, RR_HAZE_CLIFF_WORD, &queue[0], far_slot);
    rr95_distance_haze_ramp(pool + 0xa8, RR_HAZE_CLIFF_WORD, &queue[1], near_slot);
    CHECK(rr95_distance_haze_begin_at(&surface, frame, 256, 256, 160, 0, 0));
    rr95_distance_haze_at(&queue[0]);
    CHECK(fabsf(ramp_point(120, 90) - 0.5f * 255) < 1 && fabsf(ramp_point(116.5, 87.5) - 255) < 1);
    rr95_distance_haze_at(&queue[1]);
    CHECK(rr95_haze_ramp.low == rr95_distance_haze_step(RR_HAZE_CLIFF_WORD, 2));
    CHECK(fabsf(ramp_point(127.5, 94) - 0) < 1 && fabsf(ramp_point(122, 90) - 0.5f * 255) < 1);
    rr95_distance_haze_end();
    rr95_distance_haze_full_color(NULL);
    remove(path);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "distance-haze.ini";
    setting_tests(path);
    banding_tests();
    table_tests(argc, argv);
    event_tests(path);
    record_tests(path);
    blend_tests();
    span_tests();
    shape_tests();
    projected_shape_tests();
    ramp_tests(path);
    neighbor_tests(path);
    if (failures) return 1;
    puts("Distance haze setting, the pieces the 3DO shades, nearest tables, node levels, frame records, full-color "
         "blends and the 32-bit smooth fade passed.");
    return 0;
}
