#ifndef MIDIPLAY_H
#define MIDIPLAY_H

#include "MIDI.H"

enum { MIDI_LOOPING = 0x2, MIDI_PAUSED = 0x4, MIDI_START_LOOP = 0x1 };

int __fastcall StartMidiStream(MidiState *pState, DWORD dwFlags);
DWORD __fastcall HandleStreamPause(MidiState *pState);
void CALLBACK MidiStreamProc(HMIDIOUT hOut, UINT nMessage, DWORD dwInstance,
                          DWORD dwParam1, DWORD dwParam2);
void PauseMidiStream(void);
void ResumeMidiStream(void);

#endif
