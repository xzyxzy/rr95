#include "../src/features/cd_player_logic.h"
#include "../src/settings/feature_flags.h"
#include "../src/settings/settings_schema.h"
#include "../src/shim/pad_map.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

enum { PC, TDO, BAND, PS1, CUSTOM };
static const int order[RR95_CD_DISCS] = {PC, TDO, PS1, BAND, CUSTOM};

static void pad_map_tests(void)
{
    uint8_t codes[RR_CD_PAD_DIRECTIONS];
    rr95_cd_pad_codes(RR_JOY_LEFT_SHOULDER, RR_JOY_RIGHT_SHOULDER, codes);
    const uint8_t standard[RR_CD_PAD_DIRECTIONS] = {0x24, 0x22, 0x21, 0x23, RR_JOY_LEFT_SHOULDER, RR_JOY_RIGHT_SHOULDER};
    CHECK(!memcmp(codes, standard, sizeof codes));
    const unsigned actions[RR_CD_PAD_DIRECTIONS] = {RR_CD_LEFT, RR_CD_RIGHT, RR_CD_UP, RR_CD_DOWN,
                                                    RR_CD_LEAN_LEFT, RR_CD_LEAN_RIGHT};
    CHECK(!memcmp(rr95_cd_pad_actions, actions, sizeof actions)); /* Track, shuffle and repeat, disc. */
    rr95_cd_pad_codes(RR_JOY_LEFT_TRIGGER, RR_JOY_Y, codes);
    CHECK(codes[4] == RR_JOY_LEFT_TRIGGER && codes[5] == RR_JOY_Y); /* Lean follows remapping. */
    rr95_cd_pad_codes(RR_JOY_STICK_LEFT, 0x21, codes);
    CHECK(!codes[4] && !codes[5]); /* A Lean on a stick or the d-pad never joins the chord. */
    for (int i = 0; i < RR_CD_PAD_DIRECTIONS; ++i) CHECK(codes[i] < 0x25 || codes[i] > 0x2a);
}

static void cycle_tests(void)
{
    bool all[RR95_CD_DISCS] = { true, true, true, true, true };
    int at = PC, seen[8];

    for (int i = 0; i < 8; ++i)
        seen[i] = at = rr95_cd_cycle(at, 1, all, order);

    const int expected[8] = {
        TDO, PS1, BAND, CUSTOM, PC, TDO, PS1, BAND
    };

    CHECK(!memcmp(seen, expected, sizeof seen));

    CHECK(rr95_cd_cycle(PC, -1, all, order) == CUSTOM &&
        rr95_cd_cycle(CUSTOM, -1, all, order) == BAND);

    bool no_ps1[RR95_CD_DISCS] = { true, true, true, false, true };
    CHECK(rr95_cd_cycle(TDO, 1, no_ps1, order) == BAND);
    CHECK(rr95_cd_cycle(BAND, -1, no_ps1, order) == TDO);

    bool only_pc[RR95_CD_DISCS] = { true, false, false, false, false };
    CHECK(rr95_cd_cycle(PC, 1, only_pc, order) == -1);
    CHECK(rr95_cd_cycle(BAND, 1, only_pc, order) == PC);

    bool none[RR95_CD_DISCS] = { false, false, false, false, false };
    CHECK(rr95_cd_cycle(PC, 1, none, order) == -1);

    CHECK(rr95_cd_cycle(-1, 1, all, order) == PC &&
        rr95_cd_cycle(-1, -1, all, order) == CUSTOM);
}

static void song_tests(void)
{
    CHECK(rr95_cd_song_step(0, 1, NULL, 5) == 1 && rr95_cd_song_step(4, 1, NULL, 5) == 0);
    CHECK(rr95_cd_song_step(0, -1, NULL, 5) == 4 && rr95_cd_song_step(5, 1, NULL, 5) == 0);
    CHECK(rr95_cd_song_step(5, -1, NULL, 5) == 4 && rr95_cd_song_step(-1, 1, NULL, 5) == 0);
    bool present[14] = {0};
    present[0] = present[2] = present[13] = true;
    CHECK(rr95_cd_song_step(0, 1, present, 14) == 2 && rr95_cd_song_step(2, 1, present, 14) == 13);
    CHECK(rr95_cd_song_step(13, 1, present, 14) == 0 && rr95_cd_song_step(0, -1, present, 14) == 13);
    CHECK(rr95_cd_song_step(7, 1, present, 14) == 13 && rr95_cd_song_step(7, -1, present, 14) == 2);
    bool one[14] = {0};
    one[6] = true;
    CHECK(rr95_cd_song_step(6, 1, one, 14) == 6 && rr95_cd_song_step(6, -1, one, 14) == 6);
    bool none[14] = {0};
    CHECK(rr95_cd_song_step(3, 1, none, 14) == -1 && rr95_cd_song_step(0, 1, NULL, 0) == -1);
}

static void slide_tests(void)
{
    RRCdAnim anim;
    RRCdFrame frame;
    rr95_cd_anim_reset(&anim, BAND);
    CHECK(!rr95_cd_anim_frame(&anim, 1000, &frame) && !frame.visible);
    rr95_cd_anim_show(&anim, 1000);
    rr95_cd_anim_frame(&anim, 1000, &frame);
    CHECK(frame.slide == 0);
    CHECK(rr95_cd_anim_frame(&anim, 1000 + RR95_CD_SHOW_MS / 2, &frame) && frame.slide > 0.5f && frame.slide < 1);
    CHECK(rr95_cd_anim_frame(&anim, 1000 + RR95_CD_SHOW_MS, &frame) && frame.slide == 1);
    uint64_t hide = 1000 + RR95_CD_SHOW_MS + RR95_CD_HOLD_MS;
    CHECK(rr95_cd_anim_frame(&anim, hide - 1, &frame) && frame.slide == 1 && frame.disc == BAND);
    CHECK(rr95_cd_anim_frame(&anim, hide + RR95_CD_HIDE_MS / 2, &frame) && frame.slide < 1 && frame.slide > 0);
    CHECK(!rr95_cd_anim_frame(&anim, hide + RR95_CD_HIDE_MS, &frame) && !anim.active);
    rr95_cd_anim_show(&anim, 20000);
    rr95_cd_anim_frame(&anim, 20000 + RR95_CD_SHOW_MS, &frame);
    rr95_cd_anim_skip(&anim, 22000);
    CHECK(rr95_cd_anim_frame(&anim, 22000, &frame) && frame.flicker);
    CHECK(rr95_cd_anim_frame(&anim, 22070, &frame) && !frame.flicker);
    CHECK(rr95_cd_anim_frame(&anim, 22000 + RR95_CD_SKIP_MS, &frame) && !frame.flicker);
    CHECK(rr95_cd_anim_frame(&anim, 22000 + RR95_CD_HOLD_MS - 1, &frame) && frame.slide == 1);
    rr95_cd_anim_show(&anim, 30000);
    rr95_cd_anim_frame(&anim, 30000 + RR95_CD_SHOW_MS, &frame);
    uint64_t out = 30000 + RR95_CD_SHOW_MS + RR95_CD_HOLD_MS + RR95_CD_HIDE_MS / 2;
    CHECK(rr95_cd_anim_frame(&anim, out, &frame));
    float partial = frame.slide;
    rr95_cd_anim_show(&anim, out);
    CHECK(rr95_cd_anim_frame(&anim, out, &frame) && fabsf(frame.slide - partial) < 0.02f);
    CHECK(rr95_cd_anim_frame(&anim, out + RR95_CD_SHOW_MS, &frame) && frame.slide == 1);
    rr95_cd_anim_hide(&anim);
    CHECK(!rr95_cd_anim_frame(&anim, out + RR95_CD_SHOW_MS + 1, &frame));
}

static void spin_tests(void)
{
    RRCdAnim anim;
    RRCdFrame frame, before;
    rr95_cd_anim_reset(&anim, PC);
    rr95_cd_anim_pin(&anim, true, 0);
    rr95_cd_anim_frame(&anim, 0, &frame);
    CHECK(frame.rpm == 0 && frame.angle == 0);
    rr95_cd_anim_frame(&anim, 110, &before);
    rr95_cd_anim_frame(&anim, 205, &frame);
    CHECK(frame.rpm > 0 && frame.rpm < before.rpm);
    rr95_cd_anim_frame(&anim, 390, &before);
    rr95_cd_anim_frame(&anim, 490, &frame);
    CHECK(frame.rpm > 0 && frame.rpm < before.rpm);
    for (int hz = 60; hz <= 120; hz += 60) {
        uint64_t start = 2000 + (uint64_t)hz * 100;
        rr95_cd_anim_frame(&anim, start, &before);
        double turned = 0;
        for (int i = 1; i <= hz; ++i) {
            rr95_cd_anim_frame(&anim, start + (1000 * i) / hz, &frame);
            float step = frame.angle - before.angle;
            if (step < 0) step += 360;
            CHECK(frame.rpm == 325 && step > 0 && step < 36);
            turned += step;
            before = frame;
        }
        CHECK(fabs(turned - 1950) < 0.01);
    }
    rr95_cd_anim_frame(&anim, 20000, &before);
    rr95_cd_anim_skip(&anim, 20000);
    rr95_cd_anim_frame(&anim, 20000, &frame);
    CHECK(frame.angle == before.angle && frame.rpm == 325 && frame.lid_open == 0);
    rr95_cd_anim_frame(&anim, 20110, &frame);
    CHECK(frame.rpm > 260 && frame.rpm < 275);
    rr95_cd_anim_frame(&anim, 20280, &frame);
    CHECK(frame.rpm > 275 && frame.rpm < 325);
    rr95_cd_anim_frame(&anim, 20430, &frame);
    CHECK(frame.rpm == 325);
    rr95_cd_anim_pin(&anim, false, 30000);
    CHECK(!rr95_cd_anim_frame(&anim, 40000, &frame));
    rr95_cd_anim_show(&anim, 90000);
    rr95_cd_anim_frame(&anim, 90000, &frame);
    CHECK(frame.rpm == 325); /* Showing the popup is not inserting a new disc. */
    rr95_cd_anim_swap(&anim, BAND, 91000);
    rr95_cd_anim_skip(&anim, 91400);
    rr95_cd_anim_frame(&anim, 91700, &frame);
    CHECK(frame.rpm == 0 && frame.angle == 0 && frame.lid_open == 1);
    rr95_cd_anim_frame(&anim, 92050, &frame);
    CHECK(frame.disc == BAND && frame.rpm > 0 && frame.rpm < 100 && frame.lid_open == 0);
    rr95_cd_anim_frame(&anim, 93200, &frame);
    CHECK(frame.rpm == 325);
}

static void search_tests(void)
{
    RRCdAnim a;
    RRCdFrame f;
    rr95_cd_anim_reset(&a, PC);
    rr95_cd_anim_pin(&a, true, 10);
    const uint64_t start = 5000;
    RRCdAnim normal = a;
    rr95_cd_anim_swap(&normal, TDO, start);
    rr95_cd_anim_search(&a, TDO, start);
    const uint64_t spin_origin = start + 633;
    CHECK(RR_CD_SOUND_AT_MS == 583 && RR_CD_SOUND_AT_MS + RR_CD_LATCH_MS == 850);
    for (unsigned t = 0; t <= 900; ++t) {
        RRCdFrame expected;
        rr95_cd_anim_frame(&normal, start + t, &expected);
        rr95_cd_anim_frame(&a, start + t, &f);
        CHECK(f.disc == expected.disc && f.lid_open == expected.lid_open && f.title_new == expected.title_new);
        CHECK(f.disc_dx == expected.disc_dx && f.disc_dy == expected.disc_dy && f.disc_alpha == expected.disc_alpha);
        if (t <= 900) CHECK(f.angle == expected.angle && f.rpm == expected.rpm);
        if (t == 633) CHECK(f.disc == TDO && f.lid_open == 1 && f.disc_dy < 0);
        if (t == 750) CHECK(f.disc_dy == 0 && f.lid_open == 1);
        if (t == 899) CHECK(f.lid_open > 0 && f.lid_open < 1);
        if (t == 900) CHECK(f.lid_open == 0);
    }
    float last = 0;
    int stalls = 0;
    for (int t = 267; t <= 2300; ++t) {
        if (t == 500 || t == 2249) rr95_cd_anim_skip(&a, spin_origin + t); /* Before the music cue. */
        rr95_cd_anim_frame(&a, spin_origin + t, &f);
        CHECK(f.lid_open == 0 && f.disc == TDO);
        if (t <= 338) CHECK(f.rpm == 0 && f.angle == 0);
        if (t == 339 || t == 1600) CHECK(f.rpm > 0);
        if (t >= 339 && t < 1600 && last > 0 && f.rpm == 0) ++stalls;
        if (t < 2000) CHECK(f.rpm < 325);
        if (t > 1600 && t <= 2000) CHECK(f.rpm > last);
        if (t >= 2000) CHECK(f.rpm == 325);
        last = f.rpm;
    }
    CHECK(stalls >= 2);
    rr95_cd_anim_search(&a, BAND, 8000);
    rr95_cd_anim_search(&a, PS1, 8060);
    rr95_cd_anim_frame(&a, 8060, &f);
    CHECK(f.disc == TDO);
    rr95_cd_anim_frame(&a, 8060 + 900, &f);
    CHECK(f.disc == PS1 && f.lid_open == 0 && f.rpm == 0);

    /* Eject during acquisition, the final ramp, or cruise. Each incoming disc has the same first turn. */
    const unsigned eject_at[] = {800, 1850, 2550};
    for (unsigned i = 0; i < sizeof eject_at / sizeof *eject_at; ++i) {
        RRCdAnim ref;
        rr95_cd_anim_reset(&ref, TDO);
        rr95_cd_anim_reset(&a, PC);
        rr95_cd_anim_search(&a, TDO, start);
        uint64_t next = spin_origin + eject_at[i];
        rr95_cd_anim_frame(&a, next, &f);
        CHECK(f.rpm > 0 && f.disc == TDO);
        rr95_cd_anim_search(&a, PS1, next);
        rr95_cd_anim_search(&ref, PS1, next);
        for (unsigned ms = 633; ms <= 633 + 2400; ms += 10) {
            RRCdFrame clean;
            rr95_cd_anim_frame(&a, next + ms, &f);
            rr95_cd_anim_frame(&ref, next + ms, &clean);
            CHECK(f.disc == PS1 && f.rpm == clean.rpm && f.angle == clean.angle);
            if (ms <= 633 + 338) CHECK(f.rpm == 0 && f.angle == 0);
        }
    }
}

static void swap_tests(void)
{
    RRCdAnim anim;
    RRCdFrame frame;
    rr95_cd_anim_reset(&anim, PC);
    rr95_cd_anim_show(&anim, 0);
    rr95_cd_anim_frame(&anim, 1000, &frame);
    rr95_cd_anim_swap(&anim, TDO, 1000);
    int old_frames = 0;
    float max_open = 0, min_alpha = 1, still_angle = -1;
    bool title_early = false, turned_while_open = false, upright = false;
    for (uint64_t t = 1000; t <= 1000 + RR95_CD_SWAP_MS + 50; t += 10) {
        CHECK(rr95_cd_anim_frame(&anim, t, &frame) && frame.visible && frame.slide == 1);
        uint64_t k = t - 1000;
        if (frame.lid_open > max_open) max_open = frame.lid_open;
        if (frame.disc_alpha < min_alpha) min_alpha = frame.disc_alpha;
        if (k < 550) { CHECK(frame.disc == PC && !frame.title_new); ++old_frames; }
        else CHECK(frame.disc == TDO && frame.title_new);
        if (k >= 360 && k < 740) CHECK(frame.lid_open == 1);
        if (k >= 560 && k < 900) {
            if (still_angle < 0) still_angle = frame.angle;
            if (frame.angle != still_angle) turned_while_open = true;
            if (frame.angle == 0) upright = true;
        }
        if (k < 200 || k >= 900) CHECK(frame.lid_open == 0);
        if (k >= 450 && k < 650) CHECK(frame.disc_dy < 0);
        if (k < 350 || k >= 750) CHECK(frame.disc_dx == 0 && frame.disc_dy == 0 && frame.disc_alpha == 1);
        if (frame.title_new && k < 550) title_early = true;
    }
    CHECK(max_open == 1 && min_alpha < 0.5f && !title_early && !turned_while_open && upright);
    CHECK(!anim.swapping && old_frames == 55);
    CHECK(rr95_cd_anim_frame(&anim, 1000 + RR95_CD_SWAP_MS + RR95_CD_HOLD_MS / 2 - 10, &frame) && frame.slide == 1);
    rr95_cd_anim_reset(&anim, PC);
    rr95_cd_anim_swap(&anim, BAND, 5000);
    CHECK(rr95_cd_anim_frame(&anim, 5000, &frame) && frame.disc == PC);
    rr95_cd_anim_swap(&anim, PS1, 5100);
    CHECK(rr95_cd_anim_frame(&anim, 5300, &frame) && frame.disc == PC && anim.old_disc == PC);
    CHECK(rr95_cd_anim_frame(&anim, 5600, &frame) && frame.disc == PS1);
    rr95_cd_anim_swap(&anim, TDO, 5700);
    CHECK(anim.old_disc == PS1 && rr95_cd_anim_frame(&anim, 5700, &frame) && frame.disc == PS1);
    CHECK(rr95_cd_anim_frame(&anim, 5700 + 600, &frame) && frame.disc == TDO);
}

static void pinned_tests(void)
{
    RRCdAnim anim;
    RRCdFrame frame;
    rr95_cd_anim_reset(&anim, BAND);
    rr95_cd_anim_pin(&anim, true, 1000);
    rr95_cd_anim_show(&anim, 1000);
    CHECK(rr95_cd_anim_frame(&anim, 1000 + RR95_CD_SHOW_MS, &frame) && frame.slide == 1 && frame.title);
    uint64_t late = 1000 + RR95_CD_SHOW_MS + RR95_CD_HOLD_MS + RR95_CD_HIDE_MS + 10;
    CHECK(rr95_cd_anim_frame(&anim, late, &frame) && frame.slide == 1 && !frame.title);
    CHECK(rr95_cd_anim_frame(&anim, late + 600000, &frame) && frame.slide == 1 && !frame.title && anim.active);
    rr95_cd_anim_skip(&anim, late + 600000);
    CHECK(rr95_cd_anim_frame(&anim, late + 600100, &frame) && frame.slide == 1 && frame.title);
    rr95_cd_anim_swap(&anim, PC, late + 700000);
    CHECK(rr95_cd_anim_frame(&anim, late + 700450, &frame) && frame.lid_open == 1 && frame.title);
    CHECK(rr95_cd_anim_frame(&anim, late + 700000 + RR95_CD_SWAP_MS + RR95_CD_HOLD_MS * 2, &frame) &&
          frame.slide == 1 && frame.disc == PC && !frame.title);
    rr95_cd_anim_pin(&anim, false, late + 800000);
    CHECK(!rr95_cd_anim_frame(&anim, late + 800000 + RR95_CD_HIDE_MS + 1, &frame));
    rr95_cd_anim_reset(&anim, TDO);
    rr95_cd_anim_show(&anim, 0);
    CHECK(rr95_cd_anim_frame(&anim, RR95_CD_SHOW_MS, &frame) && frame.title);
}

static void chord_tests(void)
{
    RRCdChord chord = {0};
    rr95_cd_chord(&chord, true, false, RR_CD_UP, 10);
    CHECK(!rr95_cd_chord(&chord, true, true, RR_CD_UP, 50).commands); /* Already on the gas. */
    CHECK(rr95_cd_chord(&chord, true, true, RR_CD_UP | RR_CD_RIGHT, 80).commands == RR_CD_RIGHT);
    CHECK(chord.consumed == RR_CD_RIGHT);
    CHECK(!rr95_cd_chord(&chord, true, true, RR_CD_RIGHT, 100).commands);
    CHECK(!rr95_cd_chord(&chord, true, false, RR_CD_RIGHT, 200).fallback); /* A command consumes even a short hold. */
    CHECK(chord.consumed == RR_CD_RIGHT);
    CHECK(!rr95_cd_chord(&chord, true, false, 0, 201).fallback && !chord.consumed);
    rr95_cd_chord(&chord, true, true, 0, 3000);
    CHECK(rr95_cd_chord(&chord, true, true, RR_CD_DOWN, 5000).commands == RR_CD_DOWN);
    CHECK(!rr95_cd_chord(&chord, true, false, 0, 5000).fallback);
    rr95_cd_chord(&chord, true, true, 0, 5100);
    CHECK(!rr95_cd_chord(&chord, true, false, 0, 9100).fallback); /* Long idle hold. */
    rr95_cd_chord(&chord, true, true, 0, 9200);
    rr95_cd_chord(&chord, false, true, 0, 9300);
    CHECK(!rr95_cd_chord(&chord, true, true, RR_CD_LEAN_LEFT, 9400).commands);
    CHECK(!rr95_cd_chord(&chord, true, false, 0, 9500).fallback); /* Focus loss is not release. */
    CHECK(rr95_cd_chord(&chord, true, true, RR_CD_LEAN_RIGHT, 9600).commands == RR_CD_LEAN_RIGHT);
    rr95_cd_chord(&chord, true, true, 0, 9640);
    CHECK(!rr95_cd_chord(&chord, true, false, 0, 9680).fallback); /* Released the command before Start. */
    rr95_cd_chord(&chord, true, true, 0, 10000);
    CHECK(rr95_cd_chord(&chord, true, false, 0, 10000 + RR_CD_SHOW_HOLD_MS - 1).fallback); /* A tap, before the player shows. */
    CHECK(!rr95_cd_chord(&chord, true, false, 0, 10400).fallback);
    rr95_cd_chord(&chord, true, true, 0, 12000);
    CHECK(!rr95_cd_chord(&chord, true, false, 0, 12000 + RR_CD_SHOW_HOLD_MS).fallback); /* The player showed. */
    rr95_cd_chord(&chord, true, true, 0, 13000);
    CHECK(!rr95_cd_chord(&chord, true, false, 0, 13500).fallback);
    rr95_cd_chord(&chord, true, true, 0, 14000);
    CHECK(!rr95_cd_chord(&chord, true, false, 0, 15500).fallback);
    rr95_cd_chord(&chord, true, true, 0, 16000);
    CHECK(!rr95_cd_chord(&chord, true, false, 0, 20000).fallback); /* Long idle hold. */
    rr95_cd_chord(&chord, true, true, 0, 21000);
    CHECK(rr95_cd_chord(&chord, true, false, 0, 21100).fallback);
}

static void lcd_tests(void)
{
    const int cols = RR_CD_LCD_COLS, rows = RR_CD_LCD_ROWS, title_y = rows - 7, detail_y = (rows - 7) / 2;
    RRCdMatrix normal, changed;
    RRCdReadout info = {"Last Train To Satansville", "Swervedriver", 11, 72, 0, 0, false};
    rr95_cd_lcd(normal, cols, rows, &info);
    CHECK(normal[0][0] == RR_CD_LCD_LIT && normal[3][3] == RR_CD_LCD_LIT && normal[0][3] == RR_CD_LCD_UNLIT);
    rr95_cd_lcd(changed, cols, rows, NULL);
    CHECK(changed[0][0] == RR_CD_LCD_UNLIT && changed[title_y][72] == RR_CD_LCD_UNLIT && !changed[title_y][71]);
    CHECK(!changed[title_y - 1][12] && !changed[detail_y - 1][12]);
    RRCdReadout short_title = {.title = "A B", .detail = "", .track = 1};
    rr95_cd_lcd(changed, cols, rows, &short_title);
    for (int dy = 0; dy < 7; ++dy)
        for (int dx = 0; dx < 5; ++dx) {
            CHECK(changed[title_y + dy][6 + dx] == RR_CD_LCD_UNLIT);  /* Space inside the title. */
            CHECK(changed[title_y + dy][72 + dx] == RR_CD_LCD_UNLIT); /* Empty final character. */
            CHECK(changed[detail_y + dy][dx] == RR_CD_LCD_UNLIT);     /* Empty artist line. */
        }
    info.seconds++;
    rr95_cd_lcd(changed, cols, rows, &info);
    CHECK(memcmp(normal, changed, sizeof normal[0] * 7) != 0);
    CHECK(!memcmp(normal[7], changed[7], sizeof normal - 7 * sizeof normal[0]));
    info.seconds--;
    info.repeat = true;
    info.shuffle = 2;
    rr95_cd_lcd(changed, cols, rows, &info);
    CHECK(changed[3][cols - 9] > normal[3][cols - 9]);
    for (int y = 0; y < 7; ++y) {
        for (int x = 17; x < 24; ++x) CHECK(changed[y][x] == RR_CD_LCD_UNLIT);
        CHECK(!memcmp(changed[y] + 24, normal[y] + 24, 25)); /* Clock fits with both modes on. */
    }
    CHECK(!memcmp(normal[7], changed[7], sizeof normal - 7 * sizeof normal[0]));
    info.scroll_tick = 6;
    rr95_cd_lcd(changed, cols, rows, &info);
    CHECK(memcmp(normal[title_y], changed[title_y], sizeof normal[0] * 7) != 0);
    for (int w = 3; w <= 80; ++w) {
        int h = 7 + w % 19;
        rr95_cd_lcd(changed, w, h, &info);
        for (int y = 0; y < RR_CD_LCD_ROWS; ++y)
            for (int x = 0; x < RR_CD_LCD_COLS; ++x)
                if (x >= w || y >= h) CHECK(!changed[y][x]);
    }
}

static void scroll_tests(void)
{
    /* Three cells wide: compare each tick with a stationary rendering of the exact visible letters. */
    static const char *const windows[] = {
        "ABC", "ABC", "ABC", "ABC", "ABC", "BCD", "CDE", "CDE",
        "CDE", "CDE", "CDE", "DE ", "E  ", "   ", "  A", " AB"
    };
    RRCdReadout item = {.title = "ABCDE", .detail = "123", .track = 1};
    RRCdMatrix actual, expected;
    for (unsigned tick = 0; tick < 32; ++tick) {
        item.scroll_tick = tick;
        rr95_cd_lcd(actual, 17, 26, &item);
        RRCdReadout still = {.title = windows[tick % 16], .detail = "123", .track = 1};
        rr95_cd_lcd(expected, 17, 26, &still);
        CHECK(!memcmp(actual, expected, sizeof actual));
    }
    /* The bottom song row survives compact status/artist paging. A one-row display pages all three. */
    item.title = "ABCDEFGHIJKLMN";
    static const unsigned at[] = {0, 5, 15, 19};
    static const char *const visible[] = {"ABC", "BCD", "LMN", "LMN"};
    for (int i = 0; i < 4; ++i) {
        item.scroll_tick = at[i];
        rr95_cd_lcd(actual, 17, 15, &item);
        RRCdReadout still = {.title = visible[i], .detail = ""};
        rr95_cd_lcd(expected, 17, 15, &still);
        CHECK(!memcmp(actual[8], expected[8], 7 * sizeof actual[0]));
        item.scroll_tick = 24 + at[i];
        rr95_cd_lcd(actual, 17, 7, &item);
        still.scroll_tick = 12;
        rr95_cd_lcd(expected, 17, 7, &still);
        CHECK(!memcmp(actual, expected, 7 * sizeof actual[0]));
    }
    item.scroll_tick = 12;
    rr95_cd_lcd(actual, 17, 15, &item);
    rr95_cd_lcd(expected, 17, 7, &item);
    CHECK(!memcmp(actual[0], expected[0], 7 * sizeof actual[0]));
}

static char *read_all(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    static char text[65536];
    size_t n = fread(text, 1, sizeof text - 1, file);
    fclose(file);
    text[n] = 0;
    return text;
}

static void write_all(const char *path, const char *text)
{
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (!file) return;
    fputs(text, file);
    fclose(file);
}

static RRCdMemory load(const char *path, RRSettings **keep)
{
    RRCdMemory memory = {0};
    RRSettings *store = NULL;
    RRSettingsKey *key = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(store && rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) == RR_OK);
    if (key) {
        CHECK(rr95_cd_load_memory(key, &memory) == RR_OK);
        rr_settings_close_key(key);
    }
    if (keep) *keep = store;
    else if (store) CHECK(rr_settings_close(store) == RR_OK);
    return memory;
}

static RRCdMemory reload(RRSettings *store)
{
    RRCdMemory memory = {0};
    RRSettingsKey *key = NULL;
    CHECK(rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) == RR_OK);
    if (key) {
        CHECK(rr95_cd_load_memory(key, &memory) == RR_OK);
        rr_settings_close_key(key);
    }
    return memory;
}

static void put_raw(RRSettings *store, const char *name, RRSettingType type, const void *data, size_t bytes)
{
    RRSettingsKey *key = NULL;
    CHECK(rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) == RR_OK);
    if (key) {
        CHECK(rr_settings_set(key, name, type, data, bytes) == RR_OK);
        rr_settings_close_key(key);
    }
}

static void memory_tests(const char *path)
{
    remove(path);
    RRSettings *store = NULL;
    RRCdMemory memory = load(path, &store);
    CHECK(memory.settings && !memory.song && memory.order == 0 && !memory.repeat && memory.disc == -1);
    CHECK(rr_settings_close(store) == RR_OK);
    char *text = read_all(path);
    CHECK(text && strstr(text, "\ncd_remember_settings = true") && strstr(text, "\ncd_remember_song = false"));
    CHECK(text && !strstr(text, "cd_order") && !strstr(text, "cd_disc") && !strstr(text, "cd_position"));

    load(path, &store);
    CHECK(rr95_cd_save_order(store, 2, true) == RR_OK);
    CHECK(rr95_cd_save_song(store, RR95_CD_BAND_DISC, 7, 123456) == RR_OK);
    CHECK(rr95_cd_save_order(store, 3, false) == RR_ERROR_ARGUMENT && rr95_cd_save_order(store, -1, false) == RR_ERROR_ARGUMENT);
    CHECK(rr95_cd_save_song(store, RR95_CD_BAND_DISC, 14, 0) == RR_ERROR_ARGUMENT);
    CHECK(rr95_cd_save_song(store, 1, 5, 0) == RR_ERROR_ARGUMENT && rr95_cd_save_song(store, RR95_CD_DISCS,0, 0) == RR_ERROR_ARGUMENT);
    CHECK(rr95_cd_save_song(store, -1, 0, 0) == RR_ERROR_ARGUMENT && rr95_cd_save_song(NULL, 0, 0, 0) == RR_ERROR_ARGUMENT);
    CHECK(rr_settings_close(store) == RR_OK);
    memory = load(path, NULL);
    CHECK(memory.settings && memory.order == 2 && memory.repeat);
    CHECK(!memory.song && memory.disc == -1);
    text = read_all(path);
    CHECK(text && strstr(text, "\ncd_order = shuffle_all") && strstr(text, "\ncd_repeat = true"));
    CHECK(text && strstr(text, "\ncd_disc = band") && strstr(text, "\ncd_track = 7 ") && strstr(text, "\ncd_position = 123456 "));

    load(path, &store);
    CHECK(rr_feature_flag_save(store, "RR95CDRememberSong", true));
    CHECK(rr_settings_close(store) == RR_OK);
    memory = load(path, NULL);
    CHECK(memory.song && memory.disc == RR95_CD_BAND_DISC && memory.track == 7 && memory.position_ms == 123456);
    int track = -1;
    uint32_t position = 1;
    CHECK(rr95_cd_resume(&memory, RR95_CD_BAND_DISC, &track, &position) && track == 7 && position == 123456);
    CHECK(!rr95_cd_resume(&memory, 0, &track, &position) && !rr95_cd_resume(&memory, 3, &track, &position));
    CHECK(!rr95_cd_resume(NULL, RR95_CD_BAND_DISC, &track, &position));
    RRCdMemory off = memory;
    off.song = false;
    CHECK(!rr95_cd_resume(&off, RR95_CD_BAND_DISC, &track, &position));
    RRCdMemory wild = memory;
    wild.track = 14;
    CHECK(!rr95_cd_resume(&wild, RR95_CD_BAND_DISC, &track, &position));
    wild = memory;
    wild.disc = 1;
    wild.track = 5;
    CHECK(!rr95_cd_resume(&wild, 1, &track, &position));
    wild.disc = 0;
    CHECK(rr95_cd_resume(&wild, 0, &track, &position) && track == 5);

    load(path, &store);
    CHECK(rr_feature_flag_save(store, "RR95CDRememberSettings", false));
    CHECK(rr_settings_close(store) == RR_OK);
    memory = load(path, NULL);
    CHECK(!memory.settings && memory.order == 0 && !memory.repeat && memory.song && memory.track == 7);
    text = read_all(path);
    CHECK(text && strstr(text, "\ncd_order = shuffle_all"));

    write_all(path, "[Music]\ncd_order = sideways\ncd_repeat = maybe\ncd_disc = pc_midi\ncd_track = 99\n"
                    "cd_position = 5000\n[Features]\ncd_remember_settings = true\ncd_remember_song = yes\n");
    memory = load(path, &store);
    CHECK(store && rr_settings_warning_count(store) == 3);
    CHECK(memory.settings && memory.song && memory.order == 0 && !memory.repeat && memory.disc == -1);
    CHECK(rr_settings_close(store) == RR_OK);
    write_all(path, "[Music]\ncd_order = shuffle_disc\ncd_repeat = on\ncd_disc = 3do\ncd_track = 4\n"
                    "cd_position = 99999999\n[Features]\ncd_remember_song = true\n");
    memory = load(path, &store);
    CHECK(memory.order == 1 && memory.repeat && memory.disc == 1 && memory.track == 4 &&
          memory.position_ms == RR95_CD_POSITION_MAX);
    put_raw(store, "RR95CDOrder", RR_SETTING_BINARY, (uint8_t[]){1}, 1);
    put_raw(store, "RR95CDRepeat", RR_SETTING_BINARY, (uint8_t[]){2}, 1);
    put_raw(store, "RR95CDPosition", RR_SETTING_UINT32, (uint8_t[]){0x81, 0xee, 0x36, 0}, 4);
    put_raw(store, "RR95CDRememberSong", RR_SETTING_BINARY, (uint8_t[]){7}, 1);
    memory = reload(store);
    CHECK(memory.order == 0 && !memory.repeat && !memory.song && memory.disc == -1);
    RRSettingsKey *key = NULL;
    CHECK(rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) == RR_OK);
    if (key) {
        uint8_t flag = 9;
        size_t size = 1;
        RRSettingType type;
        CHECK(rr_settings_get(key, "RR95CDRememberSong", &type, &flag, &size) == RR_OK && flag == 0);
        rr_settings_close_key(key);
    }
    put_raw(store, "RR95CDRememberSong", RR_SETTING_BINARY, (uint8_t[]){1}, 1);
    memory = reload(store);
    CHECK(memory.song && memory.disc == -1);
    put_raw(store, "RR95CDPosition", RR_SETTING_UINT32, (uint8_t[]){0x80, 0xee, 0x36, 0}, 4);
    memory = reload(store);
    CHECK(memory.song && memory.disc == 1 && memory.track == 4 && memory.position_ms == 3600000);
    CHECK(rr_settings_close(store) == RR_OK);
    remove(path);
}

int main(int argc, char **argv)
{
    memory_tests(argc > 1 ? argv[1] : "cd-player-test.ini");
    scroll_tests();
    lcd_tests();
    chord_tests();
    pad_map_tests();
    cycle_tests();
    song_tests();
    slide_tests();
    spin_tests();
    search_tests();
    swap_tests();
    pinned_tests();
    if (failures) fprintf(stderr, "%d cd player check(s) failed\n", failures);
    else printf("cd player: all checks passed\n");
    return failures != 0;
}
