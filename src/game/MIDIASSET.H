#ifndef MIDIASSET_H
#define MIDIASSET_H

#include "MIDIPLAY.H"
#include "SOUND.H"

// The format chunk's three fields, which MidiState holds from dwTimeDiv.
#define MIDI_FORMAT_BYTES 12

enum {
    MIDI_LOAD_FILE = 0x1, MIDI_LOAD_MEMORY = 0x2,
    MIDI_ASSET_NO_MEMORY = 1, MIDI_ASSET_NO_FILE = 2,
    MIDI_ASSET_BAD_DATA = 3, MIDI_ASSET_BAD_FLAGS = 4,
    MIDI_FORMAT_NO_STREAM_ID = 1,
    MIDI_RIFF_TAG = 0x46464952, MIDI_MIDS_TAG = 0x5344494d,
    MIDI_FMT_TAG = 0x20746d66, MIDI_DATA_TAG = 0x61746164,
    AWE_GET_CAPS = 0x68, AWE_OPEN_DEVICE = 0x65,
    AWE_LOAD_BANK = 0xcc, AWE_UNLOAD_BANK = 0xcd
};
// LoadAndPlayMidiSong's results other than 0.
#define MIDI_SONG_LOAD_FAILED 1
#define MIDI_SONG_NO_MEMORY 2
// The songs: one for each course, by g_bCurrentCourseIndex, then CLOWN_SONG, which HandleMusicPlayback
// plays when the player's name begins with Krusty or Bozo, in any case. COURSE_COUNT is RECORDS.H's;
// including that header moves ParseMidiFile (MIDIMUSIC.C).
#define COURSE_COUNT 5
#define CLOWN_SONG COURSE_COUNT

extern struct MidiSong *g_pMidiSong;
extern DWORD g_dwAweDeviceOpen, g_dwAweDevice;
extern char *g_apszCourseMidiNames[CLOWN_SONG + 1], *g_apszCourseAweMidiNames[CLOWN_SONG + 1];
extern char *g_apszCourseSoundBankNames[CLOWN_SONG + 1];
DWORD WINAPI AweManager(DWORD dwDevice, DWORD dwCommand, DWORD dwParam, DWORD dwValue);
int __fastcall LoadAndPlayMidiSong(const char *pszPath);
int __fastcall LoadMidiAsset(MidiState **ppState, const void *pSource, DWORD dwFlags);
int __fastcall ParseMidiFile(MidiState *pState, const DWORD *pData, DWORD dwBytes);
int __fastcall DecompressMidiData(const MIDIHDR *pSource, MIDIHDR *pTarget);
char __fastcall InitializeMusicSystem(int nCourse);
int __fastcall LoadAweSoundBank(WORD wBank, const char *pszPath, DWORD dwPathLength);
int __fastcall HandleMusicPlayback(HWND hWindow, int nCourse);
void InitializeRaceAudio(void);

#endif
