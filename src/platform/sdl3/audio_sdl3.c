#include "platform_sdl3.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

#define CHUNK_FRAMES 256

struct RRAudio {
    SDL_AudioStream *stream;
    RRAudioMixFn mix;
    void *user;
    char driver[64];
    float chunk[CHUNK_FRAMES * 2];
};

static char audio_error[512];

static void SDLCALL feed(void *userdata, SDL_AudioStream *stream, int additional, int total)
{
    (void)total;
    RRAudio *audio = userdata;
    int frames = additional / (int)(2 * sizeof(float));
    while (frames > 0) {
        int count = frames < CHUNK_FRAMES ? frames : CHUNK_FRAMES;
        audio->mix(audio->user, audio->chunk, (uint32_t)count);
        SDL_PutAudioStreamData(stream, audio->chunk, count * (int)(2 * sizeof(float)));
        frames -= count;
    }
}

static RRStatus audio_open(const RRAudioDesc *desc, RRAudio **out)
{
    if (!desc || !out || !desc->mix || !desc->sample_rate) {
        return RR_ERROR_ARGUMENT;
    }
    *out = NULL;
    RRAudio *audio = calloc(1, sizeof *audio);
    if (!audio) {
        return RR_ERROR_MEMORY;
    }
    audio->mix = desc->mix;
    audio->user = desc->user;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        snprintf(audio_error, sizeof audio_error, "SDL audio: %s", SDL_GetError());
        free(audio);
        return RR_ERROR_BACKEND;
    }
    SDL_AudioSpec spec = {SDL_AUDIO_F32, 2, (int)desc->sample_rate};
    audio->stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, audio);
    if (!audio->stream) {
        snprintf(audio_error, sizeof audio_error, "SDL audio device: %s", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        free(audio);
        return RR_ERROR_BACKEND;
    }
    const char *driver = SDL_GetCurrentAudioDriver();
    snprintf(audio->driver, sizeof audio->driver, "%s", driver ? driver : "unknown");
    if (!SDL_ResumeAudioStreamDevice(audio->stream)) {
        snprintf(audio_error, sizeof audio_error, "SDL audio resume: %s", SDL_GetError());
        SDL_DestroyAudioStream(audio->stream);
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        free(audio);
        return RR_ERROR_BACKEND;
    }
    *out = audio;
    return RR_OK;
}

static void audio_close(RRAudio *audio)
{
    if (!audio) {
        return;
    }
    SDL_DestroyAudioStream(audio->stream);
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    free(audio);
}

static RRStatus audio_set_paused(RRAudio *audio, bool paused)
{
    if (!audio) {
        return RR_ERROR_ARGUMENT;
    }
    bool ok = paused ? SDL_PauseAudioStreamDevice(audio->stream) : SDL_ResumeAudioStreamDevice(audio->stream);
    if (!ok) {
        snprintf(audio_error, sizeof audio_error, "SDL audio pause: %s", SDL_GetError());
        return RR_ERROR_BACKEND;
    }
    return RR_OK;
}

static const char *audio_last_error(void)
{
    return audio_error;
}

static const char *audio_driver_name(const RRAudio *audio)
{
    return audio ? audio->driver : "";
}

const RRAudioApi *rr_audio_sdl3(void)
{
    static const RRAudioApi api = {
        audio_open, audio_close, audio_set_paused, audio_last_error, audio_driver_name,
    };
    return &api;
}
