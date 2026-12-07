#include "../src/features/achievements.h"
#include "../src/settings/feature_flags.h"
#include "../src/settings/settings_schema.h"

#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
void shim_log(const char *format, ...) { (void)format; }

static char folder[MAX_PATH], file[MAX_PATH + 32];

static void write_bytes(const char *path, const void *data, size_t size)
{
    FILE *out = fopen(path, "wb");
    CHECK(out != NULL);
    if (!out) return;
    if (size) fwrite(data, 1, size, out);
    fclose(out);
}

static void write_text(const char *path, const char *text) { write_bytes(path, text, strlen(text)); }

static char *read_all(const char *path, size_t *size)
{
    FILE *in = fopen(path, "rb");
    if (!in) return NULL;
    fseek(in, 0, SEEK_END);
    long length = ftell(in);
    fseek(in, 0, SEEK_SET);
    char *text = malloc((size_t)length + 1);
    if (text) text[fread(text, 1, (size_t)length, in)] = 0;
    fclose(in);
    if (size) *size = (size_t)length;
    return text;
}

static bool has(const char *path, const char *needle)
{
    char *text = read_all(path, NULL);
    bool found = text && strstr(text, needle);
    free(text);
    return found;
}

static bool exists(const char *path) { return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES; }

static void clean(void)
{
    char path[MAX_PATH + 40];
    remove(file);
    snprintf(path, sizeof path, "%s.tmp", file);
    remove(path);
    snprintf(path, sizeof path, "%s.bad", file);
    remove(path);
    for (int n = 2; n < 6; ++n) {
        snprintf(path, sizeof path, "%s.bad%d", file, n);
        remove(path);
    }
}

static void fresh(void)
{
    clean();
    rr_ach_reset();
    rr_ach_set_switch(RR_ACH_ON);
    CHECK(rr_ach_open(file));
}

static RRRaceFacts race(int mode, int course, int level)
{
    RRRaceFacts facts = {.mode = mode, .course = course, .level = level, .character = 3, .riders = 14,
                         .cop_frequency = 0, .cop_aggression = 1, .rider_aggression = 1};
    return facts;
}

static void run(RRRaceFacts facts, int outcome, int place)
{
    rr_ach_race_begin(&facts);
    rr_ach_race_end(outcome, place);
}

static int drain(int *ids, int limit)
{
    int count = 0;
    RRAchievementToast toast;
    for (uint64_t t = 1000000; rr_ach_queue_length() && t < 2000000; t += 50) {
        if (rr_ach_toast(t, false, &toast) && count < limit && (count == 0 || ids[count - 1] != toast.id))
            ids[count++] = toast.id;
    }
    return count;
}

static void test_table(void)
{
    static const char *const ids[RR_ACH_COUNT] = {"city_master", "peninsula_master", "napa_master", "crowd_control",
        "sierra_master", "pacific_coast_master", "thrash_champion", "most_wanted", "big_game_champion",
        "every_face_on_the_podium", "road_rash_legend"};
    CHECK(RR_ACH_COUNT == 11);
    for (int i = 0; i < RR_ACH_COUNT; ++i) {
        CHECK(!strcmp(rr_achievement_defs[i].id, ids[i]));
        CHECK(rr_ach_find(ids[i]) == i);
        CHECK(rr_achievement_defs[i].name[0] && rr_achievement_defs[i].line[0] && rr_achievement_defs[i].detail[0]);
        for (int k = 0; k < i; ++k) CHECK(strcmp(rr_achievement_defs[k].id, ids[i]));
    }
    CHECK(!strcmp(rr_achievement_defs[0].name, "City Master") && rr_achievement_defs[0].course == 1);
    CHECK(rr_achievement_defs[1].course == 3 && rr_achievement_defs[2].course == 4);
    CHECK(rr_achievement_defs[4].course == 2 && rr_achievement_defs[5].course == 5);
    CHECK(rr_ach_find("no_such") < 0 && rr_ach_find(NULL) < 0);
}

static void test_course_masters(void)
{
    fresh();
    for (int level = 0; level < 4; ++level) {
        run(race(1, 1, level), 2, 2);
        CHECK(rr_ach_streak(1) == level + 1);
    }
    CHECK(!rr_ach_unlocked(RR_ACH_CITY_MASTER));
    int target = 0;
    CHECK(rr_ach_progress(RR_ACH_CITY_MASTER, &target) == 4 && target == 5);
    run(race(1, 1, 4), 2, 1);
    CHECK(rr_ach_unlocked(RR_ACH_CITY_MASTER) && rr_ach_streak(1) == 0);
    CHECK(rr_ach_unlocked_count() == 1);

    fresh();
    run(race(1, 3, 0), 2, 0);
    run(race(1, 3, 1), 2, 0);
    run(race(1, 1, 0), 3, 5);
    run(race(1, 3, 2), 2, 0);
    CHECK(rr_ach_streak(3) == 3 && rr_ach_streak(1) == 0);
    run(race(1, 3, 3), 3, 3);
    CHECK(rr_ach_streak(3) == 0);
    run(race(1, 3, 1), 2, 0);
    CHECK(rr_ach_streak(3) == 0);
    run(race(1, 3, 0), 2, 0);
    CHECK(rr_ach_streak(3) == 1);
    run(race(1, 3, 2), 2, 0);
    CHECK(rr_ach_streak(3) == 0);
    for (int level = 0; level < 5; ++level) run(race(1, 3, level), level == 2 ? 4 : 2, 0);
    CHECK(!rr_ach_unlocked(RR_ACH_PENINSULA_MASTER));

    fresh();
    run(race(1, 4, 0), 2, 0);
    run(race(1, 4, 1), 2, 0);
    rr_ach_mode_change(2);
    CHECK(rr_ach_streak(4) == 0);
    run(race(1, 4, 0), 2, 0);
    rr_ach_mode_change(1);
    CHECK(rr_ach_streak(4) == 1);
    run(race(2, 4, 1), 2, 0);
    CHECK(rr_ach_streak(4) == 1);
    RRRaceFacts cheated = race(1, 4, 1);
    cheated.cheats = true;
    run(cheated, 2, 0);
    CHECK(rr_ach_streak(4) == 0);
    for (int level = 0; level < 5; ++level) run(race(1, 4, level), 2, 0);
    CHECK(rr_ach_unlocked(RR_ACH_NAPA_MASTER));
    for (int level = 0; level < 5; ++level) run(race(1, 2, level), 2, 0);
    for (int level = 0; level < 5; ++level) run(race(1, 5, level), 2, 2);
    CHECK(rr_ach_unlocked(RR_ACH_SIERRA_MASTER) && rr_ach_unlocked(RR_ACH_PACIFIC_COAST_MASTER));
    run(race(1, 9, 0), 2, 0);
    CHECK(rr_ach_unlocked_count() == 3);
    rr_ach_race_end(2, 0);
    CHECK(rr_ach_unlocked_count() == 3);
}

static void test_crowd_and_wanted(void)
{
    fresh();
    RRRaceFacts facts = race(1, 1, 0);
    facts.riders = 249;
    run(facts, 2, 0);
    CHECK(!rr_ach_unlocked(RR_ACH_CROWD_CONTROL));
    facts.riders = 250;
    run(facts, 2, 1);
    run(facts, 3, 0);
    CHECK(!rr_ach_unlocked(RR_ACH_CROWD_CONTROL));
    facts.network = true;
    run(facts, 2, 0);
    CHECK(!rr_ach_unlocked(RR_ACH_CROWD_CONTROL));
    facts.network = false;
    facts.mode = 2;
    run(facts, 2, 0);
    CHECK(rr_ach_unlocked(RR_ACH_CROWD_CONTROL));
    facts.riders = -1;
    fresh();
    run(facts, 2, 0);
    CHECK(!rr_ach_unlocked(RR_ACH_CROWD_CONTROL));

    fresh();
    RRRaceFacts wanted = race(2, 2, 4);
    wanted.cop_frequency = 2;
    wanted.cop_aggression = 2;
    wanted.rider_aggression = 2;
    RRRaceFacts other = wanted;
    other.level = 3;
    run(other, 2, 0);
    other = wanted;
    other.cop_frequency = 1;
    run(other, 2, 0);
    other = wanted;
    other.cop_aggression = 1;
    run(other, 2, 0);
    other = wanted;
    other.rider_aggression = 3;
    run(other, 2, 0);
    run(wanted, 2, 1);
    CHECK(!rr_ach_unlocked(RR_ACH_MOST_WANTED));
    run(wanted, 2, 0);
    CHECK(rr_ach_unlocked(RR_ACH_MOST_WANTED) && rr_ach_unlocked_count() == 1);
}

static void test_big_game(void)
{
    fresh();
    rr_ach_game_beaten(1, 4, false, false, false);
    CHECK(!rr_ach_unlocked(RR_ACH_BIG_GAME_CHAMPION) && !rr_ach_champions());
    rr_ach_game_beaten(2, 4, true, false, false);
    rr_ach_game_beaten(2, 4, false, true, false);
    rr_ach_game_beaten(2, 4, false, false, true);
    CHECK(!rr_ach_unlocked(RR_ACH_BIG_GAME_CHAMPION));
    rr_ach_game_beaten(2, 4, false, false, false);
    CHECK(rr_ach_unlocked(RR_ACH_BIG_GAME_CHAMPION) && rr_ach_champions() == 1u << 4);
    int target = 0;
    CHECK(rr_ach_progress(RR_ACH_EVERY_FACE, &target) == 1 && target == 8);
    rr_ach_game_beaten(2, 4, false, false, false);
    rr_ach_game_beaten(2, 0, false, false, false);
    rr_ach_game_beaten(2, 9, false, false, false);
    CHECK(rr_ach_progress(RR_ACH_EVERY_FACE, NULL) == 1);
    for (int c = 1; c <= 8; ++c)
        if (c != 6) rr_ach_game_beaten(2, c, false, false, false);
    CHECK(rr_ach_progress(RR_ACH_EVERY_FACE, NULL) == 7 && !rr_ach_unlocked(RR_ACH_EVERY_FACE));
    rr_ach_game_beaten(2, 6, false, false, false);
    CHECK(rr_ach_unlocked(RR_ACH_EVERY_FACE) && rr_ach_progress(RR_ACH_EVERY_FACE, NULL) == 8);
    rr_ach_reset();
    CHECK(rr_ach_open(file));
    CHECK(rr_ach_champions() == 0x1feu && rr_ach_unlocked(RR_ACH_EVERY_FACE));
}

static void test_cascades_and_order(void)
{
    fresh();
    int ids[16];
    CHECK(rr_ach_force("city_master") && rr_ach_force("peninsula_master") && rr_ach_force("napa_master"));
    CHECK(rr_ach_force("sierra_master"));
    int target = 0;
    CHECK(rr_ach_progress(RR_ACH_THRASH_CHAMPION, &target) == 4 && target == 5);
    drain(ids, 16);
    for (int level = 0; level < 5; ++level) run(race(1, 5, level), 2, 0);
    CHECK(rr_ach_unlocked(RR_ACH_THRASH_CHAMPION));
    CHECK(drain(ids, 16) == 2 && ids[0] == RR_ACH_PACIFIC_COAST_MASTER && ids[1] == RR_ACH_THRASH_CHAMPION);
    CHECK(rr_ach_force("crowd_control") && rr_ach_force("most_wanted") && rr_ach_force("big_game_champion"));
    CHECK(rr_ach_progress(RR_ACH_LEGEND, &target) == 9 && target == 10 && !rr_ach_unlocked(RR_ACH_LEGEND));
    drain(ids, 16);
    static const char *const champions[] = {"champion1", "champion2", "champion3", "champion:4", "champion5",
                                            "champion6", "champion7", "champion8"};
    for (int c = 0; c < 8; ++c) CHECK(rr_ach_force(champions[c]));
    CHECK(rr_ach_unlocked(RR_ACH_EVERY_FACE) && rr_ach_unlocked(RR_ACH_LEGEND) && rr_ach_unlocked_count() == 11);
    CHECK(drain(ids, 16) == 2 && ids[0] == RR_ACH_EVERY_FACE && ids[1] == RR_ACH_LEGEND);
    CHECK(!rr_ach_force("champion9") && !rr_ach_force("no_such") && !rr_ach_force(NULL));
    CHECK(rr_ach_progress(RR_ACH_LEGEND, NULL) == 10);
}

static void test_guards(void)
{
    fresh();
    RRRaceFacts facts = race(1, 1, 0);
    CHECK(rr_ach_counts(&facts));
    facts.demo = true;
    CHECK(!rr_ach_counts(&facts));
    facts = race(1, 1, 0);
    facts.cheats = true;
    CHECK(!rr_ach_counts(&facts));
    facts = race(1, 1, 0);
    facts.network = true;
    CHECK(!rr_ach_counts(&facts));
    facts = race(3, 1, 0);
    CHECK(!rr_ach_counts(&facts));
    facts = race(0, 1, 0);
    CHECK(!rr_ach_counts(&facts));
    CHECK(!rr_ach_counts(NULL));
    facts = race(2, 1, 0);
    rr_ach_set_test(false, true);
    CHECK(!rr_ach_counts(&facts));
    facts.riders = 250;
    run(facts, 2, 0);
    CHECK(!rr_ach_unlocked(RR_ACH_CROWD_CONTROL));
    rr_ach_set_test(true, true);
    CHECK(rr_ach_counts(&facts));
    run(facts, 2, 0);
    CHECK(rr_ach_unlocked(RR_ACH_CROWD_CONTROL));
    rr_ach_set_test(false, false);
    facts.network = true;
    rr_ach_set_test(true, true);
    CHECK(!rr_ach_counts(&facts));
    rr_ach_set_test(false, false);

    fresh();
    facts = race(RR_ACH_MODE_BIG_GAME, 1, RR_ACH_LAST_LEVEL);
    facts.riders = 250;
    rr_ach_race_begin(&facts);
    rr_ach_race_cheated();
    rr_ach_race_end(2, 0);
    rr_ach_game_beaten(facts.mode, facts.character, false, false, false);
    CHECK(!rr_ach_unlocked_count() && !rr_ach_champions() && !exists(file));
    run(facts, 2, 0);
    rr_ach_game_beaten(facts.mode, facts.character, false, false, false);
    CHECK(rr_ach_unlocked(RR_ACH_CROWD_CONTROL) && rr_ach_unlocked(RR_ACH_BIG_GAME_CHAMPION));
}

static void test_switch(void)
{
    fresh();
    rr_ach_set_switch(RR_ACH_QUIET);
    RRRaceFacts facts = race(1, 1, 0);
    facts.riders = 250;
    run(facts, 2, 0);
    CHECK(rr_ach_unlocked(RR_ACH_CROWD_CONTROL) && rr_ach_queue_length() == 0);
    CHECK(has(file, "crowd_control = "));
    RRAchievementToast toast;
    CHECK(!rr_ach_toast(5000, false, &toast));

    fresh();
    rr_ach_set_switch(RR_ACH_OFF);
    run(facts, 2, 0);
    for (int level = 0; level < 5; ++level) run(race(1, 1, level), 2, 0);
    rr_ach_game_beaten(2, 1, false, false, false);
    CHECK(rr_ach_unlocked_count() == 0 && rr_ach_streak(1) == 0 && !rr_ach_champions() && !exists(file));

    fresh();
    rr_ach_force("crowd_control");
    rr_ach_force("most_wanted");
    CHECK(rr_ach_queue_length() == 2);
    rr_ach_set_switch(RR_ACH_QUIET);
    CHECK(rr_ach_queue_length() == 0);
    rr_ach_set_switch((RRAchievementSwitch)7);
    CHECK(rr_ach_switch() == RR_ACH_ON);

    char ini[MAX_PATH + 32];
    snprintf(ini, sizeof ini, "%s\\switch.ini", folder);
    remove(ini);
    RRSettings *settings = NULL;
    CHECK(rr_settings_open(ini, &settings) == RR_OK);
    CHECK(rr95_achievements_startup(settings, ini, NULL));
    CHECK(rr_ach_switch() == RR_ACH_ON);
    char expected[MAX_PATH + 40];
    snprintf(expected, sizeof expected, "%s\\achievements.ini", folder);
    CHECK(!strcmp(rr_ach_path(), expected));
    CHECK(rr95_achievements_select(RR_ACH_QUIET) && rr_ach_switch() == RR_ACH_QUIET);
    CHECK(has(ini, "achievements = quiet"));
    rr_settings_close(settings);
    settings = NULL;
    CHECK(rr_settings_open(ini, &settings) == RR_OK);
    rr_ach_set_switch(RR_ACH_ON);
    CHECK(rr95_achievements_startup(settings, ini, file));
    CHECK(rr_ach_switch() == RR_ACH_QUIET && !strcmp(rr_ach_path(), file));
    CHECK(rr95_achievements_select(RR_ACH_OFF) && has(ini, "achievements = off"));
    CHECK(!rr95_achievements_select((RRAchievementSwitch)5));
    rr_settings_close(settings);
    rr95_achievements_shutdown();
    CHECK(!rr95_achievements_select(RR_ACH_ON));
    write_text(ini, "[Features]\nachievements = loud\n");
    settings = NULL;
    CHECK(rr_settings_open(ini, &settings) == RR_OK);
    CHECK(rr95_achievements_startup(settings, ini, file) && rr_ach_switch() == RR_ACH_ON);
    rr_settings_close(settings);
    rr95_achievements_shutdown();
    remove(ini);
    rr_ach_set_switch(RR_ACH_ON);
}

static void test_persistence(void)
{
    fresh();
    rr_ach_force("napa_master");
    rr_ach_force("most_wanted");
    rr_ach_force("champion2");
    rr_ach_force("champion7");
    char date[24];
    snprintf(date, sizeof date, "%s", rr_ach_date(RR_ACH_NAPA_MASTER));
    CHECK(strlen(date) == 16 && date[4] == '-' && date[7] == '-' && date[10] == ' ' && date[13] == ':');
    CHECK(has(file, "[Achievements]") && has(file, "napa_master = ") && has(file, "champions = 2, 7"));
    rr_ach_reset();
    CHECK(rr_ach_open(file));
    CHECK(rr_ach_unlocked(RR_ACH_NAPA_MASTER) && rr_ach_unlocked(RR_ACH_MOST_WANTED) && rr_ach_unlocked_count() == 2);
    CHECK(!strcmp(rr_ach_date(RR_ACH_NAPA_MASTER), date) && rr_ach_champions() == (1u << 2 | 1u << 7));
    CHECK(!strcmp(rr_ach_date(RR_ACH_CITY_MASTER), ""));

    clean();
    write_text(file, "; written by a newer rr95\r\n[Achievements]\r\nversion = 2\r\ncity_master = 2026-11-25 21:14\r\n"
               "lap_of_honor = 2027-01-02 10:00\r\nmost_wanted = yes\r\ncrowd_control = no\r\n"
               "[Big Game]\r\nchampions = 1, 3, 12, junk\r\nfastest_lap = 99\r\n[Hall Of Fame]\r\nbest = 1:23\r\n");
    rr_ach_reset();
    CHECK(rr_ach_open(file) && !rr_ach_file_was_bad());
    CHECK(rr_ach_unlocked_count() == 2 && rr_ach_unlocked(RR_ACH_CITY_MASTER) && rr_ach_unlocked(RR_ACH_MOST_WANTED));
    CHECK(!rr_ach_unlocked(RR_ACH_CROWD_CONTROL) && !strcmp(rr_ach_date(RR_ACH_MOST_WANTED), ""));
    CHECK(rr_ach_champions() == (1u << 1 | 1u << 3) && rr_ach_extra_count() == 4);
    int target = 0;
    CHECK(rr_ach_progress(RR_ACH_LEGEND, &target) == 2 && target == 10);
    rr_ach_force("sierra_master");
    CHECK(has(file, "lap_of_honor = 2027-01-02 10:00") && has(file, "fastest_lap = 99"));
    CHECK(has(file, "[Hall Of Fame]") && has(file, "best = 1:23") && has(file, "most_wanted = yes"));
    CHECK(has(file, "city_master = 2026-11-25 21:14"));
    rr_ach_reset();
    CHECK(rr_ach_open(file) && rr_ach_unlocked_count() == 3 && rr_ach_extra_count() == 4);
    CHECK(has(file, "lap_of_honor") && !exists("achievements.ini.bad"));
    char bad[MAX_PATH + 40];
    snprintf(bad, sizeof bad, "%s.bad", file);
    CHECK(!exists(bad));
}

static void expect_bad(const char *label, const void *data, size_t size)
{
    clean();
    write_bytes(file, data, size);
    rr_ach_reset();
    rr_ach_open(file);
    if (!rr_ach_file_was_bad()) fprintf(stderr, "not treated as bad: %s\n", label);
    CHECK(rr_ach_file_was_bad() && rr_ach_unlocked_count() == 0);
    char bad[MAX_PATH + 40];
    snprintf(bad, sizeof bad, "%s.bad", file);
    size_t before = 0;
    char *original = read_all(file, &before);
    CHECK(original && before == size);
    rr_ach_force("crowd_control");
    size_t kept = 0;
    char *copy = read_all(bad, &kept);
    CHECK(copy && kept == size && !memcmp(copy, data, size));
    CHECK(has(file, "crowd_control = "));
    free(original);
    free(copy);
}

static void test_robustness(void)
{
    clean();
    write_bytes(file, "", 0);
    rr_ach_reset();
    CHECK(rr_ach_open(file) && !rr_ach_file_was_bad() && rr_ach_unlocked_count() == 0);
    rr_ach_force("napa_master");
    char bad[MAX_PATH + 40], bad2[MAX_PATH + 40];
    snprintf(bad, sizeof bad, "%s.bad", file);
    snprintf(bad2, sizeof bad2, "%s.bad2", file);
    CHECK(!exists(bad) && has(file, "napa_master"));

    clean();
    write_text(file, "  \r\n\r\n");
    rr_ach_reset();
    CHECK(rr_ach_open(file) && !rr_ach_file_was_bad());

    const char *full = "; rr95 achievements\n[Achievements]\nversion = 1\ncity_master = 2026-11-25 21:14\n"
                       "napa_master = 2026-11-25 21:40\n[Big Game]\nchampions = 1, 2\n";
    for (size_t cut = 0; cut <= strlen(full); ++cut) {
        clean();
        write_bytes(file, full, cut);
        rr_ach_reset();
        rr_ach_open(file);
        if (!rr_ach_file_was_bad()) {
            CHECK(rr_ach_unlocked_count() <= 2 && (rr_ach_champions() & ~0x6u) == 0);
        }
    }
    clean();
    write_bytes(file, full, strlen(full) - 3);
    rr_ach_reset();
    CHECK(rr_ach_open(file) && rr_ach_unlocked_count() == 2 && rr_ach_champions() == 0x2u);
    write_bytes(file, full, 63);
    rr_ach_reset();
    CHECK(rr_ach_open(file) && rr_ach_unlocked(RR_ACH_CITY_MASTER) && !strcmp(rr_ach_date(RR_ACH_CITY_MASTER), ""));

    expect_bad("truncated before any section", full, 14);
    expect_bad("garbage text", "this is not an ini file at all\nnope\n", 37);
    static const unsigned char binary[] = {0x89, 'P', 'N', 'G', 0, 0, 0, 13, 'I', 'H', 'D', 'R', 0xff, 0xfe, 7, 0};
    expect_bad("binary", binary, sizeof binary);
    char *line = malloc(RR_ACH_LINE_LIMIT + 64);
    if (line) {
        strcpy(line, "[Achievements]\ncity_master = ");
        size_t at = strlen(line);
        memset(line + at, 'x', RR_ACH_LINE_LIMIT + 10);
        line[at + RR_ACH_LINE_LIMIT + 10] = 0;
        expect_bad("overlong line", line, strlen(line));
        free(line);
    }
    char *huge = malloc(RR_ACH_FILE_LIMIT + 100);
    if (huge) {
        strcpy(huge, "[Achievements]\n");
        size_t at = strlen(huge);
        while (at + 20 < RR_ACH_FILE_LIMIT + 90) {
            memcpy(huge + at, "; padding padding\n", 18);
            at += 18;
        }
        expect_bad("oversized", huge, at);
        free(huge);
    }
    expect_bad("nul inside", "[Achievements]\ncity_master = 2026\0-11-25\n", 41);

    clean();
    write_text(file, "garbage one\n");
    write_text(bad, "earlier bad file\n");
    rr_ach_reset();
    rr_ach_open(file);
    CHECK(rr_ach_file_was_bad());
    rr_ach_force("most_wanted");
    CHECK(has(bad, "earlier bad file") && has(bad2, "garbage one") && has(file, "most_wanted = "));

    clean();
    CHECK(CreateDirectoryA(file, NULL));
    rr_ach_reset();
    CHECK(!rr_ach_open(file) && rr_ach_file_was_bad());
    rr_ach_force("most_wanted");
    CHECK(!exists(bad) && (GetFileAttributesA(file) & FILE_ATTRIBUTE_DIRECTORY));
    CHECK(RemoveDirectoryA(file));

    clean();
    write_text(file, "[Achievements]\r\n= nothing\r\n[broken\r\ncity_master\r\nnapa_master = maybe\r\n"
               "sierra_master = 2026-13-40\r\n[Big Game]\r\nchampions = -3, 0, 9, 5\r\n");
    rr_ach_reset();
    CHECK(rr_ach_open(file) && !rr_ach_file_was_bad());
    CHECK(rr_ach_unlocked(RR_ACH_NAPA_MASTER) && rr_ach_unlocked(RR_ACH_SIERRA_MASTER) && !rr_ach_unlocked(RR_ACH_CITY_MASTER));
    CHECK(!strcmp(rr_ach_date(RR_ACH_SIERRA_MASTER), "") && rr_ach_champions() == (1u << 3 | 1u << 5));
    clean();
}

static void test_toast_timing(void)
{
    fresh();
    RRAchievementToast toast;
    CHECK(!rr_ach_toast(0, false, &toast));
    rr_ach_force("crowd_control");
    CHECK(rr_ach_toast(1000, false, &toast) && toast.id == RR_ACH_CROWD_CONTROL && toast.opacity == 0);
    CHECK(toast.slide > 0.99f && toast.more == 0);
    uint64_t serial = toast.serial;
    CHECK(rr_ach_toast(1150, false, &toast) && toast.opacity > 100 && toast.opacity < 160 && toast.slide > 0 &&
          toast.slide < 0.5f);
    CHECK(rr_ach_toast(1300, false, &toast) && toast.opacity == 255 && toast.slide == 0);
    CHECK(rr_ach_toast(5299, false, &toast) && toast.opacity == 255);
    CHECK(rr_ach_toast(5600, false, &toast) && toast.opacity > 100 && toast.opacity < 160);
    CHECK(rr_ach_toast(5899, false, &toast) && toast.opacity <= 2 && toast.serial == serial);
    CHECK(!rr_ach_toast(5900, false, &toast) && rr_ach_queue_length() == 0);

    rr_ach_force("most_wanted");
    rr_ach_force("big_game_champion");
    rr_ach_force("napa_master");
    CHECK(rr_ach_queue_length() == 3);
    CHECK(!rr_ach_toast(6000, false, &toast));
    CHECK(rr_ach_toast(6300, false, &toast) && toast.id == RR_ACH_MOST_WANTED && toast.more == 2);
    CHECK(rr_ach_toast(7000, true, &toast) == false);
    CHECK(rr_ach_toast(20000, true, &toast) == false && rr_ach_queue_length() == 3);
    CHECK(rr_ach_toast(30000, false, &toast) && toast.id == RR_ACH_MOST_WANTED && toast.opacity == 0);
    CHECK(rr_ach_toast(34899, false, &toast) && toast.id == RR_ACH_MOST_WANTED);
    CHECK(!rr_ach_toast(34900, false, &toast));
    CHECK(!rr_ach_toast(35199, false, &toast));
    CHECK(rr_ach_toast(35200, false, &toast) && toast.id == RR_ACH_BIG_GAME_CHAMPION && toast.more == 0);
    CHECK(!rr_ach_toast(40100, false, &toast));
    CHECK(rr_ach_toast(40400, false, &toast) && toast.id == RR_ACH_NAPA_MASTER && toast.more == 0);
    CHECK(!rr_ach_toast(45300, false, &toast) && rr_ach_queue_length() == 0);
    for (int i = 0; i < 40; ++i) rr_ach_reset(), rr_ach_set_switch(RR_ACH_ON);
}

static void check_layout(int32_t x, int32_t y, uint32_t w, uint32_t h, int32_t dash_top)
{
    RRToastRect rect = rr_ach_toast_rect(x, y, w, h);
    CHECK(rr_ach_toast_inside(rect, x, y, w, h));
    double unit = (h < 1440 ? h : 1440) / 480.0;
    if (unit * 292 <= w) {
        CHECK(abs(rect.width - (int32_t)(268 * unit + 0.5)) <= 1 && abs(rect.height - (int32_t)(58 * unit + 0.5)) <= 1);
        CHECK(abs((x + (int32_t)w) - (rect.x + rect.width) - (int32_t)(12 * unit + 0.5)) <= 1);
    }
    CHECK(rect.y + rect.height < y + (int32_t)(h * 120 / 480));
    if (dash_top) CHECK(rect.y + rect.height < dash_top);
    CHECK(rect.x > x + (int32_t)w / 2);
}

static void test_layout(void)
{
    check_layout(0, 0, 640, 480, 374);
    check_layout(0, 0, 1280, 960, 748);
    check_layout(0, 0, 1920, 1080, 841);
    check_layout(240, 0, 1440, 1080, 841);
    check_layout(0, 60, 1280, 720, 621);
    check_layout(0, 0, 2560, 1080, 841);
    check_layout(0, 0, 320, 240, 187);
    check_layout(0, 0, 3840, 2160, 0);
    RRToastRect big = rr_ach_toast_rect(0, 0, 3840, 2160), cap = rr_ach_toast_rect(0, 0, 1920, 1440);
    CHECK(big.width == cap.width && big.height == cap.height && big.width == 804 && big.height == 174);
    RRToastRect small = rr_ach_toast_rect(0, 0, 640, 480);
    CHECK(small.width == 268 && small.height == 58 && small.x == 640 - 12 - 268 && small.y == 12);
    RRToastRect narrow = rr_ach_toast_rect(10, 0, 300, 960);
    CHECK(rr_ach_toast_inside(narrow, 10, 0, 300, 960) && narrow.width < 300);
    CHECK(!rr_ach_toast_inside((RRToastRect){0, 0, 0, 0}, 0, 0, 640, 480));
}

static char *read_view(const char *views, const char *name)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", views, name);
    return read_all(path, NULL);
}

static void test_views(const char *views)
{
    char *text = read_view(views, "RACERS.C");
    CHECK(text && strstr(text, "rr95_achievements_race_begin(); ResetForkCommandIndex();"));
    free(text);
    text = read_view(views, "RACESTART.C");
    CHECK(text && strstr(text, "rr95_achievements_race_end(); switch (g_nGameRaceState) {"));
    free(text);
    text = read_view(views, "MENUSCREENS.C");
    CHECK(text && strstr(text, "return rr95_achievements_game_beaten(MENU_SCREEN_END_CREDITS);"));
    free(text);
    text = read_view(views, "RESTROOM.C");
    CHECK(text && strstr(text, "rr95_achievements_mode(nMode); g_dwGameMode = nMode;"));
    free(text);
    text = read_view(views, "CHEATS.C");
    CHECK(text && strstr(text, "g_bKeyCommandsUnlocked = 1; rr_ach_race_cheated();"));
    free(text);
}

int main(int argc, char **argv)
{
    snprintf(folder, sizeof folder, "%s", argc > 1 ? argv[1] : "achievements-test");
    CreateDirectoryA(folder, NULL);
    snprintf(file, sizeof file, "%s\\achievements.ini", folder);
    test_table();
    test_course_masters();
    test_crowd_and_wanted();
    test_big_game();
    test_cascades_and_order();
    test_guards();
    test_switch();
    test_persistence();
    test_robustness();
    test_toast_timing();
    test_layout();
    if (argc > 2) test_views(argv[2]);
    else puts("Achievements: no compiler views given, hook check skipped.");
    clean();
    if (!failures) puts("Achievements: triggers, guards, switch, persistence, broken files, timing and layout checked.");
    return failures ? 1 : 0;
}
