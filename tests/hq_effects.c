#include "../src/features/hq_effects.h"
#include "../src/compat/hq_effects_bridge.h"
#include "../src/audio/mixer.h"
#include "../src/settings/feature_flags.h"
#include "SOUND.H"
#include "SOUNDLOAD.H"
#include <dsound.h>
#include <direct.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { FAIL_CREATE = 1, FAIL_LOCK, FAIL_UNLOCK, FAIL_FREQUENCY, FAIL_VOLUME, FAIL_PAN };
static int failures, errors, live_buffers, fail_buffer;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
extern IUnknown *g_pDirectSound;
IUnknown *g_pRacePrimaryBuffer;
BYTE g_bSwapSpeakers;
static RRMixer *mixer;
typedef struct Buffer { IDirectSoundBuffer iface; RRSound *sound; } Buffer;
static IDirectSoundBufferVtbl buffer_vtable;
static IDirectSound device;

void shim_log(const char *format, ...) { (void)format; }
void __cdecl ShowErrorMessage(const char *title, const char *message, ...) { (void)title; (void)message; ++errors; }
SoundEffect *__fastcall LoadSoundEffect(char *path);
void __fastcall PlayAudioStream(SoundEffect *track, int volume, int pan, int frequency, DWORD flags);
void __fastcall ControlAudioStream(SoundEffect *track, int frequency, int volume, int pan);
void __fastcall StopAudioStream(SoundEffect *track);

static int fail_once(int stage)
{
    if (fail_buffer != stage) return 0;
    fail_buffer = 0;
    return 1;
}

static Buffer *buffer_of(IDirectSoundBuffer *buffer) { return (Buffer *)buffer; }
static ULONG WINAPI release_buffer(IDirectSoundBuffer *buffer)
{
    rr_sound_release(buffer_of(buffer)->sound); free(buffer); --live_buffers; return 0;
}
static HRESULT WINAPI lock_buffer(IDirectSoundBuffer *buffer, DWORD offset, DWORD bytes,
                                  void **first, DWORD *first_bytes, void **second, DWORD *second_bytes, DWORD flags)
{
    (void)flags;
    if (fail_once(FAIL_LOCK)) return E_FAIL;
    CHECK(offset + bytes <= rr_sound_bytes(buffer_of(buffer)->sound));
    *first = rr_sound_data(buffer_of(buffer)->sound) + offset; *first_bytes = bytes;
    *second = NULL; *second_bytes = 0; return S_OK;
}
static HRESULT WINAPI unlock_buffer(IDirectSoundBuffer *buffer, void *first, DWORD bytes, void *second, DWORD more)
{
    (void)buffer; (void)first; (void)bytes; (void)second; (void)more;
    return fail_once(FAIL_UNLOCK) ? E_FAIL : S_OK;
}
static HRESULT WINAPI frequency_buffer(IDirectSoundBuffer *buffer, DWORD value)
{
    if (fail_once(FAIL_FREQUENCY)) return E_FAIL;
    rr_sound_set_frequency(buffer_of(buffer)->sound, value); return S_OK;
}
static HRESULT WINAPI volume_buffer(IDirectSoundBuffer *buffer, LONG value)
{
    if (fail_once(FAIL_VOLUME)) return E_FAIL;
    rr_sound_set_volume(buffer_of(buffer)->sound, value); return S_OK;
}
static HRESULT WINAPI pan_buffer(IDirectSoundBuffer *buffer, LONG value)
{
    if (fail_once(FAIL_PAN)) return E_FAIL;
    rr_sound_set_pan(buffer_of(buffer)->sound, value); return S_OK;
}
static HRESULT WINAPI status_buffer(IDirectSoundBuffer *buffer, DWORD *status)
{
    bool loop;
    *status = rr_sound_playing(buffer_of(buffer)->sound, &loop) ? DSBSTATUS_PLAYING : 0;
    return S_OK;
}
static HRESULT WINAPI play_buffer(IDirectSoundBuffer *buffer, DWORD a, DWORD b, DWORD flags)
{ (void)a; (void)b; rr_sound_play(buffer_of(buffer)->sound, (flags & DSBPLAY_LOOPING) != 0); return S_OK; }
static HRESULT WINAPI stop_buffer(IDirectSoundBuffer *buffer)
{ rr_sound_stop(buffer_of(buffer)->sound); return S_OK; }
static HRESULT WINAPI create_buffer(IDirectSound *self, const DSBUFFERDESC *desc, IDirectSoundBuffer **out, IUnknown *outer)
{
    (void)self; (void)outer;
    *out = NULL;
    CHECK(desc->dwSize == sizeof(*desc));
    if (fail_once(FAIL_CREATE)) return E_OUTOFMEMORY;
    Buffer *buffer = calloc(1, sizeof *buffer);
    if (!buffer) return E_OUTOFMEMORY;
    RRSoundFormat pcm = {desc->lpwfxFormat->nSamplesPerSec, desc->lpwfxFormat->nChannels, desc->lpwfxFormat->wBitsPerSample};
    buffer->sound = rr_sound_create(mixer, &pcm, desc->dwBufferBytes);
    if (!buffer->sound) { free(buffer); return E_OUTOFMEMORY; }
    buffer->iface.lpVtbl = &buffer_vtable; *out = &buffer->iface; ++live_buffers; return S_OK;
}
static IDirectSoundBufferVtbl buffer_vtable = {
    .Release = release_buffer, .Lock = lock_buffer, .Unlock = unlock_buffer, .SetFrequency = frequency_buffer,
    .SetVolume = volume_buffer, .SetPan = pan_buffer, .GetStatus = status_buffer, .Play = play_buffer, .Stop = stop_buffer
};
static IDirectSoundVtbl device_vtable = {.CreateSoundBuffer = create_buffer};

static void put16(BYTE *p, unsigned value) { p[0] = (BYTE)value; p[1] = (BYTE)(value >> 8); }
static void put32(BYTE *p, DWORD value) { put16(p, value); put16(p + 2, value >> 16); }
static size_t make_wave(BYTE *wave, unsigned rate, unsigned channels, unsigned bits, bool metadata)
{
    memset(wave, 0, 512);
    memcpy(wave, "RIFF", 4); memcpy(wave + 8, "WAVEfmt ", 8); put32(wave + 16, 16);
    put16(wave + 20, 1); put16(wave + 22, channels); put32(wave + 24, rate);
    unsigned block = channels * bits / 8;
    put32(wave + 28, rate * block); put16(wave + 32, block); put16(wave + 34, bits);
    size_t at = 36;
    if (metadata) { memcpy(wave + at, "JUNK", 4); put32(wave + at + 4, 3); memcpy(wave + at + 8, "abc", 3); at += 12; }
    memcpy(wave + at, "data", 4); put32(wave + at + 4, 32 * block); at += 8;
    for (unsigned i = 0; i < 32; ++i)
        for (unsigned c = 0; c < channels; ++c)
            if (bits == 8) wave[at + i * block + c] = (BYTE)(160 + i);
            else put16(wave + at + i * block + c * 2, (c ? -1 : 1) * (8192 + i * 128));
    at += 32 * block; put32(wave + 4, (DWORD)at - 8); return at;
}
static void write_bytes(const char *path, const BYTE *bytes, size_t count)
{
    FILE *file = fopen(path, "wb"); CHECK(file != NULL);
    if (file) { CHECK(fwrite(bytes, 1, count, file) == count); CHECK(!fclose(file)); }
}
static void free_track(SoundEffect *track)
{
    if (!track) return;
    ReleaseSoundBuffer(track);
    if (track->pWaveFormat) GlobalFree(track->pWaveFormat);
    if (track->pSampleData) GlobalFree(track->pSampleData);
    GlobalFree(track);
}
static RRSound *sound_of(SoundEffect *track) { return buffer_of((IDirectSoundBuffer *)track->pSoundBuffer)->sound; }
static void check_fallback(char *original)
{
    SoundEffect *track = LoadSoundEffect(original); CHECK(track != NULL);
    if (track) {
        CHECK(track->pWaveFormat->nSamplesPerSec == 11025 && track->pWaveFormat->wBitsPerSample == 8);
        CHECK(track->pSoundBuffer && track->dwUnused18 == 0); free_track(track);
    }
    CHECK(live_buffers == 0 && errors == 0);
}

static void check_original_failures(char *original)
{
    BYTE samples[32] = {0};
    WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, 11025, 11025, 1, 8, 0};
    SoundEffect effect = {.pSampleData = samples, .dwSampleBytes = sizeof(samples), .pWaveFormat = &format};
    for (int stage = FAIL_CREATE; stage <= FAIL_PAN; ++stage) {
        fail_buffer = stage;
        CHECK(InitializeSoundBuffer(&effect) != 0);
        CHECK(!fail_buffer && !effect.pSoundBuffer && !live_buffers);

        fail_buffer = stage;
        SoundEffect *track = LoadSoundEffect(original);
        CHECK(!track && !fail_buffer && errors == 1 && !live_buffers);
        free_track(track);
        errors = 0;
    }
    check_fallback(original);
}

int main(int argc, char **argv)
{
    const char *root = argc > 1 ? argv[1] : "hq-effects-test";
    char ini[MAX_PATH], path[MAX_PATH], original[MAX_PATH], effects[MAX_PATH];
    snprintf(ini, sizeof ini, "%s/settings.ini", root);
    snprintf(original, sizeof original, "%s/BoUnCe.WaV", root);
    snprintf(effects, sizeof effects, "%s/rr95data/AUDIO/EFFECTS", root);
    snprintf(path, sizeof path, "%s/rr95data", root); _mkdir(root); _mkdir(path);
    snprintf(path, sizeof path, "%s/rr95data/AUDIO", root); _mkdir(path); _mkdir(effects);
    snprintf(path, sizeof path, "%s/rr95data/AUDIO/EFFECTS/BOUNCE.WAV", root);
    remove(ini); remove(path);
    BYTE wave[512], retail[512];
    size_t retail_bytes = make_wave(retail, 11025, 1, 8, false);
    write_bytes(original, retail, retail_bytes);
    RRSettings *settings = NULL; CHECK(rr_settings_open(ini, &settings) == RR_OK);
    mixer = rr_mixer_create(44100, NULL); CHECK(mixer != NULL);
    device.lpVtbl = &device_vtable; g_pDirectSound = (IUnknown *)&device;
    CHECK(rr95_hq_effects_startup(settings, root));
    CHECK(!rr95_hq_effects_available() && !rr95_hq_effects_enabled());
    CHECK(!rr95_hq_effects_select(true));
    check_original_failures(original);
#if defined(_WIN64)
    for (unsigned i = 0; i < SOUND_EFFECT_SLOTS; i += SOUND_EFFECT_SLOTS - 1) {
        SoundEffect *track = g_SoundEffectTable.apTracks[i] = LoadSoundEffect(original);
        CHECK((uintptr_t)track > UINT32_MAX);
        if (track) CHECK((uintptr_t)track->pWaveFormat > UINT32_MAX && (uintptr_t)track->pSoundBuffer > UINT32_MAX);
    }
    g_SoundEffectTable.bMidiLoaded = 0x67;
    CHECK(live_buffers == 2);
    ReleaseSoundEffectStreams();
    for (unsigned i = 0; i < SOUND_EFFECT_SLOTS; ++i) CHECK(!g_SoundEffectTable.apTracks[i]);
    CHECK(!live_buffers && g_SoundEffectTable.bMidiLoaded == 0x67);
    ReleaseSoundEffectStreams();
    CHECK(!live_buffers);
#endif
    const unsigned formats[][3] = {{44100, 1, 16}, {44100, 2, 16}, {48000, 1, 16}, {11025, 1, 8}};
    for (unsigned f = 0; f < sizeof formats / sizeof *formats; ++f) {
        unsigned rate = formats[f][0], channels = formats[f][1], bits = formats[f][2];
        size_t count = make_wave(wave, rate, channels, bits, true); write_bytes(path, wave, count);
        rr95_hq_effects_scan(); CHECK(rr95_hq_effects_available());
        CHECK(rr95_hq_effects_select(true));
        SoundEffect *track = LoadSoundEffect(original); CHECK(track != NULL);
        if (!track) continue;
        CHECK(track->pSampleData == NULL && track->dwUnused18 == 11025);
        CHECK(track->pWaveFormat->nSamplesPerSec == rate && track->pWaveFormat->nChannels == channels && track->pWaveFormat->wBitsPerSample == bits);
        CHECK(!memcmp(rr_sound_data(sound_of(track)), wave + 56, track->dwSampleBytes));
        PlayAudioStream(track, 0x4000, 0, 11025, 0);
        CHECK(rr_sound_frequency(sound_of(track)) == rate && track->dwPlayFlags == 0);
        float stereo[80]; rr_mixer_mix(mixer, stereo, 40);
        CHECK(stereo[0] > 0.2f && (channels == 2 ? stereo[1] < -0.2f : stereo[1] == stereo[0]));
        CHECK(rr_sound_playing(sound_of(track), NULL) == (rate == 11025));
        StopAudioStream(track);
        ControlAudioStream(track, 5512, 0x4000, 3000);
        CHECK(rr_sound_frequency(sound_of(track)) == (uint32_t)((int64_t)5512 * rate / 11025));
        CHECK(track->dwLooping && rr_sound_pan(sound_of(track)) == 3000);
        g_bSwapSpeakers = true;
        ControlAudioStream(track, 11025, 0x4000, 3000);
        CHECK(rr_sound_pan(sound_of(track)) == -3000); g_bSwapSpeakers = false;
        CHECK(rr95_hq_effects_select(false));
        ControlAudioStream(track, 11025, 0x4000, 0); /* Already loaded HQ tracks keep their pitch metadata. */
        CHECK(rr_sound_frequency(sound_of(track)) == rate);
        ControlAudioStream(track, 11025, 0, 0); CHECK(!track->dwLooping);
        CHECK(rr95_hq_effects_frequency(track, -1) == 100 && rr95_hq_effects_frequency(track, INT_MAX) == 100000);
        free_track(track); check_fallback(original);
    }
    CHECK(rr95_hq_effects_frequency(NULL, 11025) == 11025);
    CHECK(rr95_hq_effects_select(true));
    for (int stage = FAIL_CREATE; stage <= FAIL_PAN; ++stage) {
        fail_buffer = stage;
        check_fallback(original);
        CHECK(!fail_buffer);
    }
    size_t count = make_wave(wave, 44100, 1, 16, true);
    for (int bad = 0; bad < 11; ++bad) {
        BYTE corrupt[512]; memcpy(corrupt, wave, count); size_t length = count;
        switch (bad) {
        case 0: corrupt[0] = 'x'; break;
        case 1: put32(corrupt + 4, 0xffffffffu); break;
        case 2: put16(corrupt + 20, 3); break;
        case 3: put16(corrupt + 22, 3); break;
        case 4: put32(corrupt + 24, 0); break;
        case 5: put16(corrupt + 34, 24); break;
        case 6: put16(corrupt + 32, 1); break;
        case 7: put32(corrupt + 52, 63); break;
        case 8: --length; break;
        case 9: put32(corrupt + 40, 0xffffffffu); break;
        case 10: put32(corrupt + 52, 0); break;
        }
        write_bytes(path, corrupt, length); rr95_hq_effects_scan(); CHECK(!rr95_hq_effects_available());
        check_fallback(original); CHECK(rr95_hq_effects_enabled());
    }
    CHECK(!remove(path)); rr95_hq_effects_scan(); CHECK(!rr95_hq_effects_available()); check_fallback(original);
    rr95_hq_effects_shutdown(); CHECK(rr95_hq_effects_startup(settings, root));
    CHECK(rr95_hq_effects_enabled() && !rr95_hq_effects_available()); /* Missing packs do not rewrite saved choices. */
    CHECK(rr95_hq_effects_select(false));
    write_bytes(path, wave, count); rr95_hq_effects_shutdown();
    CHECK(rr95_hq_effects_startup(settings, root) && !rr95_hq_effects_enabled());
    CHECK(rr_settings_close(settings) == RR_OK); settings = NULL; CHECK(!remove(ini));
    CHECK(rr_settings_open(ini, &settings) == RR_OK);
    CHECK(rr95_hq_effects_startup(settings, root) && rr95_hq_effects_enabled()); /* Fresh pack defaults to HQ. */
    CHECK(rr95_hq_effects_load("BOUNCE") == NULL && rr95_hq_effects_load("../UNKNOWN.WAV") == NULL);
    char long_root[MAX_PATH + 40]; memset(long_root, 'a', sizeof long_root - 1); long_root[sizeof long_root - 1] = 0;
    CHECK(!rr95_hq_effects_startup(settings, long_root));
    CHECK(!rr95_hq_effects_enabled() && !rr95_hq_effects_available());
    rr95_hq_effects_shutdown(); CHECK(rr_settings_close(settings) == RR_OK);
    rr_mixer_destroy(mixer); CHECK(live_buffers == 0 && errors == 0);
    remove(path); remove(original); remove(ini);
    printf("HQ effects: %d failures\n", failures); return failures ? 1 : 0;
}
