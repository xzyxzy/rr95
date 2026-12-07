// SOUND.C/RACESOUND.C's shared effect-stream table and preceding native placeholder.
#include <windows.h>
#include "../SOUND.H"

// GLOBAL: ROADRASH 0x004c4060
SoundStreamTable g_SoundEffectTable;

// Existing unidentified allocation at 0x004c4040, retained by COMMON_KEEP.
// Name-hash order places it before the sound-effect stream table.
// Deleting this allocation shifts every later global.
BYTE g_abUnused4c4040[32];
