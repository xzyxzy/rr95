#ifndef RR95_AUDIO_MIDI_STREAM_H
#define RR95_AUDIO_MIDI_STREAM_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RR_MIDI_QUEUE 256
#define RR_MIDI_DEFAULT_TEMPO 500000u
#define RR_MIDI_DEFAULT_DIVISION 96u
#define RR_MIDI_FULL_VOLUME 0xffffu

#define RR_MEVT_SHORTMSG 0x00u
#define RR_MEVT_TEMPO 0x01u
#define RR_MEVT_NOP 0x02u
#define RR_MEVT_LONGMSG 0x80u
#define RR_MEVT_F_CALLBACK 0x40000000u
#define RR_MEVT_F_LONG 0x80000000u

typedef struct RRMidiEvent {
    uint32_t delta;
    uint32_t stream_id;
    uint32_t event;
    uint8_t type;
    bool callback;
    const uint8_t *payload;
    uint32_t payload_bytes;
    uint32_t next;
} RRMidiEvent;

typedef struct RRMidiOutput {
    void (*short_message)(void *user, uint32_t message);
    void (*long_message)(void *user, const uint8_t *data, uint32_t bytes);
    void (*position)(void *user, void *tag, uint32_t offset);
    void *user;
} RRMidiOutput;

typedef struct RRMidiBuffer {
    const uint8_t *data;
    uint32_t bytes;
    void *tag;
} RRMidiBuffer;

typedef struct RRMidiSequencer {
    RRMidiBuffer queue[RR_MIDI_QUEUE];
    uint32_t head;
    uint32_t count;
    uint32_t offset;
    bool have_event;
    RRMidiEvent event;
    uint64_t budget;
    uint64_t ticks;
    uint32_t division;
    uint32_t tempo;
    uint16_t volume;
    uint8_t channel_volume[16];
} RRMidiSequencer;

/* Parses the MIDIEVENT at offset of a midiStreamOut buffer. False when truncated. */
bool rr_midi_parse_event(const uint8_t *data, uint32_t bytes, uint32_t offset, RRMidiEvent *out);
uint8_t rr_midi_scale_volume(uint8_t value, uint16_t volume);
uint16_t rr_midi_volume_from_winmm(uint32_t winmm_volume);

void rr_midi_init(RRMidiSequencer *sequencer);
bool rr_midi_queue(RRMidiSequencer *sequencer, const uint8_t *data, uint32_t bytes, void *tag);

/*
 * Plays the events due within microseconds and returns how many buffers
 * finished, writing their tags to done (at most max_done per call).
 */
uint32_t rr_midi_advance(RRMidiSequencer *sequencer, uint64_t microseconds, const RRMidiOutput *output,
                         void **done, uint32_t max_done);
uint32_t rr_midi_take_all(RRMidiSequencer *sequencer, void **done, uint32_t max_done);
void rr_midi_set_volume(RRMidiSequencer *sequencer, uint16_t volume, const RRMidiOutput *output);
void rr_midi_silence(const RRMidiOutput *output);
void rr_midi_restore_volumes(const RRMidiSequencer *sequencer, const RRMidiOutput *output);

#ifdef __cplusplus
}
#endif

#endif
