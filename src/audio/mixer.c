#include "mixer.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define WRITE_LEAD_MS 10u

typedef struct SoundData {
    uint32_t references;
    uint32_t bytes;
    uint8_t bytes_data[];
} SoundData;

struct RRSound {
    RRMixer *mixer;
    SoundData *data;
    RRSoundFormat format;
    uint32_t block;
    uint32_t frames;
    uint64_t position;
    uint32_t frequency;
    int32_t volume;
    int32_t pan;
    float gain_left;
    float gain_right;
    bool playing;
    bool looping;
    RRSound *next;
};

struct RRMixer {
    uint32_t rate;
    RRMixerLock lock;
    RRSound *sounds;
    RRMixGenerator generator;
    void *generator_user;
    RRMixGenerator effects_generator;
    void *effects_user;
    RRMixGenerator tone_generator;
    void *tone_user;
};

static void enter(RRMixer *mixer)
{
    if (mixer->lock.lock) {
        mixer->lock.lock(mixer->lock.user);
    }
}

static void leave(RRMixer *mixer)
{
    if (mixer->lock.unlock) {
        mixer->lock.unlock(mixer->lock.user);
    }
}

float rr_audio_attenuation_gain(int32_t hundredths_db)
{
    if (hundredths_db >= 0) {
        return 1.0f;
    }
    if (hundredths_db <= RR_VOLUME_MIN) {
        return 0.0f;
    }
    return powf(10.0f, (float)hundredths_db / 2000.0f);
}

void rr_audio_pan_gains(int32_t pan, float *left, float *right)
{
    if (pan > RR_PAN_RIGHT) pan = RR_PAN_RIGHT;
    if (pan < RR_PAN_LEFT) pan = RR_PAN_LEFT;
    *left = pan > 0 ? rr_audio_attenuation_gain(-pan) : 1.0f;
    *right = pan < 0 ? rr_audio_attenuation_gain(pan) : 1.0f;
}

float rr_audio_sample_u8(uint8_t sample)
{
    return ((int)sample - 128) / 128.0f;
}

float rr_audio_sample_s16(int16_t sample)
{
    return sample / 32768.0f;
}

bool rr_audio_format_valid(const RRSoundFormat *format)
{
    return format && (format->channels == 1 || format->channels == 2) &&
           (format->bits == 8 || format->bits == 16) &&
           format->rate >= RR_FREQUENCY_MIN && format->rate <= RR_FREQUENCY_MAX;
}

bool rr_audio_lock_span(uint32_t size, uint32_t offset, uint32_t bytes, uint32_t *first, uint32_t *second)
{
    if (!size || offset >= size || !bytes || bytes > size) {
        return false;
    }
    uint32_t tail = size - offset;
    *first = bytes < tail ? bytes : tail;
    *second = bytes - *first;
    return true;
}

static void update_gains(RRSound *sound)
{
    float left, right;
    float gain = rr_audio_attenuation_gain(sound->volume);
    rr_audio_pan_gains(sound->pan, &left, &right);
    sound->gain_left = gain * left;
    sound->gain_right = gain * right;
}

RRMixer *rr_mixer_create(uint32_t output_rate, const RRMixerLock *lock)
{
    if (!output_rate) {
        return NULL;
    }
    RRMixer *mixer = calloc(1, sizeof *mixer);
    if (mixer) {
        mixer->rate = output_rate;
        if (lock) {
            mixer->lock = *lock;
        }
    }
    return mixer;
}

static void free_sound(RRSound *sound)
{
    if (--sound->data->references == 0) {
        free(sound->data);
    }
    free(sound);
}

void rr_mixer_destroy(RRMixer *mixer)
{
    if (!mixer) {
        return;
    }
    while (mixer->sounds) {
        RRSound *next = mixer->sounds->next;
        free_sound(mixer->sounds);
        mixer->sounds = next;
    }
    free(mixer);
}

static void frame_at(const RRSound *sound, uint32_t frame, float *left, float *right)
{
    const uint8_t *bytes = sound->data->bytes_data + (size_t)frame * sound->block;
    if (sound->format.bits == 8) {
        *left = rr_audio_sample_u8(bytes[0]);
        *right = sound->format.channels == 2 ? rr_audio_sample_u8(bytes[1]) : *left;
    } else {
        int16_t l, r;
        memcpy(&l, bytes, 2);
        *left = rr_audio_sample_s16(l);
        if (sound->format.channels == 2) {
            memcpy(&r, bytes + 2, 2);
            *right = rr_audio_sample_s16(r);
        } else {
            *right = *left;
        }
    }
}

static void mix_sound(RRSound *sound, uint32_t rate, float *out, uint32_t frames)
{
    uint64_t end = (uint64_t)sound->frames << 32;
    uint64_t step = ((uint64_t)sound->frequency << 32) / rate;
    for (uint32_t i = 0; i < frames; ++i) {
        uint32_t index = (uint32_t)(sound->position >> 32);
        uint32_t next = index + 1 < sound->frames ? index + 1 : (sound->looping ? 0 : index);
        float fraction = (float)(uint32_t)sound->position * (1.0f / 4294967296.0f);
        float l0, r0, l1, r1;
        frame_at(sound, index, &l0, &r0);
        frame_at(sound, next, &l1, &r1);
        out[2 * i] += (l0 + (l1 - l0) * fraction) * sound->gain_left;
        out[2 * i + 1] += (r0 + (r1 - r0) * fraction) * sound->gain_right;
        sound->position += step;
        if (sound->position >= end) {
            if (sound->looping) {
                sound->position %= end;
            } else {
                sound->playing = false;
                sound->position = 0;
                return;
            }
        }
    }
}

void rr_mixer_mix(RRMixer *mixer, float *stereo, uint32_t frames)
{
    memset(stereo, 0, (size_t)frames * 2 * sizeof *stereo);
    enter(mixer);
    for (RRSound *sound = mixer->sounds; sound; sound = sound->next) {
        if (sound->playing && sound->frames) {
            mix_sound(sound, mixer->rate, stereo, frames);
        }
    }
    if (mixer->generator) mixer->generator(mixer->generator_user, stereo, frames);
    if (mixer->effects_generator) mixer->effects_generator(mixer->effects_user, stereo, frames);
    if (mixer->tone_generator) mixer->tone_generator(mixer->tone_user, stereo, frames);
    leave(mixer);
    for (uint32_t i = 0; i < frames * 2; ++i) {
        if (stereo[i] > 1.0f) stereo[i] = 1.0f;
        if (stereo[i] < -1.0f) stereo[i] = -1.0f;
    }
}

void rr_mixer_set_generator(RRMixer *mixer, RRMixGenerator callback, void *user)
{
    if (!mixer) return;
    enter(mixer);
    mixer->generator = callback;
    mixer->generator_user = user;
    leave(mixer);
}

void rr_mixer_set_effects_generator(RRMixer *mixer, RRMixGenerator callback, void *user)
{
    if (!mixer) return;
    enter(mixer);
    mixer->effects_generator = callback;
    mixer->effects_user = user;
    leave(mixer);
}

void rr_mixer_set_tone_generator(RRMixer *mixer, RRMixGenerator callback, void *user)
{
    if (!mixer) return;
    enter(mixer);
    mixer->tone_generator = callback;
    mixer->tone_user = user;
    leave(mixer);
}

uint32_t rr_mixer_playing(RRMixer *mixer)
{
    uint32_t count = 0;
    enter(mixer);
    for (RRSound *sound = mixer->sounds; sound; sound = sound->next) {
        count += sound->playing;
    }
    leave(mixer);
    return count;
}

static RRSound *attach(RRMixer *mixer, SoundData *data, const RRSoundFormat *format)
{
    RRSound *sound = calloc(1, sizeof *sound);
    if (!sound) {
        return NULL;
    }
    sound->mixer = mixer;
    sound->data = data;
    sound->format = *format;
    sound->block = (uint32_t)format->channels * format->bits / 8;
    sound->frames = data->bytes / sound->block;
    sound->frequency = format->rate;
    update_gains(sound);
    enter(mixer);
    ++data->references;
    sound->next = mixer->sounds;
    mixer->sounds = sound;
    leave(mixer);
    return sound;
}

RRSound *rr_sound_create(RRMixer *mixer, const RRSoundFormat *format, uint32_t bytes)
{
    if (!mixer || !rr_audio_format_valid(format) || !bytes) {
        return NULL;
    }
    SoundData *data = malloc(sizeof *data + bytes);
    if (!data) {
        return NULL;
    }
    data->references = 0;
    data->bytes = bytes;
    memset(data->bytes_data, format->bits == 8 ? 0x80 : 0, bytes);
    RRSound *sound = attach(mixer, data, format);
    if (!sound) {
        free(data);
    }
    return sound;
}

RRSound *rr_sound_duplicate(RRSound *sound)
{
    if (!sound) {
        return NULL;
    }
    RRSound *copy = attach(sound->mixer, sound->data, &sound->format);
    if (copy) {
        enter(sound->mixer);
        copy->volume = sound->volume;
        copy->pan = sound->pan;
        copy->frequency = sound->frequency;
        update_gains(copy);
        leave(sound->mixer);
    }
    return copy;
}

void rr_sound_release(RRSound *sound)
{
    if (!sound) {
        return;
    }
    RRMixer *mixer = sound->mixer;
    enter(mixer);
    for (RRSound **link = &mixer->sounds; *link; link = &(*link)->next) {
        if (*link == sound) {
            *link = sound->next;
            break;
        }
    }
    free_sound(sound);
    leave(mixer);
}

uint8_t *rr_sound_data(RRSound *sound)
{
    return sound->data->bytes_data;
}

uint32_t rr_sound_bytes(const RRSound *sound)
{
    return sound->data->bytes;
}

RRSoundFormat rr_sound_format(const RRSound *sound)
{
    return sound->format;
}

void rr_sound_play(RRSound *sound, bool looping)
{
    enter(sound->mixer);
    sound->playing = true;
    sound->looping = looping;
    leave(sound->mixer);
}

void rr_sound_stop(RRSound *sound)
{
    enter(sound->mixer);
    sound->playing = false;
    leave(sound->mixer);
}

bool rr_sound_playing(RRSound *sound, bool *looping)
{
    enter(sound->mixer);
    bool playing = sound->playing;
    if (looping) {
        *looping = playing && sound->looping;
    }
    leave(sound->mixer);
    return playing;
}

bool rr_sound_set_position(RRSound *sound, uint32_t byte_offset)
{
    if (byte_offset >= sound->data->bytes) {
        return false;
    }
    enter(sound->mixer);
    uint32_t frame = byte_offset / sound->block;
    sound->position = frame < sound->frames ? (uint64_t)frame << 32 : 0;
    leave(sound->mixer);
    return true;
}

void rr_sound_position(RRSound *sound, uint32_t *play, uint32_t *write)
{
    enter(sound->mixer);
    uint32_t bytes = sound->frames ? sound->frames * sound->block : sound->data->bytes;
    uint32_t at = (uint32_t)(sound->position >> 32) * sound->block;
    uint32_t lead = 0;
    if (sound->playing) {
        lead = (uint32_t)((uint64_t)sound->frequency * WRITE_LEAD_MS / 1000u) * sound->block;
        if (lead >= bytes) {
            lead = bytes - 1;
        }
    }
    leave(sound->mixer);
    if (play) {
        *play = at;
    }
    if (write) {
        *write = (uint32_t)(((uint64_t)at + lead) % bytes);
    }
}

void rr_sound_set_volume(RRSound *sound, int32_t hundredths_db)
{
    enter(sound->mixer);
    sound->volume = hundredths_db;
    update_gains(sound);
    leave(sound->mixer);
}

void rr_sound_set_pan(RRSound *sound, int32_t pan)
{
    enter(sound->mixer);
    sound->pan = pan;
    update_gains(sound);
    leave(sound->mixer);
}

void rr_sound_set_frequency(RRSound *sound, uint32_t hz)
{
    enter(sound->mixer);
    sound->frequency = hz ? hz : sound->format.rate;
    leave(sound->mixer);
}

int32_t rr_sound_volume(RRSound *sound)
{
    return sound->volume;
}

int32_t rr_sound_pan(RRSound *sound)
{
    return sound->pan;
}

uint32_t rr_sound_frequency(RRSound *sound)
{
    return sound->frequency;
}
