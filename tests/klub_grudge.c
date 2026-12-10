#include "../src/features/klub_grudge.h"
#include "../src/compat/klub_grudge_bridge.h"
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
static int failures, help_draws;

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
char __fastcall GetRacerResponse(BYTE opponent);
char __fastcall CharacterToRacerIndex(char character);
void __fastcall DrawControlHelpText(MenuControl *control) { CHECK(control == g_schmoozeControls); ++help_draws; }
DWORD OnKlubSchmooze(void) { CHECK(false); return 0; }
DWORD OnChatLeave(void) { CHECK(false); return 0; }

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
    for (int racer = 0; racer < RACER_SPEC_COUNT; ++racer) {
        spec(racer)->bBikerId = (signed char)racer;
        for (int biker = 0; biker < RACER_SPEC_COUNT; ++biker) spec(racer)->aanAttitude[biker][1] = racer * 100 + biker;
    }
}

static void grudge(int record, int biker, int score)
{
    stage();
    spec(record)->aanAttitude[biker][1] = score;
}

static bool stored(RRSettings *settings, uint8_t expected)
{
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(settings, RR_SCHEMA_KEY, false, &key) != RR_OK) return false;
    RRSettingType type;
    uint8_t value = 0xff;
    size_t size = 1;
    RRStatus status = rr_settings_get(key, "RR95KlubGrudgeFix", &type, &value, &size);
    rr_settings_close_key(key);
    return status == RR_OK && type == RR_SETTING_BINARY && size == 1 && value == expected;
}

static RRSettings *settings;

static bool select_fix(bool value)
{
    return rr_feature_flag_save(settings, "RR95KlubGrudgeFix", value) && rr95_klub_grudge_startup(settings);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "klub-grudge-test.ini";
    remove(path);
    CHECK(rr_settings_open(path, &settings) == RR_OK);
    CHECK(rr95_klub_grudge_startup(settings));
    CHECK(rr95_klub_grudge_enabled() && stored(settings, 1));

    static const char racers[] = {8, 7, 2, 5, 4, 6, 3, 1};
    for (int character = 1; character <= 8; ++character) {
        int racer = racers[character - 1], row = racers[2];
        CHECK(CharacterToRacerIndex((char)character) == racer);
        g_abLocalPlayer[PLAYER_CHARACTER] = (BYTE)character;
        grudge(row, racer, 40000);
        CHECK(select_fix(true));
        help_draws = 0;
        CHECK(GetRacerResponse(2) == 'H' && help_draws == 1);
        CHECK(select_fix(false));
        CHECK(GetRacerResponse(2) == (racer == character ? 'H' : 'F') && help_draws == 2);
        grudge(row, character, 40000);
        CHECK(GetRacerResponse(2) == 'H');
        CHECK(select_fix(true));
        CHECK(GetRacerResponse(2) == (racer == character ? 'H' : 'F'));
    }
    g_abLocalPlayer[PLAYER_CHARACTER] = 2;
    for (int opponent = 0; opponent < 8; ++opponent) {
        int row = racers[opponent];
        grudge(row, 7, 40000);
        CHECK(select_fix(true) && rr95_klub_grudge_row((unsigned)opponent) == (unsigned)row);
        CHECK(GetRacerResponse((BYTE)opponent) == 'H');
        CHECK(select_fix(false) && rr95_klub_grudge_row((unsigned)opponent) == (unsigned)opponent);
        CHECK(GetRacerResponse((BYTE)opponent) == 'F');
        grudge(opponent, 2, 40000);
        CHECK(GetRacerResponse((BYTE)opponent) == 'H');
        CHECK(select_fix(true));
        CHECK(GetRacerResponse((BYTE)opponent) == 'F');
    }

    g_abLocalPlayer[PLAYER_CHARACTER] = 1;
    stage();
    spec(8)->aanAttitude[8][1] = 40000;
    spec(0)->aanAttitude[1][1] = 20000;
    CHECK(select_fix(true));
    CHECK(GetRacerResponse(0) == 'H');
    CHECK(select_fix(false));
    CHECK(GetRacerResponse(0) == 'N');
    spec(8)->aanAttitude[8][1] = 808;
    spec(0)->aanAttitude[1][1] = 1;
    spec(8)->aanAttitude[1][1] = 40000;
    spec(0)->aanAttitude[8][1] = 40000;
    CHECK(GetRacerResponse(0) == 'F');
    CHECK(select_fix(true));
    CHECK(GetRacerResponse(0) == 'F');
    spec(8)->aanAttitude[8][1] = 20000;
    CHECK(GetRacerResponse(0) == 'N');
    spec(8)->bBikerId = 5;
    spec(8)->aanAttitude[5][1] = 40000;
    CHECK(GetRacerResponse(0) == 'H');

    CHECK(select_fix(false) && stored(settings, 0));
    HANDLE locked = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(locked != INVALID_HANDLE_VALUE);
    CHECK(!select_fix(true) && !rr95_klub_grudge_enabled());
    CloseHandle(locked);
    CHECK(rr_settings_close(settings) == RR_OK);
    CHECK(rr_settings_open(path, &settings) == RR_OK && rr95_klub_grudge_startup(settings));
    CHECK(!rr95_klub_grudge_enabled());
    CHECK(select_fix(true));
    CHECK(rr_settings_close(settings) == RR_OK);
    CHECK(rr_settings_open(path, &settings) == RR_OK && rr95_klub_grudge_startup(settings));
    CHECK(rr95_klub_grudge_enabled());
    CHECK(rr_settings_close(settings) == RR_OK);
    remove(path);
    puts("Default-on Klub grudge rows and columns, the original lookups when off, and save rollback checked.");
    return failures ? 1 : 0;
}
