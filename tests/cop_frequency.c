#include "../src/features/cop_frequency.h"
#include "../src/app/display_strings.h"
#include "../src/settings/settings_schema.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
void shim_log(const char *format, ...) { (void)format; }

static void write_text(const char *path, const char *text)
{
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) { fputs(text, file); fclose(file); }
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

static char *read_all(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    fseek(file, 0, SEEK_SET);
    char *text = malloc((size_t)size + 1);
    if (text) text[fread(text, 1, (size_t)size, file)] = 0;
    fclose(file);
    return text;
}

static void test_extra_cops(void)
{
    CHECK(rr_cop_frequency_interval(RR_COP_FREQUENCY_NORMAL) == 0);
    CHECK(rr_cop_frequency_interval(RR_COP_FREQUENCY_MORE) == 2731);
    CHECK(rr_cop_frequency_interval(RR_COP_FREQUENCY_LOTS) == 1365);
    CHECK(rr_cop_frequency_interval(RR_COP_FREQUENCY_COUNT) == 0);
    for (uint32_t frame = 0; frame < (1u << 20) && failures < 20; ++frame) {
        for (int cop = 0; cop < 2; ++cop) {
            for (int choice = 0; choice < RR_COP_FREQUENCY_COUNT; ++choice)
                CHECK(!rr_cop_frequency_extra_due((RRCopFrequency)choice, frame, true, cop, 0, 0));
            CHECK(!rr_cop_frequency_extra_due(RR_COP_FREQUENCY_NORMAL, frame, false, cop, 0, 0));
            bool open = frame && !cop;
            CHECK(rr_cop_frequency_extra_due(RR_COP_FREQUENCY_MORE, frame, false, cop, 0, 0) == (open && !(frame % 2731)));
            CHECK(rr_cop_frequency_extra_due(RR_COP_FREQUENCY_LOTS, frame, false, cop, 0, 0) == (open && !(frame % 1365)));
        }
    }
    CHECK(rr_cop_frequency_extra_due(RR_COP_FREQUENCY_LOTS, 1365, false, false, 0x10000, 0x10000 + 0x2801));
    CHECK(!rr_cop_frequency_extra_due(RR_COP_FREQUENCY_LOTS, 1365, false, false, 0x10000, 0x10000 + 0x2800));
    CHECK(!rr_cop_frequency_extra_due(RR_COP_FREQUENCY_LOTS, 1365, false, false, 0x20000, 0x10000));
    CHECK(rr_cop_frequency_extra_due(RR_COP_FREQUENCY_LOTS, 1365, false, false, 0x20000, 0));
    const int spawns[] = {0, 21, 42, 0}, held[] = {0, 21, 21, 0};
    for (int choice = 0; choice < RR_COP_FREQUENCY_COUNT; ++choice) {
        int count = 0, alive = 0, overlap = 0, blocked = 0, kept = 0;
        for (uint32_t frame = 0; frame < 60u * 60u * 16u; ++frame) {
            if (rr_cop_frequency_extra_due((RRCopFrequency)choice, frame, false, alive > 0, 0, 0)) {
                overlap += alive > 0;
                ++count;
                alive = 600;
            } else if (alive) {
                --alive;
            }
            blocked += rr_cop_frequency_extra_due((RRCopFrequency)choice, frame, false, true, 0, 0);
        }
        CHECK(count == spawns[choice] && !overlap && !blocked);
        alive = 0;
        for (uint32_t frame = 0; frame < 60u * 60u * 16u; ++frame) {
            if (rr_cop_frequency_extra_due((RRCopFrequency)choice, frame, false, alive > 0, 0, 0)) ++kept, alive = 2000;
            else if (alive) --alive;
        }
        CHECK(kept == held[choice]);
    }
    CHECK(!strcmp(rr95_cop_frequency_name(RR_COP_FREQUENCY_MORE), "more"));
    CHECK(!strcmp(rr95_cop_frequency_name(RR_COP_FREQUENCY_OFF), "off"));
    CHECK(!strcmp(rr95_cop_frequency_name(RR_COP_FREQUENCY_COUNT), "normal"));
    CHECK(rr_cop_frequency_interval(RR_COP_FREQUENCY_OFF) == 0);
    for (int choice = 0; choice < RR_COP_FREQUENCY_COUNT; ++choice) {
        CHECK(rr_cop_frequency_refuses((RRCopFrequency)choice, false) == (choice == RR_COP_FREQUENCY_OFF));
        CHECK(!rr_cop_frequency_refuses((RRCopFrequency)choice, true));
        CHECK(rr_cop_frequency_shown(rr_cop_frequency_row((RRCopFrequency)choice)) == (RRCopFrequency)choice);
    }
    CHECK(rr_cop_frequency_shown(0) == RR_COP_FREQUENCY_OFF && rr_cop_frequency_shown(1) == RR_COP_FREQUENCY_NORMAL);
    CHECK(rr_cop_frequency_shown(2) == RR_COP_FREQUENCY_MORE && rr_cop_frequency_shown(3) == RR_COP_FREQUENCY_LOTS);
    CHECK(RR_COP_FREQUENCY_NORMAL == 0 && RR_COP_FREQUENCY_MORE == 1 && RR_COP_FREQUENCY_LOTS == 2 && RR_COP_FREQUENCY_OFF == 3);
}

static void test_fork_hold(void)
{
    CHECK(rr_cop_frequency_tile_clear(1, 0, -500, 500));
    CHECK(rr_cop_frequency_tile_clear(1, 0, 0, 750));
    CHECK(!rr_cop_frequency_tile_clear(2, 0, -500, 500));
    CHECK(!rr_cop_frequency_tile_clear(2, 250, 250, 750));
    CHECK(!rr_cop_frequency_tile_clear(1, 250, 250, 750));
    CHECK(!rr_cop_frequency_tile_clear(1, -250, -750, -250));
    CHECK(rr_cop_frequency_tile_clear(1, 256 * 300, 250, 750));

    int first = -1, last = -1;
    CHECK(rr_cop_frequency_spawn_steps(100, 200, &first, &last) && first == 32 && last == 40);
    CHECK(rr_cop_frequency_spawn_steps(100, 141, &first, &last) && first == 32 && last == 40);
    CHECK(rr_cop_frequency_spawn_steps(100, 137, &first, &last) && first == 32 && last == 36);
    CHECK(rr_cop_frequency_spawn_steps(100, 120, &first, &last) && first == 19 && last == 19);
    CHECK(rr_cop_frequency_spawn_steps(100, 101, &first, &last) && first == 0 && last == 0);
    CHECK(!rr_cop_frequency_spawn_steps(100, 100, &first, &last));

    bool waiting = false;
    CHECK(rr_cop_frequency_extra_ready(RR_COP_FREQUENCY_LOTS, 1365, false, false, 0, 0, true, &waiting) && !waiting);
    CHECK(!rr_cop_frequency_extra_ready(RR_COP_FREQUENCY_LOTS, 1364, false, false, 0, 0, true, &waiting) && !waiting);
    CHECK(!rr_cop_frequency_extra_ready(RR_COP_FREQUENCY_LOTS, 1365, false, false, 0, 0, false, &waiting) && waiting);
    CHECK(!rr_cop_frequency_extra_ready(RR_COP_FREQUENCY_LOTS, 1366, false, false, 0, 0, false, &waiting) && waiting);
    CHECK(rr_cop_frequency_extra_ready(RR_COP_FREQUENCY_LOTS, 1367, false, false, 0, 0, true, &waiting) && !waiting);
    CHECK(!rr_cop_frequency_extra_ready(RR_COP_FREQUENCY_MORE, 2731, false, false, 0, 0, false, &waiting) && waiting);
    CHECK(!rr_cop_frequency_extra_ready(RR_COP_FREQUENCY_MORE, 2732, false, true, 0, 0, true, &waiting) && !waiting);
    CHECK(!rr_cop_frequency_extra_ready(RR_COP_FREQUENCY_MORE, 2731, false, false, 0x10000, 0x20000, false, &waiting) && waiting);
    CHECK(!rr_cop_frequency_extra_ready(RR_COP_FREQUENCY_MORE, 2900, false, false, 0x20000 - 0x2800, 0x20000, true, &waiting) &&
          !waiting);
    waiting = true;
    CHECK(!rr_cop_frequency_extra_ready(RR_COP_FREQUENCY_LOTS, 10, true, false, 0, 0, true, &waiting) && !waiting);
    waiting = true;
    CHECK(!rr_cop_frequency_extra_ready(RR_COP_FREQUENCY_NORMAL, 10, false, false, 0, 0, true, &waiting) && !waiting);
    waiting = true;
    CHECK(!rr_cop_frequency_extra_ready(RR_COP_FREQUENCY_OFF, 10, false, false, 0, 0, true, &waiting) && !waiting);

    for (int choice = 0; choice < RR_COP_FREQUENCY_COUNT; ++choice) {
        int plain = 0, held = 0, late = 0, in_fork = 0;
        waiting = false;
        for (uint32_t frame = 0; frame < 60u * 60u * 16u; ++frame) {
            bool fork = frame % 5000 >= 1000 && frame % 5000 < 3900;
            plain += rr_cop_frequency_extra_due((RRCopFrequency)choice, frame, false, false, 0, 0);
            if (rr_cop_frequency_extra_ready((RRCopFrequency)choice, frame, false, false, 0, 0, !fork, &waiting)) {
                ++held;
                in_fork += fork;
                late += frame % 5000 == 3900 && frame % 1365;
            }
        }
        CHECK(!in_fork);
        if (choice == RR_COP_FREQUENCY_LOTS) CHECK(late > 0 && held < plain && held > plain / 2);
        if (choice == RR_COP_FREQUENCY_NORMAL || choice == RR_COP_FREQUENCY_OFF) CHECK(!held && !plain);
    }
}

static void test_stock_paths(const char *views)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/BIKEMOVE.C", views);
    char *bikes = read_all(path);
    CHECK(bikes != NULL);
    if (bikes) {
        CHECK(strstr(bikes, "pBike->nRacerKind == RACER_KIND_PLAYER && !(g_dwFrameCounter & 0xfff) && !g_pCopRacer") != NULL);
        CHECK(!strstr(bikes, "rr95_cop_frequency_due") && !strstr(bikes, "rr95_cop_frequency_tick"));
        CHECK(strstr(bikes, "if (g_pCopRacer || rr95_cop_frequency_refuse()) return;") != NULL);
        free(bikes);
    }
    snprintf(path, sizeof path, "%s/PEDSTRN.C", views);
    char *hazards = read_all(path);
    CHECK(hazards != NULL);
    if (hazards) {
        CHECK(strstr(hazards, "(GetRandomInt() % 0x81 + 0x200) * 16") != NULL && !strstr(hazards, "cop_frequency"));
        free(hazards);
    }
    snprintf(path, sizeof path, "%s/GAMETICK.C", views);
    char *ticks = read_all(path);
    CHECK(ticks != NULL);
    if (ticks) {
        CHECK(strstr(ticks, "g_nLastCameraZ = nPosition; rr95_cop_frequency_tick();") != NULL);
        free(ticks);
    }
}

static void test_text(void)
{
    const uint32_t locales[] = {0x409, 0x407, 0x40c, 0x410, 0x40a, 0x40b};
    for (unsigned i = 0; i < 6; ++i) {
        rr95_display_locale_loaded(locales[i], (void *)(uintptr_t)1);
        CHECK(rr_display_language() == i);
        for (int text = RR_COP_FREQUENCY_ROW; text <= RR_COP_FREQUENCY_ERROR; ++text) {
            const char *value = rr95_cop_frequency_text((RRCopFrequencyText)text, 0);
            CHECK(*value && strlen(value) <= 80 && !strchr(value, '\n'));
        }
        for (int choice = 0; choice < RR_COP_FREQUENCY_COUNT; ++choice)
            CHECK(*rr95_cop_frequency_text(RR_COP_FREQUENCY_NAME, (RRCopFrequency)choice));
        CHECK(!*rr95_cop_frequency_text(RR_COP_FREQUENCY_NAME, RR_COP_FREQUENCY_COUNT));
    }
    rr95_display_locale_loaded(0x409, (void *)(uintptr_t)1);
    CHECK(!strcmp(rr95_cop_frequency_text(RR_COP_FREQUENCY_ROW, 0), "Cop Frequency"));
    CHECK(!strcmp(rr95_cop_frequency_text(RR_COP_FREQUENCY_NAME, RR_COP_FREQUENCY_NORMAL), "Normal"));
    CHECK(!strcmp(rr95_cop_frequency_text(RR_COP_FREQUENCY_NAME, RR_COP_FREQUENCY_MORE), "More"));
    CHECK(!strcmp(rr95_cop_frequency_text(RR_COP_FREQUENCY_NAME, RR_COP_FREQUENCY_LOTS), "Lots"));
    CHECK(!strcmp(rr95_cop_frequency_text(RR_COP_FREQUENCY_NAME, RR_COP_FREQUENCY_OFF), "Off"));
}

static void set_number(RRSettings *store, uint32_t value)
{
    RRSettingsKey *key = NULL;
    uint8_t bytes[4] = {(uint8_t)value, (uint8_t)(value >> 8), 0, 0};
    CHECK(rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) == RR_OK);
    CHECK(rr_settings_set(key, "RR95CopFrequency", RR_SETTING_UINT32, bytes, sizeof bytes) == RR_OK);
    rr_settings_close_key(key);
}

static void test_settings(const char *path)
{
    CHECK(!rr95_cop_frequency_startup(NULL));
    CHECK(rr95_cop_frequency_choice() == RR_COP_FREQUENCY_NORMAL);
    CHECK(!rr95_cop_frequency_select(RR_COP_FREQUENCY_MORE));

    remove(path);
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_cop_frequency_startup(store) && rr95_cop_frequency_choice() == RR_COP_FREQUENCY_NORMAL);
    CHECK(rr_settings_close(store) == RR_OK);
    CHECK(file_has(path, "[Race]") && file_has(path, "cop_frequency = normal"));

    const char *const words[] = {"normal", "more", "lots", "off"};
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_cop_frequency_startup(store));
    for (int choice = RR_COP_FREQUENCY_COUNT - 1; choice >= 0; --choice) {
        CHECK(rr95_cop_frequency_select((RRCopFrequency)choice));
        CHECK(rr95_cop_frequency_choice() == (RRCopFrequency)choice);
        char line[64];
        snprintf(line, sizeof line, "cop_frequency = %s", words[choice]);
        CHECK(file_has(path, line));
    }
    CHECK(!rr95_cop_frequency_select(RR_COP_FREQUENCY_COUNT));
    CHECK(!rr95_cop_frequency_select((RRCopFrequency)-1));
    CHECK(rr95_cop_frequency_choice() == RR_COP_FREQUENCY_NORMAL);
    CHECK(rr95_cop_frequency_select(RR_COP_FREQUENCY_MORE));
    CHECK(rr_settings_close(store) == RR_OK);
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_cop_frequency_startup(store) && rr95_cop_frequency_choice() == RR_COP_FREQUENCY_MORE);
    for (uint32_t value = 0; value < 5; ++value) {
        set_number(store, value);
        CHECK(rr95_cop_frequency_startup(store));
        CHECK(rr95_cop_frequency_choice() == (value < 4 ? (RRCopFrequency)value : RR_COP_FREQUENCY_NORMAL));
    }
    CHECK(rr_settings_close(store) == RR_OK);

    const char *const files[][2] = {
        {"[Race]\ncop_frequency = more ; keep this note\n", "more"},
        {"[Race]\ncop_frequency = LOTS\n", "lots"},
        {"[Race]\ncop_frequency = normal\n", "normal"},
        {"[Race]\ncop_frequency = always\n", NULL},
        {"[Race]\n; no cop frequency yet\n", "normal"},
        {"[Race]\ncop_frequency = off\n", "off"},
        {"[Race]\ncop_frequency = OFF ; none\n", "off"},
        {"[Race]\ncop_frequency = normal    ; normal, more, lots\n", "normal"},
    };
    for (unsigned i = 0; i < sizeof files / sizeof files[0]; ++i) {
        write_text(path, files[i][0]);
        CHECK(rr_settings_open(path, &store) == RR_OK);
        CHECK(rr95_cop_frequency_startup(store));
        RRCopFrequency expected = !files[i][1] || !strcmp(files[i][1], "normal") ? RR_COP_FREQUENCY_NORMAL
                                : !strcmp(files[i][1], "more") ? RR_COP_FREQUENCY_MORE
                                : !strcmp(files[i][1], "off") ? RR_COP_FREQUENCY_OFF : RR_COP_FREQUENCY_LOTS;
        CHECK(rr95_cop_frequency_choice() == expected);
        CHECK(rr_settings_close(store) == RR_OK);
        if (i == 0) CHECK(file_has(path, "; keep this note"));
        if (i == 4) CHECK(file_has(path, "cop_frequency = normal"));
        if (i == 5) CHECK(file_has(path, "cop_frequency = off"));
    }
    remove(path);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "cop-frequency-test.ini";
    test_extra_cops();
    test_fork_hold();
    if (argc > 2) test_stock_paths(argv[2]);
    else puts("Cop frequency: no compiler views given, stock path check skipped.");
    test_text();
    test_settings(path);
    remove(path);
    puts("Cop frequency: extra cop intervals, Normal and network add none, one cop at a time, held clear of forks, stock cop paths untouched, menu text and settings checked.");
    return failures ? 1 : 0;
}
