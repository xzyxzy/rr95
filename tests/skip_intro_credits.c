#include "../src/features/skip_intro_credits.h"
#include "../src/compat/skip_intro_bridge.h"
#include "../src/settings/settings_schema.h"
#include "../src/shim/shim.h"
#include "MENUINPUT.H"
#include "SCREENFLOW.H"
#include "VIDEO.H"

#include <stdio.h>
#include <string.h>

extern BYTE g_bIntroPending, g_bUnsavedChanges;
BYTE g_abLocalPlayer[32];
extern DWORD g_dwGameMode;
extern HWND g_dwMainWindow;
extern MenuControl g_SplashControl;
static int failures, videos, restores, dialup, dialog, sleeps, network;
static int devices, formats, workers, sync_waits;
extern DWORD g_dwMusicThreadId;
DWORD g_bDirectSoundReady;
HANDLE g_hMusicStreamThread, g_hAudioSyncSemaphore;
UINT g_auMusicMessageIds[10];
char __fastcall PlayScreenTransitionVideo(int screen);
DWORD __fastcall AdvanceLevelOrGetModeScreen(MenuControl *control);
DWORD __fastcall CloseSplashScreen(MenuControl *control);

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
DWORD __fastcall CloseSplashScreen(MenuControl *control) { (void)control; CHECK(false); return 0; }
static int endings, ending_screen;
int rr95_achievements_game_beaten(int screen) { ++endings; ending_screen = screen; return screen; }
DWORD __fastcall PlayVideoClip(const char *name, int delay, DWORD flags)
{ (void)name; (void)delay; ++videos; StartMusicThread(flags); return 0; }
int __fastcall InitializeDirectSound(HWND window) { CHECK(window == g_dwMainWindow); ++devices; return 0; }
int __fastcall InitializeAudioFormat(HWND window) { CHECK(window == g_dwMainWindow); ++formats; return 0; }
DWORD WINAPI MusicThreadProc(LPVOID arg) { (void)arg; CHECK(false); return 0; }
static HANDLE WINAPI fake_create_thread(LPSECURITY_ATTRIBUTES security, SIZE_T stack,
                                        LPTHREAD_START_ROUTINE proc, LPVOID arg, DWORD flags, LPDWORD id)
{
    CHECK(!security && !stack && proc == MusicThreadProc && arg == g_dwMainWindow && !flags);
    CHECK(id == &g_dwMusicThreadId);
    *id = 123;
    ++workers;
    return (HANDLE)(uintptr_t)124;
}
static DWORD WINAPI fake_wait(HANDLE handle, DWORD timeout)
{
    CHECK(handle == g_hAudioSyncSemaphore && timeout == INFINITE);
    ++sync_waits;
    return WAIT_OBJECT_0;
}
#ifdef _WIN32
#define FAKE_IMPORT(name, bytes, fake) void *name##_slot __asm__(RR95_IMPORT_SYMBOL(name, bytes)) = (void *)fake
#else
#define FAKE_IMPORT(name, bytes, fake) extern __typeof__(fake) name __attribute__((alias(#fake)))
#endif
FAKE_IMPORT(CreateThread, 24, fake_create_thread);
FAKE_IMPORT(WaitForSingleObject, 8, fake_wait);
void __fastcall RestoreBackBuffer(const char *name, void *surface)
{ (void)name; (void)surface; ++restores; }
char CheckDialupAdapter(void) { ++dialup; return dialog != 0; }
BOOL CALLBACK DialupWarningDialogProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{ (void)window; (void)message; (void)wparam; (void)lparam; return 0; }
static void WINAPI fake_sleep(DWORD ms)
{
    if (ms == 2222) ++sleeps;
    else CHECK(ms == 20);
}
static INT_PTR WINAPI fake_dialog(HINSTANCE instance, LPCSTR name, HWND window, DLGPROC proc, LPARAM arg)
{ (void)instance; (void)name; (void)window; (void)proc; (void)arg; return dialog; }
FAKE_IMPORT(Sleep, 4, fake_sleep);
FAKE_IMPORT(DialogBoxParamA, 20, fake_dialog);
void __fastcall InitializeDialogState(MenuControl *control) { (void)control; ++network; }

static void reset(void)
{
    videos = restores = dialup = sleeps = dialog = 0;
    devices = formats = workers = sync_waits = 0;
    g_bDirectSoundReady = 0;
    g_hMusicStreamThread = NULL;
    g_hAudioSyncSemaphore = (HANDLE)(uintptr_t)125;
    g_bIntroPending = 1;
    g_dwGameMode = 0;
    memset(g_abLocalPlayer, 0, sizeof g_abLocalPlayer);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "skip-intro-test.ini";
    remove(path);
    RRSettings *settings = NULL;
    CHECK(rr_settings_open(path, &settings) == RR_OK);
    CHECK(rr95_skip_intro_startup(settings));
    CHECK(!rr95_skip_intro_enabled());
    reset();
    CHECK(PlayScreenTransitionVideo(MENU_SCREEN_CREDITS) == 1);
    CHECK(videos == 3 && restores == 2 && dialup == 1 && sleeps == 1 && !g_bIntroPending);
    CHECK(devices == 1 && formats == 1 && workers == 1 && sync_waits == 1);
    CHECK(rr95_skip_credits_screen(MENU_SCREEN_CREDITS) == MENU_SCREEN_CREDITS);
    CHECK(rr95_skip_credits_screen(MENU_SCREEN_END_CREDITS) == MENU_SCREEN_END_CREDITS);
    CHECK(rr95_skip_intro_select(true));
    reset();
    CHECK(PlayScreenTransitionVideo(MENU_SCREEN_CREDITS) == 1);
    CHECK(videos == 0 && restores == 2 && dialup == 1 && sleeps == 0 && !g_bIntroPending);
    CHECK(devices == 1 && formats == 1 && workers == 1 && sync_waits == 1 && g_bDirectSoundReady);
    CHECK(g_hMusicStreamThread == (HANDLE)(uintptr_t)124);
    CHECK(rr95_skip_credits_screen(MENU_SCREEN_CREDITS) == MENU_SCREEN_MAIN);
    CHECK(rr95_skip_credits_screen(MENU_SCREEN_END_CREDITS) == MENU_SCREEN_MAIN);
    CHECK(workers == 1 && sync_waits == 1);
    reset(); dialog = 1;
    CHECK(PlayScreenTransitionVideo(MENU_SCREEN_CREDITS) == 0);
    CHECK(videos == 0 && dialup == 1 && g_bIntroPending);
    CHECK(devices == 0 && formats == 0 && workers == 0 && sync_waits == 0);
    reset();
    CHECK(PlayScreenTransitionVideo(MENU_SCREEN_BUST) == 1);
    CHECK(videos == 1 && !dialup && g_bIntroPending);
    CHECK(rr95_skip_credits_screen(MENU_SCREEN_BUST) == MENU_SCREEN_BUST);
    const int outcomes[] = {MENU_SCREEN_WIN, MENU_SCREEN_LOSE, MENU_SCREEN_WRECK};
    for (unsigned i = 0; i < sizeof outcomes / sizeof outcomes[0]; ++i) {
        reset();
        g_abLocalPlayer[PLAYER_COURSE] = 1;
        CHECK(PlayScreenTransitionVideo(outcomes[i]) == 1);
        CHECK(videos == 1 && !dialup && g_bIntroPending);
        CHECK(rr95_skip_credits_screen(outcomes[i]) == outcomes[i]);
        if (!i) CHECK(g_abLocalPlayer[PLAYER_COURSES_WON] == 1);
    }
    g_dwGameMode = GAME_MODE_THRASH;
    CHECK(rr95_skip_credits_screen(MENU_SCREEN_CREDITS) == MENU_SCREEN_TRACKS);
    g_dwGameMode = GAME_MODE_BIG_GAME;
    g_abLocalPlayer[PLAYER_CHARACTER] = 1;
    CHECK(rr95_skip_credits_screen(MENU_SCREEN_END_CREDITS) == MENU_SCREEN_STREET);
    g_abLocalPlayer[PLAYER_COURSES_WON] = ALL_COURSES_WON;
    g_abLocalPlayer[PLAYER_LEVEL] = LAST_LEVEL;
    CHECK(AdvanceLevelOrGetModeScreen(&g_SplashControl) == MENU_SCREEN_END_CREDITS);
    CHECK(endings == 1 && ending_screen == MENU_SCREEN_END_CREDITS);
    CHECK(g_abLocalPlayer[PLAYER_COURSES_WON] == 0 && g_bUnsavedChanges);
    CHECK(rr95_skip_credits_screen(MENU_SCREEN_END_CREDITS) == MENU_SCREEN_STREET);
    g_dwGameMode = GAME_MODE_NETWORK;
    CHECK(rr95_skip_credits_screen(MENU_SCREEN_CREDITS) == MENU_SCREEN_MANO && network == 1);
    HANDLE locked = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(locked != INVALID_HANDLE_VALUE);
    CHECK(!rr95_skip_intro_select(false) && rr95_skip_intro_enabled());
    CloseHandle(locked);
    CHECK(rr_settings_close(settings) == RR_OK);
    CHECK(rr_settings_open(path, &settings) == RR_OK && rr95_skip_intro_startup(settings));
    CHECK(rr95_skip_intro_enabled());
    CHECK(rr95_skip_intro_select(false));
    CHECK(rr_settings_close(settings) == RR_OK);
    remove(path);
    puts("Default-off intro/credits, first-menu music startup, validation, progression and save rollback checked.");
    return failures ? 1 : 0;
}
