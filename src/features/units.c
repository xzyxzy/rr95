#include "units.h"
#include "../compat/units_bridge.h"
#include "../app/display_strings.h"
#include "../settings/settings_schema.h"

static RRSettings *store;
static RRUnits preference;
static const char *const names[6][RR_UNITS_COUNT] = {
    {"Automatic", "Metric", "Imperial"},
    {"Automatisch", "Metrisch", "Imperial"},
    {"Automatique", "Métrique", "Impérial"},
    {"Automatico", "Metrico", "Imperiale"},
    {"Automático", "Métrico", "Imperial"},
    {"Automaattinen", "Metrinen", "Imperiaalinen"}
};
static const char *const words[6][4] = {
    {"Language & Units", "Units", "Automatic units follow the system's regional setting.",
     "Could not save units. The previous choices were kept."},
    {"Sprache & Einheiten", "Einheiten", "Automatische Einheiten folgen den regionalen Systemeinstellungen.",
     "Einheiten nicht gespeichert. Die vorherige Auswahl bleibt erhalten."},
    {"Langue & Unités", "Unités", "Les unités automatiques suivent les paramètres régionaux du système.",
     "Impossible d'enregistrer les unités. Les choix précédents sont conservés."},
    {"Lingua & Unità", "Unità", "Le unità automatiche seguono le impostazioni regionali del sistema.",
     "Impossibile salvare le unità. Le scelte precedenti sono state mantenute."},
    {"Idioma & Unidades", "Unidades", "Las unidades automáticas siguen la configuración regional del sistema.",
     "No se pudieron guardar las unidades. Se han conservado las opciones anteriores."},
    {"Kieli & Yksiköt", "Yksiköt", "Automaattiset yksiköt seuraavat järjestelmän alueasetuksia.",
     "Yksiköitä ei voitu tallentaa. Edelliset valinnat säilytettiin."}
};
static char converted_names[RR_UNITS_COUNT][64], converted[4][256];

static RRStatus read_choice(RRSettingsKey *key, uint32_t *choice)
{
    RRSettingType type;
    size_t size = sizeof *choice;
    RRStatus status = rr_settings_get(key, "RR95Units", &type, choice, &size);
    if (status == RR_OK && (type != RR_SETTING_UINT32 || size != sizeof *choice || *choice >= RR_UNITS_COUNT))
        return RR_ERROR_ARGUMENT;
    return status;
}

bool rr95_units_startup(RRSettings *settings)
{
    store = settings;
    preference = RR_UNITS_AUTO;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    uint32_t choice = RR_UNITS_AUTO;
    RRStatus status = read_choice(key, &choice);
    if (status == RR_OK) preference = (RRUnits)choice;
    else if (status == RR_ERROR_NOT_FOUND || status == RR_ERROR_ARGUMENT || status == RR_ERROR_BUFFER_SIZE) {
        choice = RR_UNITS_AUTO;
        status = rr_settings_set(key, "RR95Units", RR_SETTING_UINT32, &choice, sizeof choice);
    }
    rr_settings_close_key(key);
    return status == RR_OK && rr_settings_flush(settings) == RR_OK;
}

RRUnits rr95_units_choice(void) { return preference; }

int rr95_units_metric(int automatic)
{
    return preference == RR_UNITS_AUTO ? automatic : preference == RR_UNITS_METRIC;
}

bool rr95_units_select(RRUnits choice)
{
    if (!store || choice < 0 || choice >= RR_UNITS_COUNT) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, false, &key) != RR_OK) return false;
    uint32_t previous = 0, next = (uint32_t)choice;
    RRStatus status = read_choice(key, &previous);
    if (status != RR_OK) { rr_settings_close_key(key); return false; }
    status = rr_settings_set(key, "RR95Units", RR_SETTING_UINT32, &next, sizeof next);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) rr_settings_set(key, "RR95Units", RR_SETTING_UINT32, &previous, sizeof previous);
    rr_settings_close_key(key);
    if (status != RR_OK) return false;
    preference = choice;
    return true;
}

char *rr95_units_name(RRUnits choice)
{
    if (choice < 0 || choice >= RR_UNITS_COUNT) return "";
    rr_display_ansi(names[rr_display_language()][choice], converted_names[choice], sizeof converted_names[choice]);
    return converted_names[choice];
}

char *rr95_units_text(RRUnitsText text)
{
    if (text < 0 || text > RR_UNITS_ERROR) return "";
    rr_display_ansi(words[rr_display_language()][text], converted[text], sizeof converted[text]);
    return converted[text];
}
