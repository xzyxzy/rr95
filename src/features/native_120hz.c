#include "native_120hz.h"
#include "frame_limit.h"
#include "../compat/native_120hz_bridge.h"
#include "../settings/feature_flags.h"
#include "lean_fix.h"
#include "race_detail.h"
#include "RACERFLOW.H"
#include "RENDERREC.H"
#include "RENDERVIEW.H"
#include "HAZARDANIM.H"
#include "ANIMREC.H"
#include "DYNFRAME.H"
#include "CAMERAFRAME.H"
#include "BIKEIMPACT.H"
#include "MAFSTREAM.H"
#if defined(_WIN64)
#include "../compat/maf_runtime_native.h"
#include "../compat/rran_native.h"
#include "../compat/scene_art_native.h"
#endif

#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

void shim_log(const char *format, ...);
extern int g_nBalanceLossTicks, g_nRaceEndDelay, g_nRaceTickCount;
extern int g_anNitroParams[6], DAT_0046dcd8;
extern struct Racer *g_pPlayerRacer;
extern BYTE g_bDemoMode;
int __fastcall GetSurfaceHeightAtOffset(struct RoadTile *tile, int lane, int z);
int __fastcall GetSineForAngle(DWORD angle);
void __fastcall RampRacerThrottleToTarget(struct Racer *bike, int target);
void __fastcall RampRacerBrakeToTarget(struct Racer *bike, int target);
void __fastcall IntegrateBikeLeanAngle(struct Racer *bike, int angle, int input);
void __fastcall QueueAudioEvent(DWORD type, const DWORD *position, const DWORD *velocity);
void __fastcall EndRaceWithOutcome(int state, int delay);

static bool enabled = true, active, managed, half_step, game_tick = true, drawing, allocation_failed;
static bool focused = true;
static uint64_t physical_step;
extern DWORD g_dwFrameCounter;
static void clear_contacts(void);
#ifndef RR95_NATIVE120_CORE_ONLY
static void clear_collision_art(void);
#endif
static void forget_contacts(void *entity);

enum { STATE_BUCKETS = 1024, CONTROL_REQUESTS = 4 };
typedef struct DriveRequest { bool brake; int target; } DriveRequest;
typedef struct NativeState {
    void *entity;
    struct NativeState *next;
    double fraction[RR120_CHANNEL_COUNT], previous_rise;
    int published[RR120_CHANNEL_COUNT];
    unsigned tracked;
    uint64_t moved;
    bool moving, lean_requested;
    int angle, input, request_count;
    DriveRequest requests[CONTROL_REQUESTS];
    int view_angle, draw_view_angle;
    void *draw_animation;
    int hazard_family, hazard_sequence;
} NativeState;

static NativeState *states[STATE_BUCKETS];

__attribute__((noinline)) static void trace_displacement(void *entity, int previous_lane, const char *phase)
{
    struct Entity *body = entity;
    shim_log("native120: large %s displacement, kind %lu, z %d, lane %d -> %d, rise %d, "
             "lateral %d, held %d, forward %d, vertical %d", phase, (unsigned long)body->dwKind,
             body->nZ, previous_lane, body->nLane, body->nRise, body->nLateralSpeed,
             body->nHeldLateralSpeed, body->nVelForward, body->nVerticalSpeed);
}

bool rr95_native120_clock_start(RRNative120Clock *clock, uint64_t frequency, uint64_t now, uint32_t rate)
{
    if (!clock || !frequency || frequency > UINT64_MAX / 2401 || !rate || rate > 120) return false;
    *clock = (RRNative120Clock){.frequency = frequency, .previous = now, .rate = rate};
    return true;
}

void rr95_native120_clock_advance(RRNative120Clock *clock, uint64_t now, uint32_t speed)
{
    if (!clock || !clock->frequency || now < clock->previous) return;
    uint64_t elapsed = now - clock->previous;
    clock->previous = now;
    if (speed < 1) speed = 1;
    if (speed > 20) speed = 20;
    uint64_t rate = (uint64_t)clock->rate * speed;
    uint64_t seconds = elapsed / clock->frequency;
    uint64_t part = elapsed % clock->frequency * rate + clock->remainder;
    clock->remainder = part % clock->frequency;
    uint64_t extra = part / clock->frequency;
    if (seconds > (UINT64_MAX - extra) / rate ||
        UINT64_MAX - clock->pending < seconds * rate + extra)
        clock->pending = UINT64_MAX;
    else clock->pending += seconds * rate + extra;
}

uint32_t rr95_native120_clock_take(RRNative120Clock *clock, uint32_t maximum)
{
    if (!clock) return 0;
    uint32_t count = clock->pending > maximum ? maximum : (uint32_t)clock->pending;
    clock->pending -= count;
    clock->completed += count;
    return count;
}

void rr95_native120_clock_resume(RRNative120Clock *clock, uint64_t now)
{
    if (!clock) return;
    clock->previous = now;
    clock->remainder = clock->pending = 0;
}

void rr95_native120_clock_limit(RRNative120Clock *clock, uint32_t steps, uint32_t speed)
{
    if (!clock) return;
    if (speed < 1) speed = 1;
    if (speed > 20) speed = 20;
    if (clock->pending > (uint64_t)steps * speed) clock->pending = (uint64_t)steps * speed;
}

uint64_t rr95_native120_pause_deadline(uint64_t deadline, uint64_t now, uint64_t frequency)
{
    return !deadline || (now > deadline && now - deadline > frequency) ? now : deadline;
}

static unsigned bucket(void *entity) { return ((uintptr_t)entity >> 4) % STATE_BUCKETS; }

static NativeState *state_for(void *entity)
{
    unsigned index = bucket(entity);
    NativeState *state = states[index];
    while (state && state->entity != entity) state = state->next;
    if (!state) {
        state = calloc(1, sizeof *state);
        if (!state) { allocation_failed = true; return NULL; }
        state->entity = entity;
        state->hazard_family = state->hazard_sequence = -1;
        state->next = states[index];
        states[index] = state;
    }
    return state;
}

static int *value_for(void *entity, RRNative120Channel channel)
{
    struct Entity *body = entity;
    struct Racer *bike = entity;
    switch (channel) {
    case RR120_SPEED: return &body->nSpeed;
    case RR120_DRIVE: return &bike->nDriveLevel;
    case RR120_LEAN: return &bike->nSteerLean;
    case RR120_LANE: return &body->nLane;
    case RR120_FORWARD: return &body->nZ;
    case RR120_VERTICAL: return &body->nVerticalSpeed;
    case RR120_RISE: return &body->nRise;
    case RR120_SMOOTH: return &body->nRiseSmooth;
    case RR120_GRIP: return &bike->nGripLossTimer;
    case RR120_BALANCE: return &g_nBalanceLossTicks;
    case RR120_PACE: return &bike->nPaceTicks;
    case RR120_REJOIN: return &bike->nRejoinDelay;
    default: return NULL;
    }
}

static void reconcile(NativeState *state)
{
    if (!state) return;
    for (int i = 0; i < RR120_CHANNEL_COUNT; ++i) {
        if ((state->tracked & (1u << i)) && *value_for(state->entity, (RRNative120Channel)i) != state->published[i])
            state->fraction[i] = 0;
    }
}

static void publish(NativeState *state)
{
    if (!state) return;
    for (int i = 0; i < RR120_CHANNEL_COUNT; ++i)
        if (state->tracked & (1u << i)) state->published[i] = *value_for(state->entity, (RRNative120Channel)i);
}

static double precise(NativeState *state, RRNative120Channel channel)
{
    int value = *value_for(state->entity, channel);
    if (!(state->tracked & (1u << channel))) {
        state->tracked |= 1u << channel;
        state->published[channel] = value;
    }
    return value + state->fraction[channel];
}

static int integral(double value)
{
    if (value > INT_MAX) return INT_MAX;
    if (value < INT_MIN) return INT_MIN;
    return (int)value;
}

static void store_value(NativeState *state, RRNative120Channel channel, double value)
{
    int whole = integral(value);
    *value_for(state->entity, channel) = whole;
    state->fraction[channel] = value - whole;
    state->tracked |= 1u << channel;
    state->published[channel] = whole;
}

void rr95_native120_forget(void *entity)
{
    if (!managed) return;
    forget_contacts(entity);
    NativeState **link = &states[bucket(entity)];
    while (*link && (*link)->entity != entity) link = &(*link)->next;
    if (*link) { NativeState *old = *link; *link = old->next; free(old); }
}

void rr95_native120_reset(void)
{
    for (unsigned i = 0; i < STATE_BUCKETS; ++i)
        while (states[i]) { NativeState *old = states[i]; states[i] = old->next; free(old); }
    clear_contacts();
#ifndef RR95_NATIVE120_CORE_ONLY
    clear_collision_art();
#endif
    active = managed = half_step = drawing = allocation_failed = false;
    game_tick = true;
    physical_step = 0;
}

bool rr95_native120_startup(RRSettings *settings)
{
    rr95_native120_reset();
    enabled = true;
    return rr_feature_flag_load_default(settings, "RR95Native120Hz", true, &enabled);
}

bool rr95_native120_enabled(void) { return enabled; }
void rr95_native120_configure(bool value) { enabled = value; }
bool rr95_native120_active(void) { return active; }
bool rr95_native120_managed(void) { return managed; }
bool rr95_native120_legacy_tick(void) { return !active || game_tick; }
bool rr95_native120_drawing(void) { return managed && drawing; }
double rr95_native120_time(void) { return active ? 1.0 + physical_step * 0.5 : g_nRaceTickCount; }

void rr95_native120_enter_step(uint64_t step, bool legacy_tick)
{
    active = managed = half_step = true;
    drawing = false;
    physical_step = step;
    game_tick = legacy_tick;
}

void rr95_native120_clear(void *entity, RRNative120Channel channel)
{
    if (!active || channel >= RR120_CHANNEL_COUNT) return;
    NativeState *state = state_for(entity);
    if (state) state->fraction[channel] = 0;
}

int rr95_native120_delta(void *entity, RRNative120Channel channel, int value)
{
    if (!active || !half_step) return value;
    NativeState *state = state_for(entity);
    if (!state) return value / 2;
    precise(state, channel);
    double amount = value * 0.5 + state->fraction[channel];
    int whole = integral(amount);
    state->fraction[channel] = amount - whole;
    state->published[channel] = (int)((unsigned)*value_for(entity, channel) + (unsigned)whole);
    return whole;
}

int rr95_native120_forward(void *entity, int original, int acceleration, int scale)
{
    if (!active || !half_step) return original;
    struct Entity *body = entity;
    NativeState *state = state_for(entity);
    if (!state) return original / 2;
    precise(state, RR120_FORWARD);
    double velocity = body->nVelForward;
    if (body->nVelForward == body->nSpeed) velocity += state->fraction[RR120_SPEED];
    double distance = (velocity * 0.5 - acceleration * 0.125) / 256.0 + state->fraction[RR120_FORWARD];
    int whole = integral(distance);
    state->fraction[RR120_FORWARD] = distance - whole;
    state->published[RR120_FORWARD] = (int)((unsigned)body->nZ + (unsigned)whole);
    return whole * scale;
}

int rr95_native120_hidden_forward(void *entity, int speed)
{
    if (!active || !half_step) return speed >> 8;
    NativeState *state = state_for(entity);
    if (!state) return speed / 512;
    precise(state, RR120_FORWARD);
    double distance = speed / 512.0 + state->fraction[RR120_FORWARD];
    int whole = integral(distance);
    state->fraction[RR120_FORWARD] = distance - whole;
    state->published[RR120_FORWARD] = (int)((unsigned)((struct Racer *)entity)->nZ + (unsigned)whole);
    return whole;
}

int rr95_native120_pace_speed(void *entity)
{
    struct Racer *bike = entity;
    if (!active) return (bike->nPaceDistance << 8) / bike->nPaceTicks;
    NativeState *state = state_for(entity);
    double ticks = state ? precise(state, RR120_PACE) : bike->nPaceTicks;
    return ticks > 0 ? integral(bike->nPaceDistance * 256.0 / ticks) : bike->nSpeed;
}

int rr95_native120_curve_speed(int curve, int gain, int elapsed)
{
    if (active && half_step) return integral((double)curve * gain / 128.0);
    return curve * gain / elapsed / 256;
}

int rr95_native120_lean_rate(int value)
{
    return active && half_step ? (int)((unsigned)value * 2u) : value;
}

int rr95_native120_rough_lean(void *entity, int lean, int coefficient)
{
    if (!active || !half_step) return coefficient * lean / 256;
    NativeState *state = state_for(entity);
    if (!state) return lean;
    double result = precise(state, RR120_LEAN) * sqrt(coefficient / 256.0);
    int whole = integral(result);
    state->fraction[RR120_LEAN] = result - whole;
    state->published[RR120_LEAN] = whole;
    return whole;
}

static bool capture_drive(struct Racer *bike, int target, bool brake)
{
    if (!active || half_step || drawing) return false;
    NativeState *state = state_for(bike);
    if (!state) return true;
    if (state->request_count < CONTROL_REQUESTS)
        state->requests[state->request_count++] = (DriveRequest){brake, target};
    else state->requests[CONTROL_REQUESTS - 1] = (DriveRequest){brake, target};
    return true;
}

bool rr95_native120_capture_throttle(void *entity, int target)
{
    struct Racer *bike = entity;
    if (capture_drive(bike, target, false)) return true;
    if (!active || !half_step) return false;
    if ((bike->bFlags & RACER_FLOW_FINISHED) || (bike == g_pPlayerRacer && g_nRaceEndDelay > 0)) {
        RampRacerBrakeToTarget(bike, bike->nBrakeMax);
        return true;
    }
    NativeState *state = state_for(bike);
    if (!state) return true;
    double throttle = precise(state, RR120_DRIVE);
    if (target > bike->nThrottleMax) target = bike->nThrottleMax;
    if (throttle < target) {
        throttle += bike->nThrottleRiseStep * 0.5;
        if (throttle > target) throttle = target;
    } else if (throttle > target) {
        throttle -= bike->nThrottleFallStep * 0.5;
        if (throttle < target) throttle = target;
    }
    if (!bike->bDriveCut) {
        if (throttle > 0) {
            bike->nDriveForce = integral(floor(bike->aanGear[bike->nGear][1] * throttle / 65536.0));
            if (bike->bFlags & 0x20) bike->nDriveForce = bike->nDriveForce * g_anNitroParams[1] >> 8;
        } else bike->nDriveForce = integral(floor(throttle / 256.0));
    } else bike->nDriveForce = 0;
    store_value(state, RR120_DRIVE, throttle);
    return true;
}

bool rr95_native120_capture_brake(void *entity, int target)
{
    struct Racer *bike = entity;
    if (capture_drive(bike, target, true)) return true;
    if (!active || !half_step) return false;
    NativeState *state = state_for(bike);
    if (!state) return true;
    double brake = precise(state, RR120_DRIVE);
    if (bike->nSpeed) {
        if (bike->bFlags & 0x10) target = bike->nBrakeMax * 0x180 / 256;
        else if (target < bike->nBrakeMax) target = bike->nBrakeMax;
        if (brake < target) {
            double step = bike->nBrakeRiseStep * 0.5;
            if (step < brake - target) brake -= step;
            else brake = target;
        } else if (brake > target) {
            double step = bike->nBrakeFallStep * 0.5;
            if (brake > step) brake += step;
            else brake = target;
        }
    } else brake = 0;
    bike->nDriveForce = integral(floor((bike->nSpeed < 0 ? -brake : brake) / 256.0));
    store_value(state, RR120_DRIVE, brake);
    return true;
}

bool rr95_native120_capture_lean(void *entity, int angle, int input)
{
    if (!active) return false;
    struct Racer *bike = entity;
    NativeState *state = state_for(bike);
    if (!state) return true;
    if (!half_step && !drawing) {
        state->lean_requested = true;
        state->angle = angle;
        state->input = input;
        return true;
    }
    if (!half_step) return false;
    if (bike->nSpeed <= 0) {
        bike->nSteerForce = bike->nLateralSpeed = 0;
        return true;
    }
    if (angle > ANGLE_FULL_TURN / 8) angle = ANGLE_FULL_TURN / 8;
    if (angle < -ANGLE_FULL_TURN / 8) angle = -ANGLE_FULL_TURN / 8;
    int target = (GetSineForAngle(ANGLE_TO_SINE_INDEX(angle)) / 256 * bike->nSpeed) / bike->nLeanToLateral;
    int limit = bike->nLeanLimit + (input ? bike->nLeanLimit / 4 : 0);
    if (target > limit) target = limit;
    if (target < -limit) target = -limit;
    double lean = precise(state, RR120_LEAN);
    bike->nPrevSteerLean = integral(lean);
    double step = (target && abs(target) > fabs(lean) ? bike->nLeanInStep : bike->nLeanOutStep) * 0.5;
    if (lean > target) {
        if (lean - target > step) {
            if (input < 0) lean -= bike->nLeanGainWith * step / 256;
            if (input > 0) lean -= bike->nLeanGainAgainst * step / 256;
            else if (!rr95_lean_fix_enabled() || !input) lean -= step;
        } else lean = target;
    } else if (lean < target) {
        if (target - lean > step) {
            if (input > 0) lean += bike->nLeanGainWith * step / 256;
            if (input < 0) lean += bike->nLeanGainAgainst * step / 256;
            else if (!rr95_lean_fix_enabled() || !input) lean += step;
        } else lean = target;
    }
    store_value(state, RR120_LEAN, lean);
    bike->nLateralSpeed = integral(lean / 256.0) * bike->nLeanToLateral;
    return true;
}

static void reset_controls(struct Racer *bike)
{
    NativeState *state = state_for(bike);
    if (state) { state->request_count = 0; state->lean_requested = false; }
}

static void replay_controls(struct Racer *bike, NativeState *state)
{
    if (!state || bike->nMountState) return;
    for (int i = 0; i < state->request_count; ++i) {
        DriveRequest request = state->requests[i];
        if (request.brake) RampRacerBrakeToTarget(bike, request.target);
        else RampRacerThrottleToTarget(bike, request.target);
    }
    if (state->lean_requested) IntegrateBikeLeanAngle(bike, state->angle, state->input);
}

void rr95_native120_begin_behavior(void *entity)
{
    if (!active) return;
    half_step = false;
    reset_controls(entity);
}

void rr95_native120_begin_motion(void *entity)
{
    if (!active) return;
    half_step = true;
    NativeState *state = state_for(entity);
    if (!state) return;
    reconcile(state);
    struct Entity *body = entity;
    if (body->dwKind == 4) replay_controls(entity, state);
    state->moving = true;
    state->moved = physical_step;
    state->previous_rise = body->nRise + state->fraction[RR120_RISE];
}

void rr95_native120_end_motion(void *entity)
{
    if (!active) return;
    NativeState *state = state_for(entity);
    reconcile(state);
    publish(state);
}

bool rr95_native120_vertical(void *entity)
{
    if (!active || !half_step) return false;
    enum { BIKE = 4, RIDER = 8, ROADSIDE = 0x20, HARD_SURFACE = 1 };
    struct Entity *body = entity;
    NativeState *state = state_for(body);
    if (!state) return true;
    int height = GetSurfaceHeightAtOffset((struct RoadTile *)body->pStepToTile, body->nLane, body->nStepToZ);
    body->nHeight = height;
    if (body->dwKind & ROADSIDE) {
        body->nVerticalSpeed = body->nRise = 0;
        body->nGroundContact = DAT_0046dcd8;
        rr95_native120_clear(body, RR120_VERTICAL);
        rr95_native120_clear(body, RR120_RISE);
        return true;
    }
    double velocity = precise(state, RR120_VERTICAL);
    double shift = (height - body->nPrevHeight) * 256.0 + body->nStepRise;
    double threshold = body->nContactSlack;
    /* Keep the legacy start-of-tick velocity convention without lifting a grounded bike. */
    double compression = precise(state, RR120_RISE) + velocity * 0.5 - shift;
    if (!body->nGroundContact || compression > threshold) compression -= body->nVerticalAccel * 0.125;
    double rise = compression * sqrt(100.0 / 99.0);
    velocity += body->nVerticalAccel * 0.5;
    store_value(state, RR120_VERTICAL, velocity);
    double previous = state->moving && state->moved == physical_step ? state->previous_rise : body->nPrevRise;
    if (threshold >= compression) {
        bool landing = threshold < previous;
        if (landing && velocity < body->nBounceSpeed) {
            if (body->dwKind == BIKE) {
                struct Racer *bike = entity;
                int roll = ((integral(fabs(velocity)) * bike->nSteerLean) >> 12) + 1;
                int limit = bike->nLeanLimit * 2;
                bike->nSteerLean = roll > limit ? limit : roll < -limit ? -limit : roll;
                rr95_native120_clear(bike, RR120_LEAN);
            }
            double bounce = -body->nBounceScale * velocity / 256.0;
            int grade = ((struct RoadTile *)body->pStepToTile)->nGrade;
            bounce += (body->nSpeed >= 0 ? grade + 5 : -5 - grade) * (body->nSpeed >> 7);
            store_value(state, RR120_VERTICAL, bounce);
            body->nVerticalAccel = -body->nGravity * 2;
            body->nGroundContact = DAT_0046dcd8;
            store_value(state, RR120_SMOOTH, -0x1000);
            if (body == (struct Entity *)g_pPlayerRacer) QueueAudioEvent(20, (DWORD *)&body->nZ, (DWORD *)&body->nSpeed);
            else if (body->dwKind == RIDER) rise = 0;
        } else {
            if (landing) body->bSkid = 1;
            store_value(state, RR120_VERTICAL, shift * 2);
            int contact = ((((struct RoadTile *)body->pStepToTile)->nGrade -
                            ((struct RoadTile *)body->pStepFromTile)->nGrade) * body->nSpeed / 256) / 8 + DAT_0046dcd8;
            body->nGroundContact = contact < 0 ? 0 : contact;
        }
        rise = 0;
    } else {
        if (body->dwKind == BIKE) ((struct Racer *)body)->bSteerFlags |= 0x20;
        if (threshold > previous) {
            int limit = body->nGravity * body->nRiseLimit;
            if (velocity > limit) store_value(state, RR120_VERTICAL, limit);
            if (compression >= 0x4600 && (body->dwKind == BIKE || body->dwKind == RIDER)) {
                struct Racer *bike = body->dwKind == BIKE ? (struct Racer *)body : ((struct Rider *)body)->pBike;
                if (((struct RoadTile *)body->pStepToTile)->bShape == HARD_SURFACE) {
                    ApplyBikeImpact(bike, 0x2000000, 0x2000000, IMPACT_HARD);
                    if (bike == g_pPlayerRacer) EndRaceWithOutcome(5, 180);
                }
                int rider_impulse[3] = {0, 0, -80}, bike_impulse[3] = {0, 0, 80};
                ThrowRiderFromBike(bike, rider_impulse, bike_impulse, IMPACT_FALL);
                rise = 0;
            }
        }
        body->nGroundContact = 0;
        body->nVerticalAccel = -body->nGravity;
    }
    store_value(state, RR120_RISE, rise);
    double smooth = precise(state, RR120_SMOOTH);
    smooth += (rise - smooth) * (1.0 - sqrt(63.0 / 64.0));
    if (smooth > 0x2000) smooth = 0x2000;
    if (smooth < -0x2000) smooth = -0x2000;
    store_value(state, RR120_SMOOTH, smooth);
    body->nRiseSmoothDelta = body->nRiseSmooth - body->nRise;
    return true;
}

typedef struct NativeContact {
    void *first, *second;
    int first_z, first_lane, second_z, second_lane;
    int first_before, second_before;
    uint64_t seen, evaluated, effect_step;
    bool effects;
    struct NativeContact *next;
} NativeContact;

static NativeContact *contacts[STATE_BUCKETS];
static NativeContact *current_contact;

static unsigned contact_bucket(void *first, void *second)
{
    return (bucket(first) ^ bucket(second)) % STATE_BUCKETS;
}

static NativeContact *contact_for(void *first, void *second, bool create)
{
    if ((uintptr_t)first > (uintptr_t)second) { void *swap = first; first = second; second = swap; }
    unsigned index = contact_bucket(first, second);
    struct Entity *a = first, *b = second;
    int az = a->dwKind <= 2 ? a->nZ : 0, ax = a->dwKind <= 2 ? a->nLane : 0;
    int bz = b->dwKind <= 2 ? b->nZ : 0, bx = b->dwKind <= 2 ? b->nLane : 0;
    NativeContact *contact = contacts[index];
    while (contact && (contact->first != first || contact->second != second ||
                      contact->first_z != az || contact->first_lane != ax ||
                      contact->second_z != bz || contact->second_lane != bx)) contact = contact->next;
    if (!contact && create) {
        for (NativeContact **link = &contacts[index]; *link;) {
            NativeContact *old = *link;
            if (old != current_contact && old->seen != UINT64_MAX && old->seen + 1 < physical_step) {
                *link = old->next;
                free(old);
            } else {
                link = &old->next;
            }
        }
        contact = calloc(1, sizeof *contact);
        if (!contact) { allocation_failed = true; return NULL; }
        *contact = (NativeContact){.first = first, .second = second, .first_z = az, .first_lane = ax,
            .second_z = bz, .second_lane = bx, .seen = UINT64_MAX,
            .next = contacts[index]};
        contacts[index] = contact;
    }
    return contact;
}

static void forget_contacts(void *entity)
{
    for (unsigned i = 0; i < STATE_BUCKETS; ++i) {
        NativeContact **link = &contacts[i];
        while (*link) {
            NativeContact *contact = *link;
            if (contact->first == entity || contact->second == entity) {
                if (current_contact == contact) current_contact = NULL;
                *link = contact->next;
                free(contact);
            }
            else link = &contact->next;
        }
    }
}

static void clear_contacts(void)
{
    current_contact = NULL;
    for (unsigned i = 0; i < STATE_BUCKETS; ++i)
        while (contacts[i]) { NativeContact *old = contacts[i]; contacts[i] = old->next; free(old); }
}

void rr95_native120_contact(void *entity, void *other)
{
    if (!active || !half_step) return;
    NativeContact *contact = contact_for(entity, other, true);
    current_contact = contact;
    if (!contact || contact->evaluated == physical_step) return;
    contact->first_before = ((struct Entity *)contact->first)->nLane;
    contact->second_before = ((struct Entity *)contact->second)->nLane;
    contact->effects = contact->seen + 1 != physical_step || physical_step - contact->effect_step >= 2;
    contact->seen = contact->evaluated = physical_step;
    if (contact->effects) contact->effect_step = physical_step;
}

bool rr95_native120_contact_effects(void *entity, void *other)
{
    if (!active || !half_step) return true;
    /* ResolveCollision can move the synthetic obstacle; keep its pre-solve identity. */
    if (current_contact && current_contact->evaluated == physical_step &&
        ((current_contact->first == entity && current_contact->second == other) ||
         (current_contact->first == other && current_contact->second == entity))) return current_contact->effects;
    NativeContact *contact = contact_for(entity, other, false);
    return !contact || contact->effects;
}

void rr95_native120_contact_end(void *entity, void *other)
{
    if (active && current_contact) {
        struct Entity *first = current_contact->first, *second = current_contact->second;
        if (fabs((double)first->nLane - current_contact->first_before) > 0x20000)
            trace_displacement(first, current_contact->first_before, "collision");
        if (fabs((double)second->nLane - current_contact->second_before) > 0x20000)
            trace_displacement(second, current_contact->second_before, "collision");
    }
    if (rr95_native120_contact_effects(entity, other)) return;
    struct Entity *a = entity, *b = other;
    a->nImpulseForward = a->nImpulseLateral = a->nImpulseVertical = 0;
    b->nImpulseForward = b->nImpulseLateral = b->nImpulseVertical = 0;
    a->bContactSides = b->bContactSides = 0;
}

bool rr95_native120_updated(void *entity, uint32_t original_frame)
{
    if (!active) return (uint32_t)((struct Entity *)entity)->nLastFrame == original_frame;
    NativeState *state = state_for(entity);
    return state && state->moving && state->moved == physical_step;
}

void rr95_native120_focus(bool has_focus) { focused = has_focus; }

#ifndef RR95_NATIVE120_CORE_ONLY
#include "../shim/shim.h"
#include "../compat/race_state.h"
#include "../compat/widescreen_bridge.h"
#include "../compat/opponents_bridge.h"
#include "RACEFADE.H"
#include "RACEWIRE.H"
#include "OBJPOOL.H"
#include "RENDERVIEW.H"
#include "HAZARDANIM.H"
#include "ANIMREC.H"
#include "DYNFRAME.H"

extern ObjList *g_pEntityList;
extern BYTE g_bEntityReleasePending, g_bRaceOver, g_bGamePaused, g_bSuppressFramesCatchUp;
extern BYTE g_bHasJoinedNetwork, g_bIsNetworkHost, g_bRaceMessageIsPinned;
extern DWORD g_dwInputMask, g_dwNetRemoteFrame;
DWORD PollInput(void);
extern int g_nTrackPosition, g_nRenderFarClip, g_nTrackScrollBase;
extern int g_nFrameTally, g_nLastFrameTally, g_nCountdownStart, g_nCountdownRemaining;
extern int g_nVisibleEntityCount;
extern DWORD g_dwCameraLift, g_dwCameraPullback;
extern struct RingSegment *g_pSegmentTable[128];
extern int g_nMafStreamCount, g_anMafBankFamily[MAF_STREAM_BANKS];
extern DWORD g_adwMafBankLock[MAF_STREAM_BANKS];
extern LPDIRECTDRAWPALETTE g_pScreenPalette;
void ReleaseDeadEntities(void);
void __fastcall ScheduleEntityPoolReturn(struct Entity *entity);
void __fastcall SortEntities(ObjNode **head);
BYTE __fastcall DetectCollisions(ObjNode **head);
void AdjustRacerPacingByPlace(void);
void __fastcall HandlePlayerRacerInput(struct Rider *rider);
void __fastcall UpdateRacerStateMachine(struct Rider *rider);
void ProcessGameTick(void);
void UpdateRenderList(void);
void UpdateNitroGauge(void);
void ServiceRaceAudio(void);
int __fastcall StepRaceFrame(int ticks);
void RenderGameScreen(void);
BYTE IsCopReleasePending(void);
void __fastcall SetCopReleasePending(BYTE value);
void ReleaseCopRacer(void);
BYTE IsCopAnnouncementPending(void);
void ProcessNetworkTransition(void);
void LockNetworkState(void);
char HaveAllClientsFinished(void);
int __fastcall ComputeVectorAngle(int x, int y);

static int camera_origin, camera_velocity;
static bool saved_half_step;
static uint64_t pause_deadline;
static uint32_t presentation_rate = 120;
static void prepare_collision_art(void);

static void leave_entity(struct Entity *entity, int reason)
{
    if (entity->pfnLeave) entity->pfnLeave(entity, reason);
    else ScheduleEntityPoolReturn(entity);
}

static void schedule_entity(struct Entity *entity)
{
    int distance = (entity->nZ - g_nTrackPosition) / 256;
    int interval = entity->nInterval;
    if (entity->pfnMove && (entity->dwKind & 0x3c)) {
        if (rr95_race_detail_full_rate(entity->dwKind)) {
            interval = 1;
        } else if (entity->dwKind == 0x10) {
            DWORD direction = ((struct TrafficVehicle *)entity)->dwDirection;
            interval = 2;
            if (direction & 1) {
                if (distance > 3) interval = (distance + 1) / 4 + 2;
                else if (distance < -1) interval = (-1 - distance) / 2 + 2;
            } else {
                if (!direction) {
                    if (distance > 3) interval = (distance - 3) / 4 + 2;
                    else if (distance < -2) interval = (-2 - distance) / 2 + 2;
                    else if (abs(g_pPlayerRacer->nVelForward - entity->nVelForward) < 2000) interval = 1;
                } else {
                    if (distance > 8) interval = (distance + 1) / 4 + 2;
                    else if (distance < -4) interval = (-4 - distance) / 2 + 2;
                }
                if (entity->nSpeed < 2000) ++interval;
                if (distance < 38 && distance > -3) { if (interval >= 6) interval = 6; }
                else { interval *= 4; if (interval >= 60) interval = 60; }
            }
        } else if (entity->dwKind & 0x0c) {
            interval = 1;
            if (!entity->pTile) interval = 30;
            else {
                if (distance > 3) interval = (distance + 1) / 4 + 1;
                else if (distance < -2) interval = (-2 - distance) / 4 + 1;
                if (g_dwFrameCounter < 300 && entity->nSpeed < 0x1800 &&
                    entity != (struct Entity *)g_pPlayerRacer && entity != (struct Entity *)g_pPlayerRacer->pRider) {
                    ++interval;
                    if (entity->nSpeed < 0x1000) ++interval;
                    if (entity->nSpeed < 0x800) interval += 2;
                }
                if (interval > 8) interval = 8;
            }
        } else {
            if (distance > 3) interval = (distance + 1) / 2;
            else if (distance < -2) interval = 1 - distance;
            else interval = 1;
        }
        entity->nInterval = interval;
    }
    entity->nWakeFrame = (int)g_dwFrameCounter + interval;
}

void rr95_native120_state_machine(void *entity)
{
    struct Rider *rider = entity;
    if (!active) { UpdateRacerStateMachine(rider); return; }
    bool previous = half_step;
    half_step = false;
    reset_controls(rider->pBike);
    UpdateRacerStateMachine(rider);
    half_step = previous;
}

static int artwork_family(unsigned shape)
{
    unsigned bank = (shape & MAF_ENTRY_BANK_MASK) >> MAF_ENTRY_BANK_SHIFT;
#if defined(_WIN64)
    return rr95_maf_resident_family(bank);
#else
    if (bank >= MAF_STREAM_BANKS || bank >= (unsigned)g_nMafStreamCount || g_adwMafBankLock[bank]) return -1;
    return g_anMafBankFamily[bank];
#endif
}

static int hazard_family(struct HazardActor *actor)
{
    return artwork_family(actor->dwArt);
}

static void clear_hazard_animation(struct HazardActor *actor)
{
    actor->bAnimReady = 0;
    memset(&actor->dwAnimCans, 0, ENTITY_ANIM_BYTES);
    memset(actor->apSequences, 0, sizeof actor->apSequences);
    AnimChannel *channel = (AnimChannel *)&actor->dwAnimCans;
    channel->ppSequences = (AnimFrame **)actor->apSequences;
    channel->bSeq = channel->bNextSeq = 0xff;
    actor->pSpriteShape = NULL;
}

void rr95_native120_prepare_hazard(void *entity)
{
    if (!managed) return;
    struct HazardActor *actor = entity;
    NativeState *state = state_for(entity);
    if (!state) return;
#if defined(_WIN64)
    rr95_hazard_art_current(actor);
#endif
    AnimChannel *channel = (AnimChannel *)&actor->dwAnimCans;
    int family = hazard_family(actor);
    if (actor->bAnimReady && state->hazard_family < 0 && family >= 0 &&
        channel->chunks.pAnim == GetMafLeaf(actor->dwArt, MAF_TABLE_HAZARD, HAZARD_LEAF_ANIM) &&
        channel->chunks.pCans == GetMafLeaf(actor->dwArt, MAF_TABLE_HAZARD, HAZARD_LEAF_CANS)) {
        state->hazard_family = family;
    }
    if (actor->bAnimReady) {
        if (channel->bSeq < 7) state->hazard_sequence = channel->bSeq;
        if (family < 0 || state->hazard_family != family) clear_hazard_animation(actor);
    }
    /* A spawned actor can be 80 tiles ahead, before its artwork's family is loaded. */
    int depth = actor->nZ - g_nCameraZ;
    if ((!game_tick && active) || actor->bAnimReady || family < 0 || depth < -512 || depth >= 0x2000) return;
    InitializeHazardActorAnims(actor);
    if (actor->bAnimReady) {
        if (hazard_family(actor) == family) {
            state->hazard_family = family;
            int sequence = actor->nKind == 10 && actor->nState == 7 ? 6 : state->hazard_sequence;
            if (sequence >= 0 && sequence < 7 && channel->bSeq != sequence && actor->apSequences[sequence] &&
                SetRiderAnimSequence(channel, (char)sequence)) TickAnimSequenceState(channel);
        } else clear_hazard_animation(actor);
    }
}

bool rr95_native120_hazard_ready(void *entity)
{
    if (!managed) return true;
    struct HazardActor *actor = entity;
    NativeState *state = state_for(entity);
    int family = hazard_family(actor);
    return state && actor->bAnimReady && family >= 0 && state->hazard_family == family;
}

void rr95_native120_entities(void)
{
    if (g_bEntityReleasePending) ReleaseDeadEntities();
    if (game_tick) prepare_collision_art();
    struct Entity *head = (struct Entity *)g_pEntityList->pHead;
    struct Entity *entity = (struct Entity *)g_pEntityList->pTail->pPrev;
    while (entity != head) {
        struct Entity *previous = (struct Entity *)entity->pPrev;
        NativeState *state = state_for(entity);
        if (!state) return;
        reconcile(state);
        state->moving = false;
        bool due = game_tick && entity->nWakeFrame <= (int)g_dwFrameCounter;
        bool player = entity == (struct Entity *)g_pPlayerRacer->pRider &&
            entity->pfnUpdate == (void (__fastcall *)(struct Entity *))HandlePlayerRacerInput;
        if (entity->pfnDraw == (void (__fastcall *)(BYTE *, void *))DrawHazardActor)
            rr95_native120_prepare_hazard(entity);
        if (player) {
            struct Racer *bike = g_pPlayerRacer;
            NativeState *owner = state_for(bike);
            reconcile(owner);
            if (!g_bDemoMode && g_nGameRaceState == RR95_RACE_ACTIVE && !bike->nMountState) reset_controls(bike);
            int elapsed = bike->nElapsed;
            int rider_elapsed = entity->nElapsed;
            bike->nElapsed = entity->nElapsed = 1;
            half_step = true;
            if (game_tick) entity->nLastFrame = (int)g_dwFrameCounter;
            entity->pfnUpdate(entity);
            bike->nElapsed = elapsed;
            entity->nElapsed = game_tick ? 1 : rider_elapsed;
            publish(owner);
        } else if (due) {
            entity->nElapsed = (int)g_dwFrameCounter - entity->nLastFrame;
            entity->nLastFrame = (int)g_dwFrameCounter;
            half_step = false;
            if (entity->dwKind == 8) reset_controls(((struct Rider *)entity)->pBike);
            if (entity->pfnUpdate) entity->pfnUpdate(entity);
        }
        if (entity->pfnMove) {
            int previous_lane = entity->nLane;
            int elapsed = entity->nElapsed;
            entity->nElapsed = 1;
            rr95_native120_begin_motion(entity);
            entity->pfnMove(entity);
            if (fabs((double)entity->nLane - previous_lane) > 0x20000)
                trace_displacement(entity, previous_lane, "motion");
            entity->nElapsed = elapsed;
            struct RoadTile *tile = (struct RoadTile *)entity->pTile;
            if (tile && (tile->apNext[2] == tile || tile->apPrev[2] == tile) &&
                ((tile->pSegment->nPosition ^ entity->nZ) & ~255)) leave_entity(entity, 0);
            if (entity->nLane < -0xc8000 || entity->nLane > 0xc8000) leave_entity(entity, 1);
            if (entity->pTile) {
                int far_margin = entity->dwKind & 0x0c ? 0x1e00 : 0;
                int near_margin = entity->dwKind & 0x0c ? 0x800 : 0;
                if (g_nRenderFarClip - entity->nZ < far_margin || entity->nZ - g_nTrackScrollBase < near_margin)
                    leave_entity(entity, 0);
            }
        }
        if (due || (player && game_tick)) {
            schedule_entity(entity);
            state->fraction[RR120_FORWARD] = 0;
        }
        reconcile(state);
        publish(state);
        entity = previous;
    }
    half_step = true;
    if (game_tick) {
        g_nLastFrameTally = g_nFrameTally;
        g_nFrameTally = 0;
        if (!g_bDemoMode) {
            g_pPlayerRacer->pRider->nWakeFrame = (int)g_dwFrameCounter + 1;
            g_pPlayerRacer->nWakeFrame = g_pPlayerRacer->pRider->nWakeFrame;
        }
    }
    SortEntities(&g_pEntityList->pHead);
    if (DetectCollisions(&g_pEntityList->pHead)) SortEntities(&g_pEntityList->pHead);
    half_step = false;
    if (game_tick) AdjustRacerPacingByPlace();
    half_step = true;
}

void rr95_native120_camera(void)
{
    if (!active || !half_step) return;
    if (game_tick) {
        camera_velocity = (g_nCameraZ - camera_origin) * 256;
        camera_origin = g_nCameraZ;
    }
    g_nCameraSpeed = camera_velocity;
}

void rr95_native120_view_angle(void *entity, int angle)
{
    if (!managed || !drawing) ((struct Entity *)entity)->nViewAngle = angle;
}

void rr95_native120_draw_begin(void)
{
    if (!managed) return;
    saved_half_step = half_step;
    half_step = false;
    drawing = true;
    for (int i = 0; i < g_nVisibleEntityCount; ++i) {
        struct Entity *entity = rr95_visible_entities[i];
        NativeState *state = state_for(entity);
        if (state) { state->draw_animation = entity->pDrawAnim; state->draw_view_angle = entity->nViewAngle; }
    }
    if (g_bGamePaused && g_shim.platform_api) {
        uint64_t frequency = g_shim.platform_api->performance_frequency(g_shim.platform);
        uint64_t now = g_shim.platform_api->performance_counter(g_shim.platform);
        pause_deadline = rr95_native120_pause_deadline(pause_deadline, now, frequency);
        while (now < pause_deadline) {
            shim_pump_platform_events();
            g_shim.platform_api->sleep_ms(g_shim.platform, 1);
            now = g_shim.platform_api->performance_counter(g_shim.platform);
        }
        pause_deadline = now + frequency / presentation_rate;
    } else pause_deadline = 0;
}

void rr95_native120_draw_end(void)
{
    if (!managed) return;
    for (int i = 0; i < g_nVisibleEntityCount; ++i) {
        struct Entity *entity = rr95_visible_entities[i];
        NativeState *state = state_for(entity);
        if (state) { entity->pDrawAnim = state->draw_animation; entity->nViewAngle = state->draw_view_angle; }
    }
    drawing = false;
    half_step = saved_half_step;
}

typedef struct CollisionArt {
    void *owner;
    struct CollisionArt *next;
    int position, family, shape, count, capacity;
    int *boxes, frame_data[3];
    DWORD frame_flags;
    bool scenery, resolved, has_frame_data;
} CollisionArt;

static CollisionArt *collision_art[STATE_BUCKETS];

static void clear_collision_art(void)
{
    for (unsigned i = 0; i < STATE_BUCKETS; ++i) {
        while (collision_art[i]) {
            CollisionArt *old = collision_art[i];
            collision_art[i] = old->next;
            if (old->scenery) {
                struct SceneryList *owner = old->owner;
                if (owner->pFrameData == old->frame_data) owner->pFrameData = NULL;
                if (owner->pBoxes == old->boxes) {
                    owner->pBoxes = NULL;
                    owner->bBoxCount = 0;
                    owner->bFlags &= ~4;
                }
            } else {
                struct TileHazard *owner = old->owner;
                if (owner->pBoxes == old->boxes) {
                    owner->pBoxes = NULL;
                    owner->bBoxCount = 0;
                    owner->bFlags &= ~4;
                }
            }
            free(old->boxes);
            free(old);
        }
    }
}

static CollisionArt *collision_art_for(void *owner, int position, int shape, bool scenery)
{
    unsigned index = bucket(owner);
    CollisionArt *art = collision_art[index];
    while (art && art->owner != owner) art = art->next;
    if (!art) {
        art = calloc(1, sizeof *art);
        if (!art) { allocation_failed = true; return NULL; }
        art->owner = owner;
        art->scenery = scenery;
        art->family = -1;
        art->next = collision_art[index];
        collision_art[index] = art;
    }
    int family = artwork_family(shape);
    if (art->position != position || art->shape != shape || art->family != family) {
        art->position = position;
        art->shape = shape;
        art->family = family;
        art->resolved = false;
        art->count = 0;
        art->frame_flags = 0;
        art->has_frame_data = false;
    }
    return art;
}

static void resolve_collision_art(CollisionArt *art)
{
    struct AnimShape *shape = art->scenery ? GetMafEntry(art->shape, BANK_TABLE_SCENERY) :
        GetMafLeaf(art->shape, BANK_TABLE_HAZARDS, 0);
#if defined(_WIN64)
    struct ShapeFrame *frame = rr95_rran_frame(shape, 2);
#else
    if (!shape || !shape->pFrameInfo || shape->pFrameInfo[SHAPE_INFO_FRAME_COUNT] <= 2) return;
    struct ShapeFrame *frame = SelectShapeFrameRecord(shape, 2);
#endif
    if (!frame || !frame->pNode || frame->nBoxCount < 0 || frame->nBoxCount > 255 ||
        (frame->nBoxCount && !frame->pBoxes)) return;
    if (frame->nBoxCount > art->capacity) {
        int *boxes = realloc(art->boxes, (size_t)frame->nBoxCount * 4 * sizeof *boxes);
        if (!boxes) { allocation_failed = true; return; }
        art->boxes = boxes;
        art->capacity = frame->nBoxCount;
    }
    art->count = frame->nBoxCount;
    if (art->count) memcpy(art->boxes, frame->pBoxes, (size_t)art->count * 4 * sizeof *art->boxes);
    struct DynamicFrame *data = (struct DynamicFrame *)frame->pSource;
    if (art->scenery && data && data->dwMagic == 12345678) {
        art->frame_flags = data->dwFlags;
        memcpy(art->frame_data, data->adwFrameData, sizeof(art->frame_data));
        art->has_frame_data = true;
    }
    art->resolved = true;
}

void rr95_native120_collision_metadata(void *address)
{
    if (!managed || !address) return;
    struct RoadTile *tile = address;
    int position = tile->pSegment->nPosition;
    int depth = position - g_nCameraZ;
    bool within_view = depth >= -512 && depth < 0x2100;
    struct SceneryList *scenery = &tile->scenery;
    if (scenery->bCount) {
        CollisionArt *art = collision_art_for(scenery, position, scenery->bShape, true);
        if (art && within_view && art->family >= 0 && !art->resolved) resolve_collision_art(art);
        scenery->bBoxCount = art ? (BYTE)art->count : 0;
        scenery->pBoxes = art && art->count ? art->boxes : NULL;
        scenery->dwFrameFlags = art ? art->frame_flags : 0;
        scenery->pFrameData = art && art->has_frame_data ? art->frame_data : NULL;
        if (scenery->bBoxCount) scenery->bFlags |= 4;
        else scenery->bFlags &= ~4;
    }
    for (unsigned i = 0; i < tile->bHazardCount && i < 2; ++i) {
        struct TileHazard *hazard = &tile->aHazard[i];
        CollisionArt *art = collision_art_for(hazard, position, hazard->bShape, false);
        if (art && within_view && art->family >= 0 && !art->resolved) resolve_collision_art(art);
        hazard->bBoxCount = art ? (BYTE)art->count : 0;
        hazard->pBoxes = art && art->count ? art->boxes : NULL;
        if (hazard->bBoxCount) hazard->bFlags |= 4;
        else hazard->bFlags &= ~4;
    }
}

static void prepare_collision_art(void)
{
    for (unsigned i = 0; i < 128; ++i) {
        struct RingSegment *segment = g_pSegmentTable[i];
        if (!segment) continue;
        for (unsigned branch = 0; branch < segment->bBranchCount && branch < 2; ++branch)
            rr95_native120_collision_metadata(segment->apTiles[branch]);
    }
}

void rr95_native120_prepare_legacy_frame(void)
{
    if (!managed) return;
#if defined(_WIN64)
    rr95_maf_render_begin();
#endif
    prepare_collision_art();
    struct Entity *entity = (struct Entity *)g_pEntityList->pHead->pNext;
    while (entity->pNext) {
        if (entity->pfnDraw == (void (__fastcall *)(BYTE *, void *))DrawHazardActor)
            rr95_native120_prepare_hazard(entity);
        entity = (struct Entity *)entity->pNext;
    }
#if defined(_WIN64)
    rr95_maf_render_end();
#endif
}

static void messages(void)
{
    MSG message;
    shim_pump_platform_events();
    while (PeekMessage(&message, NULL, 0, 0, PM_REMOVE)) {
        if (message.message == WM_QUIT) g_bRaceOver = 1;
        else { TranslateMessage(&message); DispatchMessage(&message); }
    }
}

static void publish_effects(void)
{
    UpdateNitroGauge();
    struct Entity *entity = (struct Entity *)g_pEntityList->pHead->pNext;
    while (entity->pNext) {
        int depth = entity->nZ - g_nCameraZ;
        if (depth > 0) entity->nViewAngle = ComputeVectorAngle(depth,
            entity->nLane / 256 - g_nCameraX) * ANGLE_BYTE_STEP;
        entity = (struct Entity *)entity->pNext;
    }
}

static void game_step(void)
{
    half_step = false;
    if (game_tick && g_nRaceEndDelay > 0 && HaveAllClientsFinished()) {
        g_bRaceMessageIsPinned = 0;
        if (--g_nRaceEndDelay <= 0) g_bRaceOver = 1;
    }
    g_dwInputMask = PollInput();
    if (game_tick) ServiceRaceAudio();
    if (g_bRaceOver) return;
    if (g_nCountdownRemaining > 0) {
        rr95_native120_prepare_legacy_frame();
        UpdateRenderList();
        if (game_tick && --g_nCountdownRemaining == 0)
            IDirectDrawPalette_SetEntries(g_pScreenPalette, 0, 0, 256, RACE_FULL_PALETTE);
        return;
    }
    if (game_tick) {
        ++g_dwFrameCounter;
        ++g_dwNetRemoteFrame;
        if (IsCopReleasePending()) { SetCopReleasePending(0); ReleaseCopRacer(); LockNetworkState(); }
        if (IsCopAnnouncementPending()) ProcessNetworkTransition();
    }
    half_step = true;
    ProcessGameTick();
    half_step = false;
    if (game_tick) publish_effects();
    UpdateRenderList();
}

bool rr95_native120_loop(void)
{
    if (g_bHasJoinedNetwork || g_bIsNetworkHost) {
        shim_log("native120: network race keeps the original 60 Hz simulation");
        return false;
    }
    bool native_mode = rr95_frame_limit_physics() == 120;
    rr95_native120_reset();
    uint32_t physics_rate = native_mode ? 120 : 60;
    uint64_t frequency = g_shim.platform_api->performance_frequency(g_shim.platform);
    uint64_t now = g_shim.platform_api->performance_counter(g_shim.platform);
    uint32_t render_rate = rr95_frame_limit_presentation(g_shim.config.render_fps);
    const char *prefix = native_mode ? "native120" : "frame_limit";
    RRNative120Clock simulation, presentation;
    if (!rr95_native120_clock_start(&simulation, frequency, now, physics_rate) ||
        !rr95_native120_clock_start(&presentation, frequency, now, render_rate)) {
        shim_log("%s: unusable performance clock, keeping the original 60 Hz simulation", prefix);
        return false;
    }
    active = native_mode;
    managed = true;
    half_step = false;
    game_tick = true;
    presentation_rate = render_rate;
    rr95_native120_prepare_legacy_frame();
    UpdateRenderList();
    camera_origin = g_nCameraZ;
    camera_velocity = g_nCameraSpeed;
    g_bSuppressFramesCatchUp = 0;
    uint64_t frames = 0, presented_step = 0, stats_start = now, stats_steps = 0, stats_frames = 0;
    unsigned batch = native_mode ? 40u : 20u;
    shim_log("%s: fixed %u Hz physics, original game-time units, %u FPS presentation cap", prefix, physics_rate, render_rate);
    while (!g_bRaceOver) {
        messages();
        now = g_shim.platform_api->performance_counter(g_shim.platform);
        if (!focused || g_bSuppressFramesCatchUp) {
            if (!focused && g_bSuppressFramesCatchUp && !g_bRaceOver) {
                focused = true;
                shim_log("%s: resumed from the pause in the background, the race runs", prefix);
            }
            rr95_native120_clock_resume(&simulation, now);
            rr95_native120_clock_resume(&presentation, now);
            g_bSuppressFramesCatchUp = 0;
            stats_start = now; stats_steps = simulation.completed; stats_frames = frames;
            if (!focused) { g_shim.platform_api->sleep_ms(g_shim.platform, 1); continue; }
        }
        rr95_native120_clock_advance(&simulation, now, g_shim.config.race_speed);
        rr95_native120_clock_advance(&presentation, now, 1);
        rr95_native120_clock_limit(&simulation, batch, g_shim.config.race_speed);
        for (unsigned count = 0; count < batch && simulation.pending && !g_bRaceOver; ++count) {
            rr95_native120_clock_take(&simulation, 1);
            if (native_mode) {
                rr95_native120_enter_step(simulation.completed, !(simulation.completed & 1));
                game_step();
                g_nRaceTickCount = 1 + (int)(simulation.completed / 2);
            } else {
                physical_step = simulation.completed;
                if (g_nCountdownRemaining > 0) rr95_native120_prepare_legacy_frame();
                StepRaceFrame(1);
                if (!g_bRaceOver && !g_nCountdownRemaining) publish_effects();
                UpdateRenderList();
                g_nRaceTickCount = 1 + (int)simulation.completed;
            }
            half_step = false;
            if (!focused || g_bSuppressFramesCatchUp) {
                now = g_shim.platform_api->performance_counter(g_shim.platform);
                rr95_native120_clock_resume(&simulation, now);
                rr95_native120_clock_resume(&presentation, now);
                g_bSuppressFramesCatchUp = 0;
                stats_start = now; stats_steps = simulation.completed; stats_frames = frames;
                break;
            }
        }
        if (allocation_failed) { shim_log("%s: out of memory, ending the race", prefix); g_bRaceOver = 1; }
        now = g_shim.platform_api->performance_counter(g_shim.platform);
        rr95_native120_clock_advance(&simulation, now, g_shim.config.race_speed);
        rr95_native120_clock_advance(&presentation, now, 1);
        rr95_native120_clock_limit(&simulation, batch, g_shim.config.race_speed);
        bool draw = !g_bRaceOver && (!simulation.pending || simulation.completed - presented_step >= batch) &&
                    presentation.pending;
        if (draw) {
            rr95_native120_clock_take(&presentation, UINT32_MAX);
            presented_step = simulation.completed;
            rr95_wide_race_frame();
            RenderGameScreen();
            ++frames;
        }
        if (now - stats_start >= frequency * 2) {
            double seconds = (now - stats_start) / (double)frequency;
            shim_log("%s: %.1f steps/s, %.1f frames/s, %llu overdue steps, game frame %lu", prefix,
                (simulation.completed - stats_steps) / seconds, (frames - stats_frames) / seconds,
                (unsigned long long)simulation.pending, (unsigned long)g_dwFrameCounter);
            stats_start = now; stats_steps = simulation.completed; stats_frames = frames;
        }
        /* A draw can use the rest of this tick. Check the clocks again before deciding to sleep. */
        if (!draw && !simulation.pending && !presentation.pending) g_shim.platform_api->sleep_ms(g_shim.platform, 1);
    }
    shim_log("%s: race ended after %llu physical steps and %llu presented frames", prefix,
        (unsigned long long)simulation.completed, (unsigned long long)frames);
    rr95_native120_reset();
    return true;
}
#endif
