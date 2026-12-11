#ifndef MIDI_H
#define MIDI_H

#include <windows.h>
#include <mmsystem.h>

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

// LoadMidiAsset @ 0x00434150 allocates 0x24 bytes; ParseMidiFile @ 0x00434230 fills headers.
#if defined(_WIN64)
#pragma pack(push, 8)
#else
#pragma pack(push, 1)
#endif
typedef struct MidiState {
    DWORD dwSignature; // 0x00
    DWORD dwTimeDiv; // 0x04, from the format chunk
    DWORD dwBufferBytes; // 0x08, from the format chunk: the output block size
    DWORD dwFormatFlags; // 0x0c, from the format chunk
    MIDIHDR *pHeaders; // 0x10
    volatile HMIDISTRM hStream; // 0x14
    volatile DWORD dwFlags; // 0x18
    DWORD nHeaders; // 0x1c
    DWORD nQueuedHeaders; // 0x20, headers queued on the stream
} MidiState;
#pragma pack(pop)
#if defined(_WIN64)
STATIC_ASSERT(sizeof(MidiState) == 0x30 && offsetof(MidiState, pHeaders) == 0x10 && offsetof(MidiState, hStream) == 0x18, MidiStateSize);
#else
STATIC_ASSERT(sizeof(MidiState) == 0x24, MidiStateSize);
#endif

// The race music LoadAndPlayMidiSong @ 0x004340a0 allocates. LoadMidiAsset fills pState;
// bPlaying is 1 once StartMidiStream has started the stream, and 0 before that and after
// HandleStreamPause. No code reads it.
struct MidiSong {
    MidiState *pState;              /* 0x00 */
    DWORD bPlaying;                 /* 0x04 */
};

enum {
    MIDI_STATE_SIGNATURE = 0x4953444d,
    MIDI_FREED_SIGNATURE = 0x61746164,
    MIDI_STOPPING = 0x1,
    MIDI_WINMM_FAILED = 5,
    MIDI_BAD_SIGNATURE = 6,
    MIDI_NOT_OPEN = 7
};

DWORD __fastcall StopMidiStream(MidiState *pState);
DWORD __fastcall FreeMidiState(MidiState *pState);

#endif
