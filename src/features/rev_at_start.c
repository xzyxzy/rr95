#include "rev_at_start.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"
#include "../app/display_strings.h"
#include <windows.h>
#include "RECORDS.H"
#include <math.h>
#include <string.h>

enum { IDLE = 0x2000, REDLINE = 0xffff, STEP = 0x250, CARRY_STEP = 0x4a0, LEVEL = 0x9ffe, THROTTLE = 0x001, SLOTS = 16,
       PS1_IDLE_NOTE = 5120, PS1_OCTAVE = 1536 };

typedef struct Slot { struct Racer *racer; int tick, hold, carry; bool rising; } Slot;

extern int g_nCountdownStart, g_nCountdownRemaining;
extern DWORD g_dwInputMask, g_dwFrameCounter;
extern struct Racer *g_pPlayerRacer;
void shim_log(const char *format, ...);

static const char *const words[6][3] = {
    {"Rev at Start", "Hold the gas during the countdown to rev your engine. All: nearby riders rev too.", "All"},
    {"Gas am Start", "Gib im Countdown Gas, damit der Motor aufheult. Alle: auch Fahrer in der Nähe.", "Alle"},
    {"Gaz au départ", "Accélérez pendant le compte à rebours pour faire rugir le moteur. Tous : les pilotes proches aussi.", "Tous"},
    {"Gas alla partenza", "Accelera durante il conto alla rovescia per far ruggire il motore. Tutti: anche i piloti vicini.", "Tutti"},
    {"Gas en la salida", "Acelera durante la cuenta atrás para revolucionar el motor. Todos: también los pilotos cercanos.", "Todos"},
    {"Kaasu lähdössä", "Pidä kaasua lähtölaskennan aikana, niin moottori ulvoo. Kaikki: myös lähellä olevat kuljettajat.", "Kaikki"}
};
static const char *const log_words[] = {"off", "on", "all"};
static RRRevAtStart choice = RR_REV_AT_START_ALL;
static RRSettings *store;
static char converted[3][256];
static Slot slots[SLOTS];
static int last_tick = -1;
static bool carry_armed;
static uint32_t seed = 0x52523935u;

bool rr95_rev_at_start_startup(RRSettings *settings)
{
    choice = RR_REV_AT_START_ALL;
    memset(slots, 0, sizeof slots);
    last_tick = -1;
    store = settings;
    if (!settings) return false;
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key);
    if (status != RR_OK) return false;
    uint32_t stored = 0;
    RRStatus found = rr_feature_choice_get(key, "RR95RevAtStart", RR_REV_AT_START_COUNT, &stored);
    if (found == RR_ERROR_NOT_FOUND) status = rr_feature_value_put(key, "RR95RevAtStart", choice, false);
    else if (found == RR_OK) choice = (RRRevAtStart)stored;
    else shim_log("rev at start: unreadable setting, using all");
    rr_settings_close_key(key);
    if (status != RR_OK || rr_settings_flush(settings) != RR_OK) return false;
    shim_log("rev at start: %s", log_words[choice]);
    return true;
}

RRRevAtStart rr95_rev_at_start_choice(void) { return choice; }

bool rr95_rev_at_start_select(RRRevAtStart value)
{
    if (!store || value < 0 || value >= RR_REV_AT_START_COUNT) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = rr_feature_value_put(key, "RR95RevAtStart", value, false);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) rr_feature_value_put(key, "RR95RevAtStart", choice, false);
    rr_settings_close_key(key);
    if (status != RR_OK) {
        shim_log("rev at start: could not save the choice (status %d)", (int)status);
        return false;
    }
    choice = value;
    shim_log("rev at start: %s", log_words[choice]);
    return true;
}

char *rr95_rev_at_start_text(RRRevAtStartText text)
{
    unsigned language = rr_display_language();
    if (language >= 6) language = 0;
    if (text < 0 || text > RR_REV_AT_START_ALL_NAME) return "";
    rr_display_ansi(words[language][text], converted[text], sizeof converted[text]);
    return converted[text];
}

int rr95_rev_at_start_step(int rpm, bool rising)
{
    rpm += rising ? STEP : -STEP;
    return rpm < IDLE ? IDLE : rpm > REDLINE ? REDLINE : rpm;
}

static uint32_t next_random(void)
{
    seed = seed * 1664525u + 1013904223u;
    return seed >> 16;
}

static bool revving(const struct Racer *racer)
{
    if (!racer || !choice || g_nCountdownRemaining <= 0) return false;
    return racer == g_pPlayerRacer || choice == RR_REV_AT_START_ALL;
}

static Slot *find_slot(const struct Racer *racer)
{
    for (unsigned i = 0; i < SLOTS && slots[i].racer; ++i)
        if (slots[i].racer == racer) return &slots[i];
    return NULL;
}

static Slot *slot_for(struct Racer *racer, int tick)
{
    if (last_tick < 0 || tick < last_tick) {
        memset(slots, 0, sizeof slots);
        seed ^= GetTickCount();
    }
    last_tick = tick;
    Slot *slot = find_slot(racer);
    if (slot) return slot;
    for (unsigned i = 0; i < SLOTS; ++i) {
        if (!slots[i].racer) {
            slots[i].racer = racer;
            slots[i].tick = tick;
            return &slots[i];
        }
    }
    return NULL;
}

static bool carrying(const struct Racer *racer)
{
    if (!choice || g_nCountdownRemaining > 0 || carry_armed) return false;
    const Slot *slot = find_slot(racer);
    return slot && slot->carry > IDLE;
}

bool rr95_rev_at_start_engine(struct Racer *racer)
{
    if (!revving(racer)) return false;
    int tick = g_nCountdownStart - g_nCountdownRemaining;
    Slot *slot = slot_for(racer, tick);
    if (!slot) return false;
    int rpm = racer->nRpm < IDLE ? IDLE : racer->nRpm > REDLINE ? REDLINE : racer->nRpm;
    for (; slot->tick < tick; ++slot->tick) {
        if (racer == g_pPlayerRacer) {
            rpm = rr95_rev_at_start_step(rpm, (g_dwInputMask & THROTTLE) != 0);
            continue;
        }
        if (slot->hold <= 0 || (slot->rising ? rpm >= REDLINE : rpm <= IDLE)) {
            uint32_t roll = next_random();
            slot->rising = rpm <= IDLE || (rpm < REDLINE && (roll & 1));
            slot->hold = 6 + (int)(roll >> 1) % 40;
        }
        --slot->hold;
        rpm = rr95_rev_at_start_step(rpm, slot->rising);
    }
    racer->nRpm = rpm;
    racer->nEngineLevel = LEVEL;
    slot->carry = rpm;
    carry_armed = true;
    return true;
}

int rr95_rev_at_start_carry(struct Racer *racer, int target)
{
    if (!choice || g_nCountdownRemaining > 0) return target;
    if (carry_armed) {
        carry_armed = false;
        last_tick = -1;
        for (unsigned i = 0; i < SLOTS; ++i) slots[i].tick = (int)g_dwFrameCounter;
    }
    Slot *slot = find_slot(racer);
    if (!slot || slot->carry <= IDLE) return target;
    int ticks = (int)g_dwFrameCounter - slot->tick;
    slot->tick = (int)g_dwFrameCounter;
    slot->carry = ticks < 0 || racer->nMountState ? IDLE : slot->carry - ticks * CARRY_STEP;
    if (slot->carry <= target) slot->carry = IDLE;
    return slot->carry > IDLE ? slot->carry : target;
}

int rr95_rev_at_start_ps1_note(struct Racer *racer, int note)
{
    if ((!revving(racer) && !carrying(racer)) || racer->nRpm <= IDLE) return note;
    int revved = PS1_IDLE_NOTE + (int)(PS1_OCTAVE * log2(racer->nRpm / (double)IDLE));
    return revved > note ? revved : note;
}
