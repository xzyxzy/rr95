#include "midi_stream.h"
#include "../common/byte_order.h"

#include <string.h>

#define GM_DEFAULT_CHANNEL_VOLUME 100
#define CC_VOLUME 7
#define CC_SUSTAIN 64
#define CC_ALL_SOUND_OFF 120
#define CC_ALL_NOTES_OFF 123

bool rr_midi_parse_event(const uint8_t *data, uint32_t bytes, uint32_t offset, RRMidiEvent *out)
{
    if (offset > bytes || bytes - offset < 12) {
        return false;
    }
    const uint8_t *p = data + offset;
    memset(out, 0, sizeof *out);
    out->delta = rr_le32(p);
    out->stream_id = rr_le32(p + 4);
    out->event = rr_le32(p + 8);
    out->type = (uint8_t)((out->event >> 24) & ~(RR_MEVT_F_CALLBACK >> 24));
    out->callback = (out->event & RR_MEVT_F_CALLBACK) != 0;
    out->next = offset + 12;
    if (out->event & RR_MEVT_F_LONG) {
        uint32_t length = out->event & 0xffffffu;
        uint32_t padded = (length + 3u) & ~3u;
        if (padded < length || bytes - out->next < padded) {
            return false;
        }
        out->payload = p + 12;
        out->payload_bytes = length;
        out->next += padded;
    }
    return true;
}

uint8_t rr_midi_scale_volume(uint8_t value, uint16_t volume)
{
    if (value > 127) value = 127;
    return (uint8_t)(((uint32_t)value * volume + RR_MIDI_FULL_VOLUME / 2) / RR_MIDI_FULL_VOLUME);
}

uint16_t rr_midi_volume_from_winmm(uint32_t winmm_volume)
{
    uint16_t left = (uint16_t)(winmm_volume & 0xffffu);
    uint16_t right = (uint16_t)(winmm_volume >> 16);
    return left > right ? left : right;
}

void rr_midi_init(RRMidiSequencer *sequencer)
{
    memset(sequencer, 0, sizeof *sequencer);
    sequencer->division = RR_MIDI_DEFAULT_DIVISION;
    sequencer->tempo = RR_MIDI_DEFAULT_TEMPO;
    sequencer->volume = RR_MIDI_FULL_VOLUME;
    memset(sequencer->channel_volume, GM_DEFAULT_CHANNEL_VOLUME, sizeof sequencer->channel_volume);
}

bool rr_midi_queue(RRMidiSequencer *sequencer, const uint8_t *data, uint32_t bytes, void *tag)
{
    if (sequencer->count == RR_MIDI_QUEUE) {
        return false;
    }
    RRMidiBuffer *slot = &sequencer->queue[(sequencer->head + sequencer->count) % RR_MIDI_QUEUE];
    slot->data = data;
    slot->bytes = bytes;
    slot->tag = tag;
    ++sequencer->count;
    return true;
}

static void send_short(const RRMidiOutput *output, uint32_t message)
{
    if (output && output->short_message) {
        output->short_message(output->user, message);
    }
}

static void controller(const RRMidiOutput *output, unsigned channel, unsigned number, unsigned value)
{
    send_short(output, (0xb0u | channel) | number << 8 | value << 16);
}

static void play_short(RRMidiSequencer *sequencer, uint32_t message, const RRMidiOutput *output)
{
    uint8_t status = (uint8_t)message;
    uint8_t data1 = (uint8_t)(message >> 8);
    if ((status & 0xf0) == 0xb0 && data1 == CC_VOLUME) {
        uint8_t value = (uint8_t)(message >> 16) & 0x7f;
        sequencer->channel_volume[status & 0x0f] = value;
        message = (message & 0xff00ffffu) | (uint32_t)rr_midi_scale_volume(value, sequencer->volume) << 16;
    }
    send_short(output, message);
}

static void fire(RRMidiSequencer *sequencer, const RRMidiBuffer *buffer, const RRMidiOutput *output)
{
    const RRMidiEvent *event = &sequencer->event;
    if (event->type == RR_MEVT_SHORTMSG) {
        play_short(sequencer, event->event & 0xffffffu, output);
    } else if (event->type == RR_MEVT_TEMPO) {
        uint32_t tempo = event->event & 0xffffffu;
        if (tempo) {
            sequencer->tempo = tempo;
        }
    } else if (event->type == RR_MEVT_LONGMSG && output && output->long_message) {
        output->long_message(output->user, event->payload, event->payload_bytes);
    }
    if (event->callback && output && output->position) {
        output->position(output->user, buffer->tag, sequencer->offset);
    }
}

static void *pop(RRMidiSequencer *sequencer)
{
    void *tag = sequencer->queue[sequencer->head].tag;
    sequencer->head = (sequencer->head + 1) % RR_MIDI_QUEUE;
    --sequencer->count;
    sequencer->offset = 0;
    sequencer->have_event = false;
    return tag;
}

uint32_t rr_midi_advance(RRMidiSequencer *sequencer, uint64_t microseconds, const RRMidiOutput *output,
                         void **done, uint32_t max_done)
{
    uint32_t finished = 0;
    sequencer->budget += microseconds * sequencer->division;
    while (sequencer->count) {
        RRMidiBuffer *buffer = &sequencer->queue[sequencer->head];
        if (!sequencer->have_event) {
            if (!rr_midi_parse_event(buffer->data, buffer->bytes, sequencer->offset, &sequencer->event)) {
                if (finished == max_done) {
                    return finished;
                }
                done[finished++] = pop(sequencer);
                continue;
            }
            sequencer->have_event = true;
        }
        uint64_t cost = (uint64_t)sequencer->event.delta * sequencer->tempo;
        if (sequencer->budget < cost) {
            return finished;
        }
        sequencer->budget -= cost;
        sequencer->ticks += sequencer->event.delta;
        fire(sequencer, buffer, output);
        sequencer->offset = sequencer->event.next;
        sequencer->have_event = false;
    }
    sequencer->budget = 0;
    return finished;
}

uint32_t rr_midi_take_all(RRMidiSequencer *sequencer, void **done, uint32_t max_done)
{
    uint32_t taken = 0;
    while (sequencer->count && taken < max_done) {
        done[taken++] = pop(sequencer);
    }
    sequencer->budget = 0;
    return taken;
}

void rr_midi_set_volume(RRMidiSequencer *sequencer, uint16_t volume, const RRMidiOutput *output)
{
    sequencer->volume = volume;
    rr_midi_restore_volumes(sequencer, output);
}

void rr_midi_restore_volumes(const RRMidiSequencer *sequencer, const RRMidiOutput *output)
{
    for (unsigned channel = 0; channel < 16; ++channel) {
        controller(output, channel, CC_VOLUME,
                   rr_midi_scale_volume(sequencer->channel_volume[channel], sequencer->volume));
    }
}

void rr_midi_silence(const RRMidiOutput *output)
{
    for (unsigned channel = 0; channel < 16; ++channel) {
        controller(output, channel, CC_SUSTAIN, 0);
        controller(output, channel, CC_ALL_NOTES_OFF, 0);
        controller(output, channel, CC_ALL_SOUND_OFF, 0);
    }
}
