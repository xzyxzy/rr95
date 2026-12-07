#ifndef RR95_AUDIO_MIXER_H
#define RR95_AUDIO_MIXER_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RR_VOLUME_MIN (-10000)
#define RR_PAN_LEFT (-10000)
#define RR_PAN_RIGHT 10000
#define RR_FREQUENCY_MIN 100u
#define RR_FREQUENCY_MAX 100000u

typedef struct RRMixer RRMixer;
typedef struct RRSound RRSound;
/* Add generated stereo at the mixer rate. Runs under the mixer lock, before clipping.
 * The callback must not allocate, block on I/O or call mixer APIs. */
typedef void (*RRMixGenerator)(void *user, float *stereo, uint32_t frames);

typedef struct RRSoundFormat {
    uint32_t rate;
    uint16_t channels;
    uint16_t bits;
} RRSoundFormat;

typedef struct RRMixerLock {
    void (*lock)(void *user);
    void (*unlock)(void *user);
    void *user;
} RRMixerLock;

float rr_audio_attenuation_gain(int32_t hundredths_db);
void rr_audio_pan_gains(int32_t pan, float *left, float *right);
float rr_audio_sample_u8(uint8_t sample);
float rr_audio_sample_s16(int16_t sample);
bool rr_audio_format_valid(const RRSoundFormat *format);
bool rr_audio_lock_span(uint32_t size, uint32_t offset, uint32_t bytes, uint32_t *first, uint32_t *second);

/* lock may be NULL when every call comes from one thread. */
RRMixer *rr_mixer_create(uint32_t output_rate, const RRMixerLock *lock);
void rr_mixer_destroy(RRMixer *mixer);
void rr_mixer_mix(RRMixer *mixer, float *stereo, uint32_t frames);
uint32_t rr_mixer_playing(RRMixer *mixer);
/* Clearing the generator waits for any callback in flight. */
void rr_mixer_set_generator(RRMixer *mixer, RRMixGenerator callback, void *user);
/* Independent effects source, with the same synchronization as the music generator. */
void rr_mixer_set_effects_generator(RRMixer *mixer, RRMixGenerator callback, void *user);
/* A third independent source for generated tones, synchronized the same way. */
void rr_mixer_set_tone_generator(RRMixer *mixer, RRMixGenerator callback, void *user);

RRSound *rr_sound_create(RRMixer *mixer, const RRSoundFormat *format, uint32_t bytes);
RRSound *rr_sound_duplicate(RRSound *sound);
void rr_sound_release(RRSound *sound);
uint8_t *rr_sound_data(RRSound *sound);
uint32_t rr_sound_bytes(const RRSound *sound);
RRSoundFormat rr_sound_format(const RRSound *sound);

void rr_sound_play(RRSound *sound, bool looping);
void rr_sound_stop(RRSound *sound);
bool rr_sound_playing(RRSound *sound, bool *looping);
bool rr_sound_set_position(RRSound *sound, uint32_t byte_offset);
void rr_sound_position(RRSound *sound, uint32_t *play, uint32_t *write);
void rr_sound_set_volume(RRSound *sound, int32_t hundredths_db);
void rr_sound_set_pan(RRSound *sound, int32_t pan);
void rr_sound_set_frequency(RRSound *sound, uint32_t hz);
int32_t rr_sound_volume(RRSound *sound);
int32_t rr_sound_pan(RRSound *sound);
uint32_t rr_sound_frequency(RRSound *sound);

#ifdef __cplusplus
}
#endif

#endif
