#ifndef RR95_SIREN_3DO_H
#define RR95_SIREN_3DO_H

#include <rr95/settings.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { RR_SIREN_PC, RR_SIREN_3DO, RR_SIREN_COUNT };
enum { RR_SIREN_WAIL, RR_SIREN_BLAST, RR_SIREN_PATCHES };
enum { RR_SIREN_MAX_POINTS = 16, RR_SIREN_DISTANCE_GAIN_MAX = 240 };

typedef struct RR3DOEnvelope {
    int count, sustain_begin, sustain_end, sustain_ms, unit_us;
    int time[RR_SIREN_MAX_POINTS], value[RR_SIREN_MAX_POINTS];
} RR3DOEnvelope;

typedef struct RR3DOSirenPatch {
    RR3DOEnvelope envelope;
    int frequency;
} RR3DOSirenPatch;

typedef struct RR3DOSirenVoice {
    RR3DOSirenPatch patches[RR_SIREN_PATCHES];
    uint32_t rate;
    int stage;
    uint64_t frames;
    uint32_t phase;
    unsigned cycle, switches;
    bool sounding, pending, stopping;
    float gain[2], target[2], hz;
} RR3DOSirenVoice;

bool rr95_siren_3do_parse(const uint8_t *data, size_t bytes, RR3DOSirenPatch patches[RR_SIREN_PATCHES]);
double rr95_siren_3do_envelope(const RR3DOEnvelope *envelope, double ms, unsigned *cycle);
double rr95_siren_3do_hz(const RR3DOSirenPatch *patch, double envelope_value);
double rr95_siren_3do_cycle_ms(const RR3DOEnvelope *envelope);
int rr95_siren_3do_volume(int distance_gain);
int rr95_siren_pc_volume(int distance_gain);
int rr95_siren_distance_gain(int pc_volume);
double rr95_siren_3do_decibels(int distance_gain);
double rr95_siren_pc_decibels(int distance_gain);
float rr95_siren_3do_peak(void);

void rr95_siren_3do_voice_init(RR3DOSirenVoice *voice, const RR3DOSirenPatch patches[RR_SIREN_PATCHES], uint32_t rate);
void rr95_siren_3do_voice_start(RR3DOSirenVoice *voice, int stage);
void rr95_siren_3do_voice_switch(RR3DOSirenVoice *voice);
void rr95_siren_3do_voice_level(RR3DOSirenVoice *voice, float left, float right);
void rr95_siren_3do_voice_stop(RR3DOSirenVoice *voice);
void rr95_siren_3do_voice_render(RR3DOSirenVoice *voice, float *stereo, uint32_t frames);

bool rr95_siren_3do_startup(RRSettings *settings, const char *exe_folder);
void rr95_siren_3do_shutdown(void);
int rr95_siren_choice(void);
bool rr95_siren_3do_available(void);
bool rr95_siren_select(int choice);
const char *rr95_siren_3do_path(void);

#endif
