#ifndef __DSOUND_INCLUDED__
#define __DSOUND_INCLUDED__

#include <windows.h>
#include <mmsystem.h>
#include <unknwn.h>

RR95_EXTERN_C_BEGIN

#ifndef DIRECTSOUND_VERSION
#define DIRECTSOUND_VERSION 0x0300
#endif

typedef struct IDirectSound IDirectSound, *LPDIRECTSOUND;
typedef struct IDirectSoundBuffer IDirectSoundBuffer, *LPDIRECTSOUNDBUFFER, **LPLPDIRECTSOUNDBUFFER;

typedef struct _DSCAPS {
    DWORD dwSize;
    DWORD dwFlags;
    DWORD dwMinSecondarySampleRate;
    DWORD dwMaxSecondarySampleRate;
    DWORD dwPrimaryBuffers;
    DWORD dwMaxHwMixingAllBuffers;
    DWORD dwMaxHwMixingStaticBuffers;
    DWORD dwMaxHwMixingStreamingBuffers;
    DWORD dwFreeHwMixingAllBuffers;
    DWORD dwFreeHwMixingStaticBuffers;
    DWORD dwFreeHwMixingStreamingBuffers;
    DWORD dwMaxHw3DAllBuffers;
    DWORD dwMaxHw3DStaticBuffers;
    DWORD dwMaxHw3DStreamingBuffers;
    DWORD dwFreeHw3DAllBuffers;
    DWORD dwFreeHw3DStaticBuffers;
    DWORD dwFreeHw3DStreamingBuffers;
    DWORD dwTotalHwMemBytes;
    DWORD dwFreeHwMemBytes;
    DWORD dwMaxContigFreeHwMemBytes;
    DWORD dwUnlockTransferRateHwBuffers;
    DWORD dwPlayCpuOverheadSwBuffers;
    DWORD dwReserved1;
    DWORD dwReserved2;
} DSCAPS, *LPDSCAPS;
typedef const DSCAPS *LPCDSCAPS;

typedef struct _DSBCAPS {
    DWORD dwSize;
    DWORD dwFlags;
    DWORD dwBufferBytes;
    DWORD dwUnlockTransferRate;
    DWORD dwPlayCpuOverhead;
} DSBCAPS, *LPDSBCAPS;
typedef const DSBCAPS *LPCDSBCAPS;

typedef struct _DSBUFFERDESC1 {
    DWORD dwSize;
    DWORD dwFlags;
    DWORD dwBufferBytes;
    DWORD dwReserved;
    LPWAVEFORMATEX lpwfxFormat;
} DSBUFFERDESC1, *LPDSBUFFERDESC1;
typedef const DSBUFFERDESC1 *LPCDSBUFFERDESC1;

typedef struct _DSBUFFERDESC {
    DWORD dwSize;
    DWORD dwFlags;
    DWORD dwBufferBytes;
    DWORD dwReserved;
    LPWAVEFORMATEX lpwfxFormat;
#if DIRECTSOUND_VERSION >= 0x0700
    GUID guid3DAlgorithm;
#endif
} DSBUFFERDESC, *LPDSBUFFERDESC;
typedef const DSBUFFERDESC *LPCDSBUFFERDESC;

typedef struct IDirectSoundVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IDirectSound *This, REFIID riid, void **object);
    ULONG (STDMETHODCALLTYPE *AddRef)(IDirectSound *This);
    ULONG (STDMETHODCALLTYPE *Release)(IDirectSound *This);
    HRESULT (STDMETHODCALLTYPE *CreateSoundBuffer)(IDirectSound *This, LPCDSBUFFERDESC desc,
                                                   LPDIRECTSOUNDBUFFER *buffer, LPUNKNOWN outer);
    HRESULT (STDMETHODCALLTYPE *GetCaps)(IDirectSound *This, LPDSCAPS caps);
    HRESULT (STDMETHODCALLTYPE *DuplicateSoundBuffer)(IDirectSound *This, LPDIRECTSOUNDBUFFER original,
                                                      LPDIRECTSOUNDBUFFER *duplicate);
    HRESULT (STDMETHODCALLTYPE *SetCooperativeLevel)(IDirectSound *This, HWND hwnd, DWORD level);
    HRESULT (STDMETHODCALLTYPE *Compact)(IDirectSound *This);
    HRESULT (STDMETHODCALLTYPE *GetSpeakerConfig)(IDirectSound *This, LPDWORD config);
    HRESULT (STDMETHODCALLTYPE *SetSpeakerConfig)(IDirectSound *This, DWORD config);
    HRESULT (STDMETHODCALLTYPE *Initialize)(IDirectSound *This, LPCGUID guid);
} IDirectSoundVtbl;
struct IDirectSound {
    const IDirectSoundVtbl *lpVtbl;
};

typedef struct IDirectSoundBufferVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IDirectSoundBuffer *This, REFIID riid, void **object);
    ULONG (STDMETHODCALLTYPE *AddRef)(IDirectSoundBuffer *This);
    ULONG (STDMETHODCALLTYPE *Release)(IDirectSoundBuffer *This);
    HRESULT (STDMETHODCALLTYPE *GetCaps)(IDirectSoundBuffer *This, LPDSBCAPS caps);
    HRESULT (STDMETHODCALLTYPE *GetCurrentPosition)(IDirectSoundBuffer *This, LPDWORD play, LPDWORD write);
    HRESULT (STDMETHODCALLTYPE *GetFormat)(IDirectSoundBuffer *This, LPWAVEFORMATEX format, DWORD size,
                                           LPDWORD written);
    HRESULT (STDMETHODCALLTYPE *GetVolume)(IDirectSoundBuffer *This, LPLONG volume);
    HRESULT (STDMETHODCALLTYPE *GetPan)(IDirectSoundBuffer *This, LPLONG pan);
    HRESULT (STDMETHODCALLTYPE *GetFrequency)(IDirectSoundBuffer *This, LPDWORD frequency);
    HRESULT (STDMETHODCALLTYPE *GetStatus)(IDirectSoundBuffer *This, LPDWORD status);
    HRESULT (STDMETHODCALLTYPE *Initialize)(IDirectSoundBuffer *This, LPDIRECTSOUND sound, LPCDSBUFFERDESC desc);
    HRESULT (STDMETHODCALLTYPE *Lock)(IDirectSoundBuffer *This, DWORD offset, DWORD bytes, LPVOID *first,
                                      LPDWORD first_bytes, LPVOID *second, LPDWORD second_bytes, DWORD flags);
    HRESULT (STDMETHODCALLTYPE *Play)(IDirectSoundBuffer *This, DWORD reserved, DWORD priority, DWORD flags);
    HRESULT (STDMETHODCALLTYPE *SetCurrentPosition)(IDirectSoundBuffer *This, DWORD position);
    HRESULT (STDMETHODCALLTYPE *SetFormat)(IDirectSoundBuffer *This, LPCWAVEFORMATEX format);
    HRESULT (STDMETHODCALLTYPE *SetVolume)(IDirectSoundBuffer *This, LONG volume);
    HRESULT (STDMETHODCALLTYPE *SetPan)(IDirectSoundBuffer *This, LONG pan);
    HRESULT (STDMETHODCALLTYPE *SetFrequency)(IDirectSoundBuffer *This, DWORD frequency);
    HRESULT (STDMETHODCALLTYPE *Stop)(IDirectSoundBuffer *This);
    HRESULT (STDMETHODCALLTYPE *Unlock)(IDirectSoundBuffer *This, LPVOID first, DWORD first_bytes, LPVOID second,
                                        DWORD second_bytes);
    HRESULT (STDMETHODCALLTYPE *Restore)(IDirectSoundBuffer *This);
} IDirectSoundBufferVtbl;
struct IDirectSoundBuffer {
    const IDirectSoundBufferVtbl *lpVtbl;
};

#define IDirectSound_QueryInterface(p, a, b) (p)->lpVtbl->QueryInterface(p, a, b)
#define IDirectSound_AddRef(p) (p)->lpVtbl->AddRef(p)
#define IDirectSound_Release(p) (p)->lpVtbl->Release(p)
#define IDirectSound_CreateSoundBuffer(p, a, b, c) (p)->lpVtbl->CreateSoundBuffer(p, a, b, c)
#define IDirectSound_GetCaps(p, a) (p)->lpVtbl->GetCaps(p, a)
#define IDirectSound_DuplicateSoundBuffer(p, a, b) (p)->lpVtbl->DuplicateSoundBuffer(p, a, b)
#define IDirectSound_SetCooperativeLevel(p, a, b) (p)->lpVtbl->SetCooperativeLevel(p, a, b)
#define IDirectSound_Compact(p) (p)->lpVtbl->Compact(p)
#define IDirectSound_GetSpeakerConfig(p, a) (p)->lpVtbl->GetSpeakerConfig(p, a)
#define IDirectSound_SetSpeakerConfig(p, b) (p)->lpVtbl->SetSpeakerConfig(p, b)
#define IDirectSound_Initialize(p, a) (p)->lpVtbl->Initialize(p, a)
#define IDirectSoundBuffer_QueryInterface(p, a, b) (p)->lpVtbl->QueryInterface(p, a, b)
#define IDirectSoundBuffer_AddRef(p) (p)->lpVtbl->AddRef(p)
#define IDirectSoundBuffer_Release(p) (p)->lpVtbl->Release(p)
#define IDirectSoundBuffer_GetCaps(p, a) (p)->lpVtbl->GetCaps(p, a)
#define IDirectSoundBuffer_GetCurrentPosition(p, a, b) (p)->lpVtbl->GetCurrentPosition(p, a, b)
#define IDirectSoundBuffer_GetFormat(p, a, b, c) (p)->lpVtbl->GetFormat(p, a, b, c)
#define IDirectSoundBuffer_GetVolume(p, a) (p)->lpVtbl->GetVolume(p, a)
#define IDirectSoundBuffer_GetPan(p, a) (p)->lpVtbl->GetPan(p, a)
#define IDirectSoundBuffer_GetFrequency(p, a) (p)->lpVtbl->GetFrequency(p, a)
#define IDirectSoundBuffer_GetStatus(p, a) (p)->lpVtbl->GetStatus(p, a)
#define IDirectSoundBuffer_Initialize(p, a, b) (p)->lpVtbl->Initialize(p, a, b)
#define IDirectSoundBuffer_Lock(p, a, b, c, d, e, f, g) (p)->lpVtbl->Lock(p, a, b, c, d, e, f, g)
#define IDirectSoundBuffer_Play(p, a, b, c) (p)->lpVtbl->Play(p, a, b, c)
#define IDirectSoundBuffer_SetCurrentPosition(p, a) (p)->lpVtbl->SetCurrentPosition(p, a)
#define IDirectSoundBuffer_SetFormat(p, a) (p)->lpVtbl->SetFormat(p, a)
#define IDirectSoundBuffer_SetVolume(p, a) (p)->lpVtbl->SetVolume(p, a)
#define IDirectSoundBuffer_SetPan(p, a) (p)->lpVtbl->SetPan(p, a)
#define IDirectSoundBuffer_SetFrequency(p, a) (p)->lpVtbl->SetFrequency(p, a)
#define IDirectSoundBuffer_Stop(p) (p)->lpVtbl->Stop(p)
#define IDirectSoundBuffer_Unlock(p, a, b, c, d) (p)->lpVtbl->Unlock(p, a, b, c, d)
#define IDirectSoundBuffer_Restore(p) (p)->lpVtbl->Restore(p)

#define _FACDS 0x878
#define MAKE_DSHRESULT(code) MAKE_HRESULT(1, _FACDS, code)
#define DS_OK S_OK
#define DS_NO_VIRTUALIZATION MAKE_HRESULT(0, _FACDS, 10)
#define DSERR_ALLOCATED MAKE_DSHRESULT(10)
#define DSERR_CONTROLUNAVAIL MAKE_DSHRESULT(30)
#define DSERR_INVALIDPARAM E_INVALIDARG
#define DSERR_INVALIDCALL MAKE_DSHRESULT(50)
#define DSERR_GENERIC E_FAIL
#define DSERR_PRIOLEVELNEEDED MAKE_DSHRESULT(70)
#define DSERR_OUTOFMEMORY E_OUTOFMEMORY
#define DSERR_BADFORMAT MAKE_DSHRESULT(100)
#define DSERR_UNSUPPORTED E_NOTIMPL
#define DSERR_NODRIVER MAKE_DSHRESULT(120)
#define DSERR_ALREADYINITIALIZED MAKE_DSHRESULT(130)
#define DSERR_NOAGGREGATION CLASS_E_NOAGGREGATION
#define DSERR_BUFFERLOST MAKE_DSHRESULT(150)
#define DSERR_OTHERAPPHASPRIO MAKE_DSHRESULT(160)
#define DSERR_UNINITIALIZED MAKE_DSHRESULT(170)
#define DSERR_NOINTERFACE E_NOINTERFACE

#define DSCAPS_PRIMARYMONO 0x00000001
#define DSCAPS_PRIMARYSTEREO 0x00000002
#define DSCAPS_PRIMARY8BIT 0x00000004
#define DSCAPS_PRIMARY16BIT 0x00000008
#define DSCAPS_CONTINUOUSRATE 0x00000010
#define DSCAPS_EMULDRIVER 0x00000020
#define DSCAPS_CERTIFIED 0x00000040
#define DSCAPS_SECONDARYMONO 0x00000100
#define DSCAPS_SECONDARYSTEREO 0x00000200
#define DSCAPS_SECONDARY8BIT 0x00000400
#define DSCAPS_SECONDARY16BIT 0x00000800
#define DSBPLAY_LOOPING 0x00000001
#define DSBSTATUS_PLAYING 0x00000001
#define DSBSTATUS_BUFFERLOST 0x00000002
#define DSBSTATUS_LOOPING 0x00000004
#define DSBLOCK_FROMWRITECURSOR 0x00000001
#define DSBLOCK_ENTIREBUFFER 0x00000002
#define DSSCL_NORMAL 1
#define DSSCL_PRIORITY 2
#define DSSCL_EXCLUSIVE 3
#define DSSCL_WRITEPRIMARY 4
#define DSSPEAKER_HEADPHONE 1
#define DSSPEAKER_MONO 2
#define DSSPEAKER_QUAD 3
#define DSSPEAKER_STEREO 4
#define DSSPEAKER_SURROUND 5
#define DSBCAPS_PRIMARYBUFFER 0x00000001
#define DSBCAPS_STATIC 0x00000002
#define DSBCAPS_LOCHARDWARE 0x00000004
#define DSBCAPS_LOCSOFTWARE 0x00000008
#define DSBCAPS_CTRL3D 0x00000010
#define DSBCAPS_CTRLFREQUENCY 0x00000020
#define DSBCAPS_CTRLPAN 0x00000040
#define DSBCAPS_CTRLVOLUME 0x00000080
#define DSBCAPS_CTRLPOSITIONNOTIFY 0x00000100
#define DSBCAPS_CTRLFX 0x00000200
#define DSBCAPS_STICKYFOCUS 0x00004000
#define DSBCAPS_GLOBALFOCUS 0x00008000
#define DSBCAPS_GETCURRENTPOSITION2 0x00010000
#define DSBCAPS_MUTE3DATMAXDISTANCE 0x00020000
#define DSBCAPS_CTRLDEFAULT 0x000000E0
#define DSBCAPS_CTRLALL 0x000001F0
#define DSBFREQUENCY_MIN 100
#define DSBFREQUENCY_MAX 200000
#define DSBFREQUENCY_ORIGINAL 0
#define DSBPAN_LEFT (-10000)
#define DSBPAN_CENTER 0
#define DSBPAN_RIGHT 10000
#define DSBVOLUME_MIN (-10000)
#define DSBVOLUME_MAX 0
#define DSBSIZE_MIN 4
#define DSBSIZE_MAX 0x0FFFFFFF

HRESULT WINAPI DirectSoundCreate(LPCGUID guid, LPDIRECTSOUND *out, LPUNKNOWN outer);

RR95_EXTERN_C_END

#endif
