#ifndef RR95_FAST_MIDI_CHANGES_H
#define RR95_FAST_MIDI_CHANGES_H

#include <rr95/settings.h>
#include <stdbool.h>

typedef enum { RR_MIDI_READY, RR_MIDI_OPENING, RR_MIDI_UNAVAILABLE } RRMidiReadiness;

bool rr95_fast_midi_startup(RRSettings *settings);
RRMidiReadiness rr95_fast_midi_prepare(void);
void rr95_fast_midi_begin(void *outgoing_stream);
void rr95_fast_midi_end(void);
bool rr95_fast_midi_park(void *stream, void *device);
void *rr95_fast_midi_take(void *new_stream);
void rr95_fast_midi_release(void);

#endif
