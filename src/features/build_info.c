#include <windows.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "../app/display_strings.h"
#include "../compat/build_info_bridge.h"
#include "feature_files.h"
#include "rr95_build_info.h"

#define BUILD_NAME "RR95 " RR95_VERSION " (" RR95_COMMIT ")"
#define BUILD_DATE "Built " RR95_BUILT

enum { ART_PACK_VERSION_CHARS = 24, LANGUAGES = 6 };
typedef enum ArtPack { ART_PACK_FOUND, ART_PACK_MISSING, ART_PACK_UNKNOWN } ArtPack;

static const char *const words[LANGUAGES][3] = {
    {"Data %s", "Data not installed", "Data version unknown"},
    {"Daten %s", "Daten nicht installiert", "Datenversion unbekannt"},
    {"Données %s", "Données non installées", "Version des données inconnue"},
    {"Dati %s", "Dati non installati", "Versione dei dati sconosciuta"},
    {"Datos %s", "Datos no instalados", "Versión de los datos desconocida"},
    {"Data %s", "Dataa ei ole asennettu", "Datan versio tuntematon"}
};

static bool blank(char c)
{
    return c == ' ' || c == '\t';
}

static bool version_char(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
           c == '.' || c == '-' || c == '+';
}

static bool take(const char *p, const char *end, char *out)
{
    while (p < end && blank(*p)) ++p;
    while (end > p && blank(end[-1])) --end;
    size_t count = (size_t)(end - p);
    if (!count || count > ART_PACK_VERSION_CHARS || *p < '0' || *p > '9') return false;
    for (size_t i = 0; i < count; ++i)
        if (!version_char(p[i])) return false;
    memcpy(out, p, count);
    out[count] = 0;
    return true;
}

static ArtPack art_pack_version(char *out)
{
    char path[1024], text[256];
    if (!rr95_exe_path(path, sizeof path, "rr95data\\version.txt")) return ART_PACK_UNKNOWN;
    DWORD attributes = GetFileAttributesA(path);
    if (attributes == INVALID_FILE_ATTRIBUTES) return ART_PACK_MISSING;
    if (attributes & FILE_ATTRIBUTE_DIRECTORY) return ART_PACK_UNKNOWN;
    FILE *file = fopen(path, "rb");
    if (!file) return ART_PACK_UNKNOWN;
    size_t length = fread(text, 1, sizeof text - 1, file);
    fclose(file);
    text[length] = 0;
    const char *line = length >= 3 && !memcmp(text, "\xef\xbb\xbf", 3) ? text + 3 : text;
    bool first = true;
    while (*line) {
        const char *end = line + strcspn(line, "\r\n"), *p = line;
        while (p < end && blank(*p)) ++p;
        if (p < end) {
            if (end - p > 7 && !_strnicmp(p, "version", 7)) {
                const char *q = p + 7;
                while (q < end && blank(*q)) ++q;
                if (q < end && *q == ':') return take(q + 1, end, out) ? ART_PACK_FOUND : ART_PACK_UNKNOWN;
            }
            if (first && take(p, end, out)) return ART_PACK_FOUND;
            first = false;
        }
        line = end + strspn(end, "\r\n");
    }
    return ART_PACK_UNKNOWN;
}

const char *rr95_build_version_text(void)
{
    static char text[sizeof BUILD_NAME + sizeof BUILD_DATE + 256];
    char version[ART_PACK_VERSION_CHARS + 1], line[160], ansi[160];
    unsigned language = rr_display_language();
    if (language >= LANGUAGES) language = 0;
    ArtPack state = art_pack_version(version);
    if (state == ART_PACK_FOUND) snprintf(line, sizeof line, words[language][0], version);
    else snprintf(line, sizeof line, "%s", words[language][state]);
    rr_display_ansi(line, ansi, sizeof ansi);
    snprintf(text, sizeof text, "%s\n%s\n%s", BUILD_NAME, ansi, BUILD_DATE);
    return text;
}
