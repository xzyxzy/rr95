#ifndef RR95_AUDIO_H
#define RR95_AUDIO_H

#include <stdbool.h>
#include <stdint.h>
#include "rr95/status.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RRAudio RRAudio;

/*
 * Fills frames of interleaved stereo float samples in [-1, 1]. Runs on the
 * backend's audio thread, so it must not block on the main thread.
 */
typedef void (*RRAudioMixFn)(void *user, float *stereo, uint32_t frames);

typedef struct RRAudioDesc {
    uint32_t sample_rate;
    RRAudioMixFn mix;
    void *user;
} RRAudioDesc;

/* The output is always two channels of 32-bit float at desc->sample_rate. */
typedef struct RRAudioApi {
    RRStatus (*open)(const RRAudioDesc *, RRAudio **out);
    void (*close)(RRAudio *);
    RRStatus (*set_paused)(RRAudio *, bool paused);
    const char *(*last_error)(void);
    const char *(*driver_name)(const RRAudio *);
} RRAudioApi;

#ifdef __cplusplus
}
#endif

#endif
