#include "shim.h"

#include <stdio.h>
#include <string.h>
#include <dsound.h>

typedef struct ShimDirectSound {
    IDirectSound iface;
    LONG references;
    DWORD level;
} ShimDirectSound;

typedef struct ShimSoundBuffer {
    IDirectSoundBuffer iface;
    LONG references;
    DWORD flags;
    bool primary;
    bool primary_playing;
    WAVEFORMATEX format;
    RRSound *sound;
} ShimSoundBuffer;

static const GUID iid_unknown = {0x00000000, 0x0000, 0x0000, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID iid_direct_sound = {0x279afa83, 0x4981, 0x11ce, {0xa5, 0x21, 0x00, 0x20, 0xaf, 0x0b, 0xe5, 0x60}};
static const GUID iid_sound_buffer = {0x279afa85, 0x4981, 0x11ce, {0xa5, 0x21, 0x00, 0x20, 0xaf, 0x0b, 0xe5, 0x60}};

static IDirectSoundBufferVtbl buffer_vtbl;

static ShimSoundBuffer *buffer_of(IDirectSoundBuffer *iface)
{
    return (ShimSoundBuffer *)iface;
}

static HRESULT WINAPI buffer_QueryInterface(IDirectSoundBuffer *iface, REFIID riid, void **out)
{
    if (!out) {
        return E_POINTER;
    }
    if (IsEqualGUID(riid, &iid_unknown) || IsEqualGUID(riid, &iid_sound_buffer)) {
        InterlockedIncrement(&buffer_of(iface)->references);
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI buffer_AddRef(IDirectSoundBuffer *iface)
{
    return (ULONG)InterlockedIncrement(&buffer_of(iface)->references);
}

static ULONG WINAPI buffer_Release(IDirectSoundBuffer *iface)
{
    ShimSoundBuffer *buffer = buffer_of(iface);
    LONG left = InterlockedDecrement(&buffer->references);
    if (left == 0) {
        rr_sound_release(buffer->sound);
        HeapFree(GetProcessHeap(), 0, buffer);
    }
    return (ULONG)left;
}

static HRESULT WINAPI buffer_GetCaps(IDirectSoundBuffer *iface, LPDSBCAPS caps)
{
    ShimSoundBuffer *buffer = buffer_of(iface);
    if (!caps || caps->dwSize < sizeof *caps) {
        return DSERR_INVALIDPARAM;
    }
    caps->dwFlags = buffer->flags | DSBCAPS_LOCSOFTWARE;
    caps->dwBufferBytes = buffer->sound ? rr_sound_bytes(buffer->sound) : 0;
    caps->dwUnlockTransferRate = 0;
    caps->dwPlayCpuOverhead = 0;
    return DS_OK;
}

static HRESULT WINAPI buffer_GetCurrentPosition(IDirectSoundBuffer *iface, LPDWORD play, LPDWORD write)
{
    ShimSoundBuffer *buffer = buffer_of(iface);
    if (buffer->primary) {
        shim_not_implemented("IDirectSoundBuffer::GetCurrentPosition", "primary buffer cursors");
        return DSERR_PRIOLEVELNEEDED;
    }
    uint32_t p, w;
    rr_sound_position(buffer->sound, &p, &w);
    if (play) *play = p;
    if (write) *write = w;
    return DS_OK;
}

static HRESULT WINAPI buffer_GetFormat(IDirectSoundBuffer *iface, LPWAVEFORMATEX format, DWORD size, LPDWORD written)
{
    ShimSoundBuffer *buffer = buffer_of(iface);
    if (!format && !written) {
        return DSERR_INVALIDPARAM;
    }
    if (format) {
        DWORD bytes = size < sizeof buffer->format ? size : sizeof buffer->format;
        memcpy(format, &buffer->format, bytes);
        if (written) *written = bytes;
    } else {
        *written = sizeof buffer->format;
    }
    return DS_OK;
}

static HRESULT WINAPI buffer_GetVolume(IDirectSoundBuffer *iface, LPLONG volume)
{
    ShimSoundBuffer *buffer = buffer_of(iface);
    if (!volume) return DSERR_INVALIDPARAM;
    if (!(buffer->flags & DSBCAPS_CTRLVOLUME) || !buffer->sound) return DSERR_CONTROLUNAVAIL;
    *volume = rr_sound_volume(buffer->sound);
    return DS_OK;
}

static HRESULT WINAPI buffer_GetPan(IDirectSoundBuffer *iface, LPLONG pan)
{
    ShimSoundBuffer *buffer = buffer_of(iface);
    if (!pan) return DSERR_INVALIDPARAM;
    if (!(buffer->flags & DSBCAPS_CTRLPAN) || !buffer->sound) return DSERR_CONTROLUNAVAIL;
    *pan = rr_sound_pan(buffer->sound);
    return DS_OK;
}

static HRESULT WINAPI buffer_GetFrequency(IDirectSoundBuffer *iface, LPDWORD frequency)
{
    ShimSoundBuffer *buffer = buffer_of(iface);
    if (!frequency) return DSERR_INVALIDPARAM;
    if (!(buffer->flags & DSBCAPS_CTRLFREQUENCY) || !buffer->sound) return DSERR_CONTROLUNAVAIL;
    *frequency = rr_sound_frequency(buffer->sound);
    return DS_OK;
}

static HRESULT WINAPI buffer_GetStatus(IDirectSoundBuffer *iface, LPDWORD status)
{
    ShimSoundBuffer *buffer = buffer_of(iface);
    if (!status) return DSERR_INVALIDPARAM;
    if (buffer->primary) {
        *status = buffer->primary_playing ? DSBSTATUS_PLAYING | DSBSTATUS_LOOPING : 0;
        return DS_OK;
    }
    bool looping;
    bool playing = rr_sound_playing(buffer->sound, &looping);
    *status = (playing ? DSBSTATUS_PLAYING : 0) | (looping ? DSBSTATUS_LOOPING : 0);
    return DS_OK;
}

static HRESULT WINAPI buffer_Initialize(IDirectSoundBuffer *iface, LPDIRECTSOUND device, LPCDSBUFFERDESC desc)
{
    (void)iface; (void)device; (void)desc;
    return DSERR_ALREADYINITIALIZED;
}

static HRESULT WINAPI buffer_Lock(IDirectSoundBuffer *iface, DWORD offset, DWORD bytes, LPVOID *first,
                                  LPDWORD first_bytes, LPVOID *second, LPDWORD second_bytes, DWORD flags)
{
    ShimSoundBuffer *buffer = buffer_of(iface);
    if (buffer->primary) {
        return DSERR_PRIOLEVELNEEDED;
    }
    if (!first || !first_bytes) {
        return DSERR_INVALIDPARAM;
    }
    uint32_t size = rr_sound_bytes(buffer->sound);
    if (flags & DSBLOCK_FROMWRITECURSOR) {
        uint32_t write;
        rr_sound_position(buffer->sound, NULL, &write);
        offset = write;
    }
    if (flags & DSBLOCK_ENTIREBUFFER) {
        bytes = size;
    }
    uint32_t length1, length2;
    if (!rr_audio_lock_span(size, offset, bytes, &length1, &length2) || (length2 && (!second || !second_bytes))) {
        return DSERR_INVALIDPARAM;
    }
    uint8_t *data = rr_sound_data(buffer->sound);
    *first = data + offset;
    *first_bytes = length1;
    if (second) *second = length2 ? data : NULL;
    if (second_bytes) *second_bytes = length2;
    return DS_OK;
}

static HRESULT WINAPI buffer_Play(IDirectSoundBuffer *iface, DWORD reserved1, DWORD reserved2, DWORD flags)
{
    (void)reserved1; (void)reserved2;
    ShimSoundBuffer *buffer = buffer_of(iface);
    if (buffer->primary) {
        if (!(flags & DSBPLAY_LOOPING)) {
            return DSERR_INVALIDPARAM;
        }
        buffer->primary_playing = true;
        return DS_OK;
    }
    rr_sound_play(buffer->sound, (flags & DSBPLAY_LOOPING) != 0);
    return DS_OK;
}

static HRESULT WINAPI buffer_SetCurrentPosition(IDirectSoundBuffer *iface, DWORD position)
{
    ShimSoundBuffer *buffer = buffer_of(iface);
    if (buffer->primary) {
        return DSERR_INVALIDCALL;
    }
    return rr_sound_set_position(buffer->sound, position) ? DS_OK : DSERR_INVALIDPARAM;
}

static bool pcm_format(const WAVEFORMATEX *format, RRSoundFormat *out)
{
    if (!format || format->wFormatTag != WAVE_FORMAT_PCM) {
        return false;
    }
    out->rate = format->nSamplesPerSec;
    out->channels = format->nChannels;
    out->bits = format->wBitsPerSample;
    return rr_audio_format_valid(out) && format->nBlockAlign == out->channels * out->bits / 8;
}

static HRESULT WINAPI buffer_SetFormat(IDirectSoundBuffer *iface, LPCWAVEFORMATEX format)
{
    ShimSoundBuffer *buffer = buffer_of(iface);
    RRSoundFormat parsed;
    if (!buffer->primary) {
        return DSERR_INVALIDCALL;
    }
    if (!pcm_format(format, &parsed)) {
        return DSERR_BADFORMAT;
    }
    buffer->format = *format;
    buffer->format.cbSize = 0;
    shim_log("DirectSound primary format %lu Hz, %u bit, %u channel; the SDL3 mix stays at 44100 Hz float",
             format->nSamplesPerSec, format->wBitsPerSample, format->nChannels);
    return DS_OK;
}

static HRESULT WINAPI buffer_SetVolume(IDirectSoundBuffer *iface, LONG volume)
{
    ShimSoundBuffer *buffer = buffer_of(iface);
    if (!(buffer->flags & DSBCAPS_CTRLVOLUME) || !buffer->sound) return DSERR_CONTROLUNAVAIL;
    if (volume > DSBVOLUME_MAX || volume < DSBVOLUME_MIN) return DSERR_INVALIDPARAM;
    rr_sound_set_volume(buffer->sound, volume);
    return DS_OK;
}

static HRESULT WINAPI buffer_SetPan(IDirectSoundBuffer *iface, LONG pan)
{
    ShimSoundBuffer *buffer = buffer_of(iface);
    if (!(buffer->flags & DSBCAPS_CTRLPAN) || !buffer->sound) return DSERR_CONTROLUNAVAIL;
    if (pan > DSBPAN_RIGHT || pan < DSBPAN_LEFT) return DSERR_INVALIDPARAM;
    rr_sound_set_pan(buffer->sound, pan);
    return DS_OK;
}

static HRESULT WINAPI buffer_SetFrequency(IDirectSoundBuffer *iface, DWORD frequency)
{
    ShimSoundBuffer *buffer = buffer_of(iface);
    if (!(buffer->flags & DSBCAPS_CTRLFREQUENCY) || !buffer->sound) return DSERR_CONTROLUNAVAIL;
    if (frequency != DSBFREQUENCY_ORIGINAL && (frequency < RR_FREQUENCY_MIN || frequency > RR_FREQUENCY_MAX)) {
        return DSERR_INVALIDPARAM;
    }
    rr_sound_set_frequency(buffer->sound, frequency);
    return DS_OK;
}

static HRESULT WINAPI buffer_Stop(IDirectSoundBuffer *iface)
{
    ShimSoundBuffer *buffer = buffer_of(iface);
    if (buffer->primary) {
        buffer->primary_playing = false;
        return DS_OK;
    }
    rr_sound_stop(buffer->sound);
    return DS_OK;
}

static HRESULT WINAPI buffer_Unlock(IDirectSoundBuffer *iface, LPVOID first, DWORD first_bytes, LPVOID second,
                                    DWORD second_bytes)
{
    ShimSoundBuffer *buffer = buffer_of(iface);
    if (buffer->primary) {
        return DSERR_PRIOLEVELNEEDED;
    }
    uint8_t *data = rr_sound_data(buffer->sound);
    uint32_t size = rr_sound_bytes(buffer->sound);
    bool first_ok = first && (uint8_t *)first >= data && (uint8_t *)first + first_bytes <= data + size;
    bool second_ok = !second_bytes || (second == data && second_bytes <= size);
    return first_ok && second_ok ? DS_OK : DSERR_INVALIDPARAM;
}

static HRESULT WINAPI buffer_Restore(IDirectSoundBuffer *iface)
{
    (void)iface;
    return DS_OK;
}

static IDirectSoundBufferVtbl buffer_vtbl = {
    buffer_QueryInterface, buffer_AddRef, buffer_Release, buffer_GetCaps, buffer_GetCurrentPosition,
    buffer_GetFormat, buffer_GetVolume, buffer_GetPan, buffer_GetFrequency, buffer_GetStatus,
    buffer_Initialize, buffer_Lock, buffer_Play, buffer_SetCurrentPosition, buffer_SetFormat,
    buffer_SetVolume, buffer_SetPan, buffer_SetFrequency, buffer_Stop, buffer_Unlock, buffer_Restore,
};

static ShimSoundBuffer *new_buffer(DWORD flags)
{
    ShimSoundBuffer *buffer = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *buffer);
    if (buffer) {
        buffer->iface.lpVtbl = &buffer_vtbl;
        buffer->references = 1;
        buffer->flags = flags;
    }
    return buffer;
}

static ShimDirectSound *device_of(IDirectSound *iface)
{
    return (ShimDirectSound *)iface;
}

static HRESULT WINAPI device_QueryInterface(IDirectSound *iface, REFIID riid, void **out)
{
    if (!out) {
        return E_POINTER;
    }
    if (IsEqualGUID(riid, &iid_unknown) || IsEqualGUID(riid, &iid_direct_sound)) {
        InterlockedIncrement(&device_of(iface)->references);
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI device_AddRef(IDirectSound *iface)
{
    return (ULONG)InterlockedIncrement(&device_of(iface)->references);
}

static ULONG WINAPI device_Release(IDirectSound *iface)
{
    LONG left = InterlockedDecrement(&device_of(iface)->references);
    if (left == 0) {
        HeapFree(GetProcessHeap(), 0, iface);
    }
    return (ULONG)left;
}

static HRESULT WINAPI device_CreateSoundBuffer(IDirectSound *iface, LPCDSBUFFERDESC desc,
                                               LPLPDIRECTSOUNDBUFFER out, IUnknown *outer)
{
    ShimDirectSound *device = device_of(iface);
    if (!out || !desc || desc->dwSize < sizeof(DSBUFFERDESC1)) {
        return DSERR_INVALIDPARAM;
    }
    *out = NULL;
    if (outer) {
        return DSERR_NOAGGREGATION;
    }
    if (!device->level) {
        return DSERR_PRIOLEVELNEEDED;
    }
    if (desc->dwFlags & (DSBCAPS_CTRL3D | DSBCAPS_CTRLPOSITIONNOTIFY | DSBCAPS_CTRLFX)) {
        char detail[64];
        snprintf(detail, sizeof detail, "buffer flags 0x%lx", (unsigned long)desc->dwFlags);
        shim_not_implemented("IDirectSound::CreateSoundBuffer", detail);
        return DSERR_CONTROLUNAVAIL;
    }
    ShimSoundBuffer *buffer;
    if (desc->dwFlags & DSBCAPS_PRIMARYBUFFER) {
        if (desc->dwBufferBytes || desc->lpwfxFormat) {
            return DSERR_INVALIDPARAM;
        }
        buffer = new_buffer(desc->dwFlags);
        if (!buffer) {
            return DSERR_OUTOFMEMORY;
        }
        buffer->primary = true;
        buffer->format = (WAVEFORMATEX){WAVE_FORMAT_PCM, 2, 22050, 44100, 2, 8, 0};
        *out = &buffer->iface;
        return DS_OK;
    }
    RRSoundFormat format;
    if (!pcm_format(desc->lpwfxFormat, &format)) {
        return DSERR_BADFORMAT;
    }
    if (desc->dwBufferBytes < DSBSIZE_MIN || desc->dwBufferBytes > DSBSIZE_MAX) {
        return DSERR_INVALIDPARAM;
    }
    RRMixer *mixer = shim_audio_mixer();
    if (!mixer) {
        return DSERR_NODRIVER;
    }
    buffer = new_buffer(desc->dwFlags);
    if (!buffer) {
        return DSERR_OUTOFMEMORY;
    }
    buffer->sound = rr_sound_create(mixer, &format, desc->dwBufferBytes);
    if (!buffer->sound) {
        HeapFree(GetProcessHeap(), 0, buffer);
        return DSERR_OUTOFMEMORY;
    }
    buffer->format = *desc->lpwfxFormat;
    buffer->format.cbSize = 0;
    shim_trace("CreateSoundBuffer %lu bytes, %lu Hz %u bit %u channel, flags 0x%lx", desc->dwBufferBytes,
               format.rate, format.bits, format.channels, desc->dwFlags);
    *out = &buffer->iface;
    return DS_OK;
}

static HRESULT WINAPI device_GetCaps(IDirectSound *iface, LPDSCAPS caps)
{
    (void)iface;
    if (!caps || caps->dwSize != sizeof *caps) {
        return DSERR_INVALIDPARAM;
    }
    memset((BYTE *)caps + sizeof caps->dwSize, 0, sizeof *caps - sizeof caps->dwSize);
    caps->dwFlags = DSCAPS_PRIMARYMONO | DSCAPS_PRIMARYSTEREO | DSCAPS_PRIMARY8BIT | DSCAPS_PRIMARY16BIT |
                    DSCAPS_CONTINUOUSRATE | DSCAPS_SECONDARYMONO | DSCAPS_SECONDARYSTEREO |
                    DSCAPS_SECONDARY8BIT | DSCAPS_SECONDARY16BIT;
    caps->dwMinSecondarySampleRate = RR_FREQUENCY_MIN;
    caps->dwMaxSecondarySampleRate = RR_FREQUENCY_MAX;
    caps->dwPrimaryBuffers = 1;
    return DS_OK;
}

static HRESULT WINAPI device_DuplicateSoundBuffer(IDirectSound *iface, LPDIRECTSOUNDBUFFER original,
                                                  LPLPDIRECTSOUNDBUFFER out)
{
    (void)iface;
    if (!original || !out) {
        return DSERR_INVALIDPARAM;
    }
    *out = NULL;
    ShimSoundBuffer *source = buffer_of(original);
    if (source->primary) {
        return DSERR_INVALIDCALL;
    }
    ShimSoundBuffer *copy = new_buffer(source->flags);
    if (!copy) {
        return DSERR_OUTOFMEMORY;
    }
    copy->format = source->format;
    copy->sound = rr_sound_duplicate(source->sound);
    if (!copy->sound) {
        HeapFree(GetProcessHeap(), 0, copy);
        return DSERR_OUTOFMEMORY;
    }
    *out = &copy->iface;
    return DS_OK;
}

static HRESULT WINAPI device_SetCooperativeLevel(IDirectSound *iface, HWND hwnd, DWORD level)
{
    if (level < DSSCL_NORMAL || level > DSSCL_WRITEPRIMARY) {
        return DSERR_INVALIDPARAM;
    }
    if (level == DSSCL_WRITEPRIMARY) {
        shim_not_implemented("IDirectSound::SetCooperativeLevel", "write-primary level");
        return DSERR_UNSUPPORTED;
    }
    (void)hwnd;
    device_of(iface)->level = level;
    return DS_OK;
}

static HRESULT WINAPI device_Compact(IDirectSound *iface)
{
    (void)iface;
    return DS_OK;
}

static HRESULT WINAPI device_GetSpeakerConfig(IDirectSound *iface, LPDWORD config)
{
    (void)iface;
    if (!config) {
        return DSERR_INVALIDPARAM;
    }
    *config = DSSPEAKER_STEREO;
    return DS_OK;
}

static HRESULT WINAPI device_SetSpeakerConfig(IDirectSound *iface, DWORD config)
{
    (void)iface; (void)config;
    shim_not_implemented("IDirectSound::SetSpeakerConfig", "speaker configuration");
    return DSERR_UNSUPPORTED;
}

static HRESULT WINAPI device_Initialize(IDirectSound *iface, LPCGUID guid)
{
    (void)iface; (void)guid;
    return DSERR_ALREADYINITIALIZED;
}

static IDirectSoundVtbl device_vtbl = {
    device_QueryInterface, device_AddRef, device_Release, device_CreateSoundBuffer, device_GetCaps,
    device_DuplicateSoundBuffer, device_SetCooperativeLevel, device_Compact, device_GetSpeakerConfig,
    device_SetSpeakerConfig, device_Initialize,
};

HRESULT WINAPI DirectSoundCreate(LPCGUID guid, LPDIRECTSOUND *out, LPUNKNOWN outer)
{
    if (!out) {
        return DSERR_INVALIDPARAM;
    }
    *out = NULL;
    if (outer) {
        return DSERR_NOAGGREGATION;
    }
    if (guid) {
        shim_not_implemented("DirectSoundCreate", "devices other than the default");
        return DSERR_NODRIVER;
    }
    if (!shim_audio_mixer()) {
        return DSERR_NODRIVER;
    }
    ShimDirectSound *device = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *device);
    if (!device) {
        return DSERR_OUTOFMEMORY;
    }
    device->iface.lpVtbl = &device_vtbl;
    device->references = 1;
    *out = &device->iface;
    shim_log("DirectSoundCreate: SDL3 mixer ready");
    return DS_OK;
}
