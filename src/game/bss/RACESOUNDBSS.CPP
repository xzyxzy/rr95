// MUSICINIT.C/RACESOUND.C/SFXREADY.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include "../MIXERUI.H"
#include "../STREAMCTL.H"
#include "../CAMERAFRAME.H"
#include "../GAMEEVENT.H"
#include "../MIDIASSET.H"
#include "../SOUNDLOAD.H"
#include "../SAVEGAME.H"

// Race mixer level/mute pairs, set by CalculateAudioVolumes in RACESOUND.C but for +0x10/+0x14.
// GLOBAL: ROADRASH 0x00497668
DWORD g_adwRaceMixLevels[10];
// GLOBAL: ROADRASH 0x00497690
int g_bRaceSfxReady;
// GLOBAL: ROADRASH 0x00497694
DWORD g_dwPlayerVoiceOffset;
}
