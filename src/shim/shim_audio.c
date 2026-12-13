#include "shim.h"
#include "../platform/sdl3/platform_sdl3.h"
#include "../features/background_audio.h"
#ifndef _WIN32
#include "../platform/posix/midi_synth.h"
#endif

#include <math.h>
#include <stdio.h>
#include <string.h>

#define OUTPUT_RATE 44100u

static CRITICAL_SECTION mixer_lock;
static bool mixer_lock_ready;
static RRMixer *mixer;
static RRAudio *output;
static const RRAudioApi *output_api;
static bool output_failed;
static volatile LONG midi_notes;

typedef struct Tap {
    FILE *file;
    uint64_t frames;
    uint64_t window_frames;
    float window_peak;
    double window_squares;
    uint32_t seconds;
} Tap;

static Tap tap;

static void lock_mixer(void *user)
{
    EnterCriticalSection(user);
}

static void unlock_mixer(void *user)
{
    LeaveCriticalSection(user);
}

static void write_u32(FILE *file, uint32_t value)
{
    uint8_t bytes[4] = {(uint8_t)value, (uint8_t)(value >> 8), (uint8_t)(value >> 16), (uint8_t)(value >> 24)};
    fwrite(bytes, 1, 4, file);
}

static void write_u16(FILE *file, uint16_t value)
{
    uint8_t bytes[2] = {(uint8_t)value, (uint8_t)(value >> 8)};
    fwrite(bytes, 1, 2, file);
}

static void write_wave_header(FILE *file, uint32_t data_bytes)
{
    fwrite("RIFF", 1, 4, file);
    write_u32(file, 36 + data_bytes);
    fwrite("WAVEfmt ", 1, 8, file);
    write_u32(file, 16);
    write_u16(file, 1);
    write_u16(file, 2);
    write_u32(file, OUTPUT_RATE);
    write_u32(file, OUTPUT_RATE * 4);
    write_u16(file, 4);
    write_u16(file, 16);
    fwrite("data", 1, 4, file);
    write_u32(file, data_bytes);
}

static void tap_frames(const float *stereo, uint32_t frames)
{
    int16_t samples[512];
    uint32_t done = 0;
    while (done < frames) {
        uint32_t count = frames - done < 256 ? frames - done : 256;
        for (uint32_t i = 0; i < count * 2; ++i) {
            float value = stereo[done * 2 + i];
            float magnitude = fabsf(value);
            if (magnitude > tap.window_peak) {
                tap.window_peak = magnitude;
            }
            tap.window_squares += (double)value * value;
            samples[i] = (int16_t)lrintf(value * 32767.0f);
        }
        fwrite(samples, sizeof samples[0], count * 2, tap.file);
        done += count;
        tap.window_frames += count;
        if (tap.window_frames >= OUTPUT_RATE) {
            double rms = sqrt(tap.window_squares / (double)(tap.window_frames * 2));
            uint64_t ms = g_shim.platform_api->ticks_ms(g_shim.platform) - g_shim.start_ms;
            shim_log("audio tap: second %u (game time %llu ms) peak %.4f rms %.4f, %u buffers playing, "
                     "%ld MIDI notes", tap.seconds, (unsigned long long)ms, tap.window_peak, rms,
                     rr_mixer_playing(mixer), InterlockedExchange(&midi_notes, 0));
            ++tap.seconds;
            tap.window_frames = 0;
            tap.window_peak = 0;
            tap.window_squares = 0;
        }
    }
    tap.frames += frames;
}

static void mix(void *user, float *stereo, uint32_t frames)
{
    (void)user;
    rr_mixer_mix(mixer, stereo, frames);
#ifndef _WIN32
    rr95_midi_synth_mix(stereo, frames);
#endif
    rr95_background_audio_mix(stereo, frames);
    if (tap.file) {
        tap_frames(stereo, frames);
    }
}

RRMixer *shim_audio_mixer(void)
{
    if (mixer || output_failed) {
        return mixer;
    }
    if (!mixer_lock_ready) {
        InitializeCriticalSection(&mixer_lock);
        mixer_lock_ready = true;
    }
    RRMixerLock lock = {lock_mixer, unlock_mixer, &mixer_lock};
    RRMixer *created = rr_mixer_create(OUTPUT_RATE, &lock);
    if (!created) {
        output_failed = true;
        return NULL;
    }
    if (g_shim.config.audio_tap_path) {
        tap.file = fopen(g_shim.config.audio_tap_path, "wb");
        if (tap.file) {
            write_wave_header(tap.file, 0);
        } else {
            shim_log("audio tap: cannot write %s", g_shim.config.audio_tap_path);
        }
    }
    mixer = created;
    output_api = rr_audio_sdl3();
    RRAudioDesc desc = {OUTPUT_RATE, mix, NULL};
    RRStatus status = output_api->open(&desc, &output);
    if (status != RR_OK) {
        shim_log("audio output unavailable: %s", output_api->last_error());
        output_failed = true;
        rr_mixer_destroy(mixer);
        mixer = NULL;
        return NULL;
    }
    shim_log("audio output open: %u Hz stereo float through SDL3 (%s driver)", OUTPUT_RATE,
             output_api->driver_name(output));
    return mixer;
}

void shim_audio_count_midi_note(void)
{
    InterlockedIncrement(&midi_notes);
}

void shim_audio_shutdown(void)
{
    if (output) {
        output_api->close(output);
        output = NULL;
    }
    if (tap.file) {
        uint64_t bytes = tap.frames * 4;
        if (bytes > 0xffffffffull - 36) {
            bytes = 0xffffffffull - 36;
        }
        fseek(tap.file, 0, SEEK_SET);
        write_wave_header(tap.file, (uint32_t)bytes);
        fclose(tap.file);
        shim_log("audio tap: wrote %llu frames to %s", (unsigned long long)tap.frames,
                 g_shim.config.audio_tap_path);
        tap.file = NULL;
    }
}
