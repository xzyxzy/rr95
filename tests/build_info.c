#include "../src/app/display_strings.h"
#include "../src/compat/build_info_bridge.h"
#include "rr95_build_info.h"

#include <windows.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static const char name[] = "RR95 " RR95_VERSION " (" RR95_COMMIT ")", date[] = "Built " RR95_BUILT;
static char folder[MAX_PATH], data[MAX_PATH + 16], file[MAX_PATH + 32];

bool rr95_exe_path(char *out, size_t size, const char *relative)
{
    int written = snprintf(out, size, "%s\\%s", folder, relative);
    return written >= 0 && (size_t)written < size;
}

static void put(const char *text, size_t length)
{
    FILE *out = fopen(file, "wb");
    CHECK(out != NULL);
    if (!out) return;
    CHECK(fwrite(text, 1, length, out) == length);
    fclose(out);
}

static bool reads(const char *line)
{
    char ansi[256], expected[512];
    rr_display_ansi(line, ansi, sizeof ansi);
    snprintf(expected, sizeof expected, "%s\n%s\n%s", name, ansi, date);
    const char *actual = rr95_build_version_text();
    if (strcmp(actual, expected)) fprintf(stderr, "got [%s]\nwant [%s]\n", actual, expected);
    return !strcmp(actual, expected);
}

static bool shows(const char *text, const char *version)
{
    char line[128];
    put(text, strlen(text));
    snprintf(line, sizeof line, "Data %s", version);
    return reads(line);
}

static bool unknown(const char *text, size_t length)
{
    put(text, length);
    return reads("Data version unknown");
}

static void english(void)
{
    rr95_display_locale_loaded(0x409, (void *)1);
}

int main(int argc, char **argv)
{
    snprintf(folder, sizeof folder, "%s", argc > 1 ? argv[1] : "build-info");
    snprintf(data, sizeof data, "%s\\rr95data", folder);
    snprintf(file, sizeof file, "%s\\version.txt", data);
    CreateDirectoryA(folder, NULL);
    DeleteFileA(file);
    RemoveDirectoryA(data);
    english();

    CHECK(!strcmp(RR95_VERSION, "1.0.0"));
    CHECK(!strncmp(rr95_build_version_text(), name, strlen(name)));
    CHECK(rr95_build_version_text()[strlen(name)] == '\n');
    CHECK(strstr(rr95_build_version_text(), date) != NULL);

    CHECK(reads("Data not installed"));
    CreateDirectoryA(data, NULL);
    CHECK(reads("Data not installed"));

    CHECK(shows("version: 0.1.0\n", "0.1.0"));
    CHECK(shows("version: 0.1.0", "0.1.0"));
    CHECK(shows("  version: 0.1.0  \r\n", "0.1.0"));
    CHECK(shows("\xef\xbb\xbfVersion:0.2.0\r\n", "0.2.0"));
    CHECK(shows("  VERSION :  1.0.0-beta \t\r\n", "1.0.0-beta"));
    CHECK(shows("name: pack\nversion: 3\n", "3"));
    CHECK(shows("\n\nversion: 2.1\n", "2.1"));
    CHECK(shows("1.0.0\n", "1.0.0"));
    CHECK(shows("1.0.0", "1.0.0"));
    CHECK(shows("\xef\xbb\xbf  1.0.0 \r\n", "1.0.0"));
    CHECK(shows("1.0.0+20261129\n", "1.0.0+20261129"));
    CHECK(shows("version: 123456789012345678901234\n", "123456789012345678901234"));

    CHECK(unknown("", 0));
    CHECK(unknown("\r\n\r\n", 4));
    CHECK(unknown("   \t\n", 5));
    CHECK(unknown("\xef\xbb\xbf", 3));
    CHECK(unknown("version:\n", 9));
    CHECK(unknown("version: \t \n", 12));
    CHECK(unknown("version 0.1.0\n", 14));
    CHECK(unknown("versions: 1\n", 12));
    CHECK(unknown("version: beta\n", 14));
    CHECK(unknown("version: 1.0 beta\n", 18));
    CHECK(unknown("version: 1234567890123456789012345\n", 35));
    CHECK(unknown("version: 0.1\x01.0\n", 15));
    CHECK(unknown("version: 0.1.\xe9\n", 15));
    CHECK(shows("version: 1.0\nversion: 2.0\n", "1.0"));
    CHECK(unknown("\0version: 0.1.0\n", 16));
    CHECK(unknown("hello\n", 6));
    CHECK(unknown("hello\n1.0.0\n", 12));
    CHECK(unknown("<html>404</html>", 16));
    CHECK(unknown("\xff\xfe" "1\0.\0" "0\0", 8));
    static char big[100000];
    memset(big, 'x', sizeof big);
    CHECK(unknown(big, sizeof big));
    memcpy(big + 300, "\nversion: 9\n", 12);
    CHECK(unknown(big, sizeof big));
    for (int round = 0; round < 500; ++round) {
        size_t length = (size_t)(rand() % 300);
        for (size_t i = 0; i < length; ++i) big[i] = (char)(rand() & 0xff);
        put(big, length);
        CHECK(strlen(rr95_build_version_text()) < 200);
    }

    rr95_display_locale_loaded(0x407, (void *)1);
    put("version: 1.0.0\n", 15);
    CHECK(reads("Daten 1.0.0"));
    put("junk", 4);
    CHECK(reads("Datenversion unbekannt"));
    DeleteFileA(file);
    CHECK(reads("Daten nicht installiert"));
    rr95_display_locale_loaded(0x40c, (void *)1);
    CHECK(reads("Données non installées"));
    rr95_display_locale_loaded(0x410, (void *)1);
    CHECK(reads("Dati non installati"));
    rr95_display_locale_loaded(0x40a, (void *)1);
    CHECK(reads("Datos no instalados"));
    rr95_display_locale_loaded(0x40b, (void *)1);
    CHECK(reads("Dataa ei ole asennettu"));
    put("0.1.0\n", 6);
    CHECK(reads("Data 0.1.0"));
    put("x", 1);
    CHECK(reads("Datan versio tuntematon"));
    rr95_display_locale_loaded(0x40c, (void *)1);
    CHECK(reads("Version des données inconnue"));
    put("version: 2.0\n", 13);
    CHECK(reads("Données 2.0"));
    rr95_display_locale_loaded(0x410, (void *)1);
    CHECK(reads("Dati 2.0"));
    put("", 0);
    CHECK(reads("Versione dei dati sconosciuta"));
    rr95_display_locale_loaded(0x40a, (void *)1);
    CHECK(reads("Versión de los datos desconocida"));
    put("3.1\n", 4);
    CHECK(reads("Datos 3.1"));
    english();

    DeleteFileA(file);
    CreateDirectoryA(file, NULL);
    CHECK(reads("Data version unknown"));
    RemoveDirectoryA(file);
    RemoveDirectoryA(data);
    RemoveDirectoryA(folder);
    if (failures) fprintf(stderr, "%d build info checks failed\n", failures);
    return failures != 0;
}
