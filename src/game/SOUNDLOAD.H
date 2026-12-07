#ifndef SOUNDLOAD_H
#define SOUNDLOAD_H

#include "SOUND.H"
#include <mmsystem.h>
#include <mmreg.h>

struct _DSBUFFERDESC;

typedef HRESULT (WINAPI *RaceSoundCreateFn)(IUnknown *, struct _DSBUFFERDESC *, IUnknown **, IUnknown *);
typedef HRESULT (WINAPI *RaceSoundFormatFn)(IUnknown *, WAVEFORMATEX *);
typedef HRESULT (WINAPI *RaceSoundPlayFn)(IUnknown *, DWORD, DWORD, DWORD);
typedef HRESULT (WINAPI *RaceSoundLockFn)(IUnknown *, DWORD, DWORD, void **, DWORD *, void **, DWORD *, DWORD);
typedef HRESULT (WINAPI *RaceSoundUnlockFn)(IUnknown *, void *, DWORD, void *, DWORD);
typedef HRESULT (WINAPI *RaceSoundValueFn)(IUnknown *, DWORD);

extern IUnknown *g_pDirectSound, *g_pRacePrimaryBuffer;
extern void *g_pRacePrimaryFormat;
extern DWORD g_dwSoundChannels;
extern char **g_pLocaleStrings;
void __cdecl ShowErrorMessage(const char *pszCaption, const char *pszFormat, ...);
int __fastcall InitializeAudioPlayback(HWND hWindow);
SoundEffect *__fastcall LoadSoundEffect(char *pszFilename);
DWORD __fastcall InitializeSoundBuffer(SoundEffect *pTrack);
int __fastcall LoadWaveFile(char *pszFilename, UINT *pSize, DWORD *pUnused, WAVEFORMATEX **ppFormat, BYTE **ppData);

#endif
