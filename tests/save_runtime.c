#include "SAVEGAME.H"
#include "RACESELECT.H"
#include "RECORDS.H"
#include "rider_colors_bridge.h"
#include "../src/features/save_slots.h"
#if defined(_WIN64)
#include "racer_data_native.h"
#include "OPPONENTDATA.H"
#endif

#include <stdio.h>
#include <string.h>

extern BYTE g_abLocalPlayer[SAVE_STATE_BYTES], g_bUnsavedChanges;
extern char g_szSaveFilePath[MAX_PATH];
void LoadUserSaveData(void);
void InitializeRacerSpecs(void);
char __fastcall CharacterToRacerIndex(char character);

_Static_assert(SAVE_IMAGE_WORDS * sizeof(DWORD) == RR95_SAVE_BYTES && SAVE_RIDER_WORDS == ATTITUDE_WORDS,
               "save wire dimensions");

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static char *strings[371] = {[367] = "write", [368] = "read", [369] = "not a save", [370] = "checksum"};
char **g_pLocaleStrings = strings;
BYTE g_bUnsavedChanges;
static int mode, saved, loaded, random_calls;
static const char *error;

void __cdecl ShowErrorMessage(const char *caption, const char *format, ...)
{ (void)caption; error = format; }
void __fastcall SetGameMode(int next) { mode = next; }
int GetRandomInt(void) { return ++random_calls; }
void rr95_rider_colors_saved(const char *path) { CHECK(!strcmp(path, g_szSaveFilePath)); ++saved; }
void rr95_rider_colors_loaded(const char *path) { CHECK(!strcmp(path, g_szSaveFilePath)); ++loaded; }

static struct RacerSpec *specs(void)
{
#if defined(_WIN64)
    return rr95_racer_specs;
#else
    extern BYTE g_abBikeSpecDataTable[RACER_SPEC_COUNT * RACER_SPEC_BYTES];
    return (struct RacerSpec *)g_abBikeSpecDataTable;
#endif
}

/* Character 2 maps to racer index 7, not simply character minus one. */
static const BYTE career[SAVE_STATE_BYTES] = {
    0, 2, 2, 0x15, 12, 4, 0, 0, 0x31, 0xd4, 0, 0, 'T', 'e', 's', 't', 'e', 'r'
};
enum { CAREER_RACER = 7, OTHER_RACER = 4 };
static int templates[RACER_SPEC_COUNT][ATTITUDE_BIKERS][ATTITUDE_WORDS];
static uint32_t attitudes[RACER_SPEC_COUNT * SAVE_RIDER_WORDS];

static void expect_image(const BYTE image[RR95_SAVE_BYTES])
{
    FILE *file = fopen(g_szSaveFilePath, "rb");
    CHECK(file != NULL);
    if (!file) return;
    BYTE data[RR95_SAVE_BYTES + 1];
    size_t size = fread(data, 1, sizeof data, file);
    CHECK(size == RR95_SAVE_BYTES);
    if (size == RR95_SAVE_BYTES) CHECK(!memcmp(image, data, RR95_SAVE_BYTES));
    CHECK(fclose(file) == 0);
}

static void replace_image(const BYTE *image, size_t bytes)
{
    FILE *file = fopen(g_szSaveFilePath, "wb");
    CHECK(file != NULL);
    if (!file) return;
    CHECK(fwrite(image, 1, bytes, file) == bytes);
    CHECK(fclose(file) == 0);
}

static void forget_career(void)
{
    mode = GAME_MODE_THRASH;
    g_bSelectedRacerIndex = OTHER_RACER;
    g_bUnsavedChanges = 1;
    memset(g_abLocalPlayer, 0, sizeof g_abLocalPlayer);
    specs()[0].aanAttitude[OTHER_RACER][0] = -12345678;
    error = NULL;
}

static void expect_load(void)
{
    forget_career();
    int before = loaded;
    LoadUserSaveData();
    CHECK(loaded == before + 1 && !error);
    CHECK(mode == GAME_MODE_BIG_GAME && !g_bUnsavedChanges);
    CHECK(!memcmp(g_abLocalPlayer, career, sizeof career));
    CHECK(g_bSelectedRacerIndex == CAREER_RACER);
    for (int row = 0; row < RACER_SPEC_COUNT; ++row) {
        for (int biker = 0; biker < ATTITUDE_BIKERS; ++biker) {
            if (biker == CAREER_RACER) {
                CHECK(!memcmp(specs()[row].aanAttitude[biker], attitudes + row * SAVE_RIDER_WORDS,
                              sizeof specs()[row].aanAttitude[biker]));
            } else {
                CHECK(!memcmp(specs()[row].aanAttitude[biker], templates[row][biker], sizeof templates[row][biker]));
            }
        }
    }
}

static void expect_reject(const BYTE *image, size_t bytes, int text)
{
    replace_image(image, bytes);
    forget_career();
    BYTE player[SAVE_STATE_BYTES];
    memcpy(player, g_abLocalPlayer, sizeof player);
    int before = loaded, rng = random_calls;
    LoadUserSaveData();
    CHECK(error == strings[text]);
    CHECK(loaded == before && random_calls == rng);
    CHECK(mode == GAME_MODE_THRASH && g_bUnsavedChanges && g_bSelectedRacerIndex == OTHER_RACER);
    CHECK(!memcmp(g_abLocalPlayer, player, sizeof player));
    CHECK(specs()[0].aanAttitude[OTHER_RACER][0] == -12345678);
}

int main(void)
{
    char folder[MAX_PATH];
    DWORD length = GetTempPathA(sizeof folder, folder);
    if (!length || length >= sizeof folder || !GetTempFileNameA(folder, "rrs", 0, g_szSaveFilePath)) {
        fprintf(stderr, "Cannot create a temporary save: %lu\n", (unsigned long)GetLastError());
        return 1;
    }

    InitializeRacerSpecs();
    memcpy(g_abLocalPlayer, career, sizeof career);
    g_bSelectedRacerIndex = CharacterToRacerIndex(career[PLAYER_CHARACTER]);
    CHECK(g_bSelectedRacerIndex == CAREER_RACER);
    for (int row = 0; row < RACER_SPEC_COUNT; ++row) {
        memcpy(templates[row], specs()[row].aanAttitude, sizeof templates[row]);
        for (int word = 0; word < SAVE_RIDER_WORDS; ++word) {
            int value = -900 - row * 31 + word * 502;
            attitudes[row * SAVE_RIDER_WORDS + word] = (uint32_t)value;
            specs()[row].aanAttitude[CAREER_RACER][word] = value;
        }
    }

    BYTE image[RR95_SAVE_BYTES + 8];
    rr95_save_image(career, attitudes, image);
    g_bUnsavedChanges = 1;
    SaveGameData();
    CHECK(saved == 1 && !error && !g_bUnsavedChanges);
    expect_image(image);
    expect_load();

    /* The omitted byte still matches the previous image in the file buffer. */
    expect_reject(image, RR95_SAVE_BYTES - 1, 369);
    BYTE invalid[RR95_SAVE_BYTES];
    memcpy(invalid, image, sizeof invalid);
    invalid[4] ^= 1;
    expect_reject(invalid, sizeof invalid, 369);
    memcpy(invalid, image, sizeof invalid);
    invalid[RR95_SAVE_BYTES - 1] ^= 1;
    expect_reject(invalid, sizeof invalid, 370);

    memset(image + RR95_SAVE_BYTES, 0x5a, sizeof image - RR95_SAVE_BYTES);
    replace_image(image, sizeof image);
    expect_load();
    CHECK(DeleteFileA(g_szSaveFilePath));
    if (!failures) puts("160-byte save image, native attitude round trip and incomplete-read rejection checked.");
    return failures ? 1 : 0;
}
