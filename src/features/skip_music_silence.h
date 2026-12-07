#ifndef RR95_SKIP_MUSIC_SILENCE_H
#define RR95_SKIP_MUSIC_SILENCE_H

#include "../audio/mp3.h"
#include <rr95/settings.h>

typedef struct RRMusicSpan { uint32_t first, end; } RRMusicSpan;
typedef bool (*RRMusicRead)(void *user, uint32_t at, uint32_t frames, void *pcm);

bool rr95_music_silence_startup(RRSettings *settings);
bool rr95_music_silence_enabled(void);
bool rr95_music_silence_measure(RRSoundFormat format, uint32_t frames, RRMusicRead read, void *user, RRMusicSpan *span);
RRMusicSpan rr95_music_silence_pcm(RRSoundFormat format, uint32_t frames, const uint8_t *pcm);
/* Only for newly opened music streams. Video uses the original, unsliced timeline. */
bool rr95_music_silence_prepare(RRMP3Stream *stream);

#endif
