#include "../src/features/hq_music.h"
#include "../src/features/skip_music_silence.h"
#include "../src/compat/hq_music_bridge.h"
#include "../src/compat/music_stream_native.h"
#include "../src/audio/rrm.h"
#include "../src/audio/mp3.h"
#include "../src/shim/shim_mmio.h"
#include "mp3_fixture.h"

#include <dsound.h>
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, switches, pauses;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

HANDLE g_hMusicStreamThread;
DWORD g_dwMusicThreadId;
extern DWORD g_bMusicMixerRunning;
DWORD g_aMixerRows[7][6];
extern IUnknown *g_pDirectSound;
IUnknown *g_pMusicPrimaryBuffer;
extern DWORD g_bMusicStreamIdle;
static bool fail_buffer;
#if defined(_WIN64)
extern BYTE g_bMusicOpen;
extern LPDIRECTSOUNDBUFFER g_pMusicBuffer;
#else
BYTE g_bMusicOpen;
LPDIRECTSOUNDBUFFER g_pMusicBuffer;
MusicStream g_MusicStream;
#endif

static char game_directory[MAX_PATH], asset_path[MAX_PATH * 2];
static uint8_t *sound_bytes;
static uint32_t sound_size;
static WAVEFORMATEX sound_format;
static IDirectSoundBuffer fake_buffer;
static IDirectSound fake_device;

static bool menu_music_muted;
bool rr95_menu_music_muted(void) { return menu_music_muted; }
void shim_log(const char *format, ...) { (void)format; }
int __fastcall SwitchMusicSong(const char *song) { CHECK(song && *song); ++switches; g_bMusicMixerRunning = 1; return 0; }
void PauseMusicStream(void) { ++pauses; g_bMusicMixerRunning = 0; }
char *__fastcall BuildAssetPath(const char *folder, const char *name, const char *extension)
{
    snprintf(asset_path, sizeof asset_path, "%s/%s%s%s", game_directory, folder, name, extension);
    return GetFileAttributesA(asset_path) != INVALID_FILE_ATTRIBUTES ? asset_path : NULL;
}
int __fastcall OpenMusicStream(const char *song);
void CloseMusicStream(void);
int __fastcall StartWaveDataRead(HMMIO *handle, MMCKINFO *data, MMCKINFO *riff);
int __fastcall ReadWaveFile(HMMIO handle, UINT wanted, BYTE *out, MMCKINFO *data, UINT *read);
int __fastcall CloseWaveFile(HMMIO *handle, WAVEFORMATEX **format);

static HRESULT WINAPI lock_buffer(IDirectSoundBuffer *buffer, DWORD offset, DWORD bytes,
                                  void **first, DWORD *first_bytes, void **second, DWORD *second_bytes, DWORD flags)
{
    (void)buffer; (void)flags;
    CHECK(offset + bytes <= sound_size);
    *first = sound_bytes + offset; *first_bytes = bytes;
    *second = NULL; *second_bytes = 0;
    return S_OK;
}
static HRESULT WINAPI unlock_buffer(IDirectSoundBuffer *buffer, void *first, DWORD bytes, void *second, DWORD more)
{ (void)buffer; (void)first; (void)bytes; (void)second; (void)more; return S_OK; }
static HRESULT WINAPI stop_buffer(IDirectSoundBuffer *buffer) { (void)buffer; return S_OK; }
static ULONG WINAPI release_buffer(IDirectSoundBuffer *buffer)
{
    (void)buffer;
    free(sound_bytes); sound_bytes = NULL;
    return 0;
}
static HRESULT WINAPI create_buffer(IDirectSound *device, const DSBUFFERDESC *desc,
                                    IDirectSoundBuffer **out, IUnknown *outer)
{
    (void)device; (void)outer;
    CHECK(desc->dwSize == sizeof(*desc));
    if (fail_buffer) { *out = NULL; return E_OUTOFMEMORY; }
    free(sound_bytes);
    sound_size = desc->dwBufferBytes;
    sound_format = *desc->lpwfxFormat;
    sound_bytes = calloc(1, sound_size);
    *out = &fake_buffer;
    return sound_bytes ? S_OK : E_OUTOFMEMORY;
}
static IDirectSoundBufferVtbl buffer_vtable = {.Release = release_buffer, .Lock = lock_buffer, .Stop = stop_buffer, .Unlock = unlock_buffer};
static IDirectSoundVtbl device_vtable = {.CreateSoundBuffer = create_buffer};

static void write_bytes(const char *path, const uint8_t *data, size_t bytes)
{
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file) {
        CHECK(fwrite(data, 1, bytes, file) == bytes); fclose(file);
        static DWORD writes;
        FILETIME written;
        GetSystemTimeAsFileTime(&written);
        ULARGE_INTEGER ticks = {.LowPart = written.dwLowDateTime, .HighPart = written.dwHighDateTime};
        ticks.QuadPart += (uint64_t)++writes * 100000;
        written = (FILETIME){ticks.LowPart, ticks.HighPart};
        HANDLE handle = CreateFileA(path, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        CHECK(handle != INVALID_HANDLE_VALUE);
        if (handle != INVALID_HANDLE_VALUE) { CHECK(SetFileTime(handle, NULL, NULL, &written)); CloseHandle(handle); }
    }
}

static void set_stamp(const char *path, const FILETIME *created, const FILETIME *written)
{
    HANDLE file = CreateFileA(path, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(file != INVALID_HANDLE_VALUE);
    if (file != INVALID_HANDLE_VALUE) {
        CHECK(SetFileTime(file, created, NULL, written));
        CloseHandle(file);
    }
}

static void cache_tests(const char *path, const uint8_t *rrm, size_t bytes)
{
    rr95_hq_music_scan();
    CHECK(rr95_hq_music_available());
    HANDLE locked = CreateFileA(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(locked != INVALID_HANDLE_VALUE);
    if (locked != INVALID_HANDLE_VALUE) {
        for (int i = 0; i < 20; ++i) rr95_hq_music_scan();
        CHECK(rr95_hq_music_available() && rr95_hq_music_select(true));
        CHECK(rr95_hq_music_open("HB_TRIP") == NULL);
        CloseHandle(locked);
    }
    WIN32_FILE_ATTRIBUTE_DATA stamp;
    CHECK(GetFileAttributesExA(path, GetFileExInfoStandard, &stamp));
    uint8_t *damaged = malloc(bytes);
    CHECK(damaged != NULL);
    if (!damaged) return;
    memcpy(damaged, rrm, bytes);
    damaged[bytes - 1] ^= 1;
    write_bytes(path, damaged, bytes);
    set_stamp(path, &stamp.ftCreationTime, &stamp.ftLastWriteTime);
    rr95_hq_music_scan();
    CHECK(rr95_hq_music_available()); /* Unchanged metadata can never bypass playback validation. */
    CHECK(rr95_hq_music_open("HB_TRIP") == NULL);
    FILETIME changed = stamp.ftLastWriteTime;
    ++changed.dwHighDateTime;
    set_stamp(path, NULL, &changed);
    rr95_hq_music_scan();
    CHECK(rr95_hq_music_available() && rr95_hq_music_enabled()); /* A probe does not validate the tail CRC. */
    locked = CreateFileA(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(locked != INVALID_HANDLE_VALUE);
    if (locked != INVALID_HANDLE_VALUE) {
        rr95_hq_music_scan();
        CHECK(rr95_hq_music_available());
        CloseHandle(locked);
    }
    write_bytes(path, rrm, bytes);
    FILETIME created = stamp.ftCreationTime;
    ++created.dwHighDateTime;
    set_stamp(path, &created, &changed); /* Same size/write time, replaced file identity. */
    rr95_hq_music_scan();
    CHECK(rr95_hq_music_available());
    write_bytes(path, rrm, RR_RRM_HEADER_BYTES);
    rr95_hq_music_scan();
    CHECK(!rr95_hq_music_available());
    CHECK(!remove(path));
    rr95_hq_music_scan();
    CHECK(!rr95_hq_music_available());
    CHECK(!_mkdir(path));
    rr95_hq_music_scan();
    CHECK(!rr95_hq_music_available());
    CHECK(!_rmdir(path));
    write_bytes(path, rrm, bytes);
    rr95_hq_music_scan();
    CHECK(rr95_hq_music_available());
    free(damaged);
}

static uint8_t *read_bytes(const char *path, size_t *bytes)
{
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    long length = fseek(file, 0, SEEK_END) ? -1 : ftell(file);
    uint8_t *data = NULL;
    if (length > 0 && length <= RR_RRM_MAX_BYTES + RR_RRM_HEADER_BYTES && !fseek(file, 0, SEEK_SET)) {
        data = malloc((size_t)length);
        if (data && fread(data, 1, (size_t)length, file) != (size_t)length) { free(data); data = NULL; }
        if (data) *bytes = (size_t)length;
    }
    fclose(file);
    return data;
}

static int audit(const char *original, const char *converted)
{
    size_t source_bytes = 0, file_bytes = 0, decoded_bytes = 0;
    uint8_t *source = read_bytes(original, &source_bytes), *file = read_bytes(converted, &file_bytes), *mp3 = NULL;
    uint8_t *a = NULL, *b = NULL;
    uint32_t a_bytes = 0, b_bytes = 0;
    char error[160] = "could not read inputs";
    bool ok = source && file && rr_rrm_decode(file, file_bytes, &mp3, &decoded_bytes, error, sizeof error) &&
              source_bytes == decoded_bytes && !memcmp(source, mp3, source_bytes) &&
              rr_mp3_wave(source, source_bytes, &a, &a_bytes, error, sizeof error) &&
              rr_mp3_wave(mp3, decoded_bytes, &b, &b_bytes, error, sizeof error) &&
              a_bytes == b_bytes && !memcmp(a, b, a_bytes);
    if (ok) {
        uint32_t rate = a[24] | (uint32_t)a[25] << 8 | (uint32_t)a[26] << 16 | (uint32_t)a[27] << 24;
        unsigned channels = a[22] | (unsigned)a[23] << 8;
        printf("%s: exact MP3 and PCM match, %u Hz, %u channels, %.3f seconds, PCM CRC32 %08x\n",
               original, rate, channels, (a_bytes - 44) / (double)(rate * channels * 2), rr_rrm_checksum(a + 44, a_bytes - 44));
    } else fprintf(stderr, "%s: audit failed: %s\n", original, error);
    free(source); free(file); free(a); free(b);
    return ok ? 0 : 1;
}

static void mmio_tests(const char *path, const uint8_t *wave, uint32_t bytes)
{
    for (int attempt = 0; attempt < 30; ++attempt) {
        char error[160];
        HMMIO handle = rr95_mmio_open_stream(rr_mp3_stream_open(path, error, sizeof error));
        CHECK(handle && rr95_mmio_is_stream(handle));
        if (!handle) return;
        uint8_t result[5003];
        CHECK(mmioRead(handle, (char *)result, sizeof result) == (LONG)sizeof result);
        CHECK(!memcmp(result, wave, sizeof result));
        CHECK(mmioSeek(handle, 39, SEEK_SET) == 39);
        CHECK(mmioRead(handle, (char *)result, 5) == 5 && !memcmp(result, wave + 39, 5));
        /* WinMM counts SEEK_END offsets backwards from the end. */
        CHECK(mmioSeek(handle, 7, SEEK_END) == (LONG)bytes - 7);
        CHECK(mmioRead(handle, (char *)result, 30) == 7 && !memcmp(result, wave + bytes - 7, 7));
        CHECK(mmioSeek(handle, 0, SEEK_SET) == 0);
        MMCKINFO riff = {0}, data = {0};
        CHECK(!mmioDescend(handle, &riff, NULL, 0) && riff.fccType == mmioFOURCC('W', 'A', 'V', 'E'));
        CHECK(!StartWaveDataRead(&handle, &data, &riff) && data.cksize == bytes - 44);
        UINT read = 0;
        CHECK(!ReadWaveFile(handle, sizeof result, result, &data, &read) && read == sizeof result);
        CHECK(!memcmp(result, wave + 44, sizeof result));
        CHECK(!mmioClose(handle, 0));
    }
    CHECK(!rr95_mmio_open_stream(NULL));
    CHECK(!rr95_mmio_is_stream(NULL));
}

extern DWORD g_bMusicTimerActive;
extern UINT g_uMusicTimer;
static volatile LONG refill_running, refill_calls;

static void CALLBACK slow_refill(UINT timer, UINT message, DWORD_PTR user, DWORD_PTR first, DWORD_PTR second)
{
    (void)timer; (void)message; (void)user; (void)first; (void)second;
    InterlockedIncrement(&refill_calls);
    InterlockedExchange(&refill_running, 1);
    Sleep(60);
    InterlockedExchange(&refill_running, 0);
}

static bool refill_started(void)
{
    for (int i = 0; i < 400; ++i) {
        if (InterlockedCompareExchange(&refill_running, 0, 0)) return true;
        Sleep(5);
    }
    return false;
}

static void timer_tests(void)
{
    /* A stop must wait out a refill that is still decoding, or the stream is freed under it. */
    UINT timer = rr95_music_timer_start(10, 1, slow_refill);
    CHECK(timer && refill_started());
    rr95_music_timer_stop(timer);
    CHECK(!InterlockedCompareExchange(&refill_running, 0, 0));
    LONG calls = InterlockedCompareExchange(&refill_calls, 0, 0);
    Sleep(150);
    CHECK(InterlockedCompareExchange(&refill_calls, 0, 0) == calls);
    g_uMusicTimer = rr95_music_timer_start(10, 1, slow_refill);
    g_bMusicTimerActive = 1;
    g_bMusicOpen = 0;
    CHECK(g_uMusicTimer && refill_started());
    CloseMusicStream();
    CHECK(!g_bMusicTimerActive && !InterlockedCompareExchange(&refill_running, 0, 0));
    calls = InterlockedCompareExchange(&refill_calls, 0, 0);
    Sleep(150);
    CHECK(InterlockedCompareExchange(&refill_calls, 0, 0) == calls);
    g_uMusicTimer = 0;
}

static void feature_tests(const char *folder)
{
    char path[MAX_PATH * 2], ini[MAX_PATH * 2], cover[MAX_PATH * 3], original[MAX_PATH * 3];
    _mkdir(folder);
    snprintf(path, sizeof path, "%s/rr95data", folder); _mkdir(path);
    snprintf(path, sizeof path, "%s/rr95data/AUDIO", folder); _mkdir(path);
    snprintf(path, sizeof path, "%s/rr95data/AUDIO/MUSIC", folder); _mkdir(path);
    snprintf(cover, sizeof cover, "%s/HB_TRIP.rrm", path); remove(cover);
    snprintf(game_directory, sizeof game_directory, "%s/game", folder); _mkdir(game_directory);
    snprintf(path, sizeof path, "%s/Audio", game_directory); _mkdir(path);
    snprintf(path, sizeof path, "%s/Audio/Music", game_directory); _mkdir(path);
    snprintf(original, sizeof original, "%s/HB_Trip.RRA", path);
    snprintf(ini, sizeof ini, "%s/settings.ini", folder); remove(ini);
    RRSettings *settings = NULL;
    CHECK(rr_settings_open(ini, &settings) == RR_OK);
    CHECK(rr95_music_silence_startup(settings));
    CHECK(rr95_hq_music_startup(settings, folder));
    CHECK(!rr95_hq_music_enabled() && !rr95_hq_music_available());
    CHECK(!rr95_hq_music_select(true));
    uint8_t mp3[16000], *rrm = NULL, *wave = NULL;
    size_t mp3_bytes = test_mp3(mp3, 24, 0, 1, 1), rrm_bytes = 0;
    uint32_t wave_bytes = 0;
    char error[160];
    CHECK(rr_rrm_encode(mp3, mp3_bytes, 789, &rrm, &rrm_bytes, error, sizeof error));
    CHECK(rr_mp3_wave(mp3, mp3_bytes, &wave, &wave_bytes, error, sizeof error));
    if (!rrm || !wave) { free(rrm); free(wave); return; }
    write_bytes(cover, rrm, rrm_bytes);
    mmio_tests(cover, wave, wave_bytes);
    char automatic_ini[MAX_PATH * 2];
    snprintf(automatic_ini, sizeof automatic_ini, "%s/automatic.ini", folder); remove(automatic_ini);
    RRSettings *automatic = NULL;
    CHECK(rr_settings_open(automatic_ini, &automatic) == RR_OK);
    CHECK(rr95_hq_music_startup(automatic, folder) && rr95_hq_music_enabled());
    CHECK(rr95_hq_music_select(false));
    CHECK(rr95_hq_music_startup(automatic, folder) && !rr95_hq_music_enabled());
    rr95_hq_music_shutdown();
    CHECK(rr_settings_close(automatic) == RR_OK); remove(automatic_ini);
    CHECK(rr95_hq_music_startup(settings, folder) && !rr95_hq_music_enabled());
    rr95_hq_music_scan();
    CHECK(rr95_hq_music_available() && !rr95_hq_music_present("HB_Trip"));
    CHECK(rr95_hq_music_select(true) && rr95_hq_music_present("hb_trip"));
    CHECK(!rr95_hq_music_present("../HB_TRIP") && !rr95_hq_music_present("unknown"));
    cache_tests(cover, rrm, rrm_bytes);
    RRMP3Stream *loaded = rr95_hq_music_open("HB_Trip");
    uint8_t *comparison = malloc(wave_bytes);
    CHECK(loaded && comparison && rr_mp3_stream_wave_bytes(loaded) == wave_bytes);
    if (loaded && comparison) {
        CHECK(rr_mp3_stream_wave_read(loaded, comparison, wave_bytes) == wave_bytes);
        CHECK(!memcmp(comparison, wave, wave_bytes));
    }
    free(comparison);
    rr_mp3_stream_close(loaded);
    fake_buffer.lpVtbl = &buffer_vtable;
    fake_device.lpVtbl = &device_vtable;
    g_pDirectSound = (IUnknown *)&fake_device;
    g_pMusicPrimaryBuffer = (IUnknown *)&fake_buffer;
    remove(original);
    CHECK(!OpenMusicStream("HB_Trip"));
    CHECK(sound_format.wBitsPerSample == 16 && sound_format.nChannels == 2);
    CHECK(g_MusicStream.dwSegmentSize % sound_format.nBlockAlign == 0);
    CHECK(sound_size == g_MusicStream.dwBufferSize && sound_size % sound_format.nBlockAlign == 0);
    CHECK(rr95_music_wave_end(g_MusicStream.hmmio, 0) == 0);
    CHECK(rr95_music_wave_end(g_MusicStream.hmmio, wave_bytes - 48) == 0);
    CHECK(rr95_music_wave_end(g_MusicStream.hmmio, wave_bytes - 48) == 0);
    CHECK(rr95_music_wave_end(g_MusicStream.hmmio, wave_bytes - 44) == 1);
    CHECK(sound_bytes[wave_bytes - 44] == 0 && sound_bytes[sound_size - 1] == 0);
    g_bMusicOpen = 1;
    g_bMusicStreamIdle = 1;
    CloseMusicStream();
    CHECK(!g_MusicStream.hmmio && !g_MusicStream.pwfx && !g_pMusicBuffer && !g_MusicStream.pBuffer);
    CloseMusicStream();
    fail_buffer = true;
    CHECK(OpenMusicStream("HB_Trip"));
    CHECK(!g_MusicStream.hmmio && !g_MusicStream.pwfx && !g_pMusicBuffer);
    fail_buffer = false;
    for (uint32_t i = 44; i < wave_bytes; ++i) wave[i] = 0x11;
    write_bytes(original, wave, wave_bytes);
    rrm[rrm_bytes - 1] ^= 1;
    write_bytes(cover, rrm, rrm_bytes);
    CHECK(!OpenMusicStream("HB_Trip") && !rr95_mmio_is_stream(g_MusicStream.hmmio));
    CHECK(sound_size == g_MusicStream.dwBufferSize + 1 && sound_bytes[0] == 0x11);
    /* The original WAV fallback must trim both edges, not a long rest between two notes. */
    memset(wave + 44, 0, wave_bytes - 44);
    uint32_t lead = sound_format.nSamplesPerSec / 8, block = sound_format.nBlockAlign;
    uint32_t total = (wave_bytes - 44) / block;
    wave[44 + lead * block + 3] = wave[44 + (total - lead - 1) * block + 3] = 0x11;
    CloseWaveFile(&g_MusicStream.hmmio, &g_MusicStream.pwfx);
    write_bytes(original, wave, wave_bytes);
    CHECK(!OpenMusicStream("HB_Trip"));
    uint32_t guard = (sound_format.nSamplesPerSec * 15 + 999) / 1000;
    uint32_t kept = total - 2 * (lead - guard);
    CHECK(!memcmp(sound_bytes, wave + 44 + (lead - guard) * block, kept * block));
    CHECK(rr95_music_wave_end(g_MusicStream.hmmio, kept * block - block) == 0);
    CHECK(rr95_music_wave_end(g_MusicStream.hmmio, kept * block) == 1);
    CHECK(rr95_music_wave_end((HMMIO)(uintptr_t)1, 0) == -1);
    CloseWaveFile(&g_MusicStream.hmmio, &g_MusicStream.pwfx);
    rr95_hq_music_scan();
    CHECK(rr95_hq_music_available() && rr95_hq_music_enabled());
    CHECK(rr95_hq_music_select(false));
    rrm[rrm_bytes - 1] ^= 1;
    write_bytes(cover, rrm, rrm_bytes);
    MSG message;
    PeekMessageA(&message, NULL, 0, 0, PM_NOREMOVE);
    g_hMusicStreamThread = (HANDLE)(uintptr_t)1;
    g_dwMusicThreadId = GetCurrentThreadId();
    g_bMusicOpen = 1;
    g_bMusicMixerRunning = 0;
    CHECK(rr95_hq_music_select(true));
    CHECK(PeekMessageA(&message, NULL, 0xc000, 0xffff, PM_REMOVE));
    CHECK(rr95_hq_music_refresh_menu(message.message, "HB_Trip") && switches == 1 && pauses == 1 && !g_bMusicMixerRunning);
    g_bMusicMixerRunning = 1;
    g_aMixerRows[1][5] = 1;
    CHECK(rr95_hq_music_select(false));
    CHECK(PeekMessageA(&message, NULL, 0xc000, 0xffff, PM_REMOVE));
    CHECK(rr95_hq_music_refresh_menu(message.message, "HB_Trip") && switches == 2 && pauses == 1 && g_bMusicMixerRunning);
    g_aMixerRows[1][5] = 0;
    menu_music_muted = true;
    CHECK(rr95_hq_music_select(true));
    CHECK(PeekMessageA(&message, NULL, 0xc000, 0xffff, PM_REMOVE));
    CHECK(rr95_hq_music_refresh_menu(message.message, "HB_Trip") && pauses == 2 && !g_bMusicMixerRunning);
    menu_music_muted = false;
    CHECK(!rr95_hq_music_refresh_menu(WM_USER, "HB_Trip"));
    g_hMusicStreamThread = NULL;
    HANDLE held = CreateFileA(ini, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(held != INVALID_HANDLE_VALUE);
    CHECK(!rr95_hq_music_select(false) && rr95_hq_music_enabled());
    if (held != INVALID_HANDLE_VALUE) CloseHandle(held);
    rr95_hq_music_shutdown();
    CHECK(rr95_hq_music_startup(settings, folder) && rr95_hq_music_enabled());
    remove(cover);
    rr95_hq_music_shutdown();
    CHECK(rr95_hq_music_startup(settings, folder) && rr95_hq_music_enabled() && !rr95_hq_music_available());
    CHECK(!OpenMusicStream("HB_Trip") && !rr95_mmio_is_stream(g_MusicStream.hmmio));
    CloseWaveFile(&g_MusicStream.hmmio, &g_MusicStream.pwfx);
    CHECK(rr95_hq_music_select(false));
    rr95_hq_music_shutdown();
    CHECK(rr_settings_close(settings) == RR_OK);
    remove(original); remove(ini);
    free(rrm); free(wave); free(sound_bytes); sound_bytes = NULL;
}

static int scan_benchmark(const char *folder, const char *ini)
{
    RRSettings *settings = NULL;
    if (rr_settings_open(ini, &settings) != RR_OK) return 1;
    LARGE_INTEGER frequency, first, scanned, last;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&first);
    bool ready = rr95_hq_music_startup(settings, folder);
    QueryPerformanceCounter(&scanned);
    for (int i = 0; i < 100; ++i) rr95_hq_music_scan();
    QueryPerformanceCounter(&last);
    printf("Music scan: startup %.3f ms, cached %.3f ms average (100 scans), available %d\n",
           1000.0 * (scanned.QuadPart - first.QuadPart) / frequency.QuadPart,
           10.0 * (last.QuadPart - scanned.QuadPart) / frequency.QuadPart, rr95_hq_music_available());
    if (ready && rr95_hq_music_enabled()) {
        char path[MAX_PATH * 2], error[160];
        snprintf(path, sizeof path, "%s/rr95data/AUDIO/MUSIC/HB_TRIP.rrm", folder);
        uint8_t *mp3 = NULL, *wave = NULL;
        size_t bytes = 0, mp3_bytes = 0;
        uint32_t wave_bytes = 0;
        QueryPerformanceCounter(&first);
        uint8_t *file = read_bytes(path, &bytes);
        bool decoded = file && rr_rrm_decode(file, bytes, &mp3, &mp3_bytes, error, sizeof error) &&
                       rr_mp3_wave(mp3, mp3_bytes, &wave, &wave_bytes, error, sizeof error);
        QueryPerformanceCounter(&scanned);
        if (decoded) printf("Whole-song baseline: %.3f ms, %u PCM bytes, %llu file/WAV bytes\n",
            1000.0 * (scanned.QuadPart - first.QuadPart) / frequency.QuadPart,
            wave_bytes - 44, (unsigned long long)(bytes + wave_bytes));
        free(wave); free(file);
        QueryPerformanceCounter(&first);
        RRMP3Stream *stream = rr95_hq_music_open("HB_TRIP");
        QueryPerformanceCounter(&scanned);
        if (stream) {
            RRSoundFormat format = rr_mp3_stream_format(stream);
            uint32_t frames = format.rate * 16;
            int16_t *pcm = malloc(frames * format.channels * sizeof *pcm);
            uint32_t read = pcm ? rr_mp3_stream_read(stream, pcm, frames) : 0;
            QueryPerformanceCounter(&last);
            printf("HQ stream: open %.3f ms, first 16 seconds %.3f ms, %u frames, %u decoder bytes\n",
                   1000.0 * (scanned.QuadPart - first.QuadPart) / frequency.QuadPart,
                   1000.0 * (last.QuadPart - scanned.QuadPart) / frequency.QuadPart,
                   read, (unsigned)rr_mp3_stream_memory(stream));
            free(pcm);
            rr_mp3_stream_close(stream);
        }
    }
    rr95_hq_music_shutdown();
    rr_settings_close(settings);
    return ready ? 0 : 1;
}

int main(int argc, char **argv)
{
    if (argc == 4 && !strcmp(argv[1], "--scan")) return scan_benchmark(argv[2], argv[3]);
    if (argc == 4 && !strcmp(argv[1], "--audit")) return audit(argv[2], argv[3]);
    timer_tests();
    feature_tests(argc > 1 ? argv[1] : "hq-music-test");
    printf("HQ music and adapted menu streaming: %d failures\n", failures);
    return failures != 0;
}
