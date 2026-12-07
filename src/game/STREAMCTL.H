#ifndef RR_STREAMCTL_H
#define RR_STREAMCTL_H

#include "SOUND.H"

void __fastcall StopAudioStream(SoundEffect *pTrack);
#ifdef RR_RECORDS_H
int __fastcall CheckAudioStreamStatus(SoundEffect *pTrack);
void __fastcall ControlAudioStream(SoundEffect *pTrack, int nFrequency, int nVolume, int nPan);
void __fastcall PlayAudioStream(SoundEffect *pTrack, int nVolume, int nPan, int nFrequency, DWORD dwFlags);
#else
#include "RECORDS.H"
#endif

#endif
