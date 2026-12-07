#ifndef RR95_BACKGROUND_AUDIO_H
#define RR95_BACKGROUND_AUDIO_H

#include <stdbool.h>
#include <stdint.h>

void rr95_background_audio_startup(void);
void rr95_background_audio_allow(bool enabled);
void rr95_background_audio_focus(bool focused);
bool rr95_background_audio_muted(void);
void rr95_background_audio_mix(float *stereo, uint32_t frames);

#endif
