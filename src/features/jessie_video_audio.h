#ifndef RR95_JESSIE_VIDEO_AUDIO_H
#define RR95_JESSIE_VIDEO_AUDIO_H

#include "rr95/settings.h"
#include "../audio/mixer.h"
#include <stddef.h>

typedef struct RRJessieAudio RRJessieAudio;

bool rr95_jessie_audio_startup(RRSettings *settings);
void rr95_jessie_audio_shutdown(void);
bool rr95_jessie_audio_enabled(void);
RRJessieAudio *rr95_jessie_audio_open(const char *path, uint64_t duration_us,
                                     RRSoundFormat *format, size_t *bytes);
/* Fills the existing clip buffer ahead of playback, on a worker. */
bool rr95_jessie_audio_stream(RRJessieAudio *audio, uint8_t *pcm);
size_t rr95_jessie_audio_ready(const RRJessieAudio *audio, bool *done, bool *failed);
bool rr95_jessie_audio_wait(RRJessieAudio *audio, uint64_t at_us);
/* Joins the worker before the clip's PCM can be released. */
void rr95_jessie_audio_close(RRJessieAudio *audio);

#endif
