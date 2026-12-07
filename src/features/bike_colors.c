#include "bike_colors.h"
#include "../app/display_strings.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"

#include <string.h>

extern uint8_t g_abRiderSkinRemap[15][256];
void shim_log(const char *format, ...);

static const char *const words[6][3] = {
    {"Bike Colors", "Bike and rider paint: PC original, fixed to match the 3DO, or Saturn.",
     "Could not save this choice. The previous colors were kept."},
    {"Motorradfarben", "Farben von Motorrad und Fahrer: PC-Original, wie 3DO korrigiert oder Saturn.",
     "Auswahl nicht gespeichert. Die vorherigen Farben bleiben erhalten."},
    {"Couleurs des motos", "Couleurs moto et pilote : PC d'origine, corrigées comme la 3DO, ou Saturn.",
     "Choix non enregistré. Les couleurs précédentes sont conservées."},
    {"Colori delle moto", "Colori di moto e pilota: originali PC, corretti come su 3DO, o Saturn.",
     "Impossibile salvare la scelta. Sono stati mantenuti i colori precedenti."},
    {"Colores de moto", "Colores de moto y piloto: originales de PC, corregidos como en 3DO, o Saturn.",
     "No se pudo guardar la opción. Se han conservado los colores anteriores."},
    {"Pyörien värit", "Pyörän ja kuljettajan värit: PC:n omat, 3DO:n mukaan korjatut tai Saturn.",
     "Valintaa ei voitu tallentaa. Edelliset värit säilytettiin."}
};
static const char *const names[6][RR_BIKE_COLORS_COUNT] = {
    {"Original", "Fixed (Like 3DO)", "Saturn"},
    {"Original", "Korrigiert (wie 3DO)", "Saturn"},
    {"Originales", "Corrigées (comme 3DO)", "Saturn"},
    {"Originali", "Corretti (come 3DO)", "Saturn"},
    {"Originales", "Corregidos (como 3DO)", "Saturn"},
    {"Alkuperäiset", "Korjatut (kuin 3DO)", "Saturn"}
};

static uint8_t original[15][256];
static bool captured, known;
static RRSettings *store;
static RRBikeColors current;
static char converted[4][256];

static uint32_t table_hash(const uint8_t *bytes, size_t count)
{
    uint32_t hash = 0x811c9dc5u;
    while (count--) hash = (hash ^ *bytes++) * 0x01000193u;
    return hash;
}

static void build(RRBikeColors choice, uint8_t out[15][256])
{
    if (choice == RR_BIKE_COLORS_SATURN) {
        memcpy(out, rr95_saturn_bike_colors, sizeof original);
        return;
    }
    memcpy(out, original, sizeof original);
    if (choice == RR_BIKE_COLORS_FIXED) {
        memcpy(out[0], original[5], 5 * 256);
        memcpy(out[5], original[0], 5 * 256);
    }
}

static void apply(RRBikeColors choice)
{
    build(choice, g_abRiderSkinRemap);
}

static void log_choice(RRBikeColors choice)
{
    shim_log("bike colors: %s", choice == RR_BIKE_COLORS_FIXED ? "fixed, like the 3DO"
                                : choice == RR_BIKE_COLORS_SATURN ? "Saturn" : "original");
}

static RRStatus put(RRSettingsKey *key, RRBikeColors choice)
{
    return rr_feature_value_put(key, "RR95BikeColors", (uint32_t)choice, false);
}

bool rr95_bike_colors_startup(RRSettings *settings)
{
    if (!captured) {
        memcpy(original, g_abRiderSkinRemap, sizeof original);
        known = table_hash(&original[0][0], sizeof original) == 0x6c2053f7u;
        captured = true;
    }
    memcpy(g_abRiderSkinRemap, original, sizeof original);
    store = settings;
    current = RR_BIKE_COLORS_ORIGINAL;
    if (!settings) return false;
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key);
    if (status != RR_OK) return false;
    uint32_t stored = 0;
    RRStatus found = rr_feature_choice_get(key, "RR95BikeColors", RR_BIKE_COLORS_COUNT, &stored);
    RRBikeColors choice = RR_BIKE_COLORS_ORIGINAL;
    if (found == RR_ERROR_NOT_FOUND) status = put(key, choice);
    else if (found == RR_OK) choice = (RRBikeColors)stored;
    else shim_log("bike colors: unreadable setting, using the original colors");
    rr_settings_close_key(key);
    if (status != RR_OK || rr_settings_flush(settings) != RR_OK) return false;
    if (!known) {
        shim_log("bike colors: unexpected remap table, colors left as shipped");
        return true;
    }
    apply(choice);
    current = choice;
    log_choice(choice);
    return true;
}

bool rr95_bike_colors_available(void) { return captured && known; }

bool rr95_bike_colors_rows(RRBikeColors choice, uint8_t out[15][256])
{
    if (!captured || !known || choice < 0 || choice >= RR_BIKE_COLORS_COUNT) return false;
    build(choice, out);
    return true;
}
RRBikeColors rr95_bike_colors_choice(void) { return current; }

bool rr95_bike_colors_select(RRBikeColors choice)
{
    if (!store || !known || choice < 0 || choice >= RR_BIKE_COLORS_COUNT) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = put(key, choice);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) {
        put(key, current);
        rr_settings_close_key(key);
        shim_log("bike colors: could not save the choice (status %d)", (int)status);
        return false;
    }
    rr_settings_close_key(key);
    apply(choice);
    current = choice;
    log_choice(choice);
    return true;
}

char *rr95_bike_colors_text(RRBikeColorsText text, RRBikeColors choice)
{
    unsigned language = rr_display_language();
    if (language >= 6) language = 0;
    if (text == RR_BIKE_COLORS_NAME) {
        if (choice < 0 || choice >= RR_BIKE_COLORS_COUNT) return "";
        rr_display_ansi(names[language][choice], converted[3], sizeof converted[3]);
        return converted[3];
    }
    if (text < 0 || text > RR_BIKE_COLORS_ERROR) return "";
    rr_display_ansi(words[language][text], converted[text], sizeof converted[text]);
    return converted[text];
}
