#ifndef RR95_PS1_SPU_H
#define RR95_PS1_SPU_H

#include <stdbool.h>
#include <stdint.h>

enum { RR_PS1_PROGRAMS = 128, RR_PS1_TONES = 16, RR_PS1_SAMPLES = 256,
       RR_PS1_ROOM_WORDS = 0x26c0 / 2, RR_PS1_FIR_SIZE = 64 };

typedef struct RRPS1Tone {
    uint16_t adsr1, adsr2, sample;
    uint8_t priority, mode, volume, pan, center, shift, low, high, bend_down, bend_up;
} RRPS1Tone;
typedef struct RRPS1Program {
    RRPS1Tone tones[RR_PS1_TONES];
    uint8_t count, volume, pan;
} RRPS1Program;
typedef struct RRPS1Sample { uint32_t offset, bytes; } RRPS1Sample;
typedef struct RRPS1Bank {
    uint8_t *body;
    uint32_t body_bytes;
    uint16_t sample_count;
    uint8_t volume, pan;
    RRPS1Program programs[RR_PS1_PROGRAMS];
    RRPS1Sample samples[RR_PS1_SAMPLES];
} RRPS1Bank;
typedef enum RRPS1Envelope { ATTACK, DECAY, SUSTAIN, RELEASE } RRPS1Envelope;
typedef struct RRPS1Voice {
    const RRPS1Tone *tone;
    uint32_t block, repeat, phase, pitch, counter;
    int32_t history[2], level, gain[2];
    int16_t decoded[28], window[4];
    uint8_t next, flags, channel, note, program, velocity;
    RRPS1Envelope envelope;
    bool active, held;
} RRPS1Voice;
typedef struct RRPS1Room {
    int16_t memory[RR_PS1_ROOM_WORDS], input[2][RR_PS1_FIR_SIZE], output[2][RR_PS1_FIR_SIZE];
    unsigned address, cursor;
} RRPS1Room;

static inline int16_t rr_ps1_saturate(int32_t value)
{ return (int16_t)(value > 32767 ? 32767 : value < -32768 ? -32768 : value); }
static inline int32_t rr_ps1_shift(int64_t value, unsigned bits)
{ return (int32_t)(value >= 0 ? value >> bits : -((-value + ((int64_t)1 << bits) - 1) >> bits)); }
static inline int32_t rr_ps1_multiply(int32_t a, int32_t b)
{ return rr_ps1_shift((int64_t)a * b, 15); }

bool rr95_ps1_decode_block(const uint8_t block[16], int16_t pcm[28], int32_t history[2]);
bool rr_ps1_bank_init(RRPS1Bank *bank, const void *header, uint32_t header_bytes,
                      const void *body, uint32_t body_bytes);
bool rr_ps1_bank_load(RRPS1Bank *bank, const char *header, const char *body);
void rr_ps1_bank_clear(RRPS1Bank *bank);
uint8_t *rr_ps1_read_file(const char *path, uint32_t *size);
void rr_ps1_voice_release(RRPS1Voice *voice);
int32_t rr_ps1_voice_sample(RRPS1Bank *bank, RRPS1Voice *voice);
void rr_ps1_room_sample(RRPS1Room *room, const int32_t input[2], int32_t output[2]);
/* libsnds quantizes fine notes to 1/16 semitone before its octave/table lookup. */
uint32_t rr_ps1_effect_pitch(const RRPS1Tone *tone, int note);
void rr_ps1_effect_begin(RRPS1Bank *bank, RRPS1Voice *voice, unsigned program, int note,
                         unsigned left, unsigned right);
void rr_ps1_effect_volume(RRPS1Voice *voice, unsigned left, unsigned right);

#endif
