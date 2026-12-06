#include "../src/features/race_music.h"
#include "../src/features/cd_player_logic.h"
#include "../src/features/ps1_music.h"
#include "ps1_music_fixture.h"
#include "../src/compat/race_music_bridge.h"
#include "../src/features/hq_music.h"
#include "../src/features/skip_music_silence.h"
#include "../src/audio/mixer.h"
#include "../src/settings/settings_schema.h"
#include "../src/shim/shim.h"
#include "MIDIASSET.H"
#include "MENUINPUT.H"
#include "SAVEGAME.H"
#include <windows.h>
#include <direct.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
DWORD g_aMixerRows[7][6];
static RRMixer *mixer;
RRMixer *shim_audio_mixer(void) { return mixer; }
void shim_log(const char *format, ...) { (void)format; }
int rr95_cd_player_race_music(int *course) { return rr95_race_music_start(*course); }

/* Exercise worker-fed HQ PCM independently of the decoder's file tests. */
static bool hq_enabled, hq_bad, slow_refill, quiet_edges;
static uint32_t hq_frames, hq_rate = 44100;
static DWORD mix_thread, band_open_thread;
static HANDLE band_open_started, band_open_gate;
static volatile LONG stream_count, refilling, read_calls, in_mix, largest_worker_read;
struct RRMP3Stream { uint32_t frames, position, rate, first; };
bool rr95_hq_music_present(const char *name) { return hq_enabled && !_stricmp(name, "HB_Trip"); }
RRMP3Stream *rr95_hq_music_open(const char *name)
{
    if (band_open_started) {
        band_open_thread = GetCurrentThreadId();
        SetEvent(band_open_started);
        WaitForSingleObject(band_open_gate, 5000);
    }
    if (!rr95_hq_music_present(name) || hq_bad || !hq_frames) return NULL;
    RRMP3Stream *stream = calloc(1, sizeof *stream);
    if (stream) { stream->frames = hq_frames; stream->rate = hq_rate; InterlockedIncrement(&stream_count); }
    return stream;
}
RRMP3Stream* rr95_mp3_open_path(const char* path, uint32_t known_frames) { (void)path; (void)known_frames; return NULL; }void rr_mp3_stream_close(RRMP3Stream *stream)
{ if (stream) { InterlockedDecrement(&stream_count); free(stream); } }
RRSoundFormat rr_mp3_stream_format(const RRMP3Stream *stream)
{ return (RRSoundFormat){stream->rate, 2, 16}; }
uint64_t rr_mp3_stream_content_id(const RRMP3Stream *s) { return ((uint64_t)s->rate << 32) | s->frames; }
bool rr_mp3_stream_index(RRMP3Stream *s) { return s != NULL; }
bool rr_mp3_stream_seek(RRMP3Stream *s, uint32_t frame) { s->position = frame; return frame <= s->frames; }
bool rr_mp3_stream_slice(RRMP3Stream *s, uint32_t first, uint32_t end)
{
    if (first >= end || end > s->frames) return false;
    s->first += first;
    s->frames = end - first;
    s->position = 0;
    return true;
}
uint32_t rr_mp3_stream_frames(const RRMP3Stream *stream) { return stream->frames; }
bool rr_mp3_stream_failed(const RRMP3Stream *stream) { return stream == NULL; }
uint32_t rr_mp3_stream_read(RRMP3Stream *stream, int16_t *out, uint32_t frames)
{
    CHECK(!InterlockedCompareExchange(&in_mix, 0, 0) || GetCurrentThreadId() != mix_thread);
    InterlockedIncrement(&read_calls);
    bool worker = GetCurrentThreadId() != mix_thread;
    if (worker && slow_refill) { InterlockedExchange(&refilling, 1); Sleep(30); }
    if (worker && (LONG)frames > largest_worker_read) InterlockedExchange(&largest_worker_read, (LONG)frames);
    if (frames > stream->frames - stream->position) frames = stream->frames - stream->position;
    for (uint32_t i = 0; i < frames; ++i) {
        uint32_t at = stream->first + stream->position + i;
        bool silent = quiet_edges && (at < stream->rate / 4 || at >= 3 * stream->rate / 4);
        out[2*i] = out[2*i+1] = silent ? 0 : 12000;
    }
    stream->position += frames;
    if (worker) InterlockedExchange(&refilling, 0);
    return frames;
}

static bool play_track(int source, int song)
{
    RRMusicPlay result = rr95_race_music_play(source, &song, NULL);
    for (int i = 0; i < 2000 && result == RR_MUSIC_LOADING; ++i) {
        result = rr95_band_finish_entry(NULL);
        if (result == RR_MUSIC_LOADING) Sleep(1);
    }
    return result == RR_MUSIC_ACCEPTED;
}

static void mix(float *audio, uint32_t frames)
{
    InterlockedExchange(&in_mix, 1);
    rr_mixer_mix(mixer, audio, frames);
    InterlockedExchange(&in_mix, 0);
}

SoundStreamTable g_SoundEffectTable;
DWORD g_dwAweDevice;
BYTE g_abLocalPlayer[32];
char **g_pLocaleStrings;
static int midi_loads, midi_pauses, midi_resumes;
char __fastcall InitializeMusicSystem(int course) { (void)course; return 0; }
char *__fastcall BuildAssetPath(const char *directory, const char *name, const char *extension)
{ (void)directory; (void)extension; return (char *)name; }
int __fastcall LoadAndPlayMidiSong(const char *path) { (void)path; ++midi_loads; return 0; }
DWORD __fastcall StopMidiStream(MidiState *state) { (void)state; return 0; }
DWORD __fastcall FreeMidiState(MidiState *state) { (void)state; return 0; }
DWORD __fastcall HandleStreamPause(MidiState *state) { (void)state; ++midi_pauses; return 0; }
int __fastcall StartMidiStream(MidiState *state, DWORD flags) { (void)state; (void)flags; ++midi_resumes; return 0; }
DWORD WINAPI AweManager(DWORD a, DWORD b, DWORD c, DWORD d) { (void)a; (void)b; (void)c; (void)d; return 0; }
void __cdecl ShowErrorMessage(const char *caption, const char *format, ...) { (void)caption; (void)format; }
static MMRESULT WINAPI shim_midiOutSetVolume(HMIDIOUT out, DWORD volume) { (void)out; (void)volume; return 0; }
SHIM_IMPORT(midiOutSetVolume, 8);

typedef struct Bytes { uint8_t data[8192]; size_t size; } Bytes;
static void be16(Bytes *b, unsigned v) { b->data[b->size++] = (uint8_t)(v >> 8); b->data[b->size++] = (uint8_t)v; }
static void be32(Bytes *b, uint32_t v) { be16(b, v >> 16); be16(b, v); }
static size_t begin(Bytes *b, const char *tag, const char *sub)
{
    size_t at = b->size;
    memcpy(b->data + b->size, tag, 4); b->size += 4;
    be32(b, 0);
    if (sub) { memcpy(b->data + b->size, sub, 4); b->size += 4; }
    return at;
}
static void end(Bytes *b, size_t at)
{
    uint32_t size = (uint32_t)(b->size - at - 8);
    for (int i = 0; i < 4; ++i) b->data[at + 4 + i] = (uint8_t)(size >> (24 - i * 8));
    if (size & 1) b->data[b->size++] = 0;
}
static Bytes bank(bool loop, bool envelope)
{
    Bytes b = {0};
    size_t root = begin(&b, "FORM", "SCOR"), program = begin(&b, "FORM", "SPrg");
    size_t c = begin(&b, "SPAt", NULL); b.data[b.size++] = 0; end(&b, c);
    c = begin(&b, "SPSR", NULL); b.data[b.size++] = 0; end(&b, c);
    if (envelope) {
        size_t amp = begin(&b, "FORM", "ATNV"), env = begin(&b, "FORM", "ENVL");
        c = begin(&b, "ENVH", NULL);
        for (int i = 0; i < 10; ++i) be32(&b, i == 0 ? 3 : i == 1 ? 1 : i == 9 ? 2 : 0);
        end(&b, c);
        c = begin(&b, "PNTS", NULL);
        be32(&b, 0); be32(&b, 32767);
        be32(&b, 10); be32(&b, 16384);
        be32(&b, 50); be32(&b, 0);
        end(&b, c); end(&b, env); end(&b, amp);
    }
    end(&b, program);
    size_t samples = begin(&b, "FORM", "MSMP"), aiff = begin(&b, "FORM", "AIFF");
    c = begin(&b, "COMM", NULL); be16(&b, 1); be32(&b, 512); be16(&b, 16);
    const uint8_t rate[] = {0x40, 0x0e, 0xac, 0x44, 0, 0, 0, 0, 0, 0};
    memcpy(b.data + b.size, rate, sizeof rate); b.size += sizeof rate; end(&b, c);
    c = begin(&b, "INST", NULL);
    b.data[b.size++] = 60; b.data[b.size++] = 0; b.data[b.size++] = 0; b.data[b.size++] = 127;
    be32(&b, 0); be16(&b, loop ? 1 : 0); be16(&b, 1); be16(&b, 2); end(&b, c);
    c = begin(&b, "MARK", NULL); be16(&b, 2);
    be16(&b, 1); be32(&b, 0); be16(&b, 0);
    be16(&b, 2); be32(&b, 511); be16(&b, 0); end(&b, c);
    c = begin(&b, "SSND", NULL); be32(&b, 0); be32(&b, 0);
    for (int i = 0; i < 512; ++i) be16(&b, (unsigned)(int16_t)((i % 32 - 16) * 800));
    end(&b, c); end(&b, aiff); end(&b, samples); end(&b, root);
    return b;
}
static void track(Bytes *b, int note, int velocity)
{
    size_t t = begin(b, "FORM", "EAMT"), c = begin(b, "TDat", NULL);
    const uint8_t events[] = {1, 0x90, (uint8_t)note, (uint8_t)velocity, 2, 2, (uint8_t)note, 80, 1, 13, 0xff};
    memcpy(b->data + b->size, events, sizeof events); b->size += sizeof events;
    end(b, c); end(b, t);
}
static Bytes sequence(bool two_tracks)
{
    Bytes b = {0}; size_t root = begin(&b, "FORM", "EAMS"), c = begin(&b, "GInf", NULL);
    be32(&b, 240); be32(&b, 0); end(&b, c);
    track(&b, 60, 127);
    if (two_tracks) track(&b, 64, 60);
    end(&b, root);
    return b;
}
static size_t locate(const Bytes *b, const char *tag)
{
    for (size_t i = 0; i + 4 < b->size; ++i) if (!memcmp(b->data + i, tag, 4)) return i + 8;
    CHECK(false); return 0;
}
static void write_bytes(const char *path, const void *data, size_t size)
{
    FILE *file = fopen(path, "wb"); CHECK(file != NULL);
    if (file) { CHECK(fwrite(data, 1, size, file) == size); fclose(file); }
}
static void synth_tests(void)
{
    Bytes s = sequence(false);
    for (int mode = 0; mode < 3; ++mode) {
        Bytes b = bank(mode != 0, mode == 2);
        RR3DOSong *song = rr95_3do_load_memory(b.data, (uint32_t)b.size, s.data, (uint32_t)s.size);
        CHECK(song != NULL);
        if (!song) continue;
        int length = rr95_3do_loop_frames(song);
        CHECK(length == 16 * 184);
        int16_t *first = calloc((size_t)length * 2, 2), *second = calloc((size_t)length * 2, 2);
        CHECK(first && second);
        rr95_3do_render(song, first, length);
        for (int i = 0; i < length; ++i) {
            CHECK(first[i * 2] == first[i * 2 + 1]);
            if (i < 184) CHECK(first[i * 2] == 0);
        }
        CHECK(first[402] != 0);
        for (int at = 0; at < length;) {
            int count = length - at < 257 ? length - at : 257;
            rr95_3do_render(song, second + at * 2, count); at += count;
        }
        CHECK(!memcmp(first, second, (size_t)length * 4));
        rr95_3do_rewind(song); rr95_3do_render(song, second, length);
        CHECK(!memcmp(first, second, (size_t)length * 4));
        free(first); free(second); rr95_3do_free(song);
    }
    Bytes b = bank(true, true), both = sequence(true);
    RR3DOSong *song = rr95_3do_load_memory(b.data, (uint32_t)b.size, both.data, (uint32_t)both.size);
    CHECK(song != NULL); rr95_3do_free(song);
    for (size_t cut = 0; cut < b.size; ++cut) {
        song = rr95_3do_load_memory(b.data, (uint32_t)cut, s.data, (uint32_t)s.size);
        CHECK(song == NULL); rr95_3do_free(song);
    }
    for (size_t cut = 0; cut < s.size; ++cut) {
        song = rr95_3do_load_memory(b.data, (uint32_t)b.size, s.data, (uint32_t)cut);
        CHECK(song == NULL); rr95_3do_free(song);
    }
    const char *tags[] = {"COMM", "SPSR", "SSND"};
    for (unsigned i = 0; i < 3; ++i) {
        Bytes bad = b; size_t at = locate(&bad, tags[i]);
        bad.data[at] = 0xff;
        song = rr95_3do_load_memory(bad.data, (uint32_t)bad.size, s.data, (uint32_t)s.size);
        CHECK(song == NULL); rr95_3do_free(song);
    }
    Bytes bad = s; size_t at = locate(&bad, "TDat"); bad.data[at + 1] = 0x91;
    CHECK(rr95_3do_load_memory(b.data, (uint32_t)b.size, bad.data, (uint32_t)bad.size) == NULL);
    bad = s; at = locate(&bad, "TDat"); memset(bad.data + at, 0xff, 4);
    CHECK(rr95_3do_load_memory(b.data, (uint32_t)b.size, bad.data, (uint32_t)bad.size) == NULL);
    bad = s; at = locate(&bad, "GInf"); memset(bad.data + at, 0, 4); bad.data[at + 3] = 1;
    at = locate(&bad, "TDat"); bad.data[at + 9] = 127;
    song = rr95_3do_load_memory(b.data, (uint32_t)b.size, bad.data, (uint32_t)bad.size);
    CHECK(song != NULL); rr95_3do_free(song);
    Bytes oversized = b;
    memset(oversized.data + 4, 0xff, 4);
    CHECK(rr95_3do_load_memory(oversized.data, (uint32_t)oversized.size, s.data, (uint32_t)s.size) == NULL);
    uint32_t random = 0x12345678;
    for (int trial = 0; trial < 1000; ++trial) {
        Bytes mutated = b;
        random = random * 1664525u + 1013904223u;
        mutated.data[random % mutated.size] ^= (uint8_t)(random >> 24);
        song = rr95_3do_load_memory(mutated.data, (uint32_t)mutated.size, s.data, (uint32_t)s.size);
        if (song) {
            int16_t samples[1024];
            rr95_3do_render(song, samples, 512);
            rr95_3do_free(song);
        }
    }
    int16_t silence[10]; memset(silence, 1, sizeof silence);
    rr95_3do_render(NULL, silence, 5);
    for (int i = 0; i < 10; ++i) CHECK(silence[i] == 0);
}
static CRITICAL_SECTION mixer_lock;
static volatile LONG mixing, mixed_blocks;
static void lock_audio(void *user) { EnterCriticalSection(user); }
static void unlock_audio(void *user) { LeaveCriticalSection(user); }
static DWORD WINAPI mix_worker(void *user)
{
    (void)user;
    float stereo[1024];
    while (InterlockedCompareExchange(&mixing, 0, 0)) {
        rr_mixer_mix(mixer, stereo, 512);
        InterlockedIncrement(&mixed_blocks);
    }
    return 0;
}

static float peak(const float *audio, int frames)
{
    float result = 0;
    for (int i = 0; i < frames * 2; ++i) if (fabsf(audio[i]) > result) result = fabsf(audio[i]);
    return result;
}
static void lead_in_tests(void)
{
    /* At 44.1 kHz, 583 ms puts the first sound sample at frame 25711. */
    const uint32_t offset = 25711, at = RR_RACE_AUDIO_RATE * 2300 / 1000, tail = 211;
    int16_t *cue = malloc((at + tail) * 2 * sizeof *cue);
    CHECK(cue != NULL);
    if (!cue) return;
    for (uint32_t i = 0; i < (at + tail) * 2; ++i) cue[i] = 2048;
    float expected[1024], actual[1024];
    CHECK(play_track(RR_RACE_MUSIC_3DO, 0));
    mix(expected, 512);
    g_aMixerRows[3][4] = 100;
    CHECK(!rr95_race_music_lead_in(cue, at - 1, RR_CD_SOUND_AT_MS, RR_CD_MUSIC_MS));
    CHECK(rr95_race_music_lead_in(cue, at + tail, RR_CD_SOUND_AT_MS, RR_CD_MUSIC_MS));
    CHECK(play_track(RR_RACE_MUSIC_3DO, 0));
    mix(actual, 512);
    CHECK(peak(actual, 512) == 0 && rr95_race_music_pause());
    int paused_at = rr95_race_music_lead_ms();
    mix(actual, 512);
    CHECK(peak(actual, 512) == 0 && rr95_race_music_lead_ms() == paused_at);
    CHECK(rr95_race_music_resume());
    uint32_t before = offset + at - 31;
    for (uint32_t cursor = 512; cursor < before;) {
        uint32_t n = before - cursor < 512 ? before - cursor : 512;
        mix(actual, n);
        for (uint32_t i = 0; i < n; ++i) {
            float sound = cursor + i < offset ? 0.0f : 0.0625f;
            CHECK(actual[2*i] == sound && actual[2*i+1] == sound);
        }
        cursor += n;
    }
    RRMusicClock clock;
    CHECK(rr95_race_music_now(NULL, NULL, NULL, &clock) && clock.elapsed_ms == 0 && !clock.ended);
    CHECK(rr95_race_music_lead_ms() == 2882 && rr95_race_music_pause());
    mix(actual, 512);
    CHECK(peak(actual, 512) == 0 && rr95_race_music_lead_ms() == 2882);
    CHECK(rr95_race_music_resume());
    mix(actual, 512);
    for (uint32_t i = 0; i < 512; ++i) for (int c = 0; c < 2; ++c) {
        float music = i < 31 ? 0 : expected[2*(i-31) + c];
        CHECK(actual[i*2+c] == music + (i < 31 + tail ? 0.0625f : 0));
    }
    CHECK(rr95_race_music_lead_ms() == -1);
    g_aMixerRows[3][5] = 1;
    CHECK(rr95_race_music_lead_in(cue, at + tail, 0, 2300));
    mix(actual, 512);
    CHECK(peak(actual, 512) == 0 && rr95_race_music_lead_ms() > 0);
    g_aMixerRows[3][5] = 0;
    CHECK(rr95_race_music_lead_in(cue, at + tail, RR_CD_SOUND_AT_MS, RR_CD_MUSIC_MS));
    CHECK(rr95_race_music_lead_ms() == 0);
    mix(actual, 512);
    CHECK(peak(actual, 512) == 0);
    rr95_race_music_cancel_lead();
    mix(actual, 512);
    CHECK(peak(actual, 512) == 0 && rr95_race_music_lead_ms() == -1);
    free(cue);
}

static void feature_tests(const char *folder)
{
    _mkdir(folder);
    char path[MAX_PATH], music[MAX_PATH], ini[MAX_PATH];
    snprintf(path, sizeof path, "%s/rr95data", folder); _mkdir(path);
    snprintf(path, sizeof path, "%s/rr95data/3DO", folder); _mkdir(path);
    snprintf(music, sizeof music, "%s/rr95data/3DO/MUSIC", folder); _mkdir(music);
    snprintf(ini, sizeof ini, "%s/settings.ini", folder); remove(ini);
    const char *names[] = {"City", "Highway", "Medley", "Napa", "Canyon"};
    Bytes b = bank(true, true), s = sequence(false);
    for (int i = 0; i < 5; ++i) {
        snprintf(path, sizeof path, "%s/rr95data/3DO/MUSIC/%s.SCON", folder, names[i]); remove(path);
        snprintf(path, sizeof path, "%s/rr95data/3DO/MUSIC/%s.eams", folder, names[i]); remove(path);
    }
    RRSettings *store = NULL; CHECK(rr_settings_open(ini, &store) == RR_OK);
    CHECK(rr95_race_music_startup(store, folder));
    CHECK(rr95_race_music_enabled() && rr95_race_music_choice() == 0);
    CHECK(!rr95_race_music_start(0) && !rr95_race_music_available());
    CHECK(!rr95_race_music_select(1) && rr95_race_music_choice() == 0);
    for (int i = 0; i < 5; ++i) {
        snprintf(path, sizeof path, "%s/rr95data/3DO/MUSIC/%s.SCON", folder, names[i]); write_bytes(path, b.data, b.size);
        CHECK(!rr95_race_music_available());
        snprintf(path, sizeof path, "%s/rr95data/3DO/MUSIC/%s.eams", folder, names[i]); write_bytes(path, s.data, s.size);
        CHECK(rr95_race_music_available() == (i == 4));
    }
    CHECK(rr95_race_music_select(1) && rr95_race_music_choice() == 1);
    CHECK(!rr95_race_music_select(-1) && !rr95_race_music_select(2) && !rr95_race_music_select(RR_RACE_MUSIC_COUNT));
    HANDLE locked = CreateFileA(ini, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(locked != INVALID_HANDLE_VALUE);
    CHECK(!rr95_race_music_select(0) && rr95_race_music_choice() == 1);
    if (locked != INVALID_HANDLE_VALUE) CloseHandle(locked);
    rr95_race_music_shutdown();
    CHECK(rr95_race_music_startup(store, folder) && rr95_race_music_choice() == 1);
    for (int i = 0; i < 5; ++i) {
        snprintf(path, sizeof path, "%s/rr95data/3DO/MUSIC/%s.SCON", folder, names[i]); remove(path);
        snprintf(path, sizeof path, "%s/rr95data/3DO/MUSIC/%s.eams", folder, names[i]); remove(path);
        CHECK(!rr95_race_music_start(i) && !rr95_race_music_available());
        int fallback_loads = midi_loads;
        CHECK(HandleMusicPlayback(NULL, i) == 0 && midi_loads == fallback_loads + 1);
        CHECK(rr95_race_music_choice() == 1 && !rr95_race_music_select(1));
        snprintf(path, sizeof path, "%s/rr95data/3DO/MUSIC/%s.SCON", folder, names[i]); write_bytes(path, b.data, b.size);
        CHECK(!rr95_race_music_start(i) && !rr95_race_music_available());
        snprintf(path, sizeof path, "%s/rr95data/3DO/MUSIC/%s.eams", folder, names[i]); write_bytes(path, s.data, s.size);
        CHECK(rr95_race_music_available());
        int loads = midi_loads;
        CHECK(HandleMusicPlayback(NULL, i) == 0 && midi_loads == loads);
        float audio[1024]; mix(audio, 512); CHECK(peak(audio, 512) > 0);
    }
    snprintf(path, sizeof path, "%s/rr95data/3DO/MUSIC/Canyon.eams", folder); remove(path);
    CHECK(!rr95_race_music_available() && !rr95_race_music_start(4));
    {
        int now_source = -1, now_song = -1, song = -1;
        uint32_t position = 0;
        rr95_race_music_pick_up(RR_RACE_MUSIC_3DO, 2, 20);
        CHECK(!rr95_race_music_start(1) && !rr95_race_music_midi_pick_up(&song, &position));
        CHECK(rr95_race_music_now(&now_source, &now_song, NULL, NULL) && now_source == RR_RACE_MUSIC_PC_MIDI && now_song == 1);
    }
    int fallback_loads = midi_loads;
    CHECK(HandleMusicPlayback(NULL, 0) == 0 && midi_loads == fallback_loads + 1);
    rr95_race_music_shutdown();
    CHECK(rr95_race_music_startup(store, folder) && rr95_race_music_choice() == 1);
    CHECK(!rr95_race_music_available() && !rr95_race_music_start(4));
    write_bytes(path, s.data, s.size);
    CHECK(rr95_race_music_available() && rr95_race_music_start(4));
    CHECK(!rr95_race_music_start(5) && !rr95_race_music_start(-1));
    for (int course = 0; course < 5; ++course) {
        int now_source = -1, now_song = -1;
        CHECK(play_track(RR_RACE_MUSIC_3DO, course));
        CHECK(rr95_race_music_now(&now_source, &now_song, NULL, NULL) && now_source == RR_RACE_MUSIC_3DO && now_song == course);
    }
    {
        int now_source = -1, now_song = -1;
        CHECK(!rr95_race_music_start(5));
        CHECK(rr95_race_music_now(&now_source, &now_song, NULL, NULL) && now_source == RR_RACE_MUSIC_PC_MIDI && now_song == 5);
    }
    {
        float played[1024], resumed[1024];
        RRMusicClock clock;
        int now_source = -1, now_song = -1, song = -1;
        uint32_t position = 0;
        CHECK(rr95_race_music_start(2));
        mix(played, 441); mix(played, 441);
        mix(played, 256);
        rr95_race_music_pick_up(RR_RACE_MUSIC_3DO, 2, 20);
        CHECK(rr95_race_music_start(0) && rr95_race_music_course() == 0);
        CHECK(rr95_race_music_now(&now_source, &now_song, NULL, &clock) && now_source == RR_RACE_MUSIC_3DO &&
              now_song == 2 && clock.elapsed_ms == 20);
        mix(resumed, 256);
        CHECK(!memcmp(played, resumed, sizeof(float) * 512));
        CHECK(!rr95_race_music_midi_pick_up(&song, &position));
        CHECK(rr95_race_music_start(1));
        CHECK(rr95_race_music_now(&now_source, &now_song, NULL, &clock) && now_song == 1 && clock.elapsed_ms == 0);
        const int saves[][3] = {{RR_RACE_MUSIC_3DO, 5, 20}, {RR_RACE_MUSIC_3DO, -1, 20}, {RR_RACE_MUSIC_BAND, 2, 20},
                                {RR_RACE_MUSIC_PS1, 2, 20}, {RR_RACE_MUSIC_PC_MIDI, 2, 20}, {RR_RACE_MUSIC_3DO, 2, 999999}};
        for (int i = 0; i < 6; ++i) {
            rr95_race_music_pick_up(saves[i][0], saves[i][1], (uint32_t)saves[i][2]);
            CHECK(rr95_race_music_start(3));
            CHECK(rr95_race_music_now(&now_source, &now_song, NULL, &clock) && now_source == RR_RACE_MUSIC_3DO &&
                  now_song == (i == 5 ? 2 : 3) && clock.elapsed_ms == 0);
            CHECK(!rr95_race_music_midi_pick_up(&song, &position));
        }
    }
    lead_in_tests();
    float audio[1024], expected[1024];
    CHECK(rr95_race_music_start(0)); rr_mixer_mix(mixer, audio, 256); rr_mixer_mix(mixer, expected, 256);
    CHECK(rr95_race_music_start(0)); rr_mixer_mix(mixer, audio, 256);
    CHECK(rr95_race_music_pause()); mix(audio, 512); CHECK(peak(audio, 512) == 0);
    CHECK(rr95_race_music_resume()); rr_mixer_mix(mixer, audio, 256);
    CHECK(!memcmp(expected, audio, sizeof(float) * 512));
    /* The CD uses decoded playback position, not wall time spent on pause. */
    RRMusicClock clock;
    CHECK(rr95_race_music_now(NULL, NULL, NULL, &clock) && clock.elapsed_ms == 512 * 1000 / 44100 && !clock.ended);
    CHECK(rr95_race_music_pause()); mix(audio, 512);
    CHECK(rr95_race_music_now(NULL, NULL, NULL, &clock) && clock.elapsed_ms == 512 * 1000 / 44100 && !clock.ended);
    CHECK(rr95_race_music_resume());
    for (int i = 0; i < 5; ++i) mix(audio, 512);
    CHECK(rr95_race_music_now(NULL, NULL, NULL, &clock) && clock.ended);
    CHECK(rr95_race_music_now(NULL, NULL, NULL, &clock) && !clock.ended);
    rr95_race_music_fade();
    for (int i = 0; i < 52; ++i) mix(audio, 512);
    mix(audio, 512); CHECK(peak(audio, 512) == 0);
    CHECK(!rr95_race_music_resume());
    CHECK(rr95_race_music_start(0)); rr95_race_music_pause(); rr95_race_music_fade();
    CHECK(!rr95_race_music_resume());
    for (int row = 0; row <= 4; row += 4) {
        g_aMixerRows[row][5] = 1; CHECK(rr95_race_music_start(0));
        mix(audio, 512); CHECK(peak(audio, 512) == 0); g_aMixerRows[row][5] = 0;
    }
    g_aMixerRows[4][4] = 0; CHECK(rr95_race_music_start(0));
    mix(audio, 512); CHECK(peak(audio, 512) == 0); g_aMixerRows[4][4] = 80;
    rr95_race_music_stop(); CHECK(!rr95_race_music_resume());
    int loads = midi_loads;
    strcpy((char *)g_abLocalPlayer + PLAYER_NAME, "bozo");
    CHECK(HandleMusicPlayback(NULL, 0) == 0 && midi_loads == loads + 1);
    g_abLocalPlayer[PLAYER_NAME] = 0;
    CHECK(HandleMusicPlayback(NULL, 0) == 0 && midi_loads == loads + 1);
    CHECK(rr95_race_music_pause()); mix(audio, 512); CHECK(peak(audio, 512) == 0);
    CHECK(rr95_race_music_resume()); mix(audio, 512); CHECK(peak(audio, 512) > 0);
    ShutdownMidiMusic(); mix(audio, 512); CHECK(peak(audio, 512) == 0);
    CHECK(rr95_race_music_select(0));
    CHECK(HandleMusicPlayback(NULL, 0) == 0 && midi_loads == loads + 2);
    {
        int now_source = -1, now_song = -1, song = -1;
        uint32_t position = 0;
        rr95_race_music_pick_up(RR_RACE_MUSIC_PC_MIDI, 5, 61500);
        CHECK(!rr95_race_music_start(2) && rr95_race_music_course() == 2);
        CHECK(rr95_race_music_now(&now_source, &now_song, NULL, NULL) && now_source == RR_RACE_MUSIC_PC_MIDI && now_song == 5);
        CHECK(rr95_race_music_midi_pick_up(&song, &position) && song == 5 && position == 61500);
        CHECK(!rr95_race_music_midi_pick_up(&song, &position));
        rr95_race_music_pick_up(RR_RACE_MUSIC_PC_MIDI, 6, 100);
        CHECK(!rr95_race_music_start(2) && !rr95_race_music_midi_pick_up(&song, &position));
        rr95_race_music_pick_up(RR_RACE_MUSIC_3DO, 1, 100);
        CHECK(!rr95_race_music_start(2) && !rr95_race_music_midi_pick_up(&song, &position));
        CHECK(rr95_race_music_now(&now_source, &now_song, NULL, NULL) && now_song == 2);
    }
    MidiState state = {0};
    g_pMidiSong = calloc(1, sizeof *g_pMidiSong); CHECK(g_pMidiSong != NULL);
    g_pMidiSong->pState = &state;
    PauseMidiStream(); CHECK(midi_pauses == 1 && !g_pMidiSong->bPlaying);
    ResumeMidiStream(); CHECK(midi_resumes == 1 && g_pMidiSong->bPlaying);
    ShutdownMidiMusic(); CHECK(g_pMidiSong == NULL);
    CHECK(rr95_race_music_select(1));
    InterlockedExchange(&mixing, 1);
    HANDLE thread = CreateThread(NULL, 0, mix_worker, NULL, 0, NULL);
    CHECK(thread != NULL);
    for (int i = 0; i < 30; ++i) {
        CHECK(rr95_race_music_start(i % 5));
        Sleep(1);
        rr95_race_music_pause(); rr95_race_music_resume(); rr95_race_music_stop();
    }
    rr95_race_music_shutdown();
    InterlockedExchange(&mixing, 0);
    if (thread) { CHECK(WaitForSingleObject(thread, 5000) == WAIT_OBJECT_0); CloseHandle(thread); }
    CHECK(mixed_blocks > 0);
    RRSettingsKey *key = NULL; uint8_t off = 0;
    CHECK(rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) == RR_OK);
    CHECK(rr_settings_set(key, "RR95RaceMusic", RR_SETTING_BINARY, &off, 1) == RR_OK);
    rr_settings_close_key(key);
    CHECK(rr95_race_music_startup(store, folder));
    CHECK(!rr95_race_music_enabled() && !rr95_race_music_available() && rr95_race_music_choice() == 1);
    CHECK(!rr95_race_music_start(0) && !rr95_race_music_select(0));
    rr95_race_music_shutdown(); CHECK(rr_settings_close(store) == RR_OK);
}
static void write_wave(const char *path, uint32_t frames, uint8_t level)
{
    static uint8_t bytes[44 + 8192];
    uint32_t data = frames * 2;
    memcpy(bytes, "RIFF", 4);
    uint32_t values[] = {36 + data, 16, 0x00020001, 22050, 44100, 0x00080002, data};
    memcpy(bytes + 4, &values[0], 4);
    memcpy(bytes + 8, "WAVEfmt ", 8);
    memcpy(bytes + 16, &values[1], 4);
    memcpy(bytes + 20, &values[2], 4);
    memcpy(bytes + 24, &values[3], 4);
    memcpy(bytes + 28, &values[4], 4);
    memcpy(bytes + 32, &values[5], 4);
    memcpy(bytes + 36, "data", 4);
    memcpy(bytes + 40, &values[6], 4);
    memset(bytes + 44, level, data);
    write_bytes(path, bytes, 44 + data);
}

static void band_tests(const char *folder)
{
    bool all[14], one[14] = {false}, none[14] = {false};
    for (int i = 0; i < 14; ++i) all[i] = true;
    one[5] = true;
    uint32_t seed = 12345;
    int previous = -1, repeats = 0, seen[14] = {0};
    for (int i = 0; i < 2000; ++i) {
        int pick = rr95_band_song_pick(previous, all, 14, &seed);
        CHECK(pick >= 0 && pick < 14);
        if (pick < 0 || pick >= 14) break;
        repeats += pick == previous;
        ++seen[pick];
        previous = pick;
    }
    CHECK(repeats == 0);
    for (int i = 0; i < 14; ++i) CHECK(seen[i] > 80);
    CHECK(rr95_band_song_pick(5, one, 14, &seed) == 5 && rr95_band_song_pick(-1, none, 14, &seed) == -1);
    printf("band songs: 2000 picks, %d immediate repeats, fewest picks of one song %d\n", repeats,
           seen[0] < seen[13] ? seen[0] : seen[13]);

    char path[MAX_PATH * 2], ini[MAX_PATH], game[MAX_PATH];
    snprintf(game, sizeof game, "%s/band", folder); _mkdir(game);
    snprintf(path, sizeof path, "%s/Audio", game); _mkdir(path);
    snprintf(path, sizeof path, "%s/Audio/Music", game); _mkdir(path);
    const char *names[] = {"HB_Trip", "MM_Dino", "T_Auto"};
    for (int i = 0; i < 3; ++i) {
        snprintf(path, sizeof path, "%s/Audio/Music/%s.RRA", game, names[i]);
        remove(path);
    }
    snprintf(ini, sizeof ini, "%s/band.ini", folder); remove(ini);
    RRSettings *store = NULL; CHECK(rr_settings_open(ini, &store) == RR_OK);
    CHECK(rr95_race_music_startup(store, folder) && rr95_race_music_choice() == 0);
    rr95_race_music_game_folder(game);
    CHECK(!rr95_band_songs_available() && !rr95_race_music_select(2) && rr95_race_music_choice() == 0);
    for (int i = 0; i < 3; ++i) {
        snprintf(path, sizeof path, "%s/Audio/Music/%s.RRA", game, names[i]);
        write_wave(path, 1102, 200);
    }
    CHECK(rr95_band_songs_available() && rr95_race_music_select(2) && rr95_race_music_choice() == 2);
    CHECK(!rr95_race_music_select(RR_RACE_MUSIC_COUNT) && rr95_race_music_choice() == 2);
    rr95_race_music_shutdown();
    CHECK(rr95_race_music_startup(store, folder) && rr95_race_music_choice() == 2);
    rr95_race_music_game_folder(game);

    float audio[1024];
    CHECK(rr95_race_music_start(0));
    mix(audio, 512); CHECK(peak(audio, 512) > 0.1f);
    CHECK(rr95_race_music_pause()); mix(audio, 512); CHECK(peak(audio, 512) == 0);
    CHECK(rr95_race_music_resume()); mix(audio, 512); CHECK(peak(audio, 512) > 0.1f);
    int loud = 0, quiet = 0;
    for (int block = 0; block < 60; ++block) {
        Sleep(12); /* Match a 512-frame callback's real-time cadence for disk preloading. */
        mix(audio, 512);
        if (peak(audio, 512) > 0.1f) ++loud;
        else ++quiet;
    }
    CHECK(loud >= 55);
    printf("band songs: 60 blocks of 512 frames over 3 songs of 2204 output frames, %d with music, %d silent\n", loud, quiet);
    rr95_race_music_stop(); mix(audio, 512); CHECK(peak(audio, 512) == 0);
    CHECK(!rr95_race_music_resume());

    int now_source = 0, now_song = 0;
    uint32_t serial = 0, before = 0;
    CHECK(rr95_race_music_now(&now_source, &now_song, &before, NULL) && now_source == -1 && now_song == -1);
    bool present[RR95_BAND_SONG_COUNT];
    CHECK(rr95_band_songs_present(RR_RACE_MUSIC_BAND, present, RR95_BAND_SONG_COUNT) == 3);
    CHECK(present[0] && present[2] && present[13] && !present[1] && !present[12]);
    CHECK(!strcmp(rr95_band_song_file(13), "T_Auto") && !rr95_band_song_file(14) && !rr95_band_song_file(-1));
    /* Let the worker prequeue a different track, then change order while the first still plays. */
    CHECK(play_track(RR_RACE_MUSIC_BAND, 0));
    Sleep(50);
    rr95_race_music_order(RR_MUSIC_NORMAL, true);
    Sleep(50);
    rr95_race_music_now(NULL, NULL, &before, NULL);
    for (int block = 0; block < 5; ++block) mix(audio, 512);
    CHECK(rr95_race_music_now(NULL, &now_song, &serial, NULL) && serial != before && now_song == 0);
    rr95_race_music_order(RR_MUSIC_NORMAL, false);
    Sleep(50);
    for (int block = 0; block < 4; ++block) mix(audio, 512);
    CHECK(rr95_race_music_now(NULL, &now_song, NULL, NULL) && now_song == 2);
    rr95_race_music_order(RR_MUSIC_SHUFFLE_ALL, false);
    for (int block = 0; block < 5; ++block) mix(audio, 512);
    RRMusicClock boundary;
    CHECK(rr95_race_music_now(NULL, &now_song, NULL, &boundary) && now_song == 2 && boundary.ended);
    CHECK(rr95_race_music_now(NULL, NULL, NULL, &boundary) && !boundary.ended);
    CHECK(play_track(RR_RACE_MUSIC_BAND, 13));
    Sleep(50); mix(audio, 64);
    CHECK(rr95_race_music_now(NULL, &now_song, NULL, NULL) && now_song == 13);
    rr95_race_music_order(RR_MUSIC_NORMAL, false);
    rr95_race_music_stop();
    for (int want = 0; want < 3; ++want) {
        int index = want == 0 ? 0 : want == 1 ? 2 : 13;
        CHECK(play_track(RR_RACE_MUSIC_BAND, index));
        for (int wait = 0; wait < 200; ++wait) {
            CHECK(rr95_race_music_now(&now_source, &now_song, &serial, NULL));
            if (now_song == index && serial != before) break;
            Sleep(2);
            mix(audio, 64);
        }
        CHECK(now_source == RR_RACE_MUSIC_BAND && now_song == index && serial != before);
        before = serial;
        mix(audio, 512); CHECK(peak(audio, 512) > 0.1f);
    }
    CHECK(play_track(RR_RACE_MUSIC_BAND, 1));
    for (int wait = 0; wait < 200; ++wait) {
        CHECK(rr95_race_music_now(&now_source, &now_song, &serial, NULL));
        if (serial != before) break;
        Sleep(2);
        mix(audio, 64);
    }
    CHECK(serial != before && now_song != 1 && now_song >= 0 && present[now_song]);
    rr95_race_music_stop();
    CHECK(rr95_race_music_now(&now_source, &now_song, &serial, NULL) && now_source == -1);
    mix(audio, 512); CHECK(peak(audio, 512) == 0);
    {
        RRMusicClock clock;
        rr95_race_music_pick_up(RR_RACE_MUSIC_BAND, 13, 20);
        CHECK(rr95_race_music_start(0));
        CHECK(rr95_race_music_now(&now_source, &now_song, NULL, &clock) && now_source == RR_RACE_MUSIC_BAND &&
              now_song == 13 && clock.elapsed_ms == 20);
        mix(audio, 512); CHECK(peak(audio, 512) > 0.1f);
        CHECK(rr95_race_music_now(NULL, &now_song, NULL, &clock) && now_song == 13 && clock.elapsed_ms == 31);
        rr95_race_music_pick_up(RR_RACE_MUSIC_BAND, 2, 60);
        CHECK(rr95_race_music_start(0));
        CHECK(rr95_race_music_now(NULL, &now_song, NULL, &clock) && now_song == 2 && clock.elapsed_ms == 0);
        for (int i = 0; i < 8; ++i) {
            rr95_race_music_pick_up(i < 4 ? RR_RACE_MUSIC_BAND : RR_RACE_MUSIC_3DO, i < 4 ? 1 : 2, 20);
            CHECK(rr95_race_music_start(0));
            CHECK(rr95_race_music_now(&now_source, &now_song, NULL, &clock) && now_source == RR_RACE_MUSIC_BAND &&
                  now_song >= 0 && present[now_song] && clock.elapsed_ms == 0);
        }
        rr95_race_music_stop();
    }
    CHECK(rr95_race_music_start(3) && rr95_race_music_course() == 3);
    rr95_race_music_note_midi(4);
    CHECK(rr95_race_music_now(&now_source, &now_song, &serial, NULL) && now_source == RR_RACE_MUSIC_PC_MIDI && now_song == 4);
    rr95_race_music_stop();

    CHECK(rr95_race_music_start(1));
    rr95_race_music_fade();
    for (int block = 0; block < 60; ++block) mix(audio, 512);
    CHECK(peak(audio, 512) == 0);
    g_aMixerRows[4][5] = 1;
    CHECK(rr95_race_music_start(0)); mix(audio, 512); CHECK(peak(audio, 512) == 0);
    g_aMixerRows[4][5] = 0;
    g_aMixerRows[4][4] = 40;
    CHECK(rr95_race_music_start(0)); mix(audio, 512);
    float half = peak(audio, 512);
    g_aMixerRows[4][4] = 80;
    CHECK(rr95_race_music_start(0)); mix(audio, 512);
    CHECK(half > 0 && peak(audio, 512) > half * 1.5f);
    rr95_race_music_shutdown(); /* Join the preload worker before removing its fixtures. */
    for (int i = 0; i < 3; ++i) {
        snprintf(path, sizeof path, "%s/Audio/Music/%s.RRA", game, names[i]);
        CHECK(!remove(path));
    }
    char good[MAX_PATH * 2], broken[MAX_PATH * 2];
    snprintf(good, sizeof good, "%s/Audio/Music/HB_Trip.RRA", game);
    snprintf(broken, sizeof broken, "%s/Audio/Music/MM_Dino.RRA", game);
    write_wave(good, 1102, 200);
    write_bytes(broken, (const uint8_t *)"not a wave file", 15);
    for (int race = 0; race < 4; ++race) {
        CHECK(rr95_race_music_startup(store, folder));
        rr95_race_music_game_folder(game);
        CHECK(rr95_race_music_start(0));
        int heard = 0;
        for (int block = 0; block < 60; ++block) {
            Sleep(12);
            mix(audio, 512);
            heard += peak(audio, 512) > 0.1f;
        }
        CHECK(heard >= 50);
        if (!race) printf("band songs: one of two unreadable, %d of 60 blocks with music\n", heard);
        rr95_race_music_shutdown();
    }
    CHECK(!remove(good) && !remove(broken));
    CHECK(rr95_race_music_startup(store, folder));
    rr95_race_music_game_folder(game);
    CHECK(!rr95_race_music_start(0));
    /* A 16-bit HQ song works without any original band files. */
    hq_frames = 44100;
    mix_thread = GetCurrentThreadId();
    {
        hq_enabled = true;
        CHECK(rr95_band_songs_available() && rr95_race_music_start(0));
        mix(audio, 512); CHECK(peak(audio, 512) > 0.1f);
        CHECK(rr95_race_music_pause()); mix(audio, 512); CHECK(!peak(audio, 512));
        CHECK(rr95_race_music_resume()); mix(audio, 512); CHECK(peak(audio, 512) > 0.1f);
        rr95_race_music_fade();
        for (int i = 0; i < 60; ++i) mix(audio, 512);
        CHECK(!peak(audio, 512));
        CHECK(rr95_race_music_select(0) && !rr95_race_music_start(0));
        CHECK(hq_enabled && rr95_race_music_select(2));
        hq_bad = true; CHECK(!rr95_race_music_start(0)); hq_bad = false;
        hq_enabled = false;
        CHECK(!rr95_band_songs_available() && !rr95_race_music_start(0) && rr95_race_music_choice() == 2);
        hq_enabled = true;
        for (int rate = 0; rate < 2; ++rate) {
            hq_rate = rate ? 96000 : 44100;
            hq_frames = hq_rate * 4;
            CHECK(rr95_race_music_start(0));
            LONG before_reads = read_calls;
            largest_worker_read = 0;
            int silent = 0;
            for (int i = 0; i < 1200; ++i) {
                mix(audio, 512);
                if (peak(audio, 512) == 0) { ++silent; Sleep(1); }
                if (!(i % 16)) Sleep(1);
            }
            CHECK(read_calls > before_reads + 30 && silent < 100);
            CHECK(largest_worker_read > 0 && largest_worker_read <= 4096);
            rr95_race_music_shutdown();
            CHECK(stream_count == 0);
            CHECK(rr95_race_music_startup(store, folder));
            rr95_race_music_game_folder(game);
        }
        hq_rate = 44100;
        hq_frames = 44100 * 4;
        {
            RRMusicClock clock;
            int song = -1;
            rr95_race_music_pick_up(RR_RACE_MUSIC_BAND, 0, 3000);
            CHECK(rr95_race_music_start(0));
            CHECK(rr95_race_music_now(NULL, &song, NULL, &clock) && song == 0 && clock.elapsed_ms == 3000);
            mix(audio, 512); CHECK(peak(audio, 512) > 0.1f);
            CHECK(rr95_race_music_now(NULL, NULL, NULL, &clock) && clock.elapsed_ms == 3011);
            rr95_race_music_pick_up(RR_RACE_MUSIC_BAND, 0, 5000);
            CHECK(rr95_race_music_start(0));
            CHECK(rr95_race_music_now(NULL, &song, NULL, &clock) && song == 0 && clock.elapsed_ms == 0);
            mix(audio, 512); CHECK(peak(audio, 512) > 0.1f);
            rr95_race_music_stop();
        }
        /* Cancel an in-flight refill, then restart without freeing its decoder. */
        hq_rate = 44100;
        hq_frames = 44100 * 600;
        slow_refill = true;
        for (int attempt = 0; attempt < 10; ++attempt) {
            CHECK(rr95_race_music_start(0));
            for (int i = 0; i < 80; ++i) mix(audio, 512);
            DWORD deadline = GetTickCount() + 2000;
            while (!refilling && (LONG)(deadline - GetTickCount()) > 0) Sleep(1);
            CHECK(refilling != 0);
            rr95_race_music_stop();
            mix(audio, 512); CHECK(!peak(audio, 512));
        }
        rr95_race_music_shutdown();
        CHECK(stream_count == 0);
        slow_refill = false;
        quiet_edges = true;
        hq_frames = hq_rate = 44100;
        CHECK(rr95_music_silence_startup(store) && rr95_music_silence_enabled());
        CHECK(rr95_race_music_startup(store, folder));
        rr95_race_music_game_folder(game);
        CHECK(play_track(RR_RACE_MUSIC_BAND, 0));
        /* Each 1-second fixture has 250 ms of silence at both ends. Check the
         * cold first song AND its preloaded successor, measured in output frames. */
        for (int i = 0; i < 200; ++i) {
            mix(audio, 64);
            if (peak(audio, 64) > 0.1f) break;
            Sleep(1);
        }
        CHECK(peak(audio, 64) > 0.1f);
        rr95_race_music_now(NULL, NULL, &before, NULL);
        Sleep(40);
        int rendered = 0;
        do {
            mix(audio, 128); rendered += 128;
            rr95_race_music_now(NULL, NULL, &serial, NULL);
        } while (serial == before && rendered < 44100);
        CHECK(serial != before && rendered > 22000 && rendered < 23500);
        int whole = rendered;
        rr95_race_music_shutdown();
        CHECK(rr95_race_music_startup(store, folder));
        rr95_race_music_game_folder(game);
        rr95_race_music_pick_up(RR_RACE_MUSIC_BAND, 0, 400);
        CHECK(rr95_race_music_start(0));
        for (int i = 0; i < 200; ++i) {
            mix(audio, 64);
            if (peak(audio, 64) > 0.1f) break;
            Sleep(1);
        }
        RRMusicClock trimmed;
        CHECK(peak(audio, 64) > 0.1f && rr95_race_music_now(NULL, NULL, &before, &trimmed));
        CHECK(trimmed.elapsed_ms >= 400 && trimmed.elapsed_ms < 410);
        Sleep(40);
        rendered = 0;
        do {
            mix(audio, 128); rendered += 128;
            rr95_race_music_now(NULL, NULL, &serial, NULL);
        } while (serial == before && rendered < 44100);
        /* The whole-song count starts after the 15 ms (662-frame) lead that the trim keeps; a resume lands inside the span. */
        CHECK(serial != before && abs(rendered - (whole + 662 - 17640)) <= 256);
        rr95_race_music_shutdown();
        CHECK(stream_count == 0);
        hq_enabled = quiet_edges = false;
    }
    rr95_race_music_shutdown();
    CHECK(rr_settings_close(store) == RR_OK);
    remove(ini);
}

static unsigned entry_stops;
static void entry_stop_midi(void)
{
    CHECK(GetCurrentThreadId() == mix_thread);
    ++entry_stops;
    rr95_race_music_stop(); /* The real MIDI teardown also stops generated music. */
}

static RRMusicPlay finish_entry(void)
{
    RRMusicPlay result = RR_MUSIC_LOADING;
    for (int i = 0; i < 2000 && result == RR_MUSIC_LOADING; ++i) {
        result = rr95_band_finish_entry(entry_stop_midi);
        if (result == RR_MUSIC_LOADING) Sleep(1);
    }
    return result;
}

static void band_entry_tests(const char *folder)
{
    char game[MAX_PATH], wave[MAX_PATH * 2], ini[MAX_PATH];
    snprintf(game, sizeof game, "%s/band", folder);
    snprintf(wave, sizeof wave, "%s/Audio/Music/MM_Dino.RRA", game);
    snprintf(ini, sizeof ini, "%s/band-entry.ini", folder); remove(ini);
    write_wave(wave, 4096, 200);
    RRSettings *store = NULL;
    CHECK(rr_settings_open(ini, &store) == RR_OK);
    hq_enabled = true; hq_frames = 441000; hq_rate = 44100;
    mix_thread = GetCurrentThreadId();
    CHECK(rr95_race_music_startup(store, folder));
    rr95_race_music_game_folder(game);
    CHECK(rr95_race_music_select(RR_RACE_MUSIC_3DO) && rr95_race_music_start(0));
    int disc = -1, song = -1, want = 0;
    uint32_t before = 0, after = 0;
    CHECK(rr95_race_music_now(NULL, NULL, &before, NULL));
    band_open_started = CreateEvent(NULL, TRUE, FALSE, NULL);
    band_open_gate = CreateEvent(NULL, TRUE, FALSE, NULL);
    CHECK(rr95_race_music_play(RR_RACE_MUSIC_BAND, &want, entry_stop_midi) == RR_MUSIC_LOADING);
    CHECK(WaitForSingleObject(band_open_started, 2000) == WAIT_OBJECT_0 && band_open_thread != mix_thread);
    CHECK(rr95_band_finish_entry(entry_stop_midi) == RR_MUSIC_LOADING && !entry_stops);
    float audio[1024];
    mix(audio, 512);
    CHECK(peak(audio, 512) > 0 && rr95_race_music_now(&disc, NULL, &after, NULL));
    CHECK(disc == RR_RACE_MUSIC_3DO && before == after && rr95_race_music_choice() == RR_RACE_MUSIC_3DO);
    rr95_band_cancel_entry();
    CHECK(rr95_band_finish_entry(entry_stop_midi) == RR_MUSIC_FAILED);
    want = 2;
    CHECK(rr95_race_music_play(RR_RACE_MUSIC_BAND, &want, entry_stop_midi) == RR_MUSIC_LOADING);
    SetEvent(band_open_gate);
    CHECK(finish_entry() == RR_MUSIC_ACCEPTED && entry_stops == 1);
    CHECK(rr95_race_music_now(&disc, &song, NULL, NULL) && disc == RR_RACE_MUSIC_BAND && song == 2);
    mix(audio, 64); CHECK(peak(audio, 64) > 0.1f);
    CHECK(rr95_race_music_choice() == RR_RACE_MUSIC_3DO && rr95_race_music_remember_playing());
    CHECK(rr95_race_music_choice() == RR_RACE_MUSIC_BAND);
    rr95_race_music_shutdown(); CHECK(!stream_count);
    CloseHandle(band_open_gate); CloseHandle(band_open_started);
    band_open_gate = band_open_started = NULL;

    /* An unreadable HQ track falls back to another available original. If no
     * candidate survives, neither playback nor the saved selection changes. */
    hq_bad = true;
    for (int failed = 0; failed < 2; ++failed) {
        if (failed) CHECK(!remove(wave));
        CHECK(rr95_race_music_startup(store, folder));
        rr95_race_music_game_folder(game);
        CHECK(rr95_race_music_select(RR_RACE_MUSIC_3DO) && rr95_race_music_start(0));
        want = 0;
        CHECK(rr95_race_music_play(RR_RACE_MUSIC_BAND, &want, entry_stop_midi) == RR_MUSIC_LOADING);
        CHECK(finish_entry() == (failed ? RR_MUSIC_FAILED : RR_MUSIC_ACCEPTED) && entry_stops == 2);
        CHECK(rr95_race_music_now(&disc, &song, NULL, NULL));
        CHECK(failed ? disc == RR_RACE_MUSIC_3DO : disc == RR_RACE_MUSIC_BAND && song == 2);
        CHECK(rr95_race_music_choice() == RR_RACE_MUSIC_3DO);
        rr95_race_music_shutdown();
    }
    hq_bad = hq_enabled = false;
    CHECK(rr_settings_close(store) == RR_OK); remove(ini);
}

static void ps1_feature_tests(const char *folder)
{
    char path[MAX_PATH], ini[MAX_PATH];
    snprintf(path, sizeof path, "%s/rr95data/PS1", folder); _mkdir(path);
    snprintf(path, sizeof path, "%s/rr95data/PS1/MUSIC", folder); _mkdir(path);
    snprintf(ini, sizeof ini, "%s/ps1.ini", folder); remove(ini);
    const char *names[] = {"CITY", "HIWAY", "MEDLY", "NAPA", "CANYN"};
    PS1Fixture f = ps1_fixture(37, 64, true);
    for (int i = 0; i < 5; ++i) {
        snprintf(path, sizeof path, "%s/rr95data/PS1/MUSIC/%s.SEQ", folder, names[i]); remove(path);
    }
    RRSettings *store = NULL; CHECK(rr_settings_open(ini, &store) == RR_OK);
    CHECK(rr95_race_music_startup(store, folder));
    CHECK(rr95_ps1_music_enabled() && !rr95_ps1_music_available());
    CHECK(!rr95_race_music_select(RR_RACE_MUSIC_PS1));
    snprintf(path, sizeof path, "%s/rr95data/PS1/MUSIC/RACE_V22.VH", folder);
    write_bytes(path, f.header, sizeof f.header);
    snprintf(path, sizeof path, "%s/rr95data/PS1/MUSIC/RACE_V22.VB", folder);
    write_bytes(path, f.body, sizeof f.body);
    for (int i = 0; i < 5; ++i) {
        CHECK(!strcmp(rr95_ps1_music_name(i), names[i]));
        snprintf(path, sizeof path, "%s/rr95data/PS1/MUSIC/%s.SEQ", folder, names[i]);
        PS1Fixture sequence = f; sequence.score[20] = (uint8_t)(60 + i);
        write_bytes(path, sequence.score, sequence.score_bytes);
        CHECK(rr95_ps1_music_available() == (i == 4));
    }
    CHECK(rr95_race_music_select(RR_RACE_MUSIC_PS1));
    HANDLE locked = CreateFileA(ini, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(locked != INVALID_HANDLE_VALUE);
    CHECK(!rr95_race_music_select(0) && rr95_race_music_choice() == RR_RACE_MUSIC_PS1);
    if (locked != INVALID_HANDLE_VALUE) CloseHandle(locked);
    rr95_race_music_shutdown();
    CHECK(rr95_race_music_startup(store, folder) && rr95_race_music_choice() == RR_RACE_MUSIC_PS1);
    float audio[1024], reference[1024];
    for (int course = 0; course < 5; ++course) {
        int loads = midi_loads;
        CHECK(HandleMusicPlayback(NULL, course) == 0 && midi_loads == loads);
        mix(audio, 512); CHECK(peak(audio, 512) > 0);
        mix(reference, 512);
        CHECK(rr95_race_music_start(course)); mix(audio, 512);
        CHECK(rr95_race_music_pause()); mix(audio, 512); CHECK(peak(audio, 512) == 0);
        CHECK(rr95_race_music_resume()); mix(audio, 512); CHECK(!memcmp(audio, reference, sizeof audio));
        ShutdownMidiMusic(); mix(audio, 512); CHECK(peak(audio, 512) == 0);
    }
    {
        RRMusicClock clock;
        int now_source = -1, now_song = -1;
        CHECK(rr95_race_music_start(2));
        mix(reference, 441); mix(reference, 441);
        mix(reference, 256);
        rr95_race_music_pick_up(RR_RACE_MUSIC_PS1, 2, 20);
        CHECK(rr95_race_music_start(4));
        CHECK(rr95_race_music_now(&now_source, &now_song, NULL, &clock) && now_source == RR_RACE_MUSIC_PS1 &&
              now_song == 2 && clock.elapsed_ms == 20);
        mix(audio, 256);
        CHECK(!memcmp(audio, reference, sizeof(float) * 512));
    }
    CHECK(rr95_race_music_start(0));
    rr95_race_music_fade();
    for (int i = 0; i < 53; ++i) mix(audio, 512);
    CHECK(peak(audio, 512) == 0 && !rr95_race_music_resume());
    for (int row = 0; row <= 4; row += 4) {
        g_aMixerRows[row][5] = 1;
        CHECK(rr95_race_music_start(0)); mix(audio, 512); CHECK(peak(audio, 512) == 0);
        g_aMixerRows[row][5] = 0;
    }
    g_aMixerRows[4][4] = 100;
    CHECK(rr95_race_music_start(0)); mix(reference, 512);
    g_aMixerRows[4][4] = 50;
    CHECK(rr95_race_music_start(0)); mix(audio, 512);
    CHECK(peak(audio, 512) > 0 && peak(audio, 512) < peak(reference, 512));
    g_aMixerRows[4][4] = 80;
    CHECK(rr95_race_music_select(RR_RACE_MUSIC_3DO)); CHECK(rr95_race_music_start(0));
    mix(reference, 512);
    CHECK(rr95_race_music_select(RR_RACE_MUSIC_PS1)); CHECK(rr95_race_music_start(0));
    mix(audio, 512); CHECK(memcmp(audio, reference, sizeof audio) != 0);
    snprintf(path, sizeof path, "%s/rr95data/PS1/MUSIC/CITY.SEQ", folder);
    write_bytes(path, "bad", 3);
    /* Load another course first so corrupt data cannot be hidden by the cache. */
    CHECK(rr95_race_music_start(1));
    CHECK(!rr95_race_music_start(0) && rr95_race_music_choice() == RR_RACE_MUSIC_PS1);
    write_bytes(path, f.score, f.score_bytes);
    CHECK(rr95_race_music_start(0));
    snprintf(path, sizeof path, "%s/rr95data/PS1/MUSIC/NAPA.SEQ", folder); remove(path);
    int loads = midi_loads;
    CHECK(HandleMusicPlayback(NULL, 0) == 0 && midi_loads == loads + 1);
    CHECK(rr95_race_music_choice() == RR_RACE_MUSIC_PS1);
    write_bytes(path, f.score, f.score_bytes);
    CHECK(!rr95_race_music_start(5));
    InterlockedExchange(&mixing, 1);
    HANDLE thread = CreateThread(NULL, 0, mix_worker, NULL, 0, NULL);
    CHECK(thread != NULL);
    for (int i = 0; i < 10; ++i) { CHECK(rr95_race_music_start(i % 5)); Sleep(1); }
    rr95_race_music_shutdown();
    InterlockedExchange(&mixing, 0);
    if (thread) { CHECK(WaitForSingleObject(thread, 5000) == WAIT_OBJECT_0); CloseHandle(thread); }
    RRSettingsKey *key = NULL; uint8_t off = 0;
    CHECK(rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) == RR_OK);
    CHECK(rr_settings_set(key, "RR95PS1Music", RR_SETTING_BINARY, &off, 1) == RR_OK);
    rr_settings_close_key(key);
    CHECK(rr95_race_music_startup(store, folder));
    CHECK(!rr95_ps1_music_enabled() && !rr95_race_music_start(0) && rr95_race_music_choice() == RR_RACE_MUSIC_PS1);
    rr95_race_music_shutdown();
    CHECK(rr_settings_close(store) == RR_OK);
    char text[4096] = {0}; FILE *file = fopen(ini, "rb"); CHECK(file != NULL);
    if (file) { fread(text, 1, sizeof text - 1, file); fclose(file); }
    CHECK(strstr(text, "race_music = ps1") && strstr(text, "ps1_music = false"));
}

static int render_file(const char *bank_path, const char *sequence_path, const char *output)
{
    RR3DOSong *song = rr95_3do_load(bank_path, sequence_path);
    if (!song) return 1;
    FILE *file = fopen(output, "wb"); if (!file) { rr95_3do_free(song); return 1; }
    int length = rr95_3do_loop_frames(song); int16_t pcm[514];
    for (int at = 0; at < length;) {
        int count = length - at < 257 ? length - at : 257;
        rr95_3do_render(song, pcm, count); CHECK(fwrite(pcm, 4, (size_t)count, file) == (size_t)count); at += count;
    }
    fclose(file); rr95_3do_free(song); printf("%d frames\n", length); return failures != 0;
}
int main(int argc, char **argv)
{
    if (argc == 5 && !strcmp(argv[1], "--render")) return render_file(argv[2], argv[3], argv[4]);
    InitializeCriticalSection(&mixer_lock);
    RRMixerLock lock = {lock_audio, unlock_audio, &mixer_lock};
    mixer = rr_mixer_create(44100, &lock); CHECK(mixer != NULL);
    g_aMixerRows[0][4] = 100; g_aMixerRows[4][4] = 80;
    synth_tests(); feature_tests(argc > 1 ? argv[1] : "race-music-test");
    band_tests(argc > 1 ? argv[1] : "race-music-test");
    band_entry_tests(argc > 1 ? argv[1] : "race-music-test");
    ps1_feature_tests(argc > 1 ? argv[1] : "race-music-test");
    rr_mixer_destroy(mixer);
    DeleteCriticalSection(&mixer_lock);
    return failures != 0;
}
