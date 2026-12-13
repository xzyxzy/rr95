#include "shim.h"
#include "midi_native.h"
#include "../audio/midi_stream.h"
#include "../features/background_audio.h"
#include "../features/fast_midi_changes.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <mmsystem.h>

#define STREAM_MAGIC 0x4d445253u
#define MAX_DONE 32

typedef void (CALLBACK *StreamCallback)(HMIDIOUT, UINT, DWORD_PTR, DWORD_PTR, DWORD_PTR);

typedef struct ShimMidiStream {
    uint32_t magic;
    CRITICAL_SECTION lock;
    RRMidiSequencer sequencer;
    RRMidiOutput output;
    void *device;
    StreamCallback callback;
    DWORD_PTR instance;
    bool running, started;
    bool (*start_gate)(void);
    MIDIHDR *last_header;
    uint64_t played_us, skip_us;
    uint32_t laps;
    volatile LONG closing;
    volatile LONG notes;
    HANDLE thread;
    LARGE_INTEGER last;
    struct ShimMidiStream *next;
} ShimMidiStream;

static CRITICAL_SECTION streams_lock;
static INIT_ONCE streams_once = INIT_ONCE_STATIC_INIT;
static ShimMidiStream *streams;
static uint16_t mapper_volume = RR_MIDI_FULL_VOLUME;
static LARGE_INTEGER frequency;
static _Thread_local bool (*new_stream_gate)(void);
static _Thread_local uint32_t new_stream_skip_ms;

void shim_midi_start_gate(bool (*ready)(void)) { new_stream_gate = ready; }
void shim_midi_start_at(uint32_t ms) { new_stream_skip_ms = ms; }

static BOOL CALLBACK init_streams(PINIT_ONCE once, PVOID parameter, PVOID *context)
{
    (void)once; (void)parameter; (void)context;
    InitializeCriticalSection(&streams_lock);
    QueryPerformanceFrequency(&frequency);
    return TRUE;
}

static void ensure_streams(void)
{
    InitOnceExecuteOnce(&streams_once, init_streams, NULL, NULL);
}

static ShimMidiStream *find_stream(const void *handle)
{
    ensure_streams();
    EnterCriticalSection(&streams_lock);
    ShimMidiStream *stream = streams;
    while (stream && stream != handle) {
        stream = stream->next;
    }
    LeaveCriticalSection(&streams_lock);
    return stream && stream->magic == STREAM_MAGIC ? stream : NULL;
}

static void send_short(void *user, uint32_t message)
{
    ShimMidiStream *stream = user;
    if ((message & 0xf0) == 0x90 && (message >> 16 & 0x7f)) {
        InterlockedIncrement(&stream->notes);
        shim_audio_count_midi_note();
    }
    if ((message & 0xf0) == 0xb0 && (message >> 8 & 0x7f) == 7 && rr95_background_audio_muted())
        message &= 0xffff;
    shim_midi_native_send(stream->device, message);
}

void shim_midi_refresh_volumes(void)
{
    ensure_streams();
    EnterCriticalSection(&streams_lock);
    for (ShimMidiStream *stream = streams; stream; stream = stream->next) {
        EnterCriticalSection(&stream->lock);
        rr_midi_restore_volumes(&stream->sequencer, &stream->output);
        LeaveCriticalSection(&stream->lock);
    }
    LeaveCriticalSection(&streams_lock);
}

static void send_long(void *user, const uint8_t *data, uint32_t bytes)
{
    (void)user; (void)data; (void)bytes;
    shim_not_implemented("midiStreamOut", "MEVT_LONGMSG system exclusive events (dropped)");
}

static void position_callback(void *user, void *tag, uint32_t offset)
{
    (void)user; (void)tag; (void)offset;
    shim_not_implemented("midiStreamOut", "MEVT_F_CALLBACK position callbacks (MOM_POSITIONCB)");
}

static void notify(ShimMidiStream *stream, UINT message, DWORD_PTR parameter)
{
    if (stream->callback) {
        stream->callback((HMIDIOUT)stream, message, stream->instance, parameter, 0);
    }
}

static void finish_headers(ShimMidiStream *stream, void **done, uint32_t count)
{
    for (uint32_t i = 0; i < count; ++i) {
        notify(stream, MOM_DONE, (DWORD_PTR)done[i]);
    }
}

static uint32_t mark_done(void **done, uint32_t count)
{
    for (uint32_t i = 0; i < count; ++i) {
        MIDIHDR *header = done[i];
        header->dwFlags = (header->dwFlags & ~MHDR_INQUEUE) | MHDR_DONE;
    }
    return count;
}

static void skip_short(void *user, uint32_t message)
{
    uint32_t status = message & 0xf0;
    if (status != 0x80 && status != 0x90 && status != 0xa0 && status != 0xd0) send_short(user, message);
}

/* Play the opening silently: controllers, programs and tempo land, notes do not. A loop ends the skip. */
static void skip_ahead(ShimMidiStream *stream, void **done)
{
    const RRMidiOutput quiet = {skip_short, NULL, NULL, stream};
    uint64_t left = stream->skip_us;
    stream->skip_us = 0;
    while (left && !stream->closing) {
        uint64_t step = left < 100000 ? left : 100000;
        left -= step;
        EnterCriticalSection(&stream->lock);
        uint32_t count = mark_done(done, rr_midi_advance(&stream->sequencer, step, &quiet, done, MAX_DONE));
        stream->played_us += step;
        for (uint32_t i = 0; i < count; ++i) if (done[i] == stream->last_header) {
            stream->played_us = 0;
            left = 0;
        }
        LeaveCriticalSection(&stream->lock);
        finish_headers(stream, done, count);
    }
}

static DWORD WINAPI stream_thread(LPVOID parameter)
{
    ShimMidiStream *stream = parameter;
    void *done[MAX_DONE];
    while (!stream->closing) {
        SDL_DelayPrecise(1000000);
        LARGE_INTEGER now;
        now.QuadPart = shim_native_performance_counter();
        uint32_t count = 0;
        EnterCriticalSection(&stream->lock);
        if (stream->running && stream->start_gate && stream->start_gate()) {
            stream->start_gate = NULL;
            stream->last = now;
        }
        if (stream->running && !stream->start_gate && stream->skip_us) {
            LeaveCriticalSection(&stream->lock);
            skip_ahead(stream, done);
            EnterCriticalSection(&stream->lock);
            now.QuadPart = shim_native_performance_counter();
            stream->last = now;
            shim_log("midiStreamOut: started %.1f s into the song", stream->played_us / 1e6);
        }
        if (stream->running && !stream->start_gate) {
            uint64_t elapsed = (uint64_t)(now.QuadPart - stream->last.QuadPart);
            uint64_t microseconds = elapsed * 1000000u / (uint64_t)frequency.QuadPart;
            stream->last.QuadPart += (LONGLONG)(microseconds * (uint64_t)frequency.QuadPart / 1000000u);
            stream->played_us += microseconds;
            count = mark_done(done, rr_midi_advance(&stream->sequencer, microseconds, &stream->output,
                                                    done, MAX_DONE));
            for (uint32_t i = 0; i < count; ++i) if (done[i] == stream->last_header) {
                ++stream->laps;
                stream->played_us = 0;
            }
        } else {
            stream->last = now;
        }
        LeaveCriticalSection(&stream->lock);
        finish_headers(stream, done, count);
    }
    return 0;
}

static MMRESULT WINAPI shim_midiStreamOpen(LPHMIDISTRM out, LPUINT device, DWORD count, DWORD_PTR callback,
                                           DWORD_PTR instance, DWORD flags)
{
    if (!out || !device) {
        return MMSYSERR_INVALPARAM;
    }
    *out = NULL;
    if (count != 1) {
        return MMSYSERR_INVALPARAM;
    }
    if (*device != MIDI_MAPPER && *device != 0) {
        return MMSYSERR_BADDEVICEID;
    }
    DWORD type = flags & CALLBACK_TYPEMASK;
    if (type != CALLBACK_NULL && type != CALLBACK_FUNCTION) {
        char detail[64];
        snprintf(detail, sizeof detail, "callback type 0x%lx", (unsigned long)type);
        shim_not_implemented("midiStreamOpen", detail);
        return MMSYSERR_INVALFLAG;
    }
    ensure_streams();
    ShimMidiStream *stream = calloc(1, sizeof *stream);
    if (!stream) {
        return MMSYSERR_NOMEM;
    }
    char error[128];
    stream->device = rr95_fast_midi_take(stream);
    if (!stream->device) stream->device = shim_midi_native_open(error, sizeof error);
    if (!stream->device) {
        shim_log("midiStreamOpen: %s", error);
        free(stream);
        return MMSYSERR_NODRIVER;
    }
    stream->magic = STREAM_MAGIC;
    stream->start_gate = new_stream_gate;
    stream->skip_us = (uint64_t)new_stream_skip_ms * 1000;
    new_stream_skip_ms = 0;
    InitializeCriticalSection(&stream->lock);
    rr_midi_init(&stream->sequencer);
    stream->output = (RRMidiOutput){send_short, send_long, position_callback, stream};
    stream->callback = type == CALLBACK_FUNCTION ? (StreamCallback)callback : NULL;
    stream->instance = instance;
    stream->thread = CreateThread(NULL, 0, stream_thread, stream, 0, NULL);
    if (!stream->thread) {
        shim_log("midiStreamOpen: cannot start the sequencer thread (%lu)", GetLastError());
        if (!rr95_fast_midi_park(stream, stream->device)) shim_midi_native_close(stream->device);
        DeleteCriticalSection(&stream->lock);
        free(stream);
        return MMSYSERR_ERROR;
    }
    EnterCriticalSection(&streams_lock);
    rr_midi_set_volume(&stream->sequencer, mapper_volume, &stream->output);
    stream->next = streams;
    streams = stream;
    LeaveCriticalSection(&streams_lock);
    *device = 0;
    *out = (HMIDISTRM)stream;
    shim_log("midiStreamOpen: General MIDI %s", shim_midi_native_discarding() ?
             "discarded (RR95_MIDI_NULL), nothing reaches the Windows MIDI mapper" : "through the Windows MIDI mapper");
    notify(stream, MOM_OPEN, 0);
    return MMSYSERR_NOERROR;
}
SHIM_IMPORT(midiStreamOpen, 24);

static MMRESULT WINAPI shim_midiStreamClose(HMIDISTRM handle)
{
    ShimMidiStream *stream = find_stream(handle);
    if (!stream) {
        return MMSYSERR_INVALHANDLE;
    }
    EnterCriticalSection(&stream->lock);
    bool busy = stream->sequencer.count != 0;
    LeaveCriticalSection(&stream->lock);
    if (busy) {
        return MIDIERR_STILLPLAYING;
    }
    EnterCriticalSection(&streams_lock);
    for (ShimMidiStream **link = &streams; *link; link = &(*link)->next) {
        if (*link == stream) {
            *link = stream->next;
            break;
        }
    }
    LeaveCriticalSection(&streams_lock);
    InterlockedExchange(&stream->closing, 1);
    if (stream->thread) {
        WaitForSingleObject(stream->thread, INFINITE);
        CloseHandle(stream->thread);
    }
    rr_midi_silence(&stream->output);
    if (!rr95_fast_midi_park(stream, stream->device)) shim_midi_native_close(stream->device);
    notify(stream, MOM_CLOSE, 0);
    shim_log("midiStreamClose: %ld notes played", stream->notes);
    stream->magic = 0;
    DeleteCriticalSection(&stream->lock);
    free(stream);
    return MMSYSERR_NOERROR;
}
SHIM_IMPORT(midiStreamClose, 4);

static MMRESULT WINAPI shim_midiStreamOut(HMIDISTRM handle, LPMIDIHDR header, UINT size)
{
    ShimMidiStream *stream = find_stream(handle);
    if (!stream) {
        return MMSYSERR_INVALHANDLE;
    }
    if (!header || size < sizeof *header || !header->lpData || header->dwBytesRecorded > header->dwBufferLength) {
        return MMSYSERR_INVALPARAM;
    }
    if (!(header->dwFlags & MHDR_PREPARED)) {
        return MIDIERR_UNPREPARED;
    }
    if (header->dwFlags & MHDR_INQUEUE) {
        return MIDIERR_STILLPLAYING;
    }
    MMRESULT result = MMSYSERR_NOERROR;
    EnterCriticalSection(&stream->lock);
    header->dwFlags = (header->dwFlags & ~MHDR_DONE) | MHDR_INQUEUE | MHDR_ISSTRM;
    if (!stream->started) stream->last_header = header;
    header->dwOffset = 0;
    if (!rr_midi_queue(&stream->sequencer, (const uint8_t *)header->lpData, header->dwBytesRecorded, header)) {
        header->dwFlags &= ~(MHDR_INQUEUE | MHDR_ISSTRM);
        result = MMSYSERR_NOMEM;
    }
    LeaveCriticalSection(&stream->lock);
    if (result != MMSYSERR_NOERROR) {
        shim_log("midiStreamOut: more than %d buffers queued", RR_MIDI_QUEUE);
    }
    return result;
}
SHIM_IMPORT(midiStreamOut, 12);

bool shim_midi_clock(void *handle, uint32_t *elapsed_ms, uint32_t *laps)
{
    ShimMidiStream *stream = find_stream(handle);
    /* Reading the CD clock must not wait for the driver to finish sending notes. */
    if (!stream || !TryEnterCriticalSection(&stream->lock)) return false;
    *elapsed_ms = (uint32_t)(stream->played_us / 1000);
    *laps = stream->laps;
    LeaveCriticalSection(&stream->lock);
    return true;
}

static MMRESULT set_running(HMIDISTRM handle, bool running)
{
    ShimMidiStream *stream = find_stream(handle);
    if (!stream) {
        return MMSYSERR_INVALHANDLE;
    }
    EnterCriticalSection(&stream->lock);
    if (stream->running != running) {
        stream->running = running;
        if (running) stream->started = true;
        stream->last.QuadPart = shim_native_performance_counter();
        if (!running) {
            rr_midi_silence(&stream->output);
        }
        shim_log("%s: %ld notes played so far", running ? "midiStreamRestart" : "midiStreamPause", stream->notes);
    }
    LeaveCriticalSection(&stream->lock);
    return MMSYSERR_NOERROR;
}

static MMRESULT WINAPI shim_midiStreamPause(HMIDISTRM handle)
{
    return set_running(handle, false);
}
SHIM_IMPORT(midiStreamPause, 4);

static MMRESULT WINAPI shim_midiStreamRestart(HMIDISTRM handle)
{
    return set_running(handle, true);
}
SHIM_IMPORT(midiStreamRestart, 4);

static MMRESULT WINAPI shim_midiStreamProperty(HMIDISTRM handle, LPBYTE data, DWORD property)
{
    ShimMidiStream *stream = find_stream(handle);
    if (!stream) {
        return MMSYSERR_INVALHANDLE;
    }
    bool get = property & MIDIPROP_GET;
    bool set = property & MIDIPROP_SET;
    DWORD which = property & ~(MIDIPROP_GET | MIDIPROP_SET);
    if (!data || get == set || (which != MIDIPROP_TIMEDIV && which != MIDIPROP_TEMPO)) {
        return MMSYSERR_INVALPARAM;
    }
    DWORD *fields = (DWORD *)data;
    if (fields[0] < 2 * sizeof(DWORD)) {
        return MMSYSERR_INVALPARAM;
    }
    MMRESULT result = MMSYSERR_NOERROR;
    EnterCriticalSection(&stream->lock);
    uint32_t *target = which == MIDIPROP_TIMEDIV ? &stream->sequencer.division : &stream->sequencer.tempo;
    if (get) {
        fields[1] = *target;
    } else if (!fields[1] || fields[1] > 0xffffffu || (which == MIDIPROP_TIMEDIV && (fields[1] & 0x8000u))) {
        result = MMSYSERR_INVALPARAM;
    } else {
        *target = fields[1];
    }
    LeaveCriticalSection(&stream->lock);
    if (set && which == MIDIPROP_TIMEDIV && (fields[1] & 0x8000u)) {
        shim_not_implemented("midiStreamProperty", "SMPTE time divisions");
    }
    return result;
}
SHIM_IMPORT(midiStreamProperty, 12);

static MMRESULT WINAPI shim_midiOutPrepareHeader(HMIDIOUT handle, LPMIDIHDR header, UINT size)
{
    if (!find_stream(handle)) {
        return MMSYSERR_INVALHANDLE;
    }
    if (!header || size < sizeof *header || !header->lpData) {
        return MMSYSERR_INVALPARAM;
    }
    header->dwFlags = (header->dwFlags & ~(MHDR_DONE | MHDR_INQUEUE)) | MHDR_PREPARED;
    return MMSYSERR_NOERROR;
}
SHIM_IMPORT(midiOutPrepareHeader, 12);

static MMRESULT WINAPI shim_midiOutUnprepareHeader(HMIDIOUT handle, LPMIDIHDR header, UINT size)
{
    if (!find_stream(handle)) {
        return MMSYSERR_INVALHANDLE;
    }
    if (!header || size < sizeof *header) {
        return MMSYSERR_INVALPARAM;
    }
    if (header->dwFlags & MHDR_INQUEUE) {
        return MIDIERR_STILLPLAYING;
    }
    header->dwFlags &= ~MHDR_PREPARED;
    return MMSYSERR_NOERROR;
}
SHIM_IMPORT(midiOutUnprepareHeader, 12);

static MMRESULT WINAPI shim_midiOutReset(HMIDIOUT handle)
{
    ShimMidiStream *stream = find_stream(handle);
    if (!stream) {
        return MMSYSERR_INVALHANDLE;
    }
    void *done[RR_MIDI_QUEUE];
    EnterCriticalSection(&stream->lock);
    stream->running = false;
    uint32_t count = mark_done(done, rr_midi_take_all(&stream->sequencer, done, RR_MIDI_QUEUE));
    rr_midi_silence(&stream->output);
    LeaveCriticalSection(&stream->lock);
    finish_headers(stream, done, count);
    return MMSYSERR_NOERROR;
}
SHIM_IMPORT(midiOutReset, 4);

static MMRESULT WINAPI shim_midiOutSetVolume(HMIDIOUT handle, DWORD volume)
{
    uint16_t level = rr_midi_volume_from_winmm(volume);
    ShimMidiStream *stream = find_stream(handle);
    if (stream) {
        EnterCriticalSection(&stream->lock);
        rr_midi_set_volume(&stream->sequencer, level, &stream->output);
        LeaveCriticalSection(&stream->lock);
        return MMSYSERR_NOERROR;
    }
    /* The game casts -1 directly to a handle; MIDI_MAPPER is an unsigned device ID. */
    UINT_PTR id = (UINT_PTR)handle;
    if (id != (UINT_PTR)-1 && id != MIDI_MAPPER && id != 0) {
        return MMSYSERR_INVALHANDLE;
    }
    EnterCriticalSection(&streams_lock);
    mapper_volume = level;
    for (ShimMidiStream *each = streams; each; each = each->next) {
        EnterCriticalSection(&each->lock);
        rr_midi_set_volume(&each->sequencer, level, &each->output);
        LeaveCriticalSection(&each->lock);
    }
    LeaveCriticalSection(&streams_lock);
    shim_log("midiOutSetVolume: music at %u of 65535, applied as channel volume", level);
    return MMSYSERR_NOERROR;
}
SHIM_IMPORT(midiOutSetVolume, 8);

void shim_midi_shutdown(void)
{
    ensure_streams();
    for (;;) {
        EnterCriticalSection(&streams_lock);
        ShimMidiStream *stream = streams;
        LeaveCriticalSection(&streams_lock);
        if (!stream) {
            break;
        }
        stream->callback = NULL;
        shim_midiOutReset((HMIDIOUT)stream);
        shim_midiStreamClose((HMIDISTRM)stream);
    }
}
