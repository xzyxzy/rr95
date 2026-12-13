#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>
#include <mmsystem.h>

#include "../src/platform/posix/midi_synth.h"

static int failures;

#define CHECK(condition)                                                              \
    do {                                                                              \
        if (!(condition)) {                                                           \
            fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                               \
        }                                                                             \
    } while (0)

static double level(uint32_t frames)
{
    float *stereo = calloc((size_t)frames * 2, sizeof *stereo);
    if (!stereo) return -1;
    for (uint32_t i = 0; i < frames * 2; ++i) stereo[i] = 0.25f;
    rr95_midi_synth_mix(stereo, frames);
    double sum = 0;
    for (uint32_t i = 0; i < frames * 2; ++i) sum += ((double)stereo[i] - 0.25) * (stereo[i] - 0.25);
    free(stereo);
    return sqrt(sum / (frames * 2.0));
}

int main(void)
{
    HMIDIOUT out = NULL, second = NULL;
    CHECK(midiOutOpen(&out, MIDI_MAPPER, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR && out);
    bool playing = rr95_midi_synth_open();
#ifdef RR95_FLUIDSYNTH
    CHECK(playing);
#endif
    printf("midi synth: %s\n", playing ? "playing" : "silent, no FluidSynth or no soundfont");
    CHECK(level(4410) < 1e-6);
    CHECK(midiOutShortMsg(out, 0x7f3c90) == MMSYSERR_NOERROR);
    double note = level(22050);
    printf("middle C at full velocity: rms %.4f\n", note);
    CHECK(playing ? note > 0.001 : note < 1e-6);
    CHECK(midiOutOpen(&second, MIDI_MAPPER, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR && second);
    CHECK(midiOutClose(second) == MMSYSERR_NOERROR);
    CHECK(playing ? level(4410) > 0.001 : 1);
    CHECK(midiOutReset(out) == MMSYSERR_NOERROR);
    level(88200);
    double after = level(4410);
    printf("two seconds after the reset: rms %.6f\n", after);
    CHECK(after < 0.001);
    CHECK(midiOutClose(out) == MMSYSERR_NOERROR);
    CHECK(midiOutShortMsg(NULL, 0x7f3c90) == MMSYSERR_INVALHANDLE);
    return failures != 0;
}
