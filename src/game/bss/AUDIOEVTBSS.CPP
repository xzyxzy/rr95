// RACESOUND.C's audio-event ring, kept in its native uninitialized allocation.
extern "C" {
#include "../GAMEEVENT.H"

// GLOBAL: ROADRASH 0x00497698
struct AudioEvent g_adwAudioQueue[AUDIO_EVENT_CAPACITY];
}
