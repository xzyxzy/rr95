#include "cop_aggression.h"
#include "../app/display_strings.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"

void shim_log(const char *format, ...);

static const char *const words[6][3] = {
    {"Cop Aggression", "How hard cops chase and fight you. Normal is the original.",
     "Could not save this choice. The previous setting was kept."},
    {"Polizei-Aggressivität", "Wie hart Polizisten dich jagen und bekämpfen. Normal ist das Original.",
     "Auswahl nicht gespeichert. Die vorherige Einstellung bleibt erhalten."},
    {"Agressivité des flics", "À quel point les flics vous traquent et frappent. Normale est l'original.",
     "Choix non enregistré. Le réglage précédent est conservé."},
    {"Aggressività polizia", "Quanto i poliziotti ti inseguono e ti colpiscono. Normale è l'originale.",
     "Impossibile salvare la scelta. È stata mantenuta l'impostazione precedente."},
    {"Agresividad policial", "Con qué dureza te persiguen y golpean los policías. Normal es la original.",
     "No se pudo guardar la opción. Se ha conservado el ajuste anterior."},
    {"Poliisien rajuus", "Kuinka kovaa poliisit jahtaavat ja lyövät sinua. Normaali on alkuperäinen.",
     "Valintaa ei voitu tallentaa. Edellinen asetus säilytettiin."}
};
static const char *const names[6][RR_COP_AGGRESSION_COUNT] = {
    {"Calm", "Normal", "Mean"},
    {"Ruhig", "Normal", "Fies"},
    {"Calme", "Normale", "Méchante"},
    {"Calma", "Normale", "Cattiva"},
    {"Tranquila", "Normal", "Feroz"},
    {"Rauhallinen", "Normaali", "Ilkeä"}
};
static const char *const log_names[RR_COP_AGGRESSION_COUNT] = {"calm", "normal", "mean"};

static RRSettings *store;
static RRCopAggression current = RR_COP_AGGRESSION_NORMAL;
static char converted[4][256];

RRCopAggression rr_cop_aggression_effective(RRCopAggression choice, bool network)
{
    return network || choice < 0 || choice >= RR_COP_AGGRESSION_COUNT ? RR_COP_AGGRESSION_NORMAL : choice;
}

int rr_cop_aggression_range(RRCopAggression choice, int stock)
{
    return choice == RR_COP_AGGRESSION_CALM ? RR_COP_AGGRESSION_CALM_RANGE :
           choice == RR_COP_AGGRESSION_MEAN ? RR_COP_AGGRESSION_MEAN_RANGE : stock;
}

int rr_cop_aggression_top_speed(RRCopAggression choice, int full)
{
    return choice == RR_COP_AGGRESSION_CALM ? full * RR_COP_AGGRESSION_CALM_SPEED / 100 : full;
}

int rr_cop_aggression_start_grudge(RRCopAggression choice, int resting)
{
    return choice == RR_COP_AGGRESSION_MEAN ? resting + RR_COP_AGGRESSION_MEAN_GRUDGE : resting;
}

int rr_cop_aggression_fade(RRCopAggression choice, int grudge, int resting)
{
    if (choice != RR_COP_AGGRESSION_CALM) return grudge;
    if (grudge > resting) return grudge - resting > RR_COP_AGGRESSION_FADE ? grudge - RR_COP_AGGRESSION_FADE : resting;
    return resting - grudge > RR_COP_AGGRESSION_FADE ? grudge + RR_COP_AGGRESSION_FADE : resting;
}

bool rr_cop_aggression_sag(RRCopAggression choice, int *speed, int full)
{
    if (choice == RR_COP_AGGRESSION_MEAN) return false;
    if (choice != RR_COP_AGGRESSION_CALM) return --*speed < 50;
    int top = rr_cop_aggression_top_speed(choice, full);
    if (--*speed < 50 || *speed > top) *speed = top;
    return false;
}

const char *rr95_cop_aggression_name(RRCopAggression choice)
{
    return choice >= 0 && choice < RR_COP_AGGRESSION_COUNT ? log_names[choice] : "normal";
}

static RRStatus put(RRSettingsKey *key, RRCopAggression choice)
{
    return rr_feature_value_put(key, "RR95CopAggression", (uint32_t)choice, false);
}

bool rr95_cop_aggression_startup(RRSettings *settings)
{
    store = settings;
    current = RR_COP_AGGRESSION_NORMAL;
    if (!settings) return false;
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key);
    if (status != RR_OK) return false;
    uint32_t stored = 0;
    RRStatus found = rr_feature_choice_get(key, "RR95CopAggression", RR_COP_AGGRESSION_COUNT, &stored);
    RRCopAggression choice = RR_COP_AGGRESSION_NORMAL;
    if (found == RR_ERROR_NOT_FOUND) status = put(key, choice);
    else if (found == RR_OK) choice = (RRCopAggression)stored;
    else shim_log("cop aggression: unreadable setting, using normal");
    rr_settings_close_key(key);
    if (status != RR_OK || rr_settings_flush(settings) != RR_OK) return false;
    current = choice;
    shim_log("cop aggression: %s", log_names[choice]);
    return true;
}

RRCopAggression rr95_cop_aggression_choice(void) { return current; }

bool rr95_cop_aggression_select(RRCopAggression choice)
{
    if (!store || choice < 0 || choice >= RR_COP_AGGRESSION_COUNT) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = put(key, choice);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) {
        put(key, current);
        rr_settings_close_key(key);
        shim_log("cop aggression: could not save the choice (status %d)", (int)status);
        return false;
    }
    rr_settings_close_key(key);
    current = choice;
    shim_log("cop aggression: %s", log_names[choice]);
    return true;
}

char *rr95_cop_aggression_text(RRCopAggressionText text, RRCopAggression choice)
{
    unsigned language = rr_display_language();
    if (language >= 6) language = 0;
    if (text == RR_COP_AGGRESSION_NAME) {
        if (choice < 0 || choice >= RR_COP_AGGRESSION_COUNT) return "";
        rr_display_ansi(names[language][choice], converted[3], sizeof converted[3]);
        return converted[3];
    }
    if (text < 0 || text > RR_COP_AGGRESSION_ERROR) return "";
    rr_display_ansi(words[language][text], converted[text], sizeof converted[text]);
    return converted[text];
}
