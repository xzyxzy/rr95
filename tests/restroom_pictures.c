#include "../src/features/restroom_pictures.h"
#include "../src/compat/restroom_pictures_bridge.h"
#include "../src/settings/feature_flags.h"
#include <windows.h>
#include "MENUINPUT.H"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

BYTE g_abLocalPlayer[32];
BYTE g_bAlternateArtwork;

static int failures;
static char root[MAX_PATH], art[MAX_PATH + 16], ini[MAX_PATH + 16];

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

char *__fastcall GetSceneName(int nScreen, const MenuControl *pControl);

static char game_path[MAX_PATH] = "C:/Road Rash/Images/Postcard/Rest2.RRI";
static char reference_path[MAX_PATH] = "C:/Road Rash/Images/Postcard/RestB.RRI";
static bool reference_installed, menu_art = true, wide = true;

bool rr95_menu_art_enabled(void) { return menu_art; }
bool rr95_widescreen_enabled(void) { return wide; }

static char *__fastcall game_has(const char *directory, const char *name, const char *extension)
{
    (void)directory;
    if (game_path[0]) return game_path;
    return reference_installed && name && extension && !_stricmp(name, "Postcard/RestB") &&
           !_stricmp(extension, ".RRI") ? reference_path : NULL;
}

static const char *const six[6] = {"Postcard/RestB", "Postcard/Rest2", "Postcard/Rest3",
                                   "Postcard/Rest4", "Postcard/RestA", "Postcard/Rest6"};

static const char *scene(int screen, DWORD control)
{
    MenuControl item;
    memset(&item, 0, sizeof item);
    item.dwCtrlId = control;
    return GetSceneName(screen, &item);
}

static void picture_file(const char *name, bool present)
{
    char path[MAX_PATH + 40];
    snprintf(path, sizeof path, "%sPostcard\\%.8s.RRI", art, name);
    if (!present) {
        remove(path);
        return;
    }
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) fclose(file);
}

static void install(bool rest2, bool rest3, bool rest4, bool rest6)
{
    picture_file("Rest2", rest2);
    picture_file("Rest3", rest3);
    picture_file("Rest4", rest4);
    picture_file("Rest6", rest6);
}

static void png_file(const char *name, const char *extension, unsigned width, unsigned height, bool present)
{
    char path[MAX_PATH + 80];
    snprintf(path, sizeof path, "%s%s%s", art, name, extension);
    if (!present) {
        remove(path);
        return;
    }
    unsigned char header[24] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10, 0, 0, 0, 13, 'I', 'H', 'D', 'R'};
    for (int i = 0; i < 4; ++i) {
        header[16 + i] = (unsigned char)(width >> (24 - 8 * i));
        header[20 + i] = (unsigned char)(height >> (24 - 8 * i));
    }
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) {
        CHECK(fwrite(header, 1, sizeof header, file) == sizeof header);
        fclose(file);
    }
}

static bool reload(int value)
{
    RRSettings *settings = NULL;
    bool ok = rr_settings_open(ini, &settings) == RR_OK;
    if (ok && value >= 0) ok = rr_feature_flag_save(settings, "RR95EveryRestroomPicture", value != 0);
    ok = ok && rr95_restroom_pictures_startup(settings, art);
    if (settings) ok = rr_settings_close(settings) == RR_OK && ok;
    return ok;
}

static int which(const char *name)
{
    for (int i = 0; i < 6; ++i)
        if (name && !strcmp(name, six[i])) return i;
    return -1;
}

static void original_sequence(int screen, DWORD control)
{
    srand(1996);
    const char *seen[400];
    for (int i = 0; i < 400; ++i) seen[i] = scene(screen, control);
    srand(1996);
    for (int i = 0; i < 400; ++i) CHECK(!strcmp(seen[i], rand() % 2 ? "Postcard/RestA" : "Postcard/RestB"));
}

static void counts(int screen, DWORD control, int *tally)
{
    memset(tally, 0, 6 * sizeof *tally);
    srand(95);
    for (int i = 0; i < 6000; ++i) {
        int n = which(scene(screen, control));
        CHECK(n >= 0);
        if (n >= 0) ++tally[n];
    }
}

static bool ini_has(const char *line)
{
    FILE *file = fopen(ini, "rb");
    if (!file) return false;
    char text[1 << 16];
    size_t size = fread(text, 1, sizeof text - 1, file);
    fclose(file);
    text[size] = 0;
    return strstr(text, line) != NULL;
}

int main(int argc, char **argv)
{
    snprintf(root, sizeof root, "%s", argc > 1 ? argv[1] : "restroom-pictures");
    CreateDirectoryA(root, NULL);
    snprintf(art, sizeof art, "%s\\IMAGES\\", root);
    CreateDirectoryA(art, NULL);
    char postcard[MAX_PATH + 32];
    snprintf(postcard, sizeof postcard, "%sPostcard", art);
    CreateDirectoryA(postcard, NULL);
    snprintf(ini, sizeof ini, "%s\\rr95.ini", root);
    remove(ini);
    install(false, false, false, false);

    CHECK(reload(-1) && rr95_restroom_pictures_enabled());
    CHECK(ini_has("every_restroom_picture = true"));
    CHECK(rr95_restroom_pictures_offered() == 2);
    install(true, true, true, true);
    CHECK(reload(-1) && rr95_restroom_pictures_enabled() && rr95_restroom_pictures_offered() == 6);
    CHECK(reload(0) && !rr95_restroom_pictures_enabled() && rr95_restroom_pictures_offered() == 2);
    original_sequence(MENU_SCREEN_TRACKS, 6);
    original_sequence(MENU_SCREEN_NETWORK_TRACKS, 290);

    CHECK(reload(1) && rr95_restroom_pictures_enabled() && rr95_restroom_pictures_offered() == 6);
    CHECK(ini_has("every_restroom_picture = true"));
    int tally[6];
    counts(MENU_SCREEN_TRACKS, 6, tally);
    printf("every picture, tracks:");
    for (int i = 0; i < 6; ++i) {
        printf(" %s %d", six[i] + 9, tally[i]);
        CHECK(tally[i] > 850 && tally[i] < 1150);
    }
    printf("\n");
    counts(MENU_SCREEN_NETWORK_TRACKS, 290, tally);
    printf("every picture, network tracks:");
    for (int i = 0; i < 6; ++i) {
        printf(" %s %d", six[i] + 9, tally[i]);
        CHECK(tally[i] > 850 && tally[i] < 1150);
    }
    printf("\n");
    CHECK(scene(MENU_SCREEN_NETWORK_TRACKS, 6) == NULL && scene(MENU_SCREEN_TRACKS, 290) == NULL);
    CHECK(!strcmp(scene(MENU_SCREEN_NETWORK_TRACKS, 13), "Postcard/Klub"));
    srand(7);
    int run = 0, longest = 0, last = -1;
    for (int i = 0; i < 600; ++i) {
        int n = which(scene(MENU_SCREEN_TRACKS, 6));
        run = n == last ? run + 1 : 1;
        if (run > longest) longest = run;
        last = n;
    }
    CHECK(longest < 8);

    install(false, true, false, false);
    CHECK(reload(-1) && rr95_restroom_pictures_offered() == 3);
    counts(MENU_SCREEN_TRACKS, 6, tally);
    printf("only Rest3 installed:");
    for (int i = 0; i < 6; ++i) printf(" %s %d", six[i] + 9, tally[i]);
    printf("\n");
    CHECK(tally[1] == 0 && tally[3] == 0 && tally[5] == 0);
    CHECK(tally[0] > 1800 && tally[2] > 1800 && tally[4] > 1800);

    CHECK(rr95_restroom_asset(game_has, "Images/", "Postcard/Rest2", ".RRI") == game_path);
    game_path[0] = 0;
    const char *rest3 = rr95_restroom_asset(game_has, "Images/", "Postcard/Rest3", ".RRI");
    CHECK(rest3 && strstr(rest3, "IMAGES\\Postcard\\Rest3.RRI"));
    CHECK(rr95_restroom_asset(game_has, "Images/", "Postcard/Rest3", ".JPG") == NULL);
    CHECK(rr95_restroom_asset(game_has, "Images/", "Postcard/Rest2", ".RRI") == NULL);
    CHECK(rr95_restroom_asset(game_has, "Images/", "Postcard/RestA", ".RRI") == NULL);
    CHECK(rr95_restroom_asset(game_has, "Images/", "Postcard/City", ".RRI") == NULL);
    CHECK(rr95_restroom_asset(game_has, "Images/", NULL, ".RRI") == NULL);

    install(false, false, false, false);
    CHECK(reload(-1) && rr95_restroom_pictures_enabled() && rr95_restroom_pictures_offered() == 2);
    original_sequence(MENU_SCREEN_TRACKS, 6);
    CHECK(reload(0) && !rr95_restroom_pictures_enabled());

    png_file("Postcard", "-wide.png", 680, 941, true);
    for (int i = 0; i < 6; ++i)
        if (i != 0 && i != 4) png_file(six[i], "-wide.png", 992, 941, true);
    remove(ini);
    CHECK(reload(-1) && rr95_restroom_pictures_enabled() && rr95_restroom_pictures_offered() == 6);
    reference_installed = true;
    for (int i = 0; i < 6; ++i) if (i != 0 && i != 4)
        CHECK(rr95_restroom_asset(game_has, "Images/", six[i], ".RRI") == reference_path);
    counts(MENU_SCREEN_TRACKS, 6, tally);
    for (int i = 0; i < 6; ++i) CHECK(tally[i] > 850 && tally[i] < 1150);
    counts(MENU_SCREEN_NETWORK_TRACKS, 290, tally);
    for (int i = 0; i < 6; ++i) CHECK(tally[i] > 850 && tally[i] < 1150);
    printf("PNG-only installation: all six pictures offered on both track screens\n");

    wide = false;
    CHECK(rr95_restroom_pictures_offered() == 6);
    menu_art = false;
    CHECK(rr95_restroom_pictures_offered() == 2);
    CHECK(rr95_restroom_asset(game_has, "Images/", "Postcard/Rest2", ".RRI") == NULL);
    original_sequence(MENU_SCREEN_TRACKS, 6);
    original_sequence(MENU_SCREEN_NETWORK_TRACKS, 290);
    menu_art = true;
    CHECK(rr95_restroom_pictures_offered() == 6);
    CHECK(reload(0) && rr95_restroom_pictures_offered() == 2);
    original_sequence(MENU_SCREEN_TRACKS, 6);

    png_file("Postcard/Rest2", ".png", 992, 940, true);
    CHECK(reload(1) && rr95_restroom_pictures_offered() == 5);
    wide = true;
    CHECK(rr95_restroom_pictures_offered() == 6);
    png_file("Postcard/Rest2", ".png", 0, 0, false);
    png_file("Postcard", "-wide.png", 1672, 941, true);
    png_file("Postcard/BASE", "-wide.png", 1672, 941, true);
    CHECK(reload(-1) && rr95_restroom_pictures_offered() == 2);
    png_file("Postcard", "-wide.png", 0, 0, false);
    CHECK(reload(-1) && rr95_restroom_pictures_offered() == 2);
    png_file("Postcard", "-wide.png", 680, 941, true);
    CHECK(reload(-1) && rr95_restroom_pictures_offered() == 6);

    for (int i = 0; i < 6; ++i)
        if (i != 0 && i != 4) png_file(six[i], "-wide.png", 0, 0, false);
    png_file("Postcard", "-wide.png", 0, 0, false);
    png_file("Postcard/BASE", "-wide.png", 0, 0, false);
    remove(ini);
    RemoveDirectoryA(postcard);
    RemoveDirectoryA(art);
    RemoveDirectoryA(root);
    if (failures) fprintf(stderr, "%d restroom picture checks failed\n", failures);
    else printf("restroom pictures: all checks passed\n");
    return failures != 0;
}
