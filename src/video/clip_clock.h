#ifndef RR95_VIDEO_CLIP_CLOCK_H
#define RR95_VIDEO_CLIP_CLOCK_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Clip time follows the wall clock, and moves to the audio position whenever a
 * fresh audio reading is more than RR_CLIP_SYNC_US away from it. A reading that
 * has not moved since the last one is ignored, so stalled audio never stops the clip. */
#define RR_CLIP_SYNC_US 40000u

typedef struct RRClipClock {
    int64_t origin_us;
    uint64_t held_us;
    bool running;
    bool have_audio;
    uint64_t last_audio_us;
    uint32_t resyncs;
} RRClipClock;

void rr_clip_clock_start(RRClipClock *clock, uint64_t now_ms, uint64_t at_us);
void rr_clip_clock_pause(RRClipClock *clock, uint64_t now_ms);
void rr_clip_clock_resume(RRClipClock *clock, uint64_t now_ms);
uint64_t rr_clip_clock_us(const RRClipClock *clock, uint64_t now_ms);
void rr_clip_clock_audio(RRClipClock *clock, uint64_t now_ms, uint64_t audio_us);
void rr_clip_clock_forget_audio(RRClipClock *clock);

#ifdef __cplusplus
}
#endif

#endif
