#include "../src/features/rider_aggression.h"
#include "../src/compat/rider_aggression_bridge.h"
#include "../src/app/display_strings.h"
#include "../src/settings/settings_schema.h"
#include <windows.h>
#include "RECORDS.H"
#include "RACERFLOW.H"
#include "RACERSPEC.H"
#include "ANIMCHAN.H"
#include "ATTACKANIM.H"
#include "MENUINPUT.H"
#include "native_120hz_stubs.h"
#include "vibration_stubs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

BYTE g_abLocalPlayer[32], g_bIsNetworkHost, g_bHasJoinedNetwork;
DWORD g_dwFrameCounter;
int g_nGameRaceState = 1;
int g_anRiderAnimMap[ANIMATION_MAP_WORDS];
struct Racer *g_pPlayerRacer, *g_pCopRacer;

static const int stock_chance[5] = {4, 8, 25, 64, 256};
static int roll, draws, hits;
static struct Racer *ahead, *behind;

void shim_log(const char *format, ...) { (void)format; }
int GetRandomInt(void) { ++draws; return roll; }
void __fastcall QueueAudioEvent(DWORD event, const DWORD *position, const DWORD *velocity)
{ (void)event; (void)position; (void)velocity; }
struct Entity *__fastcall FindCombatTarget(struct Racer *bike) { (void)bike; return NULL; }
char __fastcall ValidateCombatHit(struct Entity *a, struct Entity *b, BYTE right, int type)
{ (void)a; (void)b; (void)right; (void)type; return 1; }
char __fastcall IsAttackAnimPlaying(struct Racer *bike) { (void)bike; return 0; }
char __fastcall IsAttackAnimRightSide(struct Racer *bike) { (void)bike; return 1; }
char __fastcall IsAttackAnimLeftSide(struct Racer *bike) { (void)bike; return 0; }
char __fastcall IsAttackAnimBackhandOrKick(struct Racer *bike) { (void)bike; return 0; }
void __fastcall ApplyAttackHitDamage(struct Racer *a, struct Racer *b) { (void)a; (void)b; ++hits; }
void __fastcall ApplyAttitudeDelta(struct Racer *a, struct Racer *b, int event) { (void)a; (void)b; (void)event; }
void __fastcall PublishWeaponHandover(struct Racer *a, struct Racer *b) { (void)a; (void)b; }
char __fastcall SetRacerAnimation(AnimChannel *c, signed char seq) { c->bSeq = seq; return 1; }
char __fastcall SetRacerNextAnimation(AnimChannel *c, signed char seq) { c->bNextSeq = seq; return 1; }
struct Racer *__fastcall FindRacerInProximity(struct Racer *racer, char forward, int range)
{ (void)racer; (void)range; return forward ? ahead : behind; }
char __fastcall HasRaceInvitation(struct Racer *racer) { (void)racer; return 1; }
int __fastcall AbsDifference(int a, int b) { return abs(a - b); }
void __fastcall DrawControlHelpText(MenuControl *control) { (void)control; }
DWORD OnKlubSchmooze(void) { return 0; }
DWORD OnChatLeave(void) { return 0; }
bool rr95_klub_grudge_enabled(void) { return false; }
unsigned int rr95_klub_grudge_row(unsigned int opponent) { return opponent; }
char __fastcall CharacterToRacerIndex(char character) { return character; }

char __fastcall CanRiderStartAttack(struct Racer *bike, struct Racer *target);
void __fastcall ProcessCombatInteraction(struct Racer *bike);
void __fastcall UpdateOpponentBehavior(struct Racer *racer);
char __fastcall GetRacerResponse(BYTE opponent);

static struct Racer bikes[3];
static struct Rider riders[3];
static struct RiderStats stats[3];
#if defined(_WIN64)
#include "../src/compat/racer_data_native.h"
static struct RacerSpec *spec(int racer) { return &rr95_racer_specs[racer]; }
static void clear_specs(void) { memset(rr95_racer_specs, 0, RACER_SPEC_COUNT * sizeof *rr95_racer_specs); }
#else
BYTE g_abBikeSpecDataTable[RACER_SPEC_COUNT * RACER_SPEC_BYTES];
static struct RacerSpec *spec(int racer) { return (struct RacerSpec *)g_abBikeSpecDataTable + racer; }
static void clear_specs(void) { memset(g_abBikeSpecDataTable, 0, sizeof g_abBikeSpecDataTable); }
#endif
static AnimFrame frame;
static DWORD hit_flags[] = {1, 0x200000};
enum { COMPUTER, PLAYER, OTHER };

static void fixture(void)
{
    memset(bikes, 0, sizeof bikes);
    memset(riders, 0, sizeof riders);
    memset(stats, 0, sizeof stats);
    clear_specs();
    memset(&frame, 0, sizeof frame);
    frame.pFlagList = hit_flags;
    for (int i = 0; i < 3; ++i) {
        bikes[i].pRider = &riders[i];
        riders[i].pBike = &bikes[i];
        riders[i].pStats = &stats[i];
        riders[i].pSpec = spec(i);
        spec(i)->bBikerId = (signed char)i;
        spec(i)->nAttackRange = 10;
        bikes[i].nRacerKind = i == PLAYER ? RACER_KIND_PLAYER : RACER_KIND_OPPONENT;
        bikes[i].nElapsed = 1;
        bikes[i].nLeanLimit = 40000;
        ((AnimChannel *)&riders[i].dwAnimCans)->pFrame = &frame;
        ((AnimChannel *)&riders[i].dwAnimCans)->bSeq = 2;
    }
    g_pPlayerRacer = &bikes[PLAYER];
    g_pCopRacer = NULL;
    g_bIsNetworkHost = g_bHasJoinedNetwork = 0;
    g_dwFrameCounter = 1000;
    riders[PLAYER].nPlace = 8;
    draws = hits = 0;
}

static RRSettings *settings;

static void choose(RRRiderAggression choice) { CHECK(rr95_rider_aggression_select(choice)); }

static int scaled_chance(RRRiderAggression choice, int chance)
{
    return choice == RR_RIDER_AGGRESSION_CALM ? chance / 2 :
           choice == RR_RIDER_AGGRESSION_MEAN ? (chance * 2 > 256 ? 256 : chance * 2) : chance;
}

static void test_rules(void)
{
    CHECK(rr_rider_aggression_chance(RR_RIDER_AGGRESSION_CALM, 25) == 12);
    CHECK(rr_rider_aggression_chance(RR_RIDER_AGGRESSION_MEAN, 25) == 50);
    CHECK(rr_rider_aggression_chance(RR_RIDER_AGGRESSION_MEAN, 64) == 128);
    CHECK(rr_rider_aggression_chance(RR_RIDER_AGGRESSION_MEAN, 128) == 256);
    CHECK(rr_rider_aggression_chance(RR_RIDER_AGGRESSION_MEAN, 256) == 256);
    CHECK(rr_rider_aggression_chance(RR_RIDER_AGGRESSION_CALM, 256) == 128);
    CHECK(rr_rider_aggression_threshold(RR_RIDER_AGGRESSION_CALM, 16000) == 20000);
    CHECK(rr_rider_aggression_threshold(RR_RIDER_AGGRESSION_MEAN, 16000) == 12800);
    CHECK(rr_rider_aggression_threshold(RR_RIDER_AGGRESSION_CALM, 6000) == 7500);
    CHECK(rr_rider_aggression_threshold(RR_RIDER_AGGRESSION_MEAN, 12000) == 9600);
    CHECK(rr_rider_aggression_guard(RR_RIDER_AGGRESSION_CALM, 30) == 45);
    CHECK(rr_rider_aggression_guard(RR_RIDER_AGGRESSION_MEAN, 30) == 20);
    CHECK(rr_rider_aggression_guard(RR_RIDER_AGGRESSION_CALM, 6) == 9);
    CHECK(rr_rider_aggression_guard(RR_RIDER_AGGRESSION_MEAN, 6) == 4);
    for (int level = 0; level < 5; ++level) {
        CHECK(rr_rider_aggression_chance(RR_RIDER_AGGRESSION_MEAN, stock_chance[level]) <= 256);
        CHECK(rr_rider_aggression_chance(RR_RIDER_AGGRESSION_CALM, stock_chance[level]) * 2 <= stock_chance[level]);
        CHECK(rr_rider_aggression_chance(RR_RIDER_AGGRESSION_NONE, stock_chance[level]) == stock_chance[level]);
    }
    srand(95);
    for (int i = 0; i < 200000; ++i) {
        int value = rand() * (RAND_MAX + 1) + rand() - (RAND_MAX + 1) * (RAND_MAX + 1) / 2;
        CHECK(rr_rider_aggression_chance(RR_RIDER_AGGRESSION_NORMAL, value) == value);
        CHECK(rr_rider_aggression_threshold(RR_RIDER_AGGRESSION_NORMAL, value) == value);
        CHECK(rr_rider_aggression_guard(RR_RIDER_AGGRESSION_NORMAL, value) == value);
        if (failures > 20) break;
    }
    for (int choice = 0; choice < RR_RIDER_AGGRESSION_COUNT; ++choice) {
        CHECK(rr_rider_aggression_refuses((RRRiderAggression)choice, true) == (choice == RR_RIDER_AGGRESSION_NONE));
        CHECK(!rr_rider_aggression_refuses((RRRiderAggression)choice, false));
        CHECK(rr_rider_aggression_effective((RRRiderAggression)choice, true, false) == (RRRiderAggression)choice);
        CHECK(rr_rider_aggression_effective((RRRiderAggression)choice, false, false) == RR_RIDER_AGGRESSION_NORMAL);
        CHECK(rr_rider_aggression_effective((RRRiderAggression)choice, true, true) == RR_RIDER_AGGRESSION_NORMAL);
        CHECK(rr_rider_aggression_shown(rr_rider_aggression_row((RRRiderAggression)choice)) == (RRRiderAggression)choice);
    }
    CHECK(rr_rider_aggression_shown(0) == RR_RIDER_AGGRESSION_NONE && rr_rider_aggression_shown(1) == RR_RIDER_AGGRESSION_CALM);
    CHECK(rr_rider_aggression_shown(2) == RR_RIDER_AGGRESSION_NORMAL && rr_rider_aggression_shown(3) == RR_RIDER_AGGRESSION_MEAN);
    CHECK(RR_RIDER_AGGRESSION_CALM == 0 && RR_RIDER_AGGRESSION_NORMAL == 1 && RR_RIDER_AGGRESSION_MEAN == 2 &&
          RR_RIDER_AGGRESSION_NONE == 3);
    CHECK(!strcmp(rr95_rider_aggression_name(RR_RIDER_AGGRESSION_NONE), "none"));
    CHECK(!strcmp(rr95_rider_aggression_name(RR_RIDER_AGGRESSION_COUNT), "normal"));
}

static int attack(int attacker, int target, int level, int elapsed, int value)
{
    g_abLocalPlayer[PLAYER_LEVEL] = (BYTE)level;
    bikes[attacker].nElapsed = elapsed;
    roll = value;
    return CanRiderStartAttack(&bikes[attacker], &bikes[target]);
}

static void test_swings(void)
{
    for (int choice = 0; choice < RR_RIDER_AGGRESSION_COUNT; ++choice) {
        choose((RRRiderAggression)choice);
        for (int level = 0; level < 5; ++level) {
            for (int value = 0; value < 256; value += 3) {
                for (int elapsed = 1; elapsed <= 2; ++elapsed) {
                    fixture();
                    int computer = stock_chance[level], scaled = scaled_chance((RRRiderAggression)choice, computer);
                    int at_player = attack(COMPUTER, PLAYER, level, elapsed, value);
                    if (choice == RR_RIDER_AGGRESSION_NONE) CHECK(!at_player && !draws);
                    else CHECK(at_player == (scaled * elapsed > value) && draws == 1);
                    CHECK(attack(COMPUTER, OTHER, level, elapsed, value) == (scaled * elapsed > value));
                    CHECK(attack(PLAYER, COMPUTER, level, elapsed, value) == (computer * elapsed > value));
                    g_bIsNetworkHost = 1;
                    CHECK(attack(COMPUTER, PLAYER, level, elapsed, value) == (computer * elapsed > value));
                    g_bIsNetworkHost = 0;
                    g_pCopRacer = &bikes[OTHER];
                    bikes[OTHER].nRacerKind = RACER_KIND_COP;
                    riders[OTHER].nAttack = 1;
                    spec(OTHER)->aanAttitude[PLAYER][1] = 1;
                    CHECK(attack(OTHER, PLAYER, level, elapsed, value) == (computer * elapsed > value));
                    bikes[OTHER].nRacerKind = RACER_KIND_OPPONENT;
                    CHECK(attack(OTHER, PLAYER, level, elapsed, value) == (computer * elapsed > value));
                    if (failures > 20) return;
                }
            }
        }
    }
    choose(RR_RIDER_AGGRESSION_NONE);
    int started = 0;
    srand(1996);
    for (int i = 0; i < 100000; ++i) {
        fixture();
        started += attack(COMPUTER, PLAYER, rand() % 5, rand() % 4 + 1, rand() & 255);
    }
    CHECK(started == 0);
    fixture();
    CHECK(attack(COMPUTER, OTHER, 4, 1, 255) == 1);
    choose(RR_RIDER_AGGRESSION_NORMAL);
}

static DWORD hit(int attacker, int victim, int level)
{
    g_abLocalPlayer[PLAYER_LEVEL] = (BYTE)level;
    riders[victim].dwHitGuard = 0;
    riders[attacker].nAttack = 1;
    riders[attacker].pSpec->pTarget = &bikes[victim];
    roll = 1;
    hits = 0;
    ProcessCombatInteraction(&bikes[attacker]);
    return hits ? riders[victim].dwHitGuard - g_dwFrameCounter : 0;
}

static void test_cooldown(void)
{
    for (int choice = 0; choice < RR_RIDER_AGGRESSION_COUNT; ++choice) {
        choose((RRRiderAggression)choice);
        for (int level = 0; level < 5; ++level) {
            int stock = (5 - level) * 6;
            int computer = choice == RR_RIDER_AGGRESSION_CALM ? stock * 3 / 2 :
                           choice == RR_RIDER_AGGRESSION_MEAN ? stock * 2 / 3 : stock;
            fixture();
            if (choice == RR_RIDER_AGGRESSION_NONE) CHECK(hit(COMPUTER, PLAYER, level) == 0 && !hits);
            else CHECK(hit(COMPUTER, PLAYER, level) == (DWORD)computer);
            CHECK(hit(COMPUTER, OTHER, level) == (DWORD)computer);
            CHECK(hit(PLAYER, COMPUTER, level) == (DWORD)stock);
            g_bHasJoinedNetwork = 1;
            CHECK(hit(COMPUTER, PLAYER, level) == (DWORD)stock);
            g_bHasJoinedNetwork = 0;
            g_pCopRacer = &bikes[OTHER];
            bikes[OTHER].nRacerKind = RACER_KIND_COP;
            CHECK(hit(OTHER, PLAYER, level) == (DWORD)stock);
        }
    }
    CHECK(rr_rider_aggression_guard(RR_RIDER_AGGRESSION_MEAN, 30) == 20);
    choose(RR_RIDER_AGGRESSION_NORMAL);
}

static int grade(int score, int level, int place, bool network)
{
    fixture();
    g_bIsNetworkHost = network;
    g_abLocalPlayer[PLAYER_LEVEL] = (BYTE)level;
    g_abLocalPlayer[PLAYER_CHARACTER] = PLAYER;
    riders[PLAYER].nPlace = place;
    spec(COMPUTER)->aanAttitude[PLAYER][1] = score;
    ahead = &bikes[PLAYER];
    behind = NULL;
    UpdateOpponentBehavior(&bikes[COMPUTER]);
    return spec(COMPUTER)->nAheadGrade;
}

static void test_thresholds(void)
{
    static const int bounds[][2] = {{16000, 32000}, {14500, 29000}, {13000, 26000}, {11500, 23000}, {10000, 20000}};
    for (int choice = 0; choice < RR_RIDER_AGGRESSION_COUNT; ++choice) {
        choose((RRRiderAggression)choice);
        for (int level = 0; level < 5; ++level) {
            int maybe = rr_rider_aggression_threshold((RRRiderAggression)choice, bounds[level][0]);
            int hunt = rr_rider_aggression_threshold((RRRiderAggression)choice, bounds[level][1]);
            CHECK(grade(maybe - 1, level, 8, false) == 1 && grade(maybe, level, 8, false) == 2);
            CHECK(grade(hunt - 1, level, 8, false) == 2 && grade(hunt, level, 8, false) == 3);
            CHECK(grade(bounds[level][0] - 1, level, 8, true) == 1 && grade(bounds[level][0], level, 8, true) == 2);
            CHECK(grade(bounds[level][1] - 1, level, 8, true) == 2 && grade(bounds[level][1], level, 8, true) == 3);
        }
        for (int score = -1000; score < 40000; score += 97) {
            for (int level = 0; level < 5; level += 2) {
                for (int place = 0; place < 6; ++place) {
                    for (int network = 0; network < 2; ++network) {
                        int racer = grade(score, level, place, network);
                        CHECK(GetRacerResponse(COMPUTER) == "?FNH"[racer]);
                    }
                    if (failures > 20) return;
                }
            }
        }
    }
    choose(RR_RIDER_AGGRESSION_MEAN);
    fixture();
    g_pCopRacer = &bikes[COMPUTER];
    g_abLocalPlayer[PLAYER_LEVEL] = 0;
    spec(COMPUTER)->aanAttitude[PLAYER][1] = 31999;
    ahead = &bikes[PLAYER];
    UpdateOpponentBehavior(&bikes[COMPUTER]);
    CHECK(spec(COMPUTER)->nAheadGrade == 2);
    fixture();
    bikes[COMPUTER].nRacerKind = RACER_KIND_PLAYER;
    g_abLocalPlayer[PLAYER_LEVEL] = 0;
    spec(COMPUTER)->aanAttitude[PLAYER][1] = 31999;
    ahead = &bikes[PLAYER];
    UpdateOpponentBehavior(&bikes[COMPUTER]);
    CHECK(spec(COMPUTER)->nAheadGrade == 2);
    choose(RR_RIDER_AGGRESSION_NORMAL);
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

static void test_views(const char *views)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/AISTATE.C", views);
    char *ai = read_all(path);
    CHECK(ai != NULL);
    if (ai) {
        CHECK(strstr(ai, "rr95_rider_aggression_chance(pBike, g_anAttackChanceByLevel[g_abLocalPlayer[PLAYER_LEVEL]]) * pBike->nElapsed"));
        CHECK(strstr(ai, "rr95_rider_aggression_guard(pBike, (5 - g_abLocalPlayer[PLAYER_LEVEL]) * 6)"));
        CHECK(strstr(ai, "if (pRider->dwHitGuard < g_dwFrameCounter && !rr95_rider_aggression_refuse(pBike, pTarget)) {"));
        CHECK(strstr(ai, "if (pVictim && !rr95_rider_aggression_refuse(pBike, pVictim)) {"));
        CHECK(strstr(ai, "if (!g_pCopRacer || g_pCopRacer->pRider != pRider) return 1;"));
        free(ai);
    }
    snprintf(path, sizeof path, "%s/PLAYERINPUT.C", views);
    char *input = read_all(path);
    CHECK(input != NULL);
    if (input) {
        CHECK(!strstr(input, "rider_aggression"));
        free(input);
    }
}

static void test_text(void)
{
    const uint32_t locales[] = {0x409, 0x407, 0x40c, 0x410, 0x40a, 0x40b};
    for (unsigned i = 0; i < 6; ++i) {
        rr95_display_locale_loaded(locales[i], (void *)(uintptr_t)1);
        CHECK(rr_display_language() == i);
        for (int text = RR_RIDER_AGGRESSION_ROW; text <= RR_RIDER_AGGRESSION_ERROR; ++text) {
            const char *value = rr95_rider_aggression_text((RRRiderAggressionText)text, 0);
            CHECK(*value && strlen(value) <= 80 && !strchr(value, '\n'));
        }
        for (int choice = 0; choice < RR_RIDER_AGGRESSION_COUNT; ++choice)
            CHECK(*rr95_rider_aggression_text(RR_RIDER_AGGRESSION_NAME, (RRRiderAggression)choice));
        CHECK(!*rr95_rider_aggression_text(RR_RIDER_AGGRESSION_NAME, RR_RIDER_AGGRESSION_COUNT));
    }
    rr95_display_locale_loaded(0x409, (void *)(uintptr_t)1);
    CHECK(!strcmp(rr95_rider_aggression_text(RR_RIDER_AGGRESSION_ROW, 0), "Rider Aggression"));
    CHECK(!strcmp(rr95_rider_aggression_text(RR_RIDER_AGGRESSION_HELP, 0),
                  "How readily computer riders pick fights. Normal is the original."));
    const char *const english[] = {"Calm", "Normal", "Mean", "None"};
    for (int choice = 0; choice < RR_RIDER_AGGRESSION_COUNT; ++choice)
        CHECK(!strcmp(rr95_rider_aggression_text(RR_RIDER_AGGRESSION_NAME, (RRRiderAggression)choice), english[choice]));
}

static void write_text(const char *path, const char *text)
{
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) { fputs(text, file); fclose(file); }
}

static bool file_has(const char *path, const char *text)
{
    char *all = read_all(path);
    bool found = all && strstr(all, text);
    free(all);
    return found;
}

static void set_number(RRSettings *store, uint32_t value)
{
    RRSettingsKey *key = NULL;
    uint8_t bytes[4] = {(uint8_t)value, (uint8_t)(value >> 8), 0, 0};
    CHECK(rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) == RR_OK);
    CHECK(rr_settings_set(key, "RR95RiderAggression", RR_SETTING_UINT32, bytes, sizeof bytes) == RR_OK);
    rr_settings_close_key(key);
}

static void test_settings(const char *path)
{
    CHECK(rr_settings_close(settings) == RR_OK);
    settings = NULL;
    CHECK(!rr95_rider_aggression_startup(NULL));
    CHECK(rr95_rider_aggression_choice() == RR_RIDER_AGGRESSION_NORMAL);
    CHECK(!rr95_rider_aggression_select(RR_RIDER_AGGRESSION_MEAN));

    remove(path);
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_rider_aggression_startup(store) && rr95_rider_aggression_choice() == RR_RIDER_AGGRESSION_NORMAL);
    CHECK(rr_settings_close(store) == RR_OK);
    CHECK(file_has(path, "[Race]") && file_has(path, "rider_aggression = normal"));

    const char *const words[] = {"calm", "normal", "mean", "none"};
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_rider_aggression_startup(store));
    for (int choice = RR_RIDER_AGGRESSION_COUNT - 1; choice >= 0; --choice) {
        CHECK(rr95_rider_aggression_select((RRRiderAggression)choice));
        CHECK(rr95_rider_aggression_choice() == (RRRiderAggression)choice);
        char line[64];
        snprintf(line, sizeof line, "rider_aggression = %s", words[choice]);
        CHECK(file_has(path, line));
    }
    CHECK(!rr95_rider_aggression_select(RR_RIDER_AGGRESSION_COUNT));
    CHECK(!rr95_rider_aggression_select((RRRiderAggression)-1));
    CHECK(rr95_rider_aggression_choice() == RR_RIDER_AGGRESSION_CALM);
    CHECK(rr95_rider_aggression_select(RR_RIDER_AGGRESSION_MEAN));
    CHECK(rr_settings_close(store) == RR_OK);
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_rider_aggression_startup(store) && rr95_rider_aggression_choice() == RR_RIDER_AGGRESSION_MEAN);
    for (uint32_t value = 0; value < 5; ++value) {
        set_number(store, value);
        CHECK(rr95_rider_aggression_startup(store));
        CHECK(rr95_rider_aggression_choice() == (value < 4 ? (RRRiderAggression)value : RR_RIDER_AGGRESSION_NORMAL));
    }
    CHECK(rr_settings_close(store) == RR_OK);

    const char *const files[][2] = {
        {"[Race]\nrider_aggression = mean ; keep this note\n", "mean"},
        {"[Race]\nrider_aggression = CALM\n", "calm"},
        {"[Race]\nrider_aggression = normal\n", "normal"},
        {"[Race]\nrider_aggression = furious\n", "normal"},
        {"[Race]\n; no rider aggression yet\n", "normal"},
        {"[Race]\nrider_aggression = none\n", "none"},
        {"[Race]\nrider_aggression = NONE ; peace\n", "none"},
        {"[Race]\nrider_aggression = normal   ; none, calm, normal, mean\n", "normal"},
    };
    for (unsigned i = 0; i < sizeof files / sizeof files[0]; ++i) {
        write_text(path, files[i][0]);
        CHECK(rr_settings_open(path, &store) == RR_OK);
        CHECK(rr95_rider_aggression_startup(store));
        RRRiderAggression expected = RR_RIDER_AGGRESSION_NORMAL;
        for (int choice = 0; choice < RR_RIDER_AGGRESSION_COUNT; ++choice)
            if (!strcmp(files[i][1], words[choice])) expected = (RRRiderAggression)choice;
        CHECK(rr95_rider_aggression_choice() == expected);
        CHECK(rr_settings_close(store) == RR_OK);
        if (i == 0) CHECK(file_has(path, "; keep this note"));
        if (i == 4) CHECK(file_has(path, "rider_aggression = normal"));
        if (i == 5) CHECK(file_has(path, "rider_aggression = none"));
    }
    remove(path);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "rider-aggression-test.ini";
    remove(path);
    CHECK(rr_settings_open(path, &settings) == RR_OK);
    CHECK(rr95_rider_aggression_startup(settings));
    test_rules();
    test_swings();
    test_cooldown();
    test_thresholds();
    if (argc > 2) test_views(argv[2]);
    else puts("Rider aggression: no compiler views given, view check skipped.");
    test_text();
    test_settings(path);
    remove(path);
    puts("Rider aggression: swing chance, cap, hunt thresholds, Klub answers, hit cooldown, None, cops, the player, "
         "network races, menu text and settings checked.");
    return failures ? 1 : 0;
}
