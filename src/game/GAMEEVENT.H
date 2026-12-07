#ifndef RR_GAMEEVENT_H
#define RR_GAMEEVENT_H

#include <windows.h>

enum { AUDIO_EVENT_CAPACITY = 10, AUDIO_EVENT_COP_SIREN = 19 };

// A queued sound: where it happens and how fast its source moves.
struct AudioEvent {
    int nType;          // 0x00
    int nLane;          // 0x04
    int nRise;          // 0x08
    int nZ;             // 0x0c, a hazard voice cue's id on its event
    int anUnused10[2];  // 0x10, zero
    int nSpeed;         // 0x18
};

extern int g_dwAudioQueueReadCursor, g_dwAudioQueueCount, g_dwAudioQueueWriteCursor;
extern struct AudioEvent g_adwAudioQueue[AUDIO_EVENT_CAPACITY];
struct AudioEvent *DequeueAudioEvent(void);
void __fastcall QueueAudioEvent(DWORD dwType, const DWORD *pPosition, const DWORD *pVelocity);

#endif
