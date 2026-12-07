#include "rider_aggression.h"
#include "../app/display_strings.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"

void shim_log(const char *format, ...);

static const char *const words[6][3] = {
    {"Rider Aggression", "How readily computer riders pick fights. Normal is the original.",
     "Could not save this choice. The previous setting was kept."},
    {"Fahrer-Aggressivität", "Wie schnell Computerfahrer Streit anfangen. Normal ist das Original.",
     "Auswahl nicht gespeichert. Die vorherige Einstellung bleibt erhalten."},
    {"Agressivité des pilotes", "À quel point les pilotes cherchent la bagarre. Normale est l'original.",
     "Choix non enregistré. Le réglage précédent est conservé."},
    {"Aggressività piloti", "Quanto i piloti del computer cercano la rissa. Normale è l'originale.",
     "Impossibile salvare la scelta. È stata mantenuta l'impostazione precedente."},
    {"Agresividad de pilotos", "Con qué facilidad los pilotos de la CPU buscan pelea. Normal es la original.",
     "No se pudo guardar la opción. Se ha conservado el ajuste anterior."},
    {"Kuskien aggressiivisuus", "Kuinka herkästi tietokonekuskit haastavat riitaa. Normaali on alkuperäinen.",
     "Valintaa ei voitu tallentaa. Edellinen asetus säilytettiin."}
};
static const char *const names[6][RR_RIDER_AGGRESSION_COUNT] = {
    {"Calm", "Normal", "Mean", "None"},
    {"Ruhig", "Normal", "Fies", "Keine"},
    {"Calme", "Normale", "Méchante", "Aucune"},
    {"Calma", "Normale", "Cattiva", "Nessuna"},
    {"Tranquila", "Normal", "Feroz", "Ninguna"},
    {"Rauhallinen", "Normaali", "Ilkeä", "Ei lainkaan"}
};
static const char *const log_names[RR_RIDER_AGGRESSION_COUNT] = {"calm", "normal", "mean", "none"};

static RRSettings *store;
static RRRiderAggression current = RR_RIDER_AGGRESSION_NORMAL;
static char converted[4][256];

int rr_rider_aggression_chance(RRRiderAggression choice, int chance)
{
    if (choice == RR_RIDER_AGGRESSION_CALM) return chance / 2;
    if (choice != RR_RIDER_AGGRESSION_MEAN) return chance;
    return chance * 2 < RR_RIDER_AGGRESSION_CHANCE_MAX ? chance * 2 : RR_RIDER_AGGRESSION_CHANCE_MAX;
}

int rr_rider_aggression_threshold(RRRiderAggression choice, int threshold)
{
    return choice == RR_RIDER_AGGRESSION_CALM ? threshold * 5 / 4 :
           choice == RR_RIDER_AGGRESSION_MEAN ? threshold * 4 / 5 : threshold;
}

int rr_rider_aggression_guard(RRRiderAggression choice, int frames)
{
    return choice == RR_RIDER_AGGRESSION_CALM ? frames * 3 / 2 :
           choice == RR_RIDER_AGGRESSION_MEAN ? frames * 2 / 3 : frames;
}

bool rr_rider_aggression_refuses(RRRiderAggression choice, bool target_is_player)
{
    return choice == RR_RIDER_AGGRESSION_NONE && target_is_player;
}

RRRiderAggression rr_rider_aggression_effective(RRRiderAggression choice, bool computer_rider, bool network)
{
    return computer_rider && !network && choice >= 0 && choice < RR_RIDER_AGGRESSION_COUNT ? choice
                                                                                           : RR_RIDER_AGGRESSION_NORMAL;
}

const char *rr95_rider_aggression_name(RRRiderAggression choice)
{
    return choice >= 0 && choice < RR_RIDER_AGGRESSION_COUNT ? log_names[choice] : "normal";
}

static void log_choice(RRRiderAggression choice)
{
    if (choice == RR_RIDER_AGGRESSION_NORMAL) shim_log("rider aggression: normal, the original fights");
    else if (choice == RR_RIDER_AGGRESSION_NONE) shim_log("rider aggression: none, computer riders never attack you");
    else shim_log("rider aggression: %s for computer riders in single-player races", log_names[choice]);
}

static RRStatus put(RRSettingsKey *key, RRRiderAggression choice)
{
    return rr_feature_value_put(key, "RR95RiderAggression", (uint32_t)choice, false);
}

bool rr95_rider_aggression_startup(RRSettings *settings)
{
    store = settings;
    current = RR_RIDER_AGGRESSION_NORMAL;
    if (!settings) return false;
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key);
    if (status != RR_OK) return false;
    uint32_t stored = 0;
    RRStatus found = rr_feature_choice_get(key, "RR95RiderAggression", RR_RIDER_AGGRESSION_COUNT, &stored);
    RRRiderAggression choice = RR_RIDER_AGGRESSION_NORMAL;
    if (found == RR_ERROR_NOT_FOUND) status = put(key, choice);
    else if (found == RR_OK) choice = (RRRiderAggression)stored;
    else shim_log("rider aggression: unreadable setting, using normal");
    rr_settings_close_key(key);
    if (status != RR_OK || rr_settings_flush(settings) != RR_OK) return false;
    current = choice;
    log_choice(choice);
    return true;
}

RRRiderAggression rr95_rider_aggression_choice(void) { return current; }

bool rr95_rider_aggression_select(RRRiderAggression choice)
{
    if (!store || choice < 0 || choice >= RR_RIDER_AGGRESSION_COUNT) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = put(key, choice);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) {
        put(key, current);
        rr_settings_close_key(key);
        shim_log("rider aggression: could not save the choice (status %d)", (int)status);
        return false;
    }
    rr_settings_close_key(key);
    current = choice;
    log_choice(choice);
    return true;
}

char *rr95_rider_aggression_text(RRRiderAggressionText text, RRRiderAggression choice)
{
    unsigned language = rr_display_language();
    if (language >= 6) language = 0;
    if (text == RR_RIDER_AGGRESSION_NAME) {
        if (choice < 0 || choice >= RR_RIDER_AGGRESSION_COUNT) return "";
        rr_display_ansi(names[language][choice], converted[3], sizeof converted[3]);
        return converted[3];
    }
    if (text < 0 || text > RR_RIDER_AGGRESSION_ERROR) return "";
    rr_display_ansi(words[language][text], converted[text], sizeof converted[text]);
    return converted[text];
}
