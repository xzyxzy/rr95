#include "../src/features/grudges.h"
#include "../src/features/klub_grudge.h"
#include "../src/settings/feature_flags.h"
#include "../src/settings/settings_schema.h"
#include "MENUINPUT.H"
#include "RACERSPEC.H"
#include "RECORDS.H"
#include "rider_aggression_stubs.h"

#include <stdio.h>
#include <string.h>

BYTE g_abLocalPlayer[32];
struct Racer *g_pPlayerRacer;
extern MenuControl g_schmoozeControls[2];
static int failures, checks;

#define CHECK(x) do { ++checks; if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
char __fastcall GetRacerResponse(BYTE opponent);
char __fastcall CharacterToRacerIndex(char character);
void __fastcall DrawControlHelpText(MenuControl *control) { (void)control; }
DWORD OnKlubSchmooze(void) { return 0; }
DWORD OnChatLeave(void) { return 0; }

#if defined(_WIN64)
#include "../src/compat/racer_data_native.h"
static struct RacerSpec *spec(int racer) { return &rr95_racer_specs[racer]; }
static void clear_specs(void) { memset(rr95_racer_specs, 0, RACER_SPEC_COUNT * sizeof *rr95_racer_specs); }
#else
BYTE g_abBikeSpecDataTable[RACER_SPEC_COUNT * RACER_SPEC_BYTES];
static struct RacerSpec *spec(int racer) { return (struct RacerSpec *)g_abBikeSpecDataTable + racer; }
static void clear_specs(void) { memset(g_abBikeSpecDataTable, 0, sizeof g_abBikeSpecDataTable); }
#endif

static void stage(void)
{
    clear_specs();
    for (int racer = 0; racer < RACER_SPEC_COUNT; ++racer) spec(racer)->bBikerId = (signed char)racer;
}

static void set_score(int character, int player, int word0, int word1, int word2)
{
    int *row = spec(CharacterToRacerIndex((char)character))->aanAttitude[(int)CharacterToRacerIndex((char)player)];
    row[0] = word0;
    row[1] = word1;
    row[2] = word2;
}

static bool select_sheet(RRSettings *settings, bool value)
{
    return rr_feature_flag_save(settings, "RR95GrudgeSheet", value) && rr95_grudges_startup(settings);
}

static bool stored(RRSettings *settings, uint8_t expected)
{
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(settings, RR_SCHEMA_KEY, false, &key) != RR_OK) return false;
    RRSettingType type;
    uint8_t value = 0xff;
    size_t size = 1;
    RRStatus status = rr_settings_get(key, "RR95GrudgeSheet", &type, &value, &size);
    rr_settings_close_key(key);
    return status == RR_OK && type == RR_SETTING_BINARY && size == 1 && value == expected;
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "grudges-test.ini";
    remove(path);
    RRSettings *settings = NULL;
    CHECK(rr_settings_open(path, &settings) == RR_OK);
    CHECK(rr95_klub_grudge_startup(settings) && rr95_klub_grudge_enabled());
    CHECK(rr95_grudges_startup(settings));
    CHECK(rr95_grudges_enabled() && stored(settings, 1));

    static struct Rider rider;
    static struct Racer racer;
    racer.pRider = &rider;
    static const int places[] = {-1, 0, 1, 2, 3, 4, 9, 15};
    static const int scores[] = {-1048576, -20000, -1, 0, 1, 2999, 3000, 5999, 6000, 7376, 8999, 9000,
                                 12000, 15000, 15999, 16000, 20000, 23999, 24000, 31999, 32000, 40000,
                                 63999, 64000, 173512, 1048576, 2097152, 3145728};
    int agreed = 0;
    for (int player = 1; player <= 8; ++player) {
        g_abLocalPlayer[PLAYER_CHARACTER] = (BYTE)player;
        for (int level = 0; level < 5; ++level) {
            g_abLocalPlayer[PLAYER_LEVEL] = (BYTE)level;
            for (size_t p = 0; p <= sizeof places / sizeof places[0]; ++p) {
                g_pPlayerRacer = p < sizeof places / sizeof places[0] ? &racer : NULL;
                if (g_pPlayerRacer) rider.nPlace = places[p];
                int place = g_pPlayerRacer ? places[p] : 15;
                CHECK(rr95_grudge_place() == place);
                for (int opponent = 0; opponent < 8; ++opponent) {
                    int character = opponent + 1;
                    for (size_t s = 0; s < sizeof scores / sizeof scores[0]; ++s) {
                        int score = scores[s];
                        stage();
                        set_score(character, player, 1000, score / 2 + 1000, score - score / 2);
                        int marks = rr95_grudge_marks(rr95_grudge_score(character), level, place);
                        CHECK(rr95_grudge_score(character) == score);
                        CHECK(marks >= 0 && marks <= RR95_GRUDGE_MARKS);
                        char game = GetRacerResponse((BYTE)opponent);
                        CHECK(rr95_grudge_mood(marks) == game);
                        agreed += rr95_grudge_mood(marks) == game;
                    }
                }
            }
        }
    }

    for (int level = 0; level < 5; ++level)
        for (size_t p = 0; p < sizeof places / sizeof places[0]; ++p) {
            int last = 0;
            for (int score = -40000; score <= 120000; score += 250) {
                int marks = rr95_grudge_marks(score, level, places[p]);
                CHECK(marks >= last);
                last = marks;
            }
            CHECK(rr95_grudge_marks(-1048576, level, places[p]) == 0);
            CHECK(rr95_grudge_marks(3145728, level, places[p]) == RR95_GRUDGE_MARKS);
        }
    CHECK(rr95_grudge_bound(1000, 0, 15) == 16000 && rr95_grudge_bound(2000, 0, 15) == 32000);
    CHECK(rr95_grudge_bound(1000, 4, 0) == 6000 && rr95_grudge_bound(2000, 4, 0) == 12000);
    CHECK(rr95_grudge_marks(7376, 4, 0) == 2 && rr95_grudge_mood(2) == 'N');
    CHECK(rr95_grudge_marks(7376, 4, 15) == 1 && rr95_grudge_mood(1) == 'F');
    CHECK(rr95_grudge_marks(173512, 4, 0) == 5 && rr95_grudge_marks(1130, 4, 0) == 0);

    g_pPlayerRacer = NULL;
    g_abLocalPlayer[PLAYER_LEVEL] = 4;
    g_abLocalPlayer[PLAYER_CHARACTER] = 2;
    stage();
    static const int retail[9] = {0, 7376, 0, 43572, 1130, 21528, 20988, 15340, 173512};
    for (int character = 1; character <= 8; ++character) set_score(character, 2, 0, 0, retail[character]);
    set_score(1, 2, 13824, 0, 21200);
    set_score(8, 2, 0, 72448, 101064);
    RRGrudge rows[RR95_GRUDGE_RIDERS];
    memset(rows, 0xff, sizeof rows);
    int count = rr95_grudges_read(rows, RR95_GRUDGE_RIDERS);
    static const int expected_characters[7] = {8, 3, 5, 6, 7, 1, 4};
    static const int expected_marks[7] = {5, 5, 4, 4, 3, 1, 0};
    CHECK(count == 7);
    for (int i = 0; i < 7 && i < count; ++i) {
        CHECK(rows[i].character == expected_characters[i]);
        CHECK(rows[i].score == retail[expected_characters[i]]);
        CHECK(rows[i].marks == expected_marks[i]);
    }
    CHECK(rr95_grudges_read(rows, 3) == 3 && rows[0].character == 8 && rows[2].character == 5);
    set_score(1, 2, 0, 0, 20988);
    set_score(7, 2, 0, 0, 21528);
    count = rr95_grudges_read(rows, RR95_GRUDGE_RIDERS);
    static const int tied[7] = {8, 3, 5, 7, 1, 6, 4};
    for (int i = 0; i < 7 && i < count; ++i) CHECK(rows[i].character == tied[i]);
    int sorted_sets = 0;
    for (int set = 0; set < 400; ++set) {
        g_abLocalPlayer[PLAYER_CHARACTER] = (BYTE)(set % 8 + 1);
        g_abLocalPlayer[PLAYER_LEVEL] = (BYTE)(set % 5);
        stage();
        uint32_t seed = (uint32_t)set * 2654435761u + 12345u;
        for (int character = 1; character <= 8; ++character) {
            seed = seed * 1103515245u + 12345u;
            int score = (int)(seed >> 8) % 90000 - 10000;
            if (set % 3 == 0) score = (score / 9000) * 9000;
            set_score(character, set % 8 + 1, 0, score, 0);
        }
        count = rr95_grudges_read(rows, RR95_GRUDGE_RIDERS);
        CHECK(count == 7);
        bool ordered = true;
        for (int i = 0; i < count; ++i) {
            CHECK(rows[i].score == rr95_grudge_score(rows[i].character));
            CHECK(rr95_grudge_mood(rows[i].marks) == GetRacerResponse((BYTE)(rows[i].character - 1)));
            if (i && (rows[i - 1].marks < rows[i].marks ||
                      (rows[i - 1].marks == rows[i].marks && rows[i - 1].score < rows[i].score) ||
                      (rows[i - 1].marks == rows[i].marks && rows[i - 1].score == rows[i].score &&
                       rows[i - 1].character > rows[i].character)))
                ordered = false;
        }
        CHECK(ordered);
        sorted_sets += ordered;
    }
    g_abLocalPlayer[PLAYER_CHARACTER] = 2;
    g_abLocalPlayer[PLAYER_LEVEL] = 4;
    spec(CharacterToRacerIndex(2))->bBikerId = 12;
    CHECK(rr95_grudge_score(1) == 0);

    CHECK(select_sheet(settings, false) && !rr95_grudges_enabled() && stored(settings, 0));
    HANDLE locked = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(locked != INVALID_HANDLE_VALUE);
    CHECK(!select_sheet(settings, true) && !rr95_grudges_enabled());
    CloseHandle(locked);
    CHECK(rr_settings_close(settings) == RR_OK);
    CHECK(rr_settings_open(path, &settings) == RR_OK && rr95_grudges_startup(settings));
    CHECK(!rr95_grudges_enabled());
    CHECK(select_sheet(settings, true));
    CHECK(rr_settings_close(settings) == RR_OK);
    CHECK(rr_settings_open(path, &settings) == RR_OK && rr95_grudges_startup(settings));
    CHECK(rr95_grudges_enabled());
    CHECK(rr_settings_close(settings) == RR_OK);
    remove(path);
    printf("Grudge sheet scale agreed with the Klub's own reply %d times, %d shuffled sheets in order; %d checks, %d failed.\n",
           agreed, sorted_sets, checks, failures);
    return failures ? 1 : 0;
}
