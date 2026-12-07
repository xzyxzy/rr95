#include "../src/features/rev_at_start.h"
#include "../src/settings/feature_flags.h"
#include <windows.h>
#include "RECORDS.H"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int g_nCountdownStart, g_nCountdownRemaining;
DWORD g_dwInputMask, g_dwFrameCounter;
struct Racer *g_pPlayerRacer;
static int failures;

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
void shim_log(const char *format, ...) { (void)format; }
unsigned rr_display_language(void) { return 0; }
void rr_display_ansi(const char *utf8, char *out, size_t capacity) { snprintf(out, capacity, "%s", utf8); }
void __fastcall UpdateEngineRpm(struct Racer *racer);

static void stock(struct Racer *r)
{
    int speed = r->nSpeed, target, *rpm;
    if (r->nRpmSpeed == speed && speed) return;
    if (r->nRise > 100 && speed) {
        rpm = &r->nRpm;
        target = *rpm + 0x1000;
        if (target > 0xffff) target = 0xffff;
    } else {
        r->nRpmSpeed = speed;
        target = r->aanGear[r->nGear][0] * speed / 256 + 0x2000;
        rpm = &r->nRpm;
        if (r->nMountState && *rpm > 0x2000) target = *rpm - 0x1000;
        else if (target > *rpm + 0x2000) target = *rpm + 0x2000;
        else if (target < *rpm - 0x2000) target = *rpm - 0x2000;
    }
    r->nEngineLevel = 0x9ffe;
    *rpm = target;
}

static bool load(const char *path, const char *word)
{
    remove(path);
    if (word) {
        FILE *file = fopen(path, "w");
        if (!file) return false;
        fprintf(file, "[Features]\nrev_at_start = %s\n", word);
        fclose(file);
    }
    RRSettings *settings = NULL;
    bool ok = rr_settings_open(path, &settings) == RR_OK && rr95_rev_at_start_startup(settings);
    if (settings) ok = rr_settings_close(settings) == RR_OK && ok;
    return ok;
}

static bool file_has(const char *path, const char *text)
{
    static char buffer[65536];
    FILE *file = fopen(path, "r");
    if (!file) return false;
    size_t size = fread(buffer, 1, sizeof buffer - 1, file);
    fclose(file);
    buffer[size] = 0;
    return strstr(buffer, text) != NULL;
}

static void scramble(struct Racer *r, unsigned seed)
{
    srand(seed);
    r->nSpeed = rand() % 4 ? rand() % 0x4000 : 0;
    r->nRpmSpeed = rand() % 3 ? r->nSpeed : rand() % 0x4000;
    r->nRise = rand() % 300;
    r->nGear = rand() % 6;
    for (int g = 0; g < 6; ++g) r->aanGear[g][0] = rand() % 1024;
    r->nMountState = rand() % 4 == 0;
    r->nRpm = 0x2000 + rand() % 0xe000;
    r->nEngineLevel = rand();
}

static int stock_mismatches(struct Racer *racer, unsigned count)
{
    int bad = 0;
    for (unsigned i = 0; i < count; ++i) {
        memset(racer, 0, sizeof *racer);
        scramble(racer, i + 1);
        struct Racer expected = *racer;
        UpdateEngineRpm(racer);
        stock(&expected);
        if (memcmp(racer, &expected, sizeof expected)) ++bad;
    }
    return bad;
}

static int launch(const char *path, const char *word, bool hold, bool off_at_go)
{
    static struct Racer player, rider;
    RRSettings *settings = NULL;
    remove(path);
    FILE *file = fopen(path, "w");
    if (file) { fprintf(file, "[Features]\nrev_at_start = %s\n", word); fclose(file); }
    CHECK(rr_settings_open(path, &settings) == RR_OK && rr95_rev_at_start_startup(settings));
    memset(&player, 0, sizeof player);
    memset(&rider, 0, sizeof rider);
    player.nRpm = rider.nRpm = 0x2000;
    player.aanGear[0][0] = rider.aanGear[0][0] = 256;
    g_pPlayerRacer = &player;
    g_dwFrameCounter = 2;
    g_dwInputMask = hold ? 1 : 0;
    g_nCountdownStart = g_nCountdownRemaining = 180;
    while (g_nCountdownRemaining > 0) {
        UpdateEngineRpm(&player);
        UpdateEngineRpm(&rider);
        --g_nCountdownRemaining;
    }
    if (off_at_go) CHECK(rr95_rev_at_start_select(RR_REV_AT_START_OFF));
    bool all = !strcmp(word, "all") && !off_at_go, carried = !off_at_go && player.nRpm > 0x2000;
    int start = player.nRpm, rider_start = rider.nRpm, previous = start, worst = 0, blend = -1;
    bool active = carried, rider_active = all && rider_start > 0x2000;
    for (int k = 0; k < 200; ++k) {
        player.nSpeed = 0x100 * (k + 1);
        rider.nSpeed = 0x80 * (k + 1);
        struct Racer expected = player, rider_expected = rider;
        stock(&expected);
        stock(&rider_expected);
        int carry = start - k * 0x4a0, rider_carry = rider_start - k * 0x4a0;
        if (active && (carry <= 0x2000 || carry <= expected.nRpm)) { active = false; blend = k; }
        if (rider_active && (rider_carry <= 0x2000 || rider_carry <= rider_expected.nRpm)) rider_active = false;
        if (active) expected.nRpm = carry;
        if (rider_active) rider_expected.nRpm = rider_carry;
        UpdateEngineRpm(&player);
        UpdateEngineRpm(&rider);
        CHECK(!memcmp(&player, &expected, sizeof player));
        CHECK(!memcmp(&rider, &rider_expected, sizeof rider));
        if (k == 0 && carried) CHECK(player.nRpm == start);
        if (k == 1) {
            int note = rr95_rev_at_start_ps1_note(&player, 5120);
            CHECK(active ? note > 5120 : note == 5120);
        }
        if (previous - player.nRpm > worst) worst = previous - player.nRpm;
        previous = player.nRpm;
        ++g_dwFrameCounter;
    }
    CHECK(rr95_rev_at_start_ps1_note(&player, 5120) == 5120);
    if (settings) CHECK(rr_settings_close(settings) == RR_OK);
    printf("launch %s%s%s: start 0x%x, stock takes over after %d frames, largest drop 0x%x\n", word,
           hold ? " held" : " released", off_at_go ? ", off at go" : "", start, blend, worst);
    CHECK(worst <= (carried ? 0x4a0 : 0x2000));
    return blend;
}

static const char *name(int mode) { return mode == RR_REV_AT_START_ALL ? "all" : "on"; }

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "rev-at-start-test.ini";
    static struct Racer player, rider;

    CHECK(rr95_rev_at_start_step(0x2000, true) == 0x2250);
    CHECK(rr95_rev_at_start_step(0xfff0, true) == 0xffff);
    CHECK(rr95_rev_at_start_step(0xffff, false) == 0xffff - 0x250);
    CHECK(rr95_rev_at_start_step(0x2100, false) == 0x2000);
    CHECK(rr95_rev_at_start_step(0x2000, false) == 0x2000);

    CHECK(load(path, NULL) && rr95_rev_at_start_choice() == RR_REV_AT_START_ALL);
    CHECK(file_has(path, "rev_at_start = all"));
    CHECK(load(path, "on") && rr95_rev_at_start_choice() == RR_REV_AT_START_ON);
    CHECK(load(path, "off") && rr95_rev_at_start_choice() == RR_REV_AT_START_OFF);
    CHECK(load(path, "all") && rr95_rev_at_start_choice() == RR_REV_AT_START_ALL);
    {
        RRSettings *settings = NULL;
        CHECK(rr_settings_open(path, &settings) == RR_OK && rr95_rev_at_start_startup(settings));
        CHECK(rr95_rev_at_start_select(RR_REV_AT_START_OFF) && rr95_rev_at_start_choice() == RR_REV_AT_START_OFF);
        CHECK(file_has(path, "rev_at_start = off"));
        CHECK(rr95_rev_at_start_select(RR_REV_AT_START_ON) && file_has(path, "rev_at_start = on"));
        CHECK(!rr95_rev_at_start_select(RR_REV_AT_START_COUNT) && rr95_rev_at_start_choice() == RR_REV_AT_START_ON);
        if (settings) CHECK(rr_settings_close(settings) == RR_OK);
    }
    CHECK(!strcmp(rr95_rev_at_start_text(RR_REV_AT_START_ROW), "Rev at Start"));
    CHECK(!strcmp(rr95_rev_at_start_text(RR_REV_AT_START_ALL_NAME), "All"));

    CHECK(load(path, "off"));
    g_pPlayerRacer = &player;
    g_nCountdownStart = g_nCountdownRemaining = 180;
    g_dwInputMask = 1;
    CHECK(stock_mismatches(&player, 5000) == 0);
    memset(&player, 0, sizeof player);
    player.nRpm = 0x2000;
    UpdateEngineRpm(&player);
    g_nCountdownRemaining = 100;
    UpdateEngineRpm(&player);
    CHECK(player.nRpm == 0x2000);

    for (int mode = RR_REV_AT_START_ON; mode <= RR_REV_AT_START_ALL; ++mode) {
        CHECK(load(path, name(mode)));
        g_nCountdownRemaining = 0;
        CHECK(stock_mismatches(&player, 5000) == 0);
        CHECK(stock_mismatches(&rider, 5000) == 0);

        memset(&player, 0, sizeof player);
        memset(&rider, 0, sizeof rider);
        player.nRpm = rider.nRpm = 0x2000;
        g_nCountdownStart = g_nCountdownRemaining = 360;
        g_dwInputMask = 1;
        int up = -1, down = -1, previous = player.nRpm, worst = 0;
        int low = 0xffff, high = 0, rider_previous = rider.nRpm, rider_worst = 0, moves = 0;
        for (int tick = 0; g_nCountdownRemaining > 0; ++tick) {
            if (tick == 120) g_dwInputMask = 0;
            for (int call = 0; call < 3; ++call) {
                UpdateEngineRpm(&player);
                struct Racer expected = rider;
                UpdateEngineRpm(&rider);
                if (mode == RR_REV_AT_START_ON) {
                    stock(&expected);
                    CHECK(!memcmp(&expected, &rider, sizeof rider));
                }
            }
            CHECK(player.nEngineLevel == 0x9ffe);
            if (abs(player.nRpm - previous) > worst) worst = abs(player.nRpm - previous);
            previous = player.nRpm;
            if (up < 0 && player.nRpm == 0xffff) up = tick;
            if (tick > 120 && down < 0 && player.nRpm == 0x2000) down = tick - 119;
            if (rider.nRpm < low) low = rider.nRpm;
            if (rider.nRpm > high) high = rider.nRpm;
            if (abs(rider.nRpm - rider_previous) > rider_worst) rider_worst = abs(rider.nRpm - rider_previous);
            moves += rider.nRpm != rider_previous;
            rider_previous = rider.nRpm;
            --g_nCountdownRemaining;
        }
        printf("%s: redline %d ticks after the first, idle %d ticks after release, largest step 0x%x\n",
               name(mode), up, down, worst);
        CHECK(up == 97 && down == 97 && worst == 0x250);
        if (mode == RR_REV_AT_START_ALL) {
            printf("all: rider between 0x%x and 0x%x, largest step 0x%x, moved on %d of 360 ticks\n",
                   low, high, rider_worst, moves);
            CHECK(low >= 0x2000 && high <= 0xffff && rider_worst <= 0x250);
            CHECK(high - low >= 0x4000 && moves > 300 && rider.nEngineLevel == 0x9ffe);
        }

        g_nCountdownRemaining = 1;
        player.nRpm = 0xffff;
        CHECK(rr95_rev_at_start_ps1_note(&player, 5120) == 5120 + 4607);
        CHECK(rr95_rev_at_start_ps1_note(&player, 9800) == 9800);
        rider.nRpm = 0xffff;
        CHECK(rr95_rev_at_start_ps1_note(&rider, 5120) == (mode == RR_REV_AT_START_ALL ? 5120 + 4607 : 5120));
        player.nRpm = 0x2000;
        CHECK(rr95_rev_at_start_ps1_note(&player, 6000) == 6000);
        player.nRpm = 0xffff;
        g_nCountdownRemaining = 0;
        CHECK(rr95_rev_at_start_ps1_note(&player, 5120) == 5120);
        int frames = 0;
        while (player.nRpm > 0x2000 && frames < 20) { UpdateEngineRpm(&player); ++frames; }
        printf("%s: back to idle %d frames after go\n", name(mode), frames);
        CHECK(frames == 7);
    }

    CHECK(load(path, "off"));
    g_nCountdownRemaining = 1;
    player.nRpm = 0xffff;
    CHECK(rr95_rev_at_start_ps1_note(&player, 5120) == 5120);

    CHECK(launch(path, "on", true, false) > 0);
    CHECK(launch(path, "all", true, false) > 0);
    CHECK(launch(path, "all", false, false) < 0);
    CHECK(launch(path, "all", true, true) < 0);
    CHECK(launch(path, "off", true, false) < 0);
    remove(path);
    puts("Grid revs climb and fall 0x250 per tick between idle and redline, nearby riders stay in range, "
         "revs carry through the launch at 0x4a0 per tick until stock RPM is higher, "
         "stock RPM holds when off, and the setting round-trips.");
    return failures ? 1 : 0;
}
