#include "hq_music.h"
#include "skip_music_silence.h"
#include "sound_mix.h"
#include "../settings/feature_flags.h"
#include "../audio/rrm.h"
#include "../audio/mp3.h"
#include "../shim/shim.h"
#include "../shim/shim_mmio.h"
#include "../compat/hq_music_bridge.h"

#include <limits.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const names[] = {
    "HB_TRIP", "HB_PASS", "MM_DINO", "P_PANSY", "P_JESSIE", "P_BRIDGE", "SG_RUSTY",
    "SG_OUTSH", "SG_KICKS", "SG_SUPER", "SD_TRAIN", "SD_DUEL", "T_TEETH", "T_AUTO"
};
static RRSettings *store;
static char directory[MAX_PATH];
static atomic_bool enabled;
static atomic_uint available;
static UINT refresh_message;
static struct {
    WIN32_FILE_ATTRIBUTE_DATA stamp;
    bool known, playable;
} tracks[sizeof names / sizeof *names];

extern HANDLE g_hMusicStreamThread;
extern DWORD g_dwMusicThreadId, g_bMusicMixerRunning;
extern BYTE g_bMusicOpen;
extern DWORD g_aMixerRows[7][6];
int __fastcall SwitchMusicSong(const char *song);
void PauseMusicStream(void);
char *__fastcall BuildAssetPath(const char *folder, const char *name, const char *extension);
int __fastcall OpenWaveFile(char *path, HMMIO *handle, WAVEFORMATEX **format, MMCKINFO *riff);
int __fastcall CloseWaveFile(HMMIO *handle, WAVEFORMATEX **format);

static int song_index(const char *song)
{
    if (song) for (unsigned i = 0; i < sizeof names / sizeof *names; ++i)
        if (!_stricmp(song, names[i])) return (int)i;
    return -1;
}

static bool path_for(int index, char *path, size_t size)
{
    if (index < 0 || !*directory) return false;
    int n = snprintf(path, size, "%s/%s.rrm", directory, names[index]);
    return n >= 0 && n < (int)size;
}

static bool track_stamp(int index, WIN32_FILE_ATTRIBUTE_DATA *stamp)
{
    char path[MAX_PATH];
    return path_for(index, path, sizeof path) && GetFileAttributesExA(path, GetFileExInfoStandard, stamp) &&
           !(stamp->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
}

static bool same_stamp(const WIN32_FILE_ATTRIBUTE_DATA *a, const WIN32_FILE_ATTRIBUTE_DATA *b)
{
    return a->nFileSizeHigh == b->nFileSizeHigh && a->nFileSizeLow == b->nFileSizeLow &&
           !CompareFileTime(&a->ftCreationTime, &b->ftCreationTime) &&
           !CompareFileTime(&a->ftLastWriteTime, &b->ftLastWriteTime);
}

void rr95_hq_music_scan(void)
{
    unsigned mask = 0;
    for (unsigned i = 0; i < sizeof names / sizeof *names; ++i) {
        WIN32_FILE_ATTRIBUTE_DATA stamp, after;
        if (!track_stamp((int)i, &stamp)) {
            tracks[i].known = tracks[i].playable = false;
            continue;
        }
        if (!tracks[i].known || !same_stamp(&stamp, &tracks[i].stamp)) {
            char path[MAX_PATH], error[160] = "cannot read track";
            tracks[i].playable = path_for((int)i, path, sizeof path) &&
                                 rr_mp3_probe_file(path, NULL, NULL, error, sizeof error);
            /* Do not retain transient read/allocation failures or a changing file. */
            tracks[i].known = (tracks[i].playable || (strcmp(error, "cannot read track") && strcmp(error, "out of memory"))) &&
                              track_stamp((int)i, &after) && same_stamp(&stamp, &after);
            tracks[i].stamp = stamp;
        }
        if (tracks[i].known && tracks[i].playable) mask |= 1u << i;
    }
    atomic_store(&available, mask);
}

bool rr95_hq_music_startup(RRSettings *settings, const char *exe_folder)
{
    rr95_hq_music_shutdown();
    int n = exe_folder ? snprintf(directory, sizeof directory, "%s/rr95data/AUDIO/MUSIC", exe_folder) : -1;
    if (!settings || n < 0 || n >= (int)sizeof directory) { *directory = 0; return false; }
    rr95_hq_music_scan();
    bool value = false;
    if (!rr_feature_flag_load_default(settings, "RR95HQMusic", rr95_hq_music_available(), &value)) return false;
    store = settings;
    refresh_message = RegisterWindowMessageA("rr95 refresh HQ menu music");
    if (!refresh_message) return false;
    atomic_store(&enabled, value);
    unsigned mask = atomic_load(&available), count = 0;
    for (; mask; mask >>= 1) count += mask & 1;
    shim_log("HQ music: %u of 14 tracks available in %s, %s", count, directory, value ? "on" : "off");
    return true;
}

void rr95_hq_music_shutdown(void)
{
    store = NULL;
    atomic_store(&enabled, false);
    atomic_store(&available, 0);
    memset(tracks, 0, sizeof tracks);
    refresh_message = 0;
    *directory = 0;
}

bool rr95_hq_music_enabled(void) { return atomic_load(&enabled); }
bool rr95_hq_music_available(void) { return atomic_load(&available) != 0; }

bool rr95_hq_music_select(bool value)
{
    if (value) {
        rr95_hq_music_scan();
        if (!rr95_hq_music_available()) return false;
    }
    if (!rr_feature_flag_save(store, "RR95HQMusic", value)) return false;
    bool previous = atomic_exchange(&enabled, value);
    if (previous != value && g_hMusicStreamThread &&
        !PostThreadMessageA(g_dwMusicThreadId, refresh_message, 0, 0))
        shim_log("HQ music: menu worker unavailable; the new setting applies on the next song");
    return true;
}

bool rr95_hq_music_present(const char *song)
{
    int index = song_index(song);
    char path[MAX_PATH];
    if (!rr95_hq_music_enabled() || index < 0 || !(atomic_load(&available) & 1u << index) ||
        !path_for(index, path, sizeof path)) return false;
    DWORD attributes = GetFileAttributesA(path);
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

RRMP3Stream *rr95_hq_music_open(const char *song)
{
    int index = song_index(song);
    char path[MAX_PATH];
    if (!rr95_hq_music_enabled() || index < 0 || !path_for(index, path, sizeof path)) return NULL;
    char error[160] = "cannot read track";
    RRMP3Stream *stream = rr_mp3_stream_open(path, error, sizeof error);
    if (!stream && GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES)
        shim_log("HQ music: %s.rrm: %s; using the original song", names[index], error);
    else if (stream)
        shim_log("HQ music: %s.rrm streaming (%u frames, %u decoder bytes)", names[index],
                 rr_mp3_stream_frames(stream), (unsigned)rr_mp3_stream_memory(stream));
    return stream;
}

int __fastcall rr95_hq_music_open_wave(const char *song, char *original, HMMIO *handle,
                                       WAVEFORMATEX **format, MMCKINFO *riff)
{
    *handle = NULL;
    *format = NULL;
    RRMP3Stream *stream = rr95_hq_music_open(song);
    if (stream && !rr95_music_silence_prepare(stream)) {
        rr_mp3_stream_close(stream);
        stream = NULL;
    }
    if (stream) {
        HMMIO memory = rr95_mmio_open_stream(stream);
        MMCKINFO chunk = {0};
        PCMWAVEFORMAT pcm;
        chunk.ckid = mmioFOURCC('f', 'm', 't', ' ');
        if (memory && !mmioDescend(memory, riff, NULL, 0) &&
            !mmioDescend(memory, &chunk, riff, MMIO_FINDCHUNK) &&
            mmioRead(memory, (char *)&pcm, sizeof pcm) == (LONG)sizeof pcm &&
            !mmioAscend(memory, &chunk, 0) &&
            (*format = GlobalAlloc(GMEM_FIXED, sizeof **format)) != NULL) {
            memcpy(*format, &pcm, sizeof pcm);
            (*format)->cbSize = 0;
            *handle = memory;
            return 0;
        }
        if (memory) mmioClose(memory, 0);
        shim_log("HQ music: streaming WAV could not be opened; using the original song");
    }
    if (original && !OpenWaveFile(original, handle, format, riff)) return 0;
    if (rr95_hq_music_enabled()) {
        char *fallback = BuildAssetPath("Audio/Music/", song, ".WAV");
        if (fallback) return OpenWaveFile(fallback, handle, format, riff);
    }
    return 1;
}

int __fastcall StartWaveDataRead(HMMIO *handle, MMCKINFO *data, MMCKINFO *riff);

typedef struct WaveReader { HMMIO handle; LONG start; uint32_t stride; } WaveReader;
/* The menu refills in ~1.45-second segments; the last audible frame need not
 * coincide with a segment boundary. Cursor bytes, unlike wall time, stop on pause. */
static SRWLOCK clock_lock = SRWLOCK_INIT;
static struct { HMMIO handle; DWORD remaining, last, ring, stride; } wave_clock;

int rr95_music_wave_end(HMMIO handle, DWORD cursor)
{
    if (!rr95_music_silence_enabled()) return -1;
    int end = -1;
    AcquireSRWLockExclusive(&clock_lock);
    if (handle == wave_clock.handle && cursor < wave_clock.ring) {
        DWORD delta = cursor >= wave_clock.last ? cursor - wave_clock.last : wave_clock.ring - wave_clock.last + cursor;
        wave_clock.last = cursor;
        wave_clock.remaining -= delta < wave_clock.remaining ? delta : wave_clock.remaining;
        end = !wave_clock.remaining;
    }
    ReleaseSRWLockExclusive(&clock_lock);
    return end;
}

void rr95_music_wave_pad(void *dest, UINT used, UINT bytes, WORD bits)
{
    if (rr95_music_silence_enabled() && used < bytes)
        memset((uint8_t *)dest + used, bits == 8 ? 128 : 0, bytes - used);
}
static bool read_wave_frames(void *user, uint32_t at, uint32_t frames, void *out)
{
    WaveReader *w = user;
    LONG pos = w->start + (LONG)(at * w->stride), bytes = (LONG)(frames * w->stride);
    return mmioSeek(w->handle, pos, SEEK_SET) == pos && mmioRead(w->handle, out, bytes) == bytes;
}

int rr95_music_wave_data(HMMIO *handle, MMCKINFO *data, MMCKINFO *riff, const WAVEFORMATEX *format)
{
    int result = StartWaveDataRead(handle, data, riff);
    if (result || !rr95_music_silence_enabled()) return result;
    RRSoundFormat f = {format->nSamplesPerSec, format->nChannels, format->wBitsPerSample};
    uint32_t stride = f.channels * (f.bits / 8u);
    bool aligned = stride && stride == format->nBlockAlign && !(data->cksize % stride) &&
                   (uint64_t)data->dwDataOffset + data->cksize <= INT_MAX;
    if (aligned && !rr95_mmio_is_stream(*handle)) {
        WaveReader w = {*handle, (LONG)data->dwDataOffset, stride};
        RRMusicSpan span;
        rr95_music_silence_measure(f, data->cksize / stride, read_wave_frames, &w, &span);
        LONG pos = w.start + (LONG)(span.first * stride);
        if (mmioSeek(*handle, pos, SEEK_SET) != pos) return 1;
        data->cksize = (span.end - span.first) * stride;
    }
    AcquireSRWLockExclusive(&clock_lock);
    wave_clock.handle = aligned ? *handle : NULL;
    wave_clock.remaining = data->cksize;
    wave_clock.last = wave_clock.ring = 0;
    wave_clock.stride = stride;
    ReleaseSRWLockExclusive(&clock_lock);
    return 0;
}

int rr95_hq_music_stream_active(HMMIO handle) { return rr95_mmio_is_stream(handle); }

void rr95_hq_music_open_failed(HMMIO *handle, WAVEFORMATEX **format,
                                LPDIRECTSOUNDBUFFER *buffer, LPDIRECTSOUNDBUFFER *stream_buffer)
{
    if (!rr95_mmio_is_stream(*handle)) return;
    CloseWaveFile(handle, format);
    if (*buffer) (*buffer)->lpVtbl->Release(*buffer);
    *buffer = *stream_buffer = NULL;
}

/* timeKillEvent neither waits for a refill already running nor stops one about to start, and an HQ
 * refill decodes long enough for the music thread to close the stream under it. */
static SRWLOCK timer_lock = SRWLOCK_INIT;
static UINT live_timer;
static LPTIMECALLBACK timer_refill;

static void CALLBACK guarded_refill(UINT timer, UINT message, DWORD_PTR user, DWORD_PTR first, DWORD_PTR second)
{
    AcquireSRWLockExclusive(&timer_lock);
    if (timer && timer == live_timer && timer_refill) timer_refill(timer, message, user, first, second);
    ReleaseSRWLockExclusive(&timer_lock);
}

UINT rr95_music_timer_start(UINT delay, UINT resolution, LPTIMECALLBACK refill)
{
    AcquireSRWLockExclusive(&timer_lock);
    timer_refill = refill;
    live_timer = 0;
    ReleaseSRWLockExclusive(&timer_lock);
    UINT timer = timeSetEvent(delay, resolution, guarded_refill, 0, TIME_PERIODIC);
    AcquireSRWLockExclusive(&timer_lock);
    live_timer = timer;
    ReleaseSRWLockExclusive(&timer_lock);
    return timer;
}

void rr95_music_timer_stop(UINT timer)
{
    timeKillEvent(timer);
    AcquireSRWLockExclusive(&timer_lock);
    if (live_timer == timer) live_timer = 0;
    ReleaseSRWLockExclusive(&timer_lock);
}

/* Retail's extra byte and unaligned segments drift through 8-bit samples.
 * HQ 16-bit frames must stay aligned, including at the ring-buffer wrap. */
UINT rr95_hq_music_segment_size(HMMIO handle, UINT bytes, UINT alignment)
{
    return alignment && rr95_mmio_is_stream(handle) ? bytes - bytes % alignment : bytes;
}

UINT rr95_hq_music_buffer_size(HMMIO handle, UINT bytes)
{
    UINT size = bytes && rr95_mmio_is_stream(handle) ? bytes - 1 : bytes;
    AcquireSRWLockExclusive(&clock_lock);
    if (handle == wave_clock.handle && wave_clock.stride) wave_clock.ring = size - size % wave_clock.stride;
    ReleaseSRWLockExclusive(&clock_lock);
    return size;
}

int rr95_hq_music_refresh_menu(UINT message, const char *song)
{
    if (!refresh_message || message != refresh_message) return 0;
    if (!g_bMusicOpen) return 1;
    bool running = g_bMusicMixerRunning != 0;
    if (SwitchMusicSong(song)) {
        shim_log("HQ music: could not refresh the current menu song");
        return 1;
    }
    if (!running || (BYTE)g_aMixerRows[0][5] || rr95_menu_music_muted()) PauseMusicStream();
    shim_log("HQ music: current menu song refreshed, %s", rr95_hq_music_enabled() ? "on" : "off");
    return 1;
}
