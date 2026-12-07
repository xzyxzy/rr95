#include "language.h"
#include "../compat/language_bridge.h"
#include "../app/display_strings.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"
#include "MENUINPUT.H"
#include "SAVEGAME.H"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern HINSTANCE g_hInstance;
extern char *g_pszLocaleBuffer;
extern int g_nLocaleStringBase;
extern char g_szEmptyTimeText[13];
extern MenuControl g_restroomControls[RESTROOM_CONTROL_COUNT];
char **__fastcall LoadLocalizedStrings(HINSTANCE module, UINT base, char **buffer);
void __fastcall FreeLocalizedStrings(void *table, void *buffer);
DWORD *__fastcall PoolAlloc(unsigned int bytes);
void __fastcall PoolFree(void *allocation);
void shim_log(const char *format, ...);

static const LCID locales[RR_LANGUAGE_COUNT] = {0, 0x409, 0x407, 0x40c, 0x410, 0x40a, 0x40b};
static const char *const names[RR_LANGUAGE_COUNT] = {"", "English", "Deutsch", "Français", "Italiano", "Español", "Suomi"};
static const char *const words[6][4] = {
    {"Language", "Left/Right, then Apply. Current: %s.",
     "Could not load or save this language. The previous language was kept.", "Automatic"},
    {"Sprache", "Links/Rechts, dann Übernehmen. Aktuell: %s.",
     "Sprache nicht geladen oder gespeichert. Die vorherige Sprache bleibt erhalten.", "Automatisch"},
    {"Langue", "Gauche/Droite, puis Appliquer. Actuelle : %s.",
     "Impossible de charger ou d'enregistrer la langue. La langue précédente est conservée.", "Automatique"},
    {"Lingua", "Sinistra/Destra, poi Applica. Attuale: %s.",
     "Impossibile caricare o salvare la lingua. La lingua precedente è stata mantenuta.", "Automatico"},
    {"Idioma", "Izquierda/Derecha y Aplicar. Actual: %s.",
     "No se pudo cargar o guardar el idioma. Se ha conservado el anterior.", "Automático"},
    {"Kieli", "Vasen/Oikea, sitten Käytä. Nykyinen: %s.",
     "Kieltä ei voitu ladata tai tallentaa. Edellinen kieli säilytettiin.", "Automaattinen"}
};

typedef struct LanguageTable {
    LCID locale;
    HINSTANCE module;
    char **table, **original;
    char *buffer;
    int count;
    bool filter_ready;
} LanguageTable;

/* Six explicit locales plus a possible non-default system sublanguage. Keep
 * resource buffers alive for cached game pointers, bounded across repeated changes. */
static LanguageTable tables[RR_LANGUAGE_COUNT];
static unsigned table_count;
static void *owned[RR_LANGUAGE_COUNT * 2 + 2];
static unsigned owned_count;
static RRSettings *store;
static char directory[MAX_PATH];
static RRLanguage preference;
static LCID effective_locale;
static bool preparing, released;
static char converted[3][512], converted_names[RR_LANGUAGE_COUNT][64];

static unsigned translation(void)
{
    for (unsigned i = 1; i < RR_LANGUAGE_COUNT; ++i)
        if (PRIMARYLANGID(effective_locale) == PRIMARYLANGID(locales[i])) return i - 1;
    return 0;
}

static const char *effective_name(void)
{
    for (unsigned i = 1; i < RR_LANGUAGE_COUNT; ++i)
        if (PRIMARYLANGID(effective_locale) == PRIMARYLANGID(locales[i])) return names[i];
    static char name[128];
    if (effective_locale && GetLocaleInfoA(effective_locale, LOCALE_SENGLANGUAGE, name, sizeof name)) return name;
    return names[RR_LANGUAGE_ENGLISH];
}

RRLanguage rr95_language_choice(void) { return preference; }

char *rr95_language_name(RRLanguage choice)
{
    if (choice < 0 || choice >= RR_LANGUAGE_COUNT) return "";
    rr_display_ansi(choice ? names[choice] : words[translation()][3], converted_names[choice], 64);
    return converted_names[choice];
}

char *rr95_language_text(RRLanguageText text)
{
    if (text < 0 || text > RR_LANGUAGE_ERROR) return "";
    const char *format = words[translation()][text];
    char utf8[512], current[256];
    if (text == RR_LANGUAGE_HELP) {
        const char *actual = effective_name();
        if (!preference) snprintf(current, sizeof current, "%s (%s)", words[translation()][3], actual);
        else snprintf(current, sizeof current, "%s", actual);
        snprintf(utf8, sizeof utf8, format, current);
        format = utf8;
    }
    rr_display_ansi(format, converted[text], sizeof converted[text]);
    return converted[text];
}

bool rr95_language_startup(RRSettings *settings, const char *data_directory)
{
    store = settings;
    preference = RR_LANGUAGE_AUTO;
    effective_locale = 0;
    preparing = released = false;
    if (!settings || !data_directory || strlen(data_directory) >= sizeof directory) return false;
    strcpy(directory, data_directory);
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key);
    if (status != RR_OK) return false;
    uint8_t bytes[4] = {0};
    size_t size = sizeof bytes;
    RRSettingType type;
    RRStatus found = rr_settings_get(key, "RR95Language", &type, bytes, &size);
    if (found == RR_ERROR_NOT_FOUND) status = rr_feature_value_put(key, "RR95Language", RR_LANGUAGE_AUTO, false);
    else if (found == RR_OK && size == sizeof bytes && type == RR_SETTING_UINT32) {
        uint32_t value = bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
        if (value < RR_LANGUAGE_COUNT) preference = (RRLanguage)value;
    } else if (found != RR_OK && found != RR_ERROR_BUFFER_SIZE) status = found;
    rr_settings_close_key(key);
    return status == RR_OK && rr_settings_flush(store) == RR_OK;
}

uint32_t rr95_language_requested_locale(uint32_t system_locale)
{
    return preference ? locales[preference] : system_locale;
}

uint32_t rr95_language_error_locale(uint32_t system_locale)
{
    return effective_locale ? effective_locale : rr95_language_requested_locale(system_locale);
}

int rr95_language_report_fallback(int failed)
{
    if (failed) return 1;
    shim_log("language: requested text unavailable, using English");
    return 0;
}

static bool counts(HINSTANCE module, int *bytes, int *count)
{
    char header[32], extra;
    return LoadStringA(module, 0, header, sizeof header) &&
           sscanf(header, "%d %d %c", bytes, count, &extra) == 2 &&
           *count >= 505 && *count < 3000 && *bytes >= *count && *bytes <= 1024 * 1024;
}

static int checked_string(HINSTANCE module, UINT id, char *text, int capacity)
{
    const WCHAR *wide = NULL;
    int length = LoadStringW(module, id, (LPWSTR)&wide, 0);
    if (!length) return 0;
    int bytes = WideCharToMultiByte(CP_ACP, 0, wide, length, NULL, 0, NULL, NULL);
    if (!bytes || bytes >= capacity) return -1;
    return LoadStringA(module, id, text, capacity);
}

/* Validate the original decoder's remaining-byte and continuation rules before
 * handing it a new table. A damaged DLL must not corrupt the running language. */
static bool valid_module(HINSTANCE module)
{
    int bytes, count;
    if (!counts(module, &bytes, &count)) return false;
    char *text = malloc((size_t)bytes);
    if (!text) return false;
    int remaining = bytes;
    bool valid = true;
    for (int i = count; i && valid; --i) {
        int length = checked_string(module, (UINT)i, text, remaining);
        if (length < 0) { valid = false; break; }
        if (!length) continue;
        unsigned continuations = 0;
        while (text[length - 1] == (char)-1) {
            if (length < 2 || ++continuations > 256) { valid = false; break; }
            UINT id = (UINT)(3000 + (signed char)text[length - 2]);
            remaining += 2 - length;
            if (remaining < 2) { valid = false; break; }
            length = checked_string(module, id, text, remaining);
            if (length <= 0) { valid = false; break; }
        }
        remaining -= length + 1;
        if (remaining < 1 && i > 1) valid = false;
    }
    const UINT required[] = {72, 86, 143, 366, 371, 394, 431, 504, 505};
    for (unsigned i = 0; i < sizeof required / sizeof required[0] && valid; ++i)
        valid = LoadStringA(module, required[i], text, bytes) != 0;
    free(text);
    return valid;
}

void *rr95_language_locale_loaded(uint32_t locale, void *module)
{
    if (!module) return NULL;
    if (!valid_module(module)) {
        shim_log("language: invalid text library for locale %lx", (unsigned long)locale);
        FreeLibrary(module);
        return NULL;
    }
    effective_locale = locale;
    g_nLocaleStringBase = -1;
    return rr95_display_locale_loaded(locale, module);
}

/* Startup strings outlive the race arena's rewind marks. Live replacements must
 * use the same independent lifetime, not the game's transient PoolAlloc arena. */
void *rr95_language_alloc(uint32_t base, uint32_t bytes)
{
    if (base) return PoolAlloc(bytes);
    if (owned_count == sizeof owned / sizeof owned[0]) return NULL;
    void *allocation = malloc(bytes);
    if (allocation) owned[owned_count++] = allocation;
    return allocation;
}

void rr95_language_free(void *allocation)
{
    if (!allocation) return;
    for (unsigned i = 0; i < owned_count; ++i) {
        if (owned[i] == allocation) {
            owned[i] = owned[--owned_count];
            free(allocation);
            return;
        }
    }
    PoolFree(allocation);
}

static LanguageTable *remember(HINSTANCE module, LCID locale, char **table, char *buffer)
{
    int bytes, count;
    if (table_count >= RR_LANGUAGE_COUNT || !counts(module, &bytes, &count)) return NULL;
    char **original = malloc(((size_t)count + 1) * sizeof *original);
    if (!original) return NULL;
    memcpy(original, table, ((size_t)count + 1) * sizeof *original);
    LanguageTable *entry = &tables[table_count++];
    *entry = (LanguageTable){locale, module, table, original, buffer, count, false};
    return entry;
}

char **rr95_language_table_loaded(void *module, uint32_t base, char **table, char *buffer)
{
    if (preparing || base || !table) return table;
    if (remember(module, effective_locale, table, buffer)) return table;
    FreeLocalizedStrings(table, buffer);
    shim_log("language: cannot retain the text table");
    return NULL;
}

static HINSTANCE open_module(LCID locale)
{
    char abbreviation[8], path[MAX_PATH];
    if (!GetLocaleInfoA(locale, LOCALE_SABBREVLANGNAME, abbreviation, sizeof abbreviation)) return NULL;
    int length = snprintf(path, sizeof path, "%s\\TEXT\\%s.dll", directory, abbreviation);
    if (length < 0 || length >= (int)sizeof path) return NULL;
    return LoadLibraryExA(path, NULL, LOAD_LIBRARY_AS_DATAFILE);
}

static LanguageTable *cached(LCID locale)
{
    for (unsigned i = 0; i < table_count; ++i) if (tables[i].locale == locale) return &tables[i];
    return NULL;
}

bool rr95_language_available(RRLanguage choice)
{
    if (choice < 0 || choice >= RR_LANGUAGE_COUNT) return false;
    if (!choice || cached(locales[choice])) return true;
    HINSTANCE module = open_module(locales[choice]);
    if (!module) return false;
    bool valid = valid_module(module);
    FreeLibrary(module);
    return valid;
}

static LanguageTable *load_table(LCID locale)
{
    LanguageTable *entry = cached(locale);
    if (entry) return entry;
    HINSTANCE module = open_module(locale);
    if (!module) return NULL;
    if (!valid_module(module)) { FreeLibrary(module); return NULL; }
    char *buffer = NULL;
    preparing = true;
    char **table = LoadLocalizedStrings(module, 0, &buffer);
    preparing = false;
    entry = table ? remember(module, locale, table, buffer) : NULL;
    if (!entry) {
        FreeLocalizedStrings(table, buffer);
        FreeLibrary(module);
    }
    return entry;
}

static bool select_language(RRLanguage choice, bool save_units, RRUnits units)
{
    if (!store || choice < 0 || choice >= RR_LANGUAGE_COUNT) return false;
    if (save_units && (units < 0 || units >= RR_UNITS_COUNT)) return false;
    LanguageTable *old = cached(effective_locale);
    if (!old || old->table != g_pLocaleStrings) return false;
    LCID locale = choice ? locales[choice] : GetThreadLocale();
    LanguageTable *next = load_table(locale);
    if (!next && !choice) next = load_table(MAKELANGID(PRIMARYLANGID(locale), SUBLANG_DEFAULT));
    if (!next && !choice) next = load_table(0x409);
    if (!next) return false;
    /* An initialized filter is already split into NUL-separated strings in its
     * original backing buffer. Only split a fresh locale's filter once. */
    if (g_SaveFileDialog.lStructSize && g_SaveFileDialog.lpstrFilter == old->original[SAVE_FILTER_TEXT])
        old->filter_ready = true;
    char *equal = NULL, *colon = NULL;
    if (g_SaveFileDialog.lStructSize && !next->filter_ready) {
        equal = strchr(next->original[SAVE_FILTER_TEXT], '=');
        colon = strchr(next->original[SAVE_FILTER_TEXT], ':');
        if (!equal || !colon) return false;
    }
    RRSettingsKey *key = NULL;
    RRStatus status = rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key);
    if (status != RR_OK) return false;
    RRSettingType saved_type;
    size_t saved_size = 0;
    status = rr_settings_get(key, "RR95Language", &saved_type, NULL, &saved_size);
    void *saved = status == RR_OK ? malloc(saved_size) : NULL;
    if (!saved) { rr_settings_close_key(key); return false; }
    status = rr_settings_get(key, "RR95Language", &saved_type, saved, &saved_size);
    if (status == RR_OK) status = rr_feature_value_put(key, "RR95Language", (uint32_t)choice, false);
    /* Units saves the same store, so both preferences reach disk in one flush. */
    if (status == RR_OK) status = save_units ? (rr95_units_select(units) ? RR_OK : RR_ERROR_IO) : rr_settings_flush(store);
    if (status != RR_OK) {
        rr_settings_set(key, "RR95Language", saved_type, saved, saved_size);
        free(saved);
        rr_settings_close_key(key);
        shim_log("language: could not save selection (status %d)", (int)status);
        return false;
    }
    free(saved);
    rr_settings_close_key(key);
    if (next != old) {
        memcpy(next->table, next->original, ((size_t)next->count + 1) * sizeof *next->table);
        int count = old->count < next->count ? old->count : next->count;
        for (int i = 1; i <= count; ++i)
            if (old->table[i] != old->original[i]) next->table[i] = old->table[i];
        /* The game only measures zero-width Restroom rows. Drop the old locale's cache. */
        for (int i = 0; i < RESTROOM_CONTROL_COUNT; ++i) g_restroomControls[i].nW = 0;
    }
    if (equal) { *equal = *colon = 0; next->filter_ready = true; }
    if (g_SaveFileDialog.lStructSize) g_SaveFileDialog.lpstrFilter = next->table[SAVE_FILTER_TEXT];
    memset(g_szEmptyTimeText, '-', 12);
    size_t length = strlen(next->table[143]);
    g_szEmptyTimeText[length < 12 ? length : 12] = 0;
    preference = choice;
    effective_locale = next->locale;
    g_hInstance = next->module;
    g_pLocaleStrings = next->table;
    g_pszLocaleBuffer = next->buffer;
    g_nLocaleStringBase = -1;
    rr95_display_locale_loaded(effective_locale, next->module);
    shim_log("language: %s (locale %lx), selected %s", effective_name(), (unsigned long)effective_locale,
             choice ? names[choice] : "automatic");
    return true;
}

bool rr95_language_select(RRLanguage choice)
{
    return select_language(choice, false, RR_UNITS_AUTO);
}

bool rr95_language_apply(RRLanguage choice, RRUnits units)
{
    return select_language(choice, true, units);
}

void rr95_language_release_tables(void)
{
    if (released) return;
    for (unsigned i = 0; i < table_count; ++i) {
        LanguageTable *entry = &tables[i];
        if (entry->table != g_pLocaleStrings) FreeLocalizedStrings(entry->table, entry->buffer);
        free(entry->original);
        entry->original = NULL;
    }
    released = true;
}

void rr95_language_shutdown(void)
{
    if (!released) {
        rr95_language_release_tables();
        for (unsigned i = 0; i < table_count; ++i)
            if (tables[i].table == g_pLocaleStrings) FreeLocalizedStrings(tables[i].table, tables[i].buffer);
    }
    for (unsigned i = 0; i < table_count; ++i) FreeLibrary(tables[i].module);
    while (owned_count) free(owned[--owned_count]);
    memset(tables, 0, sizeof tables);
    table_count = 0;
    store = NULL;
}
