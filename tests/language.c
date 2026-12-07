#include "../src/features/language.h"
#include "../src/compat/language_bridge.h"
#include "../src/app/display_strings.h"
#include "../src/settings/settings_schema.h"
#include "MENUINPUT.H"
#include "SAVEGAME.H"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

HINSTANCE g_hInstance;
MenuControl g_restroomControls[RESTROOM_CONTROL_COUNT];
char **g_pLocaleStrings;
char *g_pszLocaleBuffer;
char g_szLocalizedString[256], g_szLocaleMeasurement[8], g_szLocaleDecimalSep[8];
char g_szEmptyTimeText[13] = "------------";
OPENFILENAME g_SaveFileDialog;
extern int g_nLocaleStringBase;
HINSTANCE LoadLocaleLibrary(void);
char **__fastcall LoadLocalizedStrings(HINSTANCE, UINT, char **);
void __fastcall FreeLocalizedStrings(void *, void *);
void InitializeLocaleStringId(void);
char IsMetricUnits(void);

static LCID system_locale = 0x804;
static char data_directory[MAX_PATH], fixture_directory[MAX_PATH], ini[512];
static int failures, dialogs, fallback_logs, allocations, live_allocations, fail_allocation;
static unsigned fail_bytes;
static const char *help_font_directory;
static void *live[64];
void *__real_malloc(size_t bytes);
void __real_free(void *allocation);

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static void restroom_width(int width)
{
    for (int i = 0; i < RESTROOM_CONTROL_COUNT; ++i) g_restroomControls[i].nW = width;
}

static void check_restroom_width(int width)
{
    for (int i = 0; i < RESTROOM_CONTROL_COUNT; ++i) CHECK(g_restroomControls[i].nW == width);
}

void shim_log(const char *format, ...)
{
    if (strstr(format, "requested text unavailable")) ++fallback_logs;
}
int ShowErrorMessage(const char *caption, const char *format, ...)
{ (void)caption; (void)format; ++dialogs; return 0; }
static LCID WINAPI shim_GetThreadLocale(void) { return system_locale; }
void *rr95_import_GetThreadLocale __asm__("__imp__GetThreadLocale@0") = (void *)shim_GetThreadLocale;
static HMODULE WINAPI shim_LoadLibraryA(LPCSTR path)
{ return LoadLibraryExA(path, NULL, LOAD_LIBRARY_AS_DATAFILE); }
void *rr95_import_LoadLibraryA __asm__("__imp__LoadLibraryA@4") = (void *)shim_LoadLibraryA;

char *__fastcall BuildAssetPath(const char *folder, const char *name, const char *extension)
{
    static char path[512];
    snprintf(path, sizeof path, "%s/%s%s%s", data_directory, folder, name, extension);
    return path;
}
void *__wrap_malloc(size_t bytes)
{
    bool tracked = bytes == 2024 || bytes == 65536;
    if (tracked) ++allocations;
    if (bytes == fail_bytes && fail_allocation && !--fail_allocation) return NULL;
    void *allocation = __real_malloc(bytes);
    if (tracked && allocation) {
        CHECK(live_allocations < 64);
        live[live_allocations++] = allocation;
    }
    return allocation;
}
void __wrap_free(void *allocation)
{
    for (int i = 0; i < live_allocations; ++i) {
        if (live[i] == allocation) { live[i] = live[--live_allocations]; break; }
    }
    __real_free(allocation);
}
DWORD *__fastcall PoolAlloc(unsigned int bytes) { return malloc(bytes); }
void __fastcall PoolFree(void *allocation) { free(allocation); }

static void copy_fixture(const char *source, const char *name)
{
    char from[512], to[512];
    snprintf(from, sizeof from, "%s/TEXT/%s.dll", fixture_directory, source);
    snprintf(to, sizeof to, "%s/TEXT/%s.dll", data_directory, name);
    CHECK(CopyFileA(from, to, FALSE));
}
static void remove_language(const char *name)
{
    char path[512];
    snprintf(path, sizeof path, "%s/TEXT/%s.dll", data_directory, name);
    DeleteFileA(path);
}
static uint32_t saved_choice(RRSettings *settings)
{
    RRSettingsKey *key = NULL;
    uint32_t value = UINT32_MAX;
    size_t size = sizeof value;
    RRSettingType type;
    CHECK(rr_settings_open_key(settings, RR_SCHEMA_KEY, false, &key) == RR_OK);
    CHECK(rr_settings_get(key, "RR95Language", &type, &value, &size) == RR_OK);
    CHECK(type == RR_SETTING_UINT32 && size == 4);
    rr_settings_close_key(key);
    return value;
}
static void check_help_text(void)
{
    if (!help_font_directory) return;
    char path[MAX_PATH];
    snprintf(path, sizeof path, "%s/FUTR.DLL", help_font_directory);
    CHECK(AddFontResourceExA(path, FR_PRIVATE, NULL) > 0);
    HFONT font = CreateFontA(32, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, ANSI_CHARSET,
                            OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH,
                            "Futura Condensed Regular");
    HDC dc = CreateCompatibleDC(NULL);
    CHECK(font && dc);
    if (!font || !dc) {
        if (font) DeleteObject(font);
        if (dc) DeleteDC(dc);
        RemoveFontResourceExA(path, FR_PRIVATE, NULL);
        return;
    }
    HGDIOBJ previous = SelectObject(dc, font);
    char text[512], current[64], automatic[64], combined[1024];
    snprintf(text, sizeof text, "%s", rr95_language_text(RR_LANGUAGE_HELP));
    snprintf(current, sizeof current, "%s", rr95_language_name(rr95_language_choice()));
    snprintf(automatic, sizeof automatic, "%s", rr95_language_name(RR_LANGUAGE_AUTO));
    char *name = strstr(text, current);
    CHECK(name != NULL);
    for (int auto_choice = 0; auto_choice < 2; ++auto_choice) {
        if (auto_choice && name)
            snprintf(combined, sizeof combined, "%.*s%s (%s)%s %s", (int)(name - text), text,
                     automatic, current, name + strlen(current), rr95_units_text(RR_UNITS_HELP));
        else snprintf(combined, sizeof combined, "%s %s", text, rr95_units_text(RR_UNITS_HELP));
        RECT rect = {0, 0, 300, 0};
        int height = DrawTextExA(dc, combined, -1, &rect,
                                DT_WORDBREAK | DT_EXPANDTABS | DT_NOPREFIX | DT_CALCRECT, NULL);
        CHECK(height + 132 + 6 <= 300 && rect.right <= 300);
    }
    SelectObject(dc, previous);
    DeleteDC(dc);
    DeleteObject(font);
    RemoveFontResourceExA(path, FR_PRIVATE, NULL);
}

static void check_selector_text(void)
{
    HFONT font = CreateFontA(24, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, ANSI_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                             DEFAULT_PITCH, "Arial Narrow");
    HDC dc = CreateCompatibleDC(NULL);
    CHECK(font && dc);
    if (!font || !dc) { if (font) DeleteObject(font); if (dc) DeleteDC(dc); return; }
    HGDIOBJ previous = SelectObject(dc, font);
    for (int i = 0; i < RR_LANGUAGE_COUNT; ++i) {
        char *text = rr95_language_name((RRLanguage)i);
        SIZE size;
        CHECK(GetTextExtentPoint32A(dc, text, (int)strlen(text), &size));
        CHECK(size.cx <= 180 - 25 && size.cy + 4 <= 30);
    }
    SelectObject(dc, previous);
    DeleteDC(dc);
    DeleteObject(font);
}

static void load_game(void)
{
    g_hInstance = LoadLocaleLibrary();
    CHECK(g_hInstance != NULL);
    g_pszLocaleBuffer = NULL;
    g_pLocaleStrings = LoadLocalizedStrings(g_hInstance, 0, &g_pszLocaleBuffer);
    CHECK(g_pLocaleStrings != NULL && g_pszLocaleBuffer != NULL);
}
static void close_game(RRSettings *settings, bool original_cleanup)
{
    if (original_cleanup) {
        rr95_language_release_tables();
        FreeLocalizedStrings(g_pLocaleStrings, g_pszLocaleBuffer);
    }
    rr95_language_shutdown();
    CHECK(live_allocations == 0);
    g_hInstance = NULL;
    g_pLocaleStrings = NULL;
    g_pszLocaleBuffer = NULL;
    memset(&g_SaveFileDialog, 0, sizeof g_SaveFileDialog);
    CHECK(rr_settings_close(settings) == RR_OK);
}

int main(int argc, char **argv)
{
    if (argc != 3 && argc != 4) return 2;
    help_font_directory = argc > 3 ? argv[3] : NULL;
    snprintf(data_directory, sizeof data_directory, "%s", argv[1]);
    snprintf(fixture_directory, sizeof fixture_directory, "%s", argv[2]);
    CreateDirectoryA(data_directory, NULL);
    char text_directory[512];
    snprintf(text_directory, sizeof text_directory, "%s/TEXT", data_directory);
    CreateDirectoryA(text_directory, NULL);
    snprintf(ini, sizeof ini, "%s/settings.ini", data_directory);
    DeleteFileA(ini);
    const char *const codes[] = {"ENU", "DEU", "FRA", "ITA", "ESP", "FIN"};
    for (unsigned i = 0; i < 6; ++i) remove_language(codes[i]);
    copy_fixture("ENU", "ENU");
    RRSettings *settings = NULL;
    CHECK(rr_settings_open(ini, &settings) == RR_OK);
    CHECK(rr95_language_startup(settings, data_directory));
    CHECK(rr95_units_startup(settings));
    CHECK(rr95_language_choice() == RR_LANGUAGE_AUTO);
    CHECK(saved_choice(settings) == RR_LANGUAGE_AUTO);
    load_game();
    CHECK(dialogs == 0 && fallback_logs == 1);
    CHECK(strstr(g_pLocaleStrings[72], "ENU") != NULL);
    CHECK(strstr(rr95_language_text(RR_LANGUAGE_HELP), "Automatic (English)") != NULL);
    CHECK(rr95_language_report_fallback(true));
    CHECK(!rr95_language_available(RR_LANGUAGE_FRENCH));

    char input[82] = "test|", message[512] = "dynamic", bio[256] = "rider bio", result[80] = "race result";
    g_pLocaleStrings[184] = input;
    g_pLocaleStrings[1] = message;
    g_pLocaleStrings[160] = bio;
    g_pLocaleStrings[300] = result;
    g_SaveFileDialog.lStructSize = sizeof g_SaveFileDialog;
    g_SaveFileDialog.lpstrFilter = g_pLocaleStrings[366];
    char *equal = strchr(g_SaveFileDialog.lpstrFilter, '=');
    char *colon = strchr(g_SaveFileDialog.lpstrFilter, ':');
    CHECK(equal && colon);
    if (equal && colon) *equal = *colon = 0;
    char **old = g_pLocaleStrings;
    copy_fixture("DEU", "DEU");
    restroom_width(230);
    fail_bytes = 2024;
    fail_allocation = 1;
    CHECK(!rr95_language_select(RR_LANGUAGE_GERMAN));
    check_restroom_width(230);
    CHECK(g_pLocaleStrings == old && saved_choice(settings) == RR_LANGUAGE_AUTO);
    fail_bytes = 65536;
    fail_allocation = 2;
    CHECK(!rr95_language_select(RR_LANGUAGE_GERMAN));
    CHECK(live_allocations == 3);
    fail_bytes = 2024;
    fail_allocation = 2;
    CHECK(!rr95_language_select(RR_LANGUAGE_GERMAN));
    CHECK(live_allocations == 3);
    CHECK(rr95_language_select(RR_LANGUAGE_GERMAN));
    check_restroom_width(0);
    CHECK(g_pLocaleStrings != old && strstr(g_pLocaleStrings[72], "DEU") != NULL);
    CHECK(g_pLocaleStrings[184] == input && g_pLocaleStrings[1] == message);
    CHECK(g_pLocaleStrings[160] == bio && g_pLocaleStrings[300] == result);
    CHECK(g_SaveFileDialog.lpstrFilter == g_pLocaleStrings[366]);
    CHECK(!strchr(g_SaveFileDialog.lpstrFilter, ':'));
    CHECK(!strcmp(rr_display_text(RR_TEXT_WINDOW), "Fenster"));
    InitializeLocaleStringId();
    CHECK(g_nLocaleStringBase == 32);
    CHECK(saved_choice(settings) == RR_LANGUAGE_GERMAN);
    CHECK(rr95_language_requested_locale(system_locale) == 0x407);
    restroom_width(265);
    CHECK(rr95_language_select(RR_LANGUAGE_ENGLISH));
    check_restroom_width(0);
    restroom_width(230);
    CHECK(rr95_language_select(RR_LANGUAGE_ENGLISH));
    check_restroom_width(230);
    CHECK(g_pLocaleStrings == old && g_pLocaleStrings[184] == input);
    CHECK(g_SaveFileDialog.lpstrFilter == old[366]);

    copy_fixture("BAD", "FRA");
    CHECK(!rr95_language_available(RR_LANGUAGE_FRENCH));
    CHECK(!rr95_language_select(RR_LANGUAGE_FRENCH));
    check_restroom_width(230);
    CHECK(g_pLocaleStrings == old && saved_choice(settings) == RR_LANGUAGE_ENGLISH);
    for (unsigned i = 2; i < 6; ++i) copy_fixture(codes[i], codes[i]);
    for (int i = 1; i < RR_LANGUAGE_COUNT; ++i) {
        CHECK(rr95_language_available((RRLanguage)i));
        CHECK(rr95_language_select((RRLanguage)i));
        CHECK(strstr(g_pLocaleStrings[72], codes[i - 1]) != NULL);
        CHECK(*rr95_language_name((RRLanguage)i));
        check_selector_text();
        check_help_text();
        for (int j = 0; j <= RR_LANGUAGE_ERROR; ++j) CHECK(*rr95_language_text((RRLanguageText)j));
    }
    int allocated = allocations;
    for (int i = 0; i < 60; ++i) {
        char **previous = g_pLocaleStrings;
        restroom_width(265);
        CHECK(rr95_language_select((RRLanguage)(i % 6 + 1)));
        check_restroom_width(previous == g_pLocaleStrings ? 265 : 0);
    }
    CHECK(allocations == allocated && live_allocations == 18);
    old = g_pLocaleStrings;
    RRLanguage before = rr95_language_choice();
    HANDLE locked = CreateFileA(ini, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(locked != INVALID_HANDLE_VALUE);
    if (locked != INVALID_HANDLE_VALUE) {
        restroom_width(265);
        CHECK(!rr95_language_select(RR_LANGUAGE_AUTO));
        check_restroom_width(265);
        CHECK(g_pLocaleStrings == old && rr95_language_choice() == before);
        CHECK(saved_choice(settings) == (uint32_t)before);
        CloseHandle(locked);
    }
    CHECK(rr95_language_select(RR_LANGUAGE_AUTO));
    CHECK(strstr(g_pLocaleStrings[72], "ENU") != NULL && dialogs == 0);
    CHECK(saved_choice(settings) == RR_LANGUAGE_AUTO);
    char measurement = g_szLocaleMeasurement[0];
    g_szLocaleMeasurement[0] = '1';
    CHECK(!IsMetricUnits());
    CHECK(rr95_language_apply(RR_LANGUAGE_GERMAN, RR_UNITS_METRIC));
    CHECK(IsMetricUnits() && rr95_units_choice() == RR_UNITS_METRIC);
    CHECK(saved_choice(settings) == RR_LANGUAGE_GERMAN);
    CHECK(rr95_language_select(RR_LANGUAGE_ENGLISH));
    CHECK(IsMetricUnits() && rr95_units_choice() == RR_UNITS_METRIC);
    old = g_pLocaleStrings;
    locked = CreateFileA(ini, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(locked != INVALID_HANDLE_VALUE);
    if (locked != INVALID_HANDLE_VALUE) {
        restroom_width(265);
        CHECK(!rr95_language_apply(RR_LANGUAGE_GERMAN, RR_UNITS_IMPERIAL));
        check_restroom_width(265);
        CHECK(g_pLocaleStrings == old && rr95_language_choice() == RR_LANGUAGE_ENGLISH);
        CHECK(saved_choice(settings) == RR_LANGUAGE_ENGLISH && rr95_units_choice() == RR_UNITS_METRIC);
        CHECK(IsMetricUnits());
        CloseHandle(locked);
    }
    CHECK(!rr95_language_apply(RR_LANGUAGE_GERMAN, RR_UNITS_COUNT));
    CHECK(saved_choice(settings) == RR_LANGUAGE_ENGLISH && rr95_units_choice() == RR_UNITS_METRIC);
    CHECK(rr95_language_apply(RR_LANGUAGE_AUTO, RR_UNITS_IMPERIAL));
    g_szLocaleMeasurement[0] = '0';
    CHECK(!IsMetricUnits());
    CHECK(rr95_language_apply(RR_LANGUAGE_AUTO, RR_UNITS_AUTO));
    CHECK(IsMetricUnits());
    g_szLocaleMeasurement[0] = measurement;
    InitializeLocaleStringId();
    CHECK(g_nLocaleStringBase == 0);
    close_game(settings, true);

    /* Automatic retries the default sublanguage before considering English. */
    system_locale = 0x807;
    CHECK(rr_settings_open(ini, &settings) == RR_OK);
    CHECK(rr95_language_startup(settings, data_directory));
    int previous_logs = fallback_logs;
    load_game();
    CHECK(strstr(g_pLocaleStrings[72], "DEU") != NULL && fallback_logs == previous_logs);
    close_game(settings, true);
    system_locale = 0x419;
    copy_fixture("ENU", "RUS");
    CHECK(rr_settings_open(ini, &settings) == RR_OK);
    CHECK(rr95_language_startup(settings, data_directory));
    load_game();
    CHECK(strstr(rr95_language_text(RR_LANGUAGE_HELP), "Automatic (Russian)") != NULL);
    close_game(settings, true);
    remove_language("RUS");
    system_locale = 0x804;

    /* A missing forced language is kept as the preference but uses English. */
    remove_language("FRA");
    FILE *file = fopen(ini, "wb");
    CHECK(file != NULL);
    if (file) { fputs("[Language]\nlanguage = french\n", file); fclose(file); }
    CHECK(rr_settings_open(ini, &settings) == RR_OK);
    CHECK(rr95_language_startup(settings, data_directory));
    load_game();
    CHECK(rr95_language_choice() == RR_LANGUAGE_FRENCH && strstr(g_pLocaleStrings[72], "ENU") != NULL);
    CHECK(!strcmp(rr_display_text(RR_TEXT_WINDOW), "Window") && dialogs == 0);
    close_game(settings, true);
    copy_fixture("FRA", "FRA");

    /* Stored selection is honored on startup; system units are not overridden. */
    file = fopen(ini, "wb");
    CHECK(file != NULL);
    if (file) { fputs("[Language]\nlanguage = GERMAN ; keep this note\n", file); fclose(file); }
    CHECK(rr_settings_open(ini, &settings) == RR_OK);
    CHECK(rr95_language_startup(settings, data_directory));
    load_game();
    CHECK(strstr(g_pLocaleStrings[72], "DEU") != NULL);
    char system_measure[8];
    GetLocaleInfoA(system_locale, LOCALE_IMEASURE, system_measure, sizeof system_measure);
    CHECK(!strcmp(g_szLocaleMeasurement, system_measure));
    close_game(settings, false);

    file = fopen(ini, "wb");
    CHECK(file != NULL);
    if (file) { fputs("[Language]\nlanguage = german\n[Features]\nlanguage_selection = false\n", file); fclose(file); }
    CHECK(rr_settings_open(ini, &settings) == RR_OK);
    CHECK(rr95_language_startup(settings, data_directory));
    load_game();
    CHECK(strstr(g_pLocaleStrings[72], "DEU") != NULL);
    CHECK(rr95_language_requested_locale(system_locale) == 0x407);
    restroom_width(265);
    CHECK(rr95_language_select(RR_LANGUAGE_ENGLISH));
    check_restroom_width(0);
    close_game(settings, false);

    /* No English library is a real error, not a silently successful fallback. */
    DeleteFileA(ini);
    remove_language("ENU");
    CHECK(rr_settings_open(ini, &settings) == RR_OK);
    CHECK(rr95_language_startup(settings, data_directory));
    int before_dialogs = dialogs;
    CHECK(LoadLocaleLibrary() == NULL && dialogs == before_dialogs + 1);
    rr95_language_shutdown();
    CHECK(rr_settings_close(settings) == RR_OK);
    DeleteFileA(ini);
    puts("Language loading, silent fallback, live tables, settings rollback and cleanup checked.");
    return failures ? 1 : 0;
}
