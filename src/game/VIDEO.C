#include "../compat/video_bridge.h"
#include "../compat/upstream_declarations.h"
#include <windows.h>
#include "VIDEO.H"
#include "RENDERDD.H"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "UIRENDER.H"
#include "MUSICMSG.H"

extern DWORD g_dwMusicThreadId;
extern UINT g_auMusicMessageIds[10];
char *__fastcall BuildAssetPath(const char *pszDirectory, const char *pszName, const char *pszExtension);

// PlayVideoClip @ 0x004023e0 -- __fastcall(ECX = video stem, EDX = variant count, stack = flags).
// FUNCTION: ROADRASH 0x004023e0
DWORD __fastcall PlayVideoClip(const char *pszVideo, int nVariants, DWORD dwFlags)
{
    union {
        DDBLTFX blt;
        MSG message;
    } scratch;
    char szPath[MAX_PATH];
    char *pszPath;

    if (!g_dwVideoMode && !rr95_showroom_play(pszVideo)) {
        pszPath = 0;
    } else {
        if (nVariants) sprintf(szPath, "%s%d", pszVideo, rand() % nVariants + 1);
        else strcpy(szPath, pszVideo);
        pszPath = rr95_videos_asset(BuildAssetPath, "Video/", szPath, ".AVI");
    }
    if (!(dwFlags & VIDEO_KEEP_AUDIO)) {
        if (!(dwFlags & VIDEO_FULLSCREEN)) StopMusicThread(1);
        else PostThreadMessage(g_dwMusicThreadId, g_auMusicMessageIds[MUSIC_MSG_SUSPEND_READ], 0, 0);
    }
    if (pszPath) {
        strcpy(szPath, pszPath);
        ShowCursor(0);
        g_hVideoInstance = GetModuleHandle(0);
        if (!(dwFlags & VIDEO_FULLSCREEN) && !rr95_videos_large(g_dwVideoMode)) {
            RestoreBackBuffer("Matte", g_pBackBuffer);
        } else {
            scratch.blt.dwSize = sizeof(scratch.blt);
            scratch.blt.dwFillColor = 0;
            IDirectDrawSurface_Blt(g_pPrimarySurface, 0, 0, 0, DDBLT_COLORFILL | DDBLT_WAIT, &scratch.blt);
        }
        if (RegisterAviWindowClass(g_hVideoInstance)) {
            g_hVideoWindow = CreateWindowEx(WS_EX_TOPMOST, g_szAviWindowClass, "DigitalVideo", WS_POPUP,
                                         0, 0, 640, 480, 0, 0, g_hVideoInstance, 0);
            if (g_hVideoWindow) {
                if (!PlayVideoSequence(szPath, dwFlags)) {
                    ShowWindow(g_hVideoWindow, SW_SHOWNORMAL);
                    UpdateWindow(g_hVideoWindow);
                    while (GetMessage(&scratch.message, 0, 0, 0)) {
                        if (ProcessVideoInput(&scratch.message, dwFlags)) {
                            PostQuitMessage(0);
                        } else {
                            TranslateMessage(&scratch.message);
                            if (scratch.message.hwnd == g_hVideoWindow) DispatchMessage(&scratch.message);
                        }
                    }
                }
                ShutdownVideoSystem();
                StartMusicThread(dwFlags);
                DestroyWindow(g_hVideoWindow);
                ShowCursor(1);
                return 0;
            }
        }
        ShowCursor(1);
    }
    StartMusicThread(dwFlags);
    return 1;
}

#include "MIXERUI.H"

extern DWORD g_aMixerRows[MIXER_ROW_COUNT][6];

// PlayVideoSequence @ 0x00402650 -- __fastcall(ECX = path, EDX = flags); callback HWND is truncated to 16 bits.
// FUNCTION: ROADRASH 0x00402650
DWORD __fastcall PlayVideoSequence(const char *pszPath, DWORD dwFlags)
{
#if defined(_WIN64)
    MCI_DGV_CUE_PARMS cue = {0};
#else
    DWORD aCue[2];
#endif
    MCI_PLAY_PARMS play;

    if (!InitVideoPlayback() && !OpenVideoDevice(g_hVideoWindow, pszPath) &&
        !ConfigureVideoWindow(g_hVideoWindow, dwFlags)) {
#if defined(_WIN64)
        cue.dwCallback = (DWORD_PTR)g_hVideoWindow & 0xffff;
        play.dwCallback = cue.dwCallback;
#else
        aCue[0] = (DWORD)g_hVideoWindow & 0xffff;
        play.dwCallback = aCue[0];
#endif
        play.dwFrom = 0;
        play.dwTo = 0;
#if defined(_WIN64)
        mciSendCommand(g_dwAviDeviceId, MCI_CUE, MCI_DGV_CUE_OUTPUT | MCI_WAIT, (DWORD_PTR)&cue);
#else
        mciSendCommand(g_dwAviDeviceId, MCI_CUE, MCI_DGV_CUE_OUTPUT | MCI_WAIT, (DWORD)aCue);
#endif
        if (!(BYTE)g_aMixerRows[0][5] && !(BYTE)g_aMixerRows[1][5]) ProcessVideoFrame();
        else IsVideoPlaying();
#if defined(_WIN64)
        if (!mciSendCommand(g_dwAviDeviceId, MCI_PLAY, MCI_NOTIFY, (DWORD_PTR)&play)) {
#else
        if (!mciSendCommand(g_dwAviDeviceId, MCI_PLAY, MCI_NOTIFY, (DWORD)&play)) {
#endif
            g_nVideoPlayStarted = 1;
            return 0;
        }
    }
    g_nVideoPlayStarted = 0;
    return 1;
}

#include "SOUNDLOAD.H"

extern HINSTANCE g_hVideoInstance;
extern MCIDEVICEID g_dwAviDeviceId;
extern BYTE g_bSkipVideoNotify;
extern int g_nVideoDriverOpen;
extern HWND g_hVideoWindow;
extern int g_nVideoDestTopOffset;
extern int g_nVideoPlayStarted;
extern MCI_DGV_RECT_PARMS g_VideoNaturalRect;

// InitVideoPlayback @ 0x00402730 -- __cdecl; driver-open status is separate from the file device ID.
// FUNCTION: ROADRASH 0x00402730
DWORD InitVideoPlayback(void)
{
    MCI_DGV_OPEN_PARMS open;
    open.dwCallback = 0;
    open.wDeviceID = 0;
    open.lpstrElementName = 0;
    open.lpstrAlias = 0;
    open.dwStyle = 0;
    open.hWndParent = 0;
    open.lpstrDeviceType = "avivideo";
#if defined(_WIN64)
    if (!mciSendCommand(0, MCI_OPEN, MCI_OPEN_TYPE, (DWORD_PTR)&open)) {
#else
    if (!mciSendCommand(0, MCI_OPEN, MCI_OPEN_TYPE, (DWORD)&open)) {
#endif
        g_nVideoDriverOpen = 1;
        return 0;
    }
    g_nVideoDriverOpen = 0;
    return 1;
}

// OpenVideoDevice @ 0x004027a0 -- __fastcall(ECX = parent HWND, EDX = file path).
// FUNCTION: ROADRASH 0x004027a0
DWORD __fastcall OpenVideoDevice(HWND hWnd, const char *pszPath)
{
    MCI_DGV_OPEN_PARMS open = {0, 0, 0, (LPSTR)pszPath, 0, WS_CHILD, hWnd};
#if defined(_WIN64)
    if (!mciSendCommand(0, MCI_OPEN, MCI_OPEN_ELEMENT | MCI_DGV_OPEN_WS | MCI_DGV_OPEN_PARENT, (DWORD_PTR)&open)) {
#else
    if (!mciSendCommand(0, MCI_OPEN, MCI_OPEN_ELEMENT | MCI_DGV_OPEN_WS | MCI_DGV_OPEN_PARENT, (DWORD)&open)) {
#endif
        g_dwAviDeviceId = open.wDeviceID;
        return 0;
    }
    ShowErrorMessage(g_pLocaleStrings[448], pszPath);
    return 1;
}

// ConfigureVideoWindow @ 0x00402820 -- __fastcall(ECX = HWND, EDX = flags); MCI reads only fields selected by flags.
// FUNCTION: ROADRASH 0x00402820
DWORD __fastcall ConfigureVideoWindow(HWND hWnd, DWORD dwFlags)
{
    MCI_DGV_RECT_PARMS destination;
    MCI_DGV_WINDOW_PARMS window;
    MCI_DGV_STATUS_PARMS status;

    window.dwCallback = 0;
    window.hWnd = hWnd;
    window.nCmdShow = SW_SHOWNORMAL;
    window.lpstrText = 0;
#if defined(_WIN64)
    if (!mciSendCommand(g_dwAviDeviceId, MCI_WINDOW, MCI_DGV_WINDOW_HWND | MCI_DGV_WINDOW_STATE, (DWORD_PTR)&window)) {
#else
    if (!mciSendCommand(g_dwAviDeviceId, MCI_WINDOW, MCI_DGV_WINDOW_HWND | MCI_DGV_WINDOW_STATE, (DWORD)&window)) {
#endif
        status.dwItem = MCI_DGV_STATUS_HWND;
#if defined(_WIN64)
        if (!mciSendCommand(g_dwAviDeviceId, MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&status) &&
            !mciSendCommand(g_dwAviDeviceId, MCI_WHERE, MCI_DGV_WHERE_SOURCE, (DWORD_PTR)&g_VideoNaturalRect)) {
#else
        if (!mciSendCommand(g_dwAviDeviceId, MCI_STATUS, MCI_STATUS_ITEM, (DWORD)&status) &&
            !mciSendCommand(g_dwAviDeviceId, MCI_WHERE, MCI_DGV_WHERE_SOURCE, (DWORD)&g_VideoNaturalRect)) {
#endif
            g_nVideoDestTopOffset = (dwFlags & VIDEO_FULLSCREEN) ? 20 : 240 - g_VideoNaturalRect.rc.bottom;
            if (!(dwFlags & VIDEO_FULLSCREEN) && g_dwVideoMode != VIDEO_MODE_FULLSCREEN) {
                destination.rc.left = 160;
                destination.rc.top = (g_VideoNaturalRect.rc.bottom >> 1) + g_nVideoDestTopOffset;
                destination.rc.right = g_VideoNaturalRect.rc.right;
                destination.rc.bottom = g_VideoNaturalRect.rc.bottom;
            } else {
                destination.rc.left = 0;
                destination.rc.top = g_nVideoDestTopOffset;
                destination.rc.right = g_VideoNaturalRect.rc.right * 2;
                destination.rc.bottom = g_VideoNaturalRect.rc.bottom * 2;
            }
            if (rr95_videos_destination(g_dwAviDeviceId, &destination.rc)) g_nVideoDestTopOffset = destination.rc.top;
#if defined(_WIN64)
            if (!mciSendCommand(g_dwAviDeviceId, MCI_PUT, MCI_DGV_PUT_DESTINATION | MCI_DGV_RECT | MCI_WAIT, (DWORD_PTR)&destination)) return 0;
#else
            if (!mciSendCommand(g_dwAviDeviceId, MCI_PUT, MCI_DGV_PUT_DESTINATION | MCI_DGV_RECT | MCI_WAIT, (DWORD)&destination)) return 0;
#endif
        }
    }
    return 1;
}

// IsVideoPlaying @ 0x00402960 -- __cdecl; the binary actually sends MCI_SET audio-off and returns 1 only when that fails.
// FUNCTION: ROADRASH 0x00402960
int IsVideoPlaying(void)
{
    MCI_SET_PARMS set;
    set.dwAudio = 0;
#if defined(_WIN64)
    return mciSendCommand(g_dwAviDeviceId, MCI_SET, MCI_SET_AUDIO | MCI_SET_OFF, (DWORD_PTR)&set) != 0;
#else
    return mciSendCommand(g_dwAviDeviceId, MCI_SET, MCI_SET_AUDIO | MCI_SET_OFF, (DWORD)&set) != 0;
#endif
}

// ProcessVideoFrame @ 0x004029a0 -- __cdecl; the retail body itself is a zero-return no-op.
// FUNCTION: ROADRASH 0x004029a0
DWORD ProcessVideoFrame(void)
{
    return 0;
}

// ShutdownVideoSystem @ 0x004029b0 -- __cdecl; status flags are cleared even when the MCI operations fail.
// FUNCTION: ROADRASH 0x004029b0
void ShutdownVideoSystem(void)
{
    if (g_nVideoPlayStarted) {
        PauseVideoPlayback();
        g_nVideoPlayStarted = 0;
    }
    if (g_nVideoDriverOpen) {
        StopVideoPlayback();
        g_nVideoDriverOpen = 0;
    }
}

// StopVideoPlayback @ 0x004029f0 -- __cdecl; close the file device, then the named driver device.
// FUNCTION: ROADRASH 0x004029f0
DWORD StopVideoPlayback(void)
{
    MCI_GENERIC_PARMS close;
#if defined(_WIN64)
    if (!mciSendCommand(g_dwAviDeviceId, MCI_CLOSE, 0, (DWORD_PTR)&close)) {
        if (!mciSendCommand(mciGetDeviceID("avivideo"), MCI_CLOSE, 0, (DWORD_PTR)&close)) {
#else
    if (!mciSendCommand(g_dwAviDeviceId, MCI_CLOSE, 0, (DWORD)&close)) {
        if (!mciSendCommand(mciGetDeviceID("avivideo"), MCI_CLOSE, 0, (DWORD)&close)) {
#endif
            g_nVideoDriverOpen = 0;
            return 0;
        }
    }
    return 1;
}

// PauseVideoPlayback @ 0x00402a50 -- __cdecl; the command is MCI_STOP with MCI_WAIT, not MCI_PAUSE.
// FUNCTION: ROADRASH 0x00402a50
int PauseVideoPlayback(void)
{
    MCI_GENERIC_PARMS stop;
#if defined(_WIN64)
    return mciSendCommand(g_dwAviDeviceId, MCI_STOP, MCI_WAIT, (DWORD_PTR)&stop) != 0;
#else
    return mciSendCommand(g_dwAviDeviceId, MCI_STOP, MCI_WAIT, (DWORD)&stop) != 0;
#endif
}

// GLOBAL: ROADRASH 0x0046341c
char *g_szAviWindowClass = "AVI Window";
// GLOBAL: ROADRASH 0x00463420
BYTE g_bAviClassAtom = 0;

// RegisterAviWindowClass @ 0x00402a80 -- __fastcall(ECX = HINSTANCE); cache and return only the atom's low byte.
// FUNCTION: ROADRASH 0x00402a80
DWORD __fastcall RegisterAviWindowClass(HINSTANCE hInstance)
{
    WNDCLASS windowClass;
    if (g_bAviClassAtom) return 1;

    windowClass.hCursor = 0;
    windowClass.hIcon = 0;
    windowClass.lpszMenuName = 0;
    windowClass.lpszClassName = g_szAviWindowClass;
    windowClass.hbrBackground = 0;
    windowClass.hInstance = hInstance;
    windowClass.cbClsExtra = 0;
    windowClass.cbWndExtra = 0;
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = AviWndProc;
    g_bAviClassAtom = (BYTE)RegisterClass(&windowClass);
    return g_bAviClassAtom;
}

// AviWndProc @ 0x00402af0 -- __stdcall window callback, RET 0x10.
// FUNCTION: ROADRASH 0x00402af0
LRESULT CALLBACK AviWndProc(HWND hWnd, UINT nMessage, WPARAM wParam, LPARAM lParam)
{
    switch (nMessage) {
    case WM_PAINT:
        PaintDialogWindow(hWnd);
        break;
    case WM_DESTROY:
    case MM_MCINOTIFY:
        break;
    default:
        return DefWindowProc(hWnd, nMessage, wParam, lParam);
    }
    return 0;
}

#include "INPUT.H"
void __stdcall CaptureScreen(void);

// ProcessVideoInput @ 0x00402b30 -- __fastcall(ECX = MSG *, EDX = unused caller flags); result is only AL.
// FUNCTION: ROADRASH 0x00402b30
char __fastcall ProcessVideoInput(MSG *pMessage, DWORD dwFlags)
{
#if defined(_WIN64)
    MCI_GENERIC_PARMS resume = {(DWORD_PTR)g_hVideoWindow & 0xffff};
    MCI_GENERIC_PARMS pause = {0};
#else
    MCI_GENERIC_PARMS resume;
    MCI_GENERIC_PARMS pause;
#endif
    JOYINFOEX joystick;
    (void)dwFlags;

    joystick.dwSize = sizeof(joystick);
    joystick.dwFlags = JOY_RETURNBUTTONS;
    memset(&joystick.dwXpos, 0, sizeof(joystick) - 2 * sizeof(DWORD));
    if (g_abJoystickPresent[0] && !joyGetPosEx(0, &joystick) && joystick.dwButtons) return 1;

    switch (pMessage->message) {
    case WM_KEYUP:
        if (pMessage->wParam == VK_SNAPSHOT) {
#if defined(_WIN64)
            mciSendCommand(g_dwAviDeviceId, MCI_PAUSE, MCI_WAIT, (DWORD_PTR)&pause);
#else
            mciSendCommand(g_dwAviDeviceId, MCI_PAUSE, MCI_WAIT, (DWORD)&pause);
#endif
            CaptureScreen();
#if defined(_WIN64)
            mciSendCommand(g_dwAviDeviceId, MCI_RESUME, MCI_NOTIFY, (DWORD_PTR)&resume);
#else
            mciSendCommand(g_dwAviDeviceId, MCI_RESUME, MCI_NOTIFY, (DWORD)&resume);
#endif
            g_bSkipVideoNotify = 1;
            return 0;
        }
        break;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
        break;
    case MM_MCINOTIFY:
        if (g_bSkipVideoNotify) {
            g_bSkipVideoNotify = 0;
            return 0;
        }
        return 1;
    default:
        return 0;
    }
    return 1;
}

#include "MENUINPUT.H"

extern DWORD g_bDirectSoundReady;

extern DWORD g_dwMusicThreadId;
extern HANDLE g_hMusicStreamThread;
extern HANDLE g_hAudioSyncSemaphore; // semaphore created and closed by GAMEFREE.C
extern UINT g_auMusicMessageIds[10];

int __fastcall InitializeDirectSound(HWND hwnd); // 0x00413b90
int __fastcall InitializeAudioFormat(HWND hwnd); // 0x00413d10
DWORD WINAPI MusicThreadProc(LPVOID lpParameter); // 0x00403040

enum {
    MUSIC_START_SKIP = 0x20,
    MUSIC_START_DEVICE_ONLY = 0x02,
    MUSIC_START_RESUME = 0x01
};

// StartMusicThread @ 0x00402c40 -- __fastcall(ECX = start flags).
// 0x20 does nothing, 0x02 opens the device only, 0x01 posts message 10 (the worker resumes reading);
// otherwise open the device and primary buffer, start the worker, and wait for it.
// FUNCTION: ROADRASH 0x00402c40
void __fastcall StartMusicThread(DWORD dwFlags)
{
    if (dwFlags & MUSIC_START_SKIP) {
        return;
    }
    if (dwFlags & MUSIC_START_DEVICE_ONLY) {
        if (!InitializeDirectSound(g_dwMainWindow)) {
            g_bDirectSoundReady = 1;
        }
        return;
    }
    if (dwFlags & MUSIC_START_RESUME) {
        PostThreadMessage(g_dwMusicThreadId, g_auMusicMessageIds[MUSIC_MSG_RESUME_READ], 0, 0);
        return;
    }
    if (InitializeDirectSound(g_dwMainWindow)) {
        return;
    }
    g_bDirectSoundReady = 1;
    if (InitializeAudioFormat(g_dwMainWindow)) {
        return;
    }
    g_hMusicStreamThread = CreateThread(0, 0, MusicThreadProc, g_dwMainWindow, 0, &g_dwMusicThreadId);
    WaitForSingleObject(g_hAudioSyncSemaphore, INFINITE);
}
