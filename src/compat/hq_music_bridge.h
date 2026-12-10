#ifndef RR95_HQ_MUSIC_BRIDGE_H
#define RR95_HQ_MUSIC_BRIDGE_H

#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>

int __fastcall rr95_hq_music_open_wave(const char *song, char *original, HMMIO *handle,
                                       WAVEFORMATEX **format, MMCKINFO *riff);
int rr95_hq_music_refresh_menu(UINT message, const char *song);
int rr95_music_wave_end(HMMIO handle, DWORD cursor);
void rr95_music_wave_pad(void *dest, UINT used, UINT bytes, WORD bits);
int rr95_music_wave_data(HMMIO *handle, MMCKINFO *data, MMCKINFO *riff, const WAVEFORMATEX *format);
UINT rr95_hq_music_segment_size(HMMIO handle, UINT bytes, UINT alignment);
UINT rr95_hq_music_buffer_size(HMMIO handle, UINT bytes);
int rr95_hq_music_stream_active(HMMIO handle);
void rr95_hq_music_open_failed(HMMIO *handle, WAVEFORMATEX **format,
                                LPDIRECTSOUNDBUFFER *buffer, LPDIRECTSOUNDBUFFER *stream_buffer);
UINT rr95_music_timer_start(UINT delay, UINT resolution, LPTIMECALLBACK refill);
void rr95_music_timer_stop(UINT timer);

#endif
