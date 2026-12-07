#include "cop_frequency.h"
#include "../app/display_strings.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"

void shim_log(const char *format, ...);

static const char *const words[6][3] = {
    {"Cop Frequency", "How often a cop comes after you in a race. Normal is the original.",
     "Could not save this choice. The previous setting was kept."},
    {"Polizei-Häufigkeit", "Wie oft dich im Rennen ein Polizist verfolgt. Normal ist das Original.",
     "Auswahl nicht gespeichert. Die vorherige Einstellung bleibt erhalten."},
    {"Fréquence des flics", "À quelle fréquence un flic vous poursuit en course. Normale est l'original.",
     "Choix non enregistré. Le réglage précédent est conservé."},
    {"Frequenza polizia", "Quanto spesso un poliziotto ti insegue in gara. Normale è l'originale.",
     "Impossibile salvare la scelta. È stata mantenuta l'impostazione precedente."},
    {"Frecuencia de policía", "Con qué frecuencia te persigue un policía en carrera. Normal es la original.",
     "No se pudo guardar la opción. Se ha conservado el ajuste anterior."},
    {"Poliisien tiheys", "Kuinka usein poliisi lähtee perääsi kisassa. Normaali on alkuperäinen.",
     "Valintaa ei voitu tallentaa. Edellinen asetus säilytettiin."}
};
static const char *const names[6][RR_COP_FREQUENCY_COUNT] = {
    {"Normal", "More", "Lots", "Off"},
    {"Normal", "Mehr", "Sehr viel", "Aus"},
    {"Normale", "Plus", "Beaucoup", "Non"},
    {"Normale", "Alta", "Altissima", "No"},
    {"Normal", "Alta", "Muy alta", "No"},
    {"Normaali", "Enemmän", "Paljon", "Pois"}
};
static const char *const log_names[RR_COP_FREQUENCY_COUNT] = {"normal", "more", "lots", "off"};

static RRSettings *store;
static RRCopFrequency current;
static char converted[4][256];

uint32_t rr_cop_frequency_interval(RRCopFrequency choice)
{
    return choice == RR_COP_FREQUENCY_MORE ? 2731u : choice == RR_COP_FREQUENCY_LOTS ? 1365u : 0u;
}

bool rr_cop_frequency_extra_due(RRCopFrequency choice, uint32_t frame, bool network, bool cop_out, int player_z,
                                int finish_z)
{
    uint32_t interval = rr_cop_frequency_interval(choice);
    if (!interval || network || cop_out || !frame || frame % interval) return false;
    return !finish_z || player_z + RR_COP_FREQUENCY_AHEAD_MAX < finish_z;
}

bool rr_cop_frequency_extra_ready(RRCopFrequency choice, uint32_t frame, bool network, bool cop_out, int player_z,
                                  int finish_z, bool road_clear, bool *waiting)
{
    if (rr_cop_frequency_extra_due(choice, frame, network, cop_out, player_z, finish_z)) *waiting = true;
    else if (*waiting && (!rr_cop_frequency_interval(choice) || network || cop_out ||
                          (finish_z && player_z + RR_COP_FREQUENCY_AHEAD_MAX >= finish_z)))
        *waiting = false;
    if (!*waiting || !road_clear) return false;
    *waiting = false;
    return true;
}

bool rr_cop_frequency_spawn_steps(int player_tile, int far_tile, int *first, int *last)
{
    int cap = far_tile - player_tile - 1;
    if (cap < 0) return false;
    *first = RR_COP_FREQUENCY_AHEAD_MIN / 256 < cap ? RR_COP_FREQUENCY_AHEAD_MIN / 256 : cap;
    *last = RR_COP_FREQUENCY_AHEAD_MAX / 256 < cap ? RR_COP_FREQUENCY_AHEAD_MAX / 256 : cap;
    return true;
}

bool rr_cop_frequency_tile_clear(int branches, int center, int left_edge, int right_edge)
{
    int lane = center >> 8;
    return branches == 1 && left_edge <= lane && lane <= right_edge;
}

bool rr_cop_frequency_refuses(RRCopFrequency choice, bool network)
{
    return choice == RR_COP_FREQUENCY_OFF && !network;
}

const char *rr95_cop_frequency_name(RRCopFrequency choice)
{
    return choice >= 0 && choice < RR_COP_FREQUENCY_COUNT ? log_names[choice] : "normal";
}

static void log_choice(RRCopFrequency choice)
{
    if (choice == RR_COP_FREQUENCY_NORMAL) shim_log("cop frequency: normal, only the course's own cops");
    else if (choice == RR_COP_FREQUENCY_OFF) shim_log("cop frequency: off, no cops in single-player races");
    else shim_log("cop frequency: %s, an extra cop ahead every %u ticks", log_names[choice],
                  (unsigned)rr_cop_frequency_interval(choice));
}

static RRStatus put(RRSettingsKey *key, RRCopFrequency choice)
{
    return rr_feature_value_put(key, "RR95CopFrequency", (uint32_t)choice, false);
}

bool rr95_cop_frequency_startup(RRSettings *settings)
{
    store = settings;
    current = RR_COP_FREQUENCY_NORMAL;
    if (!settings) return false;
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key);
    if (status != RR_OK) return false;
    uint32_t stored = 0;
    RRStatus found = rr_feature_choice_get(key, "RR95CopFrequency", RR_COP_FREQUENCY_COUNT, &stored);
    RRCopFrequency choice = RR_COP_FREQUENCY_NORMAL;
    if (found == RR_ERROR_NOT_FOUND) status = put(key, choice);
    else if (found == RR_OK) choice = (RRCopFrequency)stored;
    else shim_log("cop frequency: unreadable setting, using normal");
    rr_settings_close_key(key);
    if (status != RR_OK || rr_settings_flush(settings) != RR_OK) return false;
    current = choice;
    log_choice(choice);
    return true;
}

RRCopFrequency rr95_cop_frequency_choice(void) { return current; }

bool rr95_cop_frequency_select(RRCopFrequency choice)
{
    if (!store || choice < 0 || choice >= RR_COP_FREQUENCY_COUNT) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = put(key, choice);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) {
        put(key, current);
        rr_settings_close_key(key);
        shim_log("cop frequency: could not save the choice (status %d)", (int)status);
        return false;
    }
    rr_settings_close_key(key);
    current = choice;
    log_choice(choice);
    return true;
}

char *rr95_cop_frequency_text(RRCopFrequencyText text, RRCopFrequency choice)
{
    unsigned language = rr_display_language();
    if (language >= 6) language = 0;
    if (text == RR_COP_FREQUENCY_NAME) {
        if (choice < 0 || choice >= RR_COP_FREQUENCY_COUNT) return "";
        rr_display_ansi(names[language][choice], converted[3], sizeof converted[3]);
        return converted[3];
    }
    if (text < 0 || text > RR_COP_FREQUENCY_ERROR) return "";
    rr_display_ansi(words[language][text], converted[text], sizeof converted[text]);
    return converted[text];
}
