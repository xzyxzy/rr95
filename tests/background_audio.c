#include "../src/features/background_audio.h"
#include "../src/features/fast_midi_changes.h"
#include "../src/settings/feature_flags.h"
#include "../src/shim/shim.h"
#include "../src/audio/midi_stream.h"

#include <mmsystem.h>
#include <stdio.h>
#include <string.h>

static int failures;
ShimState g_shim;
static RREvent focus_event;
static bool event_pending;
bool rr95_display_hotkey(const RREvent *event, bool alt) { (void)event; (void)alt; return false; }
void shim_joystick_pump(void) {}
void shim_joystick_event(const RREvent *event) { (void)event; }
void shim_mci_pump(void) {}
void shim_mark_display_dirty(void) {}
void shim_present_if_dirty(void) {}
void shim_trace(const char *format, ...) { (void)format; }
static RRStatus poll(RRPlatform *platform, RREvent *event, bool *has_event)
{
    (void)platform;
    *has_event = event_pending;
    *event = focus_event;
    event_pending = false;
    return RR_OK;
}
static uint64_t ticks(RRPlatform *platform) { (void)platform; return 0; }
static const RRPlatformApi platform_api = {.poll_event = poll, .ticks_ms = ticks};
static void focus(bool focused)
{
    focus_event.type = focused ? RR_EVENT_FOCUS_GAINED : RR_EVENT_FOCUS_LOST;
    event_pending = true;
    shim_pump_platform_events();
}
static CRITICAL_SECTION spy_lock;
static unsigned next_device, closed_devices;
static DWORD open_thread;
static HANDLE open_started, allow_open;
static bool fail_open;
static unsigned silenced[12], programs[12], notes[12];
static uint8_t volumes[12][16];
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
void shim_log(const char *format, ...) { (void)format; }
void shim_not_implemented(const char *function, const char *detail) { (void)function; (void)detail; }
void shim_audio_count_midi_note(void) {}
LONGLONG shim_native_performance_counter(void)
{ LARGE_INTEGER now; QueryPerformanceCounter(&now); return now.QuadPart; }
void *shim_midi_native_open(char *error, size_t capacity)
{
    open_thread = GetCurrentThreadId();
    if (open_started) {
        SetEvent(open_started);
        WaitForSingleObject(allow_open, 5000);
    }
    if (fail_open) { snprintf(error, capacity, "no test mapper"); return NULL; }
    return (void *)(uintptr_t)++next_device;
}
void shim_midi_native_close(void *device) { CHECK(device != NULL); ++closed_devices; }
bool shim_midi_native_discarding(void) { return false; }
void shim_midi_native_send(void *device, uint32_t message)
{
    unsigned id = (unsigned)(uintptr_t)device - 1;
    EnterCriticalSection(&spy_lock);
    if ((message & 0xfff0) == 0x07b0) volumes[id][message & 15] = (uint8_t)(message >> 16);
    if ((message & 0xfffff0) == 0x78b0) ++silenced[id]; /* All Sound Off */
    if ((message & 0xfff0) == 0xc0) ++programs[id];
    if ((message & 0xf0) == 0x90 && (message >> 16 & 0x7f)) ++notes[id];
    LeaveCriticalSection(&spy_lock);
}
static void check_volumes(unsigned device, unsigned value)
{
    EnterCriticalSection(&spy_lock);
    for (unsigned i = 0; i < 16; ++i) CHECK(volumes[device][i] == value);
    LeaveCriticalSection(&spy_lock);
}
static void check_pcm(bool silent)
{
    float pcm[8] = {1, -1, .5f, -.5f, 1, -1, .5f, -.5f};
    rr95_background_audio_mix(pcm, 4);
    CHECK((pcm[0] == 0 && pcm[7] == 0) == silent);
    CHECK(rr95_background_audio_muted() == silent);
}
static HMIDISTRM open_stream(void)
{
    UINT device = MIDI_MAPPER;
    HMIDISTRM stream = NULL;
    CHECK(midiStreamOpen(&stream, &device, 1, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR);
    return stream;
}

static volatile LONG midi_ready;
static HANDLE checked_gate;
static bool gate_open(void)
{
    SetEvent(checked_gate);
    return InterlockedCompareExchange(&midi_ready, 0, 0) != 0;
}

static RRMidiReadiness await_mapper(void)
{
    RRMidiReadiness result;
    uint64_t limit = GetTickCount64() + 5000;
    do {
        result = rr95_fast_midi_prepare();
        if (result != RR_MIDI_OPENING) return result;
        Sleep(1);
    } while (GetTickCount64() < limit);
    return result;
}

int main(int argc, char **argv)
{
    InitializeCriticalSection(&spy_lock);
    g_shim.platform_api = &platform_api;
    g_shim.platform = (RRPlatform *)(uintptr_t)1;
    g_shim.main_thread = GetCurrentThreadId();
    rr95_background_audio_startup();
    check_pcm(false);
    HMIDISTRM first = open_stream();
    check_volumes(0, 100);
    focus(false);
    check_pcm(true);
    check_volumes(0, 0);
    CHECK(midiOutSetVolume((HMIDIOUT)first, 0x80008000) == MMSYSERR_NOERROR);
    check_volumes(0, 0);
    HMIDISTRM second = open_stream();
    check_volumes(1, 0);
    focus(true);
    check_pcm(false);
    check_volumes(0, rr_midi_scale_volume(100, 0x8000));
    check_volumes(1, 100);
    CHECK(midiOutSetVolume((HMIDIOUT)(UINT_PTR)MIDI_MAPPER, 0x80008000) == MMSYSERR_NOERROR);
    check_volumes(1, rr_midi_scale_volume(100, 0x8000));
    CHECK(midiOutSetVolume((HMIDIOUT)-1, 0xffffffff) == MMSYSERR_NOERROR);
#ifdef _WIN64
    CHECK(midiOutSetVolume((HMIDIOUT)(UINT_PTR)0x1ffffffffULL, 0) == MMSYSERR_INVALHANDLE);
#endif
    check_volumes(0, 100);
    check_volumes(1, 100);
    focus(false);
    rr95_background_audio_allow(true);
    check_pcm(false);
    check_volumes(1, 100);
    rr95_background_audio_allow(false);
    check_pcm(true);
    /* Channel changes and completion still advance while output is muted. */
    DWORD event[] = {0, 0, 0x004007b0};
    MIDIHDR header = {0};
    header.lpData = (LPSTR)event;
    header.dwBufferLength = header.dwBytesRecorded = sizeof event;
    CHECK(midiOutPrepareHeader((HMIDIOUT)second, &header, sizeof header) == MMSYSERR_NOERROR);
    CHECK(midiStreamOut(second, &header, sizeof header) == MMSYSERR_NOERROR);
    CHECK(midiStreamRestart(second) == MMSYSERR_NOERROR);
    for (int i = 0; i < 200 && !(header.dwFlags & MHDR_DONE); ++i) Sleep(1);
    CHECK(header.dwFlags & MHDR_DONE);
    check_volumes(1, 0);
    focus(true);
    EnterCriticalSection(&spy_lock);
    CHECK(volumes[1][0] == 64 && volumes[1][1] == 100);
    LeaveCriticalSection(&spy_lock);
    CHECK(midiOutUnprepareHeader((HMIDIOUT)second, &header, sizeof header) == MMSYSERR_NOERROR);
    focus(false);
    check_pcm(true);
    rr95_background_audio_allow(true);
    check_pcm(false);
    rr95_background_audio_startup();
    check_pcm(false);
    focus(false);
    check_pcm(true);
    rr95_background_audio_allow(true);
    check_pcm(false);
    const char *path = argc > 1 ? argv[1] : "background-audio-test.ini";
    remove(path);
    RRSettings *settings = NULL;
    if (rr_settings_open(path, &settings) != RR_OK) return 1;
    CHECK(rr95_fast_midi_startup(settings));
    rr95_fast_midi_begin(first);
    CHECK(midiStreamClose(first) == MMSYSERR_NOERROR && closed_devices == 0);
    first = open_stream();
    rr95_fast_midi_end();
    CHECK(next_device == 2 && closed_devices == 0);
    check_volumes(0, 100);
    /* Leaving MIDI silences all channels but retains the output for a later CD command. */
    rr95_fast_midi_begin(first);
    CHECK(midiStreamClose(second) == MMSYSERR_NOERROR && closed_devices == 1);
    CHECK(midiStreamClose(first) == MMSYSERR_NOERROR && closed_devices == 1);
    rr95_fast_midi_end();
    CHECK(silenced[0] == 32 && programs[0] == 16);
    second = open_stream(); /* Unrelated opens cannot take the parked mapper. */
    CHECK(next_device == 3 && midiStreamClose(second) == MMSYSERR_NOERROR && closed_devices == 2);
    CHECK(rr95_fast_midi_prepare() == RR_MIDI_READY);
    rr95_fast_midi_begin(NULL);
    first = open_stream();
    rr95_fast_midi_end();
    CHECK(next_device == 3 && programs[0] == 32);
    check_volumes(0, 100);
    rr95_fast_midi_begin(first);
    CHECK(midiStreamClose(first) == MMSYSERR_NOERROR);
    rr95_fast_midi_end();
    rr95_fast_midi_release();
    CHECK(closed_devices == 3);

    /* A race starting on Band need not wait for even the very first mapper open. */
    open_started = CreateEvent(NULL, TRUE, FALSE, NULL);
    allow_open = CreateEvent(NULL, TRUE, FALSE, NULL);
    CHECK(rr95_fast_midi_prepare() == RR_MIDI_OPENING);
    CHECK(WaitForSingleObject(open_started, 5000) == WAIT_OBJECT_0 && open_thread != GetCurrentThreadId());
    CHECK(rr95_fast_midi_prepare() == RR_MIDI_OPENING && next_device == 3);
    SetEvent(allow_open);
    CHECK(await_mapper() == RR_MIDI_READY && next_device == 4);
    rr95_fast_midi_begin(NULL);
    first = open_stream();
    rr95_fast_midi_end();
    CHECK(programs[3] == 16 && next_device == 4);
    check_volumes(3, 100);
    CHECK(midiStreamClose(first) == MMSYSERR_NOERROR && closed_devices == 4);
    fail_open = true;
    CHECK(await_mapper() == RR_MIDI_UNAVAILABLE);
    fail_open = false;
    CHECK(await_mapper() == RR_MIDI_READY && next_device == 5);
    rr95_fast_midi_release();
    /* Discarding an unclaimed preparation joins the worker and closes exactly once. */
    ResetEvent(allow_open);
    CHECK(rr95_fast_midi_prepare() == RR_MIDI_OPENING);
    SetEvent(allow_open);
    rr95_fast_midi_release();
    rr95_fast_midi_release();
    CHECK(next_device == 6 && closed_devices == 6);
    CloseHandle(allow_open);
    CloseHandle(open_started);
    open_started = allow_open = NULL;

    CHECK(rr_feature_flag_save(settings, "RR95FastMidiChanges", false) && rr95_fast_midi_startup(settings));
    CHECK(rr95_fast_midi_prepare() == RR_MIDI_READY && next_device == 6);
    first = open_stream();
    rr95_fast_midi_begin(first);
    CHECK(midiStreamClose(first) == MMSYSERR_NOERROR && closed_devices == 7);
    second = open_stream();
    rr95_fast_midi_end();
    CHECK(next_device == 8 && midiStreamClose(second) == MMSYSERR_NOERROR && closed_devices == 8);

    /* Preparing a native CD track must not issue its first event during the drive recording. */
    checked_gate = CreateEvent(NULL, TRUE, FALSE, NULL);
    shim_midi_start_gate(gate_open);
    HMIDISTRM gated = open_stream();
    shim_midi_start_gate(NULL);
    header.dwFlags = 0;
    CHECK(midiOutPrepareHeader((HMIDIOUT)gated, &header, sizeof header) == MMSYSERR_NOERROR);
    CHECK(midiStreamOut(gated, &header, sizeof header) == MMSYSERR_NOERROR);
    CHECK(midiStreamRestart(gated) == MMSYSERR_NOERROR);
    CHECK(WaitForSingleObject(checked_gate, 1000) == WAIT_OBJECT_0 && !(header.dwFlags & MHDR_DONE));
    CHECK(midiStreamPause(gated) == MMSYSERR_NOERROR);
    uint32_t ms = 99, laps = 99;
    for (int i = 0; i < 100 && !shim_midi_clock(gated, &ms, &laps); ++i) Sleep(1);
    CHECK(!ms && !laps);
    InterlockedExchange(&midi_ready, 1);
    CHECK(!(header.dwFlags & MHDR_DONE) && midiStreamRestart(gated) == MMSYSERR_NOERROR);
    for (int i = 0; i < 200 && !(header.dwFlags & MHDR_DONE); ++i) Sleep(1);
    CHECK(header.dwFlags & MHDR_DONE);
    CHECK(midiOutUnprepareHeader((HMIDIOUT)gated, &header, sizeof header) == MMSYSERR_NOERROR);
    CHECK(midiStreamClose(gated) == MMSYSERR_NOERROR);
    CloseHandle(checked_gate);

    /* A stream told to start 1.5 s in plays the program change and tempo but not the earlier notes. */
    const DWORD events[] = {0, 0, 0x0000c0, 0, 0, 0x7f3c90, 192, 0, 0x003c80, 0, 0, 0x7f3e90,
                            192, 0, 0x003e80, 0, 0, 0x7f4090, 96, 0, 0x004080};
    MIDIHDR song = {.lpData = (LPSTR)events, .dwBufferLength = sizeof events, .dwBytesRecorded = sizeof events};
    shim_midi_start_at(1500);
    HMIDISTRM later = open_stream();
    HMIDISTRM plain = open_stream();
    unsigned id = next_device - 2;
    CHECK(midiOutPrepareHeader((HMIDIOUT)later, &song, sizeof song) == MMSYSERR_NOERROR);
    CHECK(midiStreamOut(later, &song, sizeof song) == MMSYSERR_NOERROR);
    CHECK(midiStreamRestart(later) == MMSYSERR_NOERROR);
    ms = 0;
    for (int i = 0; i < 500 && (!shim_midi_clock(later, &ms, &laps) || ms < 1500); ++i) Sleep(1);
    CHECK(ms >= 1500 && ms < 1800 && !laps);
    EnterCriticalSection(&spy_lock);
    CHECK(programs[id] == 1 && notes[id] == 0);
    LeaveCriticalSection(&spy_lock);
    for (int i = 0; i < 2000 && !(song.dwFlags & MHDR_DONE); ++i) Sleep(1);
    EnterCriticalSection(&spy_lock);
    CHECK((song.dwFlags & MHDR_DONE) && notes[id] == 1);
    LeaveCriticalSection(&spy_lock);
    CHECK(midiOutUnprepareHeader((HMIDIOUT)later, &song, sizeof song) == MMSYSERR_NOERROR);
    CHECK(midiStreamClose(later) == MMSYSERR_NOERROR);
    CHECK(shim_midi_clock(plain, &ms, &laps) && !ms && midiStreamClose(plain) == MMSYSERR_NOERROR);
    CHECK(rr_settings_close(settings) == RR_OK);
    remove(path);
    DeleteCriticalSection(&spy_lock);
    puts("Default-off background PCM/MIDI, clocks, focus and volume restoration checked.");
    return failures ? 1 : 0;
}
