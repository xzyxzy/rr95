#include "clip_clock.h"

#include <string.h>

void rr_clip_clock_start(RRClipClock *clock, uint64_t now_ms, uint64_t at_us)
{
    memset(clock, 0, sizeof *clock);
    clock->origin_us = (int64_t)(now_ms * 1000u) - (int64_t)at_us;
    clock->held_us = at_us;
    clock->running = true;
}

uint64_t rr_clip_clock_us(const RRClipClock *clock, uint64_t now_ms)
{
    if (!clock->running) {
        return clock->held_us;
    }
    int64_t value = (int64_t)(now_ms * 1000u) - clock->origin_us;
    return value < 0 ? 0 : (uint64_t)value;
}

void rr_clip_clock_pause(RRClipClock *clock, uint64_t now_ms)
{
    if (clock->running) {
        clock->held_us = rr_clip_clock_us(clock, now_ms);
        clock->running = false;
    }
    clock->have_audio = false;
}

void rr_clip_clock_resume(RRClipClock *clock, uint64_t now_ms)
{
    if (!clock->running) {
        clock->origin_us = (int64_t)(now_ms * 1000u) - (int64_t)clock->held_us;
        clock->running = true;
    }
    clock->have_audio = false;
}

void rr_clip_clock_audio(RRClipClock *clock, uint64_t now_ms, uint64_t audio_us)
{
    if (!clock->running) {
        return;
    }
    if (clock->have_audio && audio_us == clock->last_audio_us) {
        return;
    }
    clock->have_audio = true;
    clock->last_audio_us = audio_us;
    uint64_t video_us = rr_clip_clock_us(clock, now_ms);
    uint64_t drift = video_us > audio_us ? video_us - audio_us : audio_us - video_us;
    if (drift > RR_CLIP_SYNC_US) {
        clock->origin_us = (int64_t)(now_ms * 1000u) - (int64_t)audio_us;
        ++clock->resyncs;
    }
}

void rr_clip_clock_forget_audio(RRClipClock *clock)
{
    clock->have_audio = false;
}
