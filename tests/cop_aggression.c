#include "../src/features/cop_aggression.h"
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

static int count_of(const char *text, const char *needle)
{
    int count = 0;
    for (const char *at = strstr(text, needle); at; at = strstr(at + 1, needle)) ++count;
    return count;
}

static void test_numbers(void)
{
    static const int full[] = {120, 130, 140, 160, 175}, calm[] = {102, 110, 119, 136, 148};
    for (int choice = -1; choice <= RR_COP_AGGRESSION_COUNT; ++choice) {
        bool valid = choice >= 0 && choice < RR_COP_AGGRESSION_COUNT;
        CHECK(rr_cop_aggression_effective((RRCopAggression)choice, true) == RR_COP_AGGRESSION_NORMAL);
        CHECK(rr_cop_aggression_effective((RRCopAggression)choice, false) ==
              (valid ? (RRCopAggression)choice : RR_COP_AGGRESSION_NORMAL));
    }
    for (int level = 0; level < 5; ++level) {
        CHECK(rr_cop_aggression_top_speed(RR_COP_AGGRESSION_CALM, full[level]) == calm[level]);
        CHECK(rr_cop_aggression_top_speed(RR_COP_AGGRESSION_NORMAL, full[level]) == full[level]);
        CHECK(rr_cop_aggression_top_speed(RR_COP_AGGRESSION_MEAN, full[level]) == full[level]);
    }
    for (int stock = -1000; stock <= 1000; stock += 50) {
        CHECK(rr_cop_aggression_range(RR_COP_AGGRESSION_NORMAL, stock) == stock);
        CHECK(rr_cop_aggression_range(RR_COP_AGGRESSION_CALM, stock) == 300);
        CHECK(rr_cop_aggression_range(RR_COP_AGGRESSION_MEAN, stock) == 800);
    }
    for (int resting = -40000; resting <= 40000; resting += 1000) {
        CHECK(rr_cop_aggression_start_grudge(RR_COP_AGGRESSION_NORMAL, resting) == resting);
        CHECK(rr_cop_aggression_start_grudge(RR_COP_AGGRESSION_CALM, resting) == resting);
        CHECK(rr_cop_aggression_start_grudge(RR_COP_AGGRESSION_MEAN, resting) == resting + 2048);
        for (int over = -5000; over <= 5000; over += 256) {
            int grudge = resting + over, expected = over > 512 ? grudge - 512 : over < -512 ? grudge + 512 : resting;
            CHECK(rr_cop_aggression_fade(RR_COP_AGGRESSION_NORMAL, grudge, resting) == grudge);
            CHECK(rr_cop_aggression_fade(RR_COP_AGGRESSION_MEAN, grudge, resting) == grudge);
            CHECK(rr_cop_aggression_fade(RR_COP_AGGRESSION_CALM, grudge, resting) == expected);
        }
    }
    int grudge = 6 * 2048, seconds = 0;
    while (grudge > 0 && seconds < 100) grudge = rr_cop_aggression_fade(RR_COP_AGGRESSION_CALM, grudge, 0), ++seconds;
    CHECK(grudge == 0 && seconds == 24);

    for (int start = -200; start <= 400; ++start) {
        int stock = start, ours = start;
        bool snapped = --stock < 50;
        CHECK(rr_cop_aggression_sag(RR_COP_AGGRESSION_NORMAL, &ours, 175) == snapped && ours == stock);
        int mean = start;
        CHECK(!rr_cop_aggression_sag(RR_COP_AGGRESSION_MEAN, &mean, 175) && mean == start);
        int calm = start;
        CHECK(!rr_cop_aggression_sag(RR_COP_AGGRESSION_CALM, &calm, 175));
        CHECK(calm == (start - 1 < 50 || start - 1 > 148 ? 148 : start - 1));
    }
    for (int choice = 0; choice < RR_COP_AGGRESSION_COUNT; ++choice) {
        int speed = rr_cop_aggression_top_speed((RRCopAggression)choice, 175), low = speed, high = speed, snaps = 0;
        for (int second = 0; second < 600; ++second) {
            if (rr_cop_aggression_sag((RRCopAggression)choice, &speed, 175)) speed = 175, ++snaps;
            if (speed < low) low = speed;
            if (speed > high) high = speed;
        }
        if (choice == RR_COP_AGGRESSION_NORMAL) CHECK(low == 50 && high == 175 && snaps == 4);
        if (choice == RR_COP_AGGRESSION_CALM) CHECK(low == 50 && high == 148 && !snaps);
        if (choice == RR_COP_AGGRESSION_MEAN) CHECK(low == 175 && high == 175 && !snaps);
    }
    CHECK(!strcmp(rr95_cop_aggression_name(RR_COP_AGGRESSION_CALM), "calm"));
    CHECK(!strcmp(rr95_cop_aggression_name(RR_COP_AGGRESSION_MEAN), "mean"));
    CHECK(!strcmp(rr95_cop_aggression_name(RR_COP_AGGRESSION_COUNT), "normal"));
    CHECK(RR_COP_AGGRESSION_CALM == 0 && RR_COP_AGGRESSION_NORMAL == 1 && RR_COP_AGGRESSION_MEAN == 2);
}

static void test_stock_paths(const char *views)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/RIVALAI.C", views);
    char *rivals = read_all(path);
    CHECK(rivals != NULL);
    if (rivals) {
        CHECK(count_of(rivals, "if (IS_COP(pRacer) && rr95_cop_aggression_sag(pAI)) {") == 1);
        CHECK(!strstr(rivals, "--pAI->nMaxSpeed"));
        CHECK(strstr(rivals, "pAI->nMaxSpeed = pAI->anMaxSpeedByLevel[g_abLocalPlayer[PLAYER_LEVEL]];") != NULL);
        free(rivals);
    }
    snprintf(path, sizeof path, "%s/AISTATE.C", views);
    char *states = read_all(path);
    CHECK(states != NULL);
    if (states) {
        CHECK(count_of(states, "nRange = rr95_cop_aggression_follow(500);") == 1);
        CHECK(!strstr(states, "nRange = 500;") && strstr(states, "else nRange = 160;"));
        CHECK(strstr(states, "return pState->aanAttitude[bId][1] > pState->aanAttitudeGoal[bId][1];") != NULL);
        free(states);
    }
    snprintf(path, sizeof path, "%s/BIKEMOVE.C", views);
    char *bikes = read_all(path);
    CHECK(bikes != NULL);
    if (bikes) {
        CHECK(count_of(bikes, "rr95_cop_aggression_spawn();") == 1);
        CHECK(strstr(bikes, "g_pPlayerRacer->pRider->pSpec->aanAttitudeGoal[nRow][2]; rr95_cop_aggression_spawn();") != NULL);
        CHECK(strstr(bikes, "pState->nMaxSpeed = pState->anMaxSpeedByLevel[g_abLocalPlayer[PLAYER_LEVEL]];") != NULL);
        free(bikes);
    }
}

static void test_text(void)
{
    const uint32_t locales[] = {0x409, 0x407, 0x40c, 0x410, 0x40a, 0x40b};
    for (unsigned i = 0; i < 6; ++i) {
        rr95_display_locale_loaded(locales[i], (void *)(uintptr_t)1);
        CHECK(rr_display_language() == i);
        for (int text = RR_COP_AGGRESSION_ROW; text <= RR_COP_AGGRESSION_ERROR; ++text) {
            const char *value = rr95_cop_aggression_text((RRCopAggressionText)text, 0);
            CHECK(*value && strlen(value) <= 80 && !strchr(value, '\n'));
        }
        for (int choice = 0; choice < RR_COP_AGGRESSION_COUNT; ++choice)
            CHECK(*rr95_cop_aggression_text(RR_COP_AGGRESSION_NAME, (RRCopAggression)choice));
        CHECK(!*rr95_cop_aggression_text(RR_COP_AGGRESSION_NAME, RR_COP_AGGRESSION_COUNT));
    }
    rr95_display_locale_loaded(0x409, (void *)(uintptr_t)1);
    CHECK(!strcmp(rr95_cop_aggression_text(RR_COP_AGGRESSION_ROW, 0), "Cop Aggression"));
    CHECK(!strcmp(rr95_cop_aggression_text(RR_COP_AGGRESSION_HELP, 0),
                  "How hard cops chase and fight you. Normal is the original."));
    CHECK(!strcmp(rr95_cop_aggression_text(RR_COP_AGGRESSION_NAME, RR_COP_AGGRESSION_CALM), "Calm"));
    CHECK(!strcmp(rr95_cop_aggression_text(RR_COP_AGGRESSION_NAME, RR_COP_AGGRESSION_NORMAL), "Normal"));
    CHECK(!strcmp(rr95_cop_aggression_text(RR_COP_AGGRESSION_NAME, RR_COP_AGGRESSION_MEAN), "Mean"));
}

static void set_number(RRSettings *store, uint32_t value)
{
    RRSettingsKey *key = NULL;
    uint8_t bytes[4] = {(uint8_t)value, (uint8_t)(value >> 8), 0, 0};
    CHECK(rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) == RR_OK);
    CHECK(rr_settings_set(key, "RR95CopAggression", RR_SETTING_UINT32, bytes, sizeof bytes) == RR_OK);
    rr_settings_close_key(key);
}

static void test_settings(const char *path)
{
    CHECK(!rr95_cop_aggression_startup(NULL));
    CHECK(rr95_cop_aggression_choice() == RR_COP_AGGRESSION_NORMAL);
    CHECK(!rr95_cop_aggression_select(RR_COP_AGGRESSION_MEAN));

    remove(path);
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_cop_aggression_startup(store) && rr95_cop_aggression_choice() == RR_COP_AGGRESSION_NORMAL);
    CHECK(rr_settings_close(store) == RR_OK);
    CHECK(file_has(path, "[Race]") && file_has(path, "cop_aggression = normal"));

    const char *const words[] = {"calm", "normal", "mean"};
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_cop_aggression_startup(store));
    for (int choice = RR_COP_AGGRESSION_COUNT - 1; choice >= 0; --choice) {
        CHECK(rr95_cop_aggression_select((RRCopAggression)choice));
        CHECK(rr95_cop_aggression_choice() == (RRCopAggression)choice);
        char line[64];
        snprintf(line, sizeof line, "cop_aggression = %s", words[choice]);
        CHECK(file_has(path, line));
    }
    CHECK(!rr95_cop_aggression_select(RR_COP_AGGRESSION_COUNT));
    CHECK(!rr95_cop_aggression_select((RRCopAggression)-1));
    CHECK(rr95_cop_aggression_choice() == RR_COP_AGGRESSION_CALM);
    CHECK(rr95_cop_aggression_select(RR_COP_AGGRESSION_MEAN));
    CHECK(rr_settings_close(store) == RR_OK);
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_cop_aggression_startup(store) && rr95_cop_aggression_choice() == RR_COP_AGGRESSION_MEAN);
    for (uint32_t value = 0; value < 4; ++value) {
        set_number(store, value);
        CHECK(rr95_cop_aggression_startup(store));
        CHECK(rr95_cop_aggression_choice() == (value < 3 ? (RRCopAggression)value : RR_COP_AGGRESSION_NORMAL));
    }
    CHECK(rr_settings_close(store) == RR_OK);

    const char *const files[][2] = {
        {"[Race]\ncop_aggression = mean ; keep this note\n", "mean"},
        {"[Race]\ncop_aggression = CALM\n", "calm"},
        {"[Race]\ncop_aggression = normal\n", "normal"},
        {"[Race]\ncop_aggression = furious\n", NULL},
        {"[Race]\n; no cop aggression yet\n", "normal"},
        {"[Race]\ncop_aggression = Mean    ; calm, normal, mean\n", "mean"},
    };
    for (unsigned i = 0; i < sizeof files / sizeof files[0]; ++i) {
        write_text(path, files[i][0]);
        CHECK(rr_settings_open(path, &store) == RR_OK);
        CHECK(rr95_cop_aggression_startup(store));
        RRCopAggression expected = !files[i][1] || !strcmp(files[i][1], "normal") ? RR_COP_AGGRESSION_NORMAL
                                 : !strcmp(files[i][1], "calm") ? RR_COP_AGGRESSION_CALM : RR_COP_AGGRESSION_MEAN;
        CHECK(rr95_cop_aggression_choice() == expected);
        CHECK(rr_settings_close(store) == RR_OK);
        if (i == 0) CHECK(file_has(path, "; keep this note"));
        if (i == 4) CHECK(file_has(path, "cop_aggression = normal"));
    }
    remove(path);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "cop-aggression-test.ini";
    test_numbers();
    if (argc > 2) test_stock_paths(argv[2]);
    else puts("Cop aggression: no compiler views given, stock path check skipped.");
    test_text();
    test_settings(path);
    remove(path);
    puts("Cop aggression: Calm, Normal and Mean numbers, Normal and network races stock, the three hooks, menu text and settings checked.");
    return failures ? 1 : 0;
}
