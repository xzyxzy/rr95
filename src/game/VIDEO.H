#ifndef VIDEO_H
#define VIDEO_H

#include <windows.h>
#include <mmsystem.h>
#include <digitalv.h>

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

enum {
    VIDEO_FULLSCREEN = 0x01,
    VIDEO_KEEP_AUDIO = 0x20,
    VIDEO_MODE_FULLSCREEN = 2
};

#if defined(_WIN64)
STATIC_ASSERT(sizeof(MCI_DGV_OPEN_PARMS) == 0x30 && offsetof(MCI_DGV_OPEN_PARMS, hWndParent) == 0x28, MCI_DGV_OPEN_PARMSSize);
STATIC_ASSERT(sizeof(MCI_DGV_WINDOW_PARMS) == 0x1c && offsetof(MCI_DGV_WINDOW_PARMS, hWnd) == 0x08, MCI_DGV_WINDOW_PARMSSize);
STATIC_ASSERT(sizeof(MCI_DGV_RECT_PARMS) == 0x18 && offsetof(MCI_DGV_RECT_PARMS, rc) == 0x08, MCI_DGV_RECT_PARMSSize);
STATIC_ASSERT(sizeof(MCI_DGV_STATUS_PARMS) == 0x24 && offsetof(MCI_DGV_STATUS_PARMS, dwReturn) == 0x08, MCI_DGV_STATUS_PARMSSize);
#else
STATIC_ASSERT(sizeof(MCI_DGV_OPEN_PARMS) == 0x1c, MCI_DGV_OPEN_PARMSSize);
STATIC_ASSERT(sizeof(MCI_DGV_WINDOW_PARMS) == 0x10, MCI_DGV_WINDOW_PARMSSize);
STATIC_ASSERT(sizeof(MCI_DGV_RECT_PARMS) == 0x14, MCI_DGV_RECT_PARMSSize);
STATIC_ASSERT(sizeof(MCI_DGV_STATUS_PARMS) == 0x18, MCI_DGV_STATUS_PARMSSize);
#endif

extern char *g_szAviWindowClass;
extern HINSTANCE g_hVideoInstance;
extern MCIDEVICEID g_dwAviDeviceId;
extern BYTE g_bSkipVideoNotify;
extern int g_nVideoDriverOpen;
extern int g_nVideoDestTopOffset;
extern int g_nVideoPlayStarted;
extern MCI_DGV_RECT_PARMS g_VideoNaturalRect;
extern int g_dwVideoMode;

// StartMusicThread @ 0x00402c40 -- __fastcall(ECX = video flags); resume/reinitialize output after video.
void __fastcall StartMusicThread(DWORD);
DWORD InitVideoPlayback(void);
int IsVideoPlaying(void);
DWORD ProcessVideoFrame(void);
void ShutdownVideoSystem(void);
DWORD StopVideoPlayback(void);
int PauseVideoPlayback(void);
extern HWND g_hVideoWindow;

// AVI device and window helpers, separate from the playback lifecycle above.
// PlayVideoSequence @ 0x00402650 -- __fastcall(ECX = path, EDX = video flags), status in EAX.
DWORD __fastcall PlayVideoSequence(const char *, DWORD);
// OpenVideoDevice @ 0x004027a0 -- __fastcall(ECX = window, EDX = path), status in EAX.
DWORD __fastcall OpenVideoDevice(HWND, const char *);
// ConfigureVideoWindow @ 0x00402820 -- __fastcall(ECX = window, EDX = video flags), status in EAX.
DWORD __fastcall ConfigureVideoWindow(HWND, DWORD);
// RegisterAviWindowClass @ 0x00402a80 -- __fastcall(ECX = instance), cached low-byte atom in EAX.
DWORD __fastcall RegisterAviWindowClass(HINSTANCE);
// AviWndProc @ 0x00402af0 -- __stdcall(HWND, UINT, WPARAM, LPARAM), RET 0x10; result in EAX.
LRESULT CALLBACK AviWndProc(HWND, UINT, WPARAM, LPARAM);
// ProcessVideoInput @ 0x00402b30 -- __fastcall(ECX = MSG pointer, EDX = unused caller flags), result in AL.
char __fastcall ProcessVideoInput(MSG *, DWORD);

#endif
