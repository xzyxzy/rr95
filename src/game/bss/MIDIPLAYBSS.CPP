// MIDIMUSIC.C's uninitialized globals, in retail's order.
extern "C" {
#include "../MIDI.H"
#include "../SOUND.H"
#include <stdlib.h>
#include "../MIDIASSET.H"
#include "../MIDIPLAY.H"
#include <string.h>
#include <malloc.h>
#include <stdio.h>

// GLOBAL: ROADRASH 0x00497654
DWORD g_dwAweDevice;
}
