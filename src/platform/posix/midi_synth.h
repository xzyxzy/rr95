#ifndef RR95_POSIX_MIDI_SYNTH_H
#define RR95_POSIX_MIDI_SYNTH_H

#include <stdbool.h>
#include <stdint.h>

bool rr95_midi_synth_open(void);
void rr95_midi_synth_short(uint32_t message);
void rr95_midi_synth_long(const uint8_t *data, uint32_t bytes);
void rr95_midi_synth_reset(void);
void rr95_midi_synth_notes_off(void);
void rr95_midi_synth_mix(float *stereo, uint32_t frames);

#endif
