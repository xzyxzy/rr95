#include "../src/features/background_play.h"
#include "../src/features/background_audio.h"
#include "../src/compat/race_state.h"
#include "../src/shim/shim.h"

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

DWORD g_dwRaceLoopActive, g_dwGameMode;
BYTE g_bGamePaused, g_bDemoMode, g_bHasJoinedNetwork, g_bIsNetworkHost;
int g_nCountdownStart, g_nCountdownRemaining, g_nGameRaceState;
HWND g_dwMainWindow;
void shim_log(const char *format, ...) { (void)format; }
static int midi_refreshes;
void shim_midi_refresh_volumes(void) { ++midi_refreshes; }

static void single_player_race(void)
{
    g_dwRaceLoopActive = 1;
    g_dwGameMode = 1;
    g_bGamePaused = g_bDemoMode = g_bHasJoinedNetwork = g_bIsNetworkHost = 0;
    g_nGameRaceState = RR95_RACE_ACTIVE;
    g_nCountdownStart = 180;
    g_nCountdownRemaining = 0;
}

static int escapes_posted(void)
{
    int count = 0;
    MSG message;
    while (PeekMessageA(&message, NULL, 0, 0, PM_REMOVE))
        if (message.message == WM_KEYUP && message.wParam == VK_ESCAPE && message.lParam == SHIM_KEY_UP_LPARAM) ++count;
    return count;
}

static void test_focus_rules(void)
{
    for (int game = 0; game < 2; ++game) {
        CHECK(rr95_background_game_select(game));
        CHECK(rr95_background_play_runs(true));
        CHECK(rr95_background_play_runs(false) == (bool)game);
        rr95_background_audio_focus(true);
        CHECK(!rr95_background_audio_muted());
        rr95_background_audio_focus(false);
        CHECK(rr95_background_audio_muted() == !game);
        CHECK(rr95_background_game_select(!game) && rr95_background_audio_muted() == (bool)game);
        CHECK(rr95_background_game_select(game) && rr95_background_audio_muted() == !game);
        rr95_background_audio_focus(true);
        CHECK(!rr95_background_audio_muted());
    }
}

static void test_old_settings(const char *path)
{
    static const char *const old[] = {
        "[Features]\naudio_in_background = true\ncontroller_in_background = true\n",
        "[Features]\naudio_in_background = true\n",
        "[Features]\ncontroller_in_background = true\n",
    };
    for (size_t i = 0; i < sizeof old / sizeof *old; ++i) {
        FILE *file = fopen(path, "wb");
        CHECK(file != NULL);
        if (!file) return;
        fputs(old[i], file);
        fclose(file);
        RRSettings *settings = NULL;
        CHECK(rr_settings_open(path, &settings) == RR_OK && rr_settings_warning_count(settings) == 0);
        CHECK(rr95_background_play_startup(settings) && !rr95_background_game_enabled());
        rr95_background_audio_focus(false);
        CHECK(rr95_background_audio_muted() && !rr95_background_play_runs(false));
        rr95_background_audio_focus(true);
        CHECK(rr_settings_close(settings) == RR_OK);
        file = fopen(path, "rb");
        char text[512] = {0};
        CHECK(file && fread(text, 1, sizeof text - 1, file) > 0);
        if (file) fclose(file);
        CHECK(strstr(text, "game_in_background = false") != NULL);
        remove(path);
    }
}

static void test_pause_rules(void)
{
    RRBackgroundRace race = {.racing = true, .active = true};
    CHECK(rr95_background_game_select(false));
    CHECK(rr95_background_play_pause_wanted(false, &race));
    CHECK(!rr95_background_play_pause_wanted(true, &race));
    CHECK(!rr95_background_play_pause_wanted(false, NULL));
    bool *flags[] = {&race.network, &race.demo, &race.paused, &race.countdown_held};
    for (size_t i = 0; i < sizeof flags / sizeof *flags; ++i) {
        *flags[i] = true;
        CHECK(!rr95_background_play_pause_wanted(false, &race));
        *flags[i] = false;
    }
    race.racing = false;
    CHECK(!rr95_background_play_pause_wanted(false, &race));
    race.racing = true;
    race.active = false;
    CHECK(!rr95_background_play_pause_wanted(false, &race));
    race.active = true;
    CHECK(rr95_background_game_select(true));
    CHECK(!rr95_background_play_pause_wanted(false, &race));
    CHECK(rr95_background_game_select(false));
}

static void test_race_state(void)
{
    RRBackgroundRace race;
    single_player_race();
    rr95_background_play_race_state(&race);
    CHECK(race.racing && race.active && !race.network && !race.demo && !race.paused && !race.countdown_held);
    g_dwGameMode = 3;
    rr95_background_play_race_state(&race);
    CHECK(race.network);
    g_dwGameMode = 1;
    g_bIsNetworkHost = 1;
    rr95_background_play_race_state(&race);
    CHECK(race.network);
    g_bIsNetworkHost = 0;
    g_bHasJoinedNetwork = 1;
    rr95_background_play_race_state(&race);
    CHECK(race.network);
    g_bHasJoinedNetwork = 0;
    g_dwGameMode = 0;
    rr95_background_play_race_state(&race);
    CHECK(race.demo);
    g_dwGameMode = 2;
    g_bDemoMode = 1;
    rr95_background_play_race_state(&race);
    CHECK(race.demo);
    g_bDemoMode = 0;
    g_nCountdownRemaining = g_nCountdownStart;
    rr95_background_play_race_state(&race);
    CHECK(race.countdown_held);
    g_nCountdownRemaining = 0;
    g_bGamePaused = 1;
    g_nGameRaceState = 2;
    rr95_background_play_race_state(&race);
    CHECK(race.paused && !race.active);
}

static void test_focus_loss_opens_pause(void)
{
    escapes_posted();
    CHECK(rr95_background_game_select(false));
    single_player_race();
    CHECK(rr95_background_play_focus(false) && escapes_posted() == 1);
    CHECK(!rr95_background_play_focus(true) && escapes_posted() == 0);
    g_bGamePaused = 1;
    CHECK(!rr95_background_play_focus(false) && escapes_posted() == 0);
    single_player_race();
    g_dwGameMode = 3;
    CHECK(!rr95_background_play_focus(false) && escapes_posted() == 0);
    single_player_race();
    g_dwRaceLoopActive = 0;
    CHECK(!rr95_background_play_focus(false) && escapes_posted() == 0);
    single_player_race();
    g_nGameRaceState = RR95_RACE_ABANDONED;
    CHECK(!rr95_background_play_focus(false) && escapes_posted() == 0);
    single_player_race();
    CHECK(rr95_background_game_select(true));
    CHECK(!rr95_background_play_focus(false) && escapes_posted() == 0);
    CHECK(rr95_background_game_select(false));
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "background-play-test.ini";
    remove(path);
    RRSettings *settings = NULL;
    CHECK(rr_settings_open(path, &settings) == RR_OK && rr95_background_play_startup(settings));
    CHECK(!rr95_background_game_enabled() && !rr95_background_play_runs(false));
    test_focus_rules();
    test_pause_rules();
    test_race_state();
    test_focus_loss_opens_pause();

    CHECK(rr95_background_game_select(true));
    CHECK(rr_settings_close(settings) == RR_OK);
    rr95_background_audio_startup();
    CHECK(rr_settings_open(path, &settings) == RR_OK && rr95_background_play_startup(settings));
    CHECK(rr95_background_game_enabled() && rr95_background_play_runs(false));
    rr95_background_audio_focus(false);
    CHECK(!rr95_background_audio_muted());
    rr95_background_audio_focus(true);

    HANDLE locked = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(locked != INVALID_HANDLE_VALUE);
    CHECK(!rr95_background_game_select(false) && rr95_background_game_enabled());
    rr95_background_audio_focus(false);
    CHECK(!rr95_background_audio_muted());
    rr95_background_audio_focus(true);
    CloseHandle(locked);
    CHECK(rr_settings_close(settings) == RR_OK);
    remove(path);
    test_old_settings(path);
    CHECK(midi_refreshes > 0);
    puts("Game in background: defaults, focus and mute rules, pause on focus loss, old settings and persistence checked.");
    return failures ? 1 : 0;
}
