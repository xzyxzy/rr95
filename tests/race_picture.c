#include "../src/features/race_picture.h"
#include "../src/settings/settings_schema.h"

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

void shim_log(const char *format, ...)
{
    (void)format;
}

static bool file_has(const char *path, const char *text)
{
    char buffer[8192] = {0};
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    size_t bytes = fread(buffer, 1, sizeof buffer - 1, file);
    fclose(file);
    buffer[bytes] = 0;
    return strstr(buffer, text) != NULL;
}

static RRRacePicture start(const char *path, const char *text)
{
    FILE *file = fopen(path, "wb");
    if (file) { fputs(text, file); fclose(file); }
    RRSettings *store = NULL;
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_race_picture_startup(store));
    CHECK(rr_settings_close(store) == RR_OK);
    return rr95_race_picture_choice();
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "race-picture.ini";
    remove(path);
    CHECK(!rr95_race_picture_startup(NULL) && !rr95_race_picture_select(RR_RACE_PICTURE_SMOOTH));
    CHECK(start(path, "") == RR_RACE_PICTURE_CRISP);
    CHECK(file_has(path, "[Display]") && file_has(path, "race_picture = crisp"));
    CHECK(start(path, "[Display]\nrace_picture = smooth\n") == RR_RACE_PICTURE_SMOOTH);
    CHECK(start(path, "[Display]\nrace_picture = SMOOTH ; mine\n") == RR_RACE_PICTURE_SMOOTH && file_has(path, "; mine"));
    CHECK(start(path, "[Display]\nrace_picture = 1\n") == RR_RACE_PICTURE_SMOOTH);
    CHECK(start(path, "[Display]\nrace_picture = blurry\n") == RR_RACE_PICTURE_CRISP);
    CHECK(!strcmp(rr95_race_picture_word(RR_RACE_PICTURE_CRISP), "crisp"));
    CHECK(!strcmp(rr95_race_picture_word(RR_RACE_PICTURE_SMOOTH), "smooth"));
    CHECK(!strcmp(rr95_race_picture_word(RR_RACE_PICTURE_COUNT), ""));

    RRSettings *store = NULL;
    remove(path);
    CHECK(rr_settings_open(path, &store) == RR_OK);
    CHECK(rr95_race_picture_startup(store) && rr95_race_picture_choice() == RR_RACE_PICTURE_CRISP);
    CHECK(rr95_race_picture_select(RR_RACE_PICTURE_SMOOTH) && rr95_race_picture_choice() == RR_RACE_PICTURE_SMOOTH);
    CHECK(file_has(path, "race_picture = smooth"));
    CHECK(!rr95_race_picture_select(RR_RACE_PICTURE_COUNT) && rr95_race_picture_choice() == RR_RACE_PICTURE_SMOOTH);
    CHECK(rr95_race_picture_select(RR_RACE_PICTURE_CRISP) && file_has(path, "race_picture = crisp"));
    CHECK(rr_settings_close(store) == RR_OK);
    remove(path);
    puts("Race picture: default, saved words, unreadable values and choosing from the menu checked.");
    return failures ? 1 : 0;
}
