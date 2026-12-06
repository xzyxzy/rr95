#ifndef RR95_MUSIC_STREAM_NATIVE_H
#define RR95_MUSIC_STREAM_NATIVE_H

#include <stddef.h>
#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>

/* One definition for the wave worker and the global it clears on open. */
typedef struct MusicStream {
    WAVEFORMATEX *pwfx;
    HMMIO hmmio;
    MMCKINFO ckData, ckRiff;
    LPDIRECTSOUNDBUFFER pBuffer;
    DWORD dwBufferSize, dwSegmentSize, dwNextWrite;
    BYTE bDonePlaying, bFoundEnd;
    int nSegmentsLeft;
} MusicStream;

#ifdef __cplusplus
static_assert(sizeof(MusicStream) == (sizeof(void *) == 8 ? 0x58 : 0x48), "music stream size");
extern "C" MusicStream g_MusicStream;
#else
_Static_assert(sizeof(MusicStream) == (sizeof(void *) == 8 ? 0x58 : 0x48), "music stream size");
_Static_assert(offsetof(MusicStream, pBuffer) == (sizeof(void *) == 8 ? 0x38 : 0x30), "music buffer slot");
extern MusicStream g_MusicStream;
#endif

#endif
