#include "MIDIASSET.H"
#include "../src/shim/shim.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

typedef void (CALLBACK *MidiCallback)(HMIDIOUT, UINT, DWORD_PTR, DWORD_PTR, DWORD_PTR);
static MidiCallback notify;
static MidiState *playing;
static MIDIHDR *headers[2];
static unsigned submitted, released, closed;
static int fail_second, fail_reset;

static MMRESULT WINAPI shim_midiStreamOpen(HMIDISTRM *stream, LPUINT device, DWORD count,
                                         DWORD_PTR callback, DWORD_PTR instance, DWORD flags)
{
    REQUIRE(stream && device && *device == MIDI_MAPPER && count == 1 && !instance && flags == CALLBACK_FUNCTION);
    REQUIRE(callback == (DWORD_PTR)MidiStreamProc);
    notify = (MidiCallback)callback;
    *stream = (HMIDISTRM)playing;
    return 0;
}
SHIM_IMPORT(midiStreamOpen, 24);

static MMRESULT WINAPI shim_midiStreamProperty(HMIDISTRM stream, LPBYTE data, DWORD property)
{
    const MIDIPROPTIMEDIV *division = (const MIDIPROPTIMEDIV *)data;
    REQUIRE(stream == (HMIDISTRM)playing && property == (MIDIPROP_SET | MIDIPROP_TIMEDIV));
    REQUIRE(division->cbStruct == sizeof(*division) && division->dwTimeDiv == 120);
    return 0;
}
SHIM_IMPORT(midiStreamProperty, 12);

static MMRESULT WINAPI shim_midiOutPrepareHeader(HMIDIOUT stream, MIDIHDR *header, UINT bytes)
{
    REQUIRE(stream == (HMIDIOUT)playing && bytes == sizeof(*header));
    REQUIRE(header == headers[0] || header == headers[1]);
    REQUIRE(header->dwUser == (DWORD_PTR)playing && header->lpData == (char *)(header + 1));
    if (fail_second && header == headers[1]) return MMSYSERR_ERROR;
    header->dwFlags = MHDR_PREPARED;
    return 0;
}
SHIM_IMPORT(midiOutPrepareHeader, 12);

static MMRESULT WINAPI shim_midiStreamOut(HMIDISTRM stream, MIDIHDR *header, UINT bytes)
{
    REQUIRE(stream == (HMIDISTRM)playing && bytes == sizeof(*header));
    REQUIRE((header->dwFlags & (MHDR_PREPARED | MHDR_INQUEUE)) == MHDR_PREPARED);
    header->dwFlags |= MHDR_INQUEUE;
    ++submitted;
    return 0;
}
SHIM_IMPORT(midiStreamOut, 12);

static MMRESULT WINAPI shim_midiStreamRestart(HMIDISTRM stream)
{
    REQUIRE(stream == (HMIDISTRM)playing);
    return 0;
}
SHIM_IMPORT(midiStreamRestart, 4);

static void complete(MIDIHDR *header)
{
    REQUIRE(header->dwFlags & MHDR_INQUEUE);
    header->dwFlags &= ~MHDR_INQUEUE;
    notify((HMIDIOUT)playing, MOM_DONE, 0, (DWORD_PTR)header, 0);
}

static MMRESULT WINAPI shim_midiOutReset(HMIDIOUT stream)
{
    REQUIRE(stream == (HMIDIOUT)playing && (playing->dwFlags & MIDI_STOPPING));
    if (fail_reset) return MMSYSERR_ERROR;
    for (unsigned i = 0; i < 2; ++i) {
        if (headers[i]->dwFlags & MHDR_INQUEUE) complete(headers[i]);
    }
    return 0;
}
SHIM_IMPORT(midiOutReset, 4);

static MMRESULT WINAPI shim_midiOutUnprepareHeader(HMIDIOUT stream, MIDIHDR *header, UINT bytes)
{
    REQUIRE(stream == (HMIDIOUT)playing && bytes == sizeof(*header));
    REQUIRE(released < 2 && header == headers[released] && !(header->dwFlags & MHDR_INQUEUE));
    header->dwFlags &= ~MHDR_PREPARED;
    ++released;
    return 0;
}
SHIM_IMPORT(midiOutUnprepareHeader, 12);

static MMRESULT WINAPI shim_midiStreamClose(HMIDISTRM stream)
{
    REQUIRE(stream == (HMIDISTRM)playing && !playing->nQueuedHeaders);
    ++closed;
    return 0;
}
SHIM_IMPORT(midiStreamClose, 4);

static DWORD score[] = {
    MIDI_RIFF_TAG, 0, MIDI_MIDS_TAG,
    MIDI_FMT_TAG, 12, 120, 20, 0,
    MIDI_DATA_TAG, 44, 2,
    0, 12, 0, 0, 0x00203c90,
    1, 12, 1, 0, 0x00303c80
};

static MidiState *state_with_score(void)
{
    MidiState *state = LocalAlloc(LMEM_ZEROINIT, sizeof(*state));
    REQUIRE(state);
    state->dwSignature = MIDI_STATE_SIGNATURE;
    REQUIRE(!ParseMidiFile(state, score, sizeof(score)));
    REQUIRE(state->nHeaders == 2 && state->dwBufferBytes == 20);
    size_t stride = sizeof(MIDIHDR) + 20;
#if defined(_WIN64)
    REQUIRE((uintptr_t)state > UINT32_MAX && (uintptr_t)state->pHeaders > UINT32_MAX);
    stride = (stride + 7) & ~(size_t)7;
#endif
    headers[0] = state->pHeaders;
    headers[1] = (MIDIHDR *)((BYTE *)headers[0] + stride);
    REQUIRE(headers[0]->dwBytesRecorded == 12 && headers[1]->dwBytesRecorded == 12);
    REQUIRE(!memcmp(headers[0]->lpData, score + 13, 12));
    REQUIRE(!memcmp(headers[1]->lpData, score + 18, 12));
    playing = state;
    return state;
}

#if defined(_WIN64)
static unsigned awe_calls;
DWORD WINAPI AweManager(DWORD device, DWORD command, DWORD parameter, DWORD value)
{
    REQUIRE(!device && command == AWE_GET_CAPS && !parameter && !value);
    ++awe_calls;
    return 1;
}

static void native_bounds(void)
{
    DWORD packed[] = {
        MIDI_RIFF_TAG, 0, MIDI_MIDS_TAG,
        MIDI_FMT_TAG, 12, 120, 28, MIDI_FORMAT_NO_STREAM_ID,
        MIDI_DATA_TAG, 32, 1, 0, 20,
        2, 0x00203c90, 3, 0x80000003, 0x00f77ef0
    };
    const DWORD expected[] = {2, 0, 0x00203c90, 3, 0, 0x80000003, 0x00f77ef0};
    MidiState *state = LocalAlloc(LMEM_ZEROINIT, sizeof(*state));
    REQUIRE(state);
    state->dwSignature = MIDI_STATE_SIGNATURE;
    packed[1] = sizeof(packed) - 8;
    for (DWORD bytes = 0; bytes < sizeof(packed); ++bytes) {
        REQUIRE(ParseMidiFile(state, packed, bytes) == MIDI_ASSET_BAD_DATA && !state->pHeaders);
    }
    packed[6] = 24; /* Enough for the file bytes, not the expanded events. */
    REQUIRE(ParseMidiFile(state, packed, sizeof(packed)) == MIDI_ASSET_BAD_DATA && !state->pHeaders);
    packed[6] = 28;
    REQUIRE(!ParseMidiFile(state, packed, sizeof(packed)));
    REQUIRE(state->pHeaders->dwBytesRecorded == sizeof(expected));
    REQUIRE(!memcmp(state->pHeaders->lpData, expected, sizeof(expected)));
    REQUIRE(!FreeMidiState(state));
    REQUIRE(!InitializeMusicSystem(0) && !g_dwAweDeviceOpen && awe_calls == 1);
}
#endif

int main(void)
{
    score[1] = sizeof(score) - 8;
    MidiState *state = state_with_score();
    REQUIRE(!StartMidiStream(state, MIDI_START_LOOP));
    REQUIRE(submitted == 2 && state->nQueuedHeaders == 2);
    complete(headers[0]);
    REQUIRE(submitted == 3 && state->nQueuedHeaders == 2);
#if defined(_WIN64)
    fail_reset = 1;
    REQUIRE(FreeMidiState(state) == MIDI_WINMM_FAILED && state->pHeaders == headers[0]);
    fail_reset = 0;
#endif
    REQUIRE(!StopMidiStream(state) && !state->hStream && !state->nQueuedHeaders);
    REQUIRE(released == 2 && closed == 1 && !FreeMidiState(state));
    released = 0;
    fail_second = 1;
    state = state_with_score();
    REQUIRE(StartMidiStream(state, MIDI_START_LOOP) == MIDI_WINMM_FAILED && !state->hStream);
#if defined(_WIN64)
    REQUIRE(released == 1);
    native_bounds();
#else
    REQUIRE(released == 2); /* Win32 unprepares both slots, even on partial startup. */
#endif
    REQUIRE(closed == 2 && !FreeMidiState(state));
    puts("MIDS payloads, native MIDI headers, callback pointers and teardown passed.");
    return 0;
}
