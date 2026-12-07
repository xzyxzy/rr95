#ifndef RR95_NATIVE_120HZ_H
#define RR95_NATIVE_120HZ_H

#include <stdbool.h>
#include <stdint.h>
#include "rr95/settings.h"

typedef struct RRNative120Clock {
    uint64_t frequency, previous, remainder, pending, completed;
    uint32_t rate;
} RRNative120Clock;

bool rr95_native120_clock_start(RRNative120Clock *clock, uint64_t frequency, uint64_t now, uint32_t rate);
void rr95_native120_clock_advance(RRNative120Clock *clock, uint64_t now, uint32_t speed);
uint32_t rr95_native120_clock_take(RRNative120Clock *clock, uint32_t maximum);
void rr95_native120_clock_resume(RRNative120Clock *clock, uint64_t now);
void rr95_native120_clock_limit(RRNative120Clock *clock, uint32_t steps, uint32_t speed);
uint64_t rr95_native120_pause_deadline(uint64_t deadline, uint64_t now, uint64_t frequency);

bool rr95_native120_startup(RRSettings *settings);
bool rr95_native120_enabled(void);
void rr95_native120_configure(bool enabled);
void rr95_native120_focus(bool focused);
void rr95_native120_reset(void);

#endif
