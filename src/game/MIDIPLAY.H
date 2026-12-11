#ifndef MIDIPLAY_H
#define MIDIPLAY_H

#include "MIDI.H"

enum { MIDI_LOOPING = 0x2, MIDI_PAUSED = 0x4, MIDI_START_LOOP = 0x1 };

int __fastcall StartMidiStream(MidiState *pState, DWORD dwFlags);
DWORD __fastcall HandleStreamPause(MidiState *pState);
#if defined(_WIN64)
void CALLBACK MidiStreamProc(HMIDIOUT hOut, UINT nMessage, DWORD_PTR dwInstance,
                          DWORD_PTR dwParam1, DWORD_PTR dwParam2);
#else
void CALLBACK MidiStreamProc(HMIDIOUT hOut, UINT nMessage, DWORD dwInstance,
                          DWORD dwParam1, DWORD dwParam2);
#endif
void PauseMidiStream(void);
void ResumeMidiStream(void);

#endif
