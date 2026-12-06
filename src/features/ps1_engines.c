#include "ps1_engines.h"
#include "rev_at_start.h"
#include "../audio/ps1_spu.h"
#include "../audio/mixer.h"
#include "../settings/feature_flags.h"
#include <windows.h>
#include "RECORDS.H"
#include "RENDERREC.H"
#include "CAMERAFRAME.H"
#include "RACERMOUNT.H"
#include "SOUND.H"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* SLUS_000.35: RPM 8001c0cc, spatial 8001bb98, bike 8001caa0, car 8001cb70.
 * The PS1 services engines on alternate 60 Hz frames (8001d684). */
enum { RANGE = 8680, VOICES = 3, RACERS = 256, BLOCK = 256, PATH_SIZE = 512 };
typedef struct RacerRpm { struct Racer *racer; RRPS1EngineRpm rpm; } RacerRpm;
static RRSettings *store;
static bool enabled, active, audible, paused, lock_ready;
static char header_path[PATH_SIZE], body_path[PATH_SIZE];
static RRPS1Bank bank;
static RRPS1Voice voices[VOICES];
static RRPS1Room room;
static RacerRpm racers[RACERS];
static unsigned service_phase;
static RRMixer *mixer;
static CRITICAL_SECTION state_lock;

extern struct Racer *g_pPlayerRacer;
extern DWORD g_adwRaceMixLevels[10];
extern BYTE g_bSwapSpeakers;
void __fastcall UpdateEngineRpm(struct Racer *racer);
void __fastcall CalculateRacerAudio(struct Entity *entity);
void __fastcall FindClosestAudioRacer(struct Entity **first, struct Entity **second);
int __fastcall ComputeVectorAngle(int x, int y);
int __fastcall GetMeanBranchGap(struct Entity *entity);
void __fastcall StopAudioStream(SoundEffect *track);
RRMixer *shim_audio_mixer(void);
void shim_log(const char *format, ...);

int rr95_ps1_engine_rpm(RRPS1EngineRpm *rpm, int speed, int rise, int gear, int gear_floor)
{
    if (rpm->speed == speed && speed) return rpm->note;
    if (rise > 100 && speed) {
        if (rpm->note < 0x2a00) rpm->note += 43;
    } else {
        rpm->speed = speed;
        int64_t target = gear ? 7424 + rr_ps1_shift(((int64_t)speed - gear_floor) * 23 * 128, 12)
                             : 5120 + rr_ps1_shift((int64_t)speed * 41 * 128, 12);
        if (gear && target < rpm->note - 285) target = rpm->note - 285;
        if (target > 0) rpm->note = target > 16383 ? 16383 : (int)target;
    }
    return rpm->note;
}

RRPS1EngineSpatial rr95_ps1_engine_spatial(int dz, int dx, int velocity, int camera_speed, int angle)
{
    RRPS1EngineSpatial result = {256, 0, 64};
    int64_t z = dz < 0 ? -(int64_t)dz : dz, x = dx < 0 ? -(int64_t)dx : dx;
    int64_t distance = z + x - (z < x ? z : x) / 2;
    if (distance >= RANGE) return result;
    int level = (int)((RANGE - distance) * 7 / 256);
    result.volume = level * level / 256;
    if (velocity < 0x13b00 && camera_speed < 0x13b00) {
        int64_t numerator = 0, denominator = 0;
        if (dz > 100) { numerator = (0x13b00LL + camera_speed) * 256; denominator = 0x13b00LL + velocity; }
        else if (dz < -100) { numerator = (0x13b00LL - camera_speed) * 256; denominator = 0x13b00LL - velocity; }
        if (denominator > 0 && numerator > 0) {
            int64_t ratio = numerator / denominator;
            result.doppler = ratio > 4096 ? 4096 : (int)ratio;
        }
    }
    angle &= 255;
    if (angle > 192) angle -= 256;
    else if (angle > 64) angle = 128 - angle;
    result.pan = angle + 64;
    return result;
}

int rr95_ps1_engine_car_note(int velocity, int doppler)
{
    int64_t note = (int64_t)(velocity > 500 ? 60 : 54) * 128 * doppler / 256;
    return note < 0 ? 0 : note > 16383 ? 16383 : (int)note;
}

static bool valid_engines(const RRPS1Bank *candidate)
{
    const unsigned programs[] = {1, 3, 4, 5};
    for (unsigned i = 0; i < sizeof programs / sizeof programs[0]; ++i) {
        const RRPS1Program *p = &candidate->programs[programs[i]];
        if (p->count != 1 || p->tones[0].low > 40 || p->tones[0].high < 96) return false;
        const RRPS1Sample *s = &candidate->samples[p->tones[0].sample];
        bool start = false, loop = false;
        for (uint32_t at = 0; at < s->bytes; at += 16) {
            unsigned flags = candidate->body[s->offset + at + 1];
            start |= (flags & 4) != 0;
            if (flags & 1) { loop = (flags & 2) != 0; break; }
        }
        if (!start || !loop) return false;
    }
    return true;
}

bool rr95_ps1_engines_available(void)
{
    if (!header_path[0] || !body_path[0]) return false;
    RRPS1Bank *candidate = calloc(1, sizeof *candidate);
    if (!candidate) return false;
    bool found = rr_ps1_bank_load(candidate, header_path, body_path) && valid_engines(candidate);
    rr_ps1_bank_clear(candidate); free(candidate);
    return found;
}

bool rr95_ps1_engines_startup(RRSettings *settings, const char *exe_folder)
{
    rr95_ps1_engines_shutdown();
    if (!settings || !exe_folder) return false;
    if (!lock_ready) { InitializeCriticalSection(&state_lock); lock_ready = true; }
    int h = snprintf(header_path, sizeof header_path, "%s/rr95data/PS1/MUSIC/RACE_V22.VH", exe_folder);
    int b = snprintf(body_path, sizeof body_path, "%s/rr95data/PS1/MUSIC/RACE_V22.VB", exe_folder);
    if (h < 0 || h >= PATH_SIZE || b < 0 || b >= PATH_SIZE) {
        header_path[0] = body_path[0] = 0;
        return false;
    }
    store = settings;
    return rr_feature_flag_load(settings, "RR95PS1Engines", &enabled);
}

bool rr95_ps1_engines_enabled(void) { return enabled; }
int rr95_ps1_engines_range(void) { return active ? RANGE : 0x1e00; }
bool rr95_ps1_engines_select(bool choice)
{
    if (choice && !rr95_ps1_engines_available()) return false;
    if (!rr_feature_flag_save(store, "RR95PS1Engines", choice)) return false;
    rr95_ps1_engines_stop();
    enabled = choice;
    shim_log("engine sound: %s", choice ? "PS1 Sound" : "PC Sound");
    return true;
}

static void render(void *user, float *stereo, uint32_t frames)
{
    (void)user;
    EnterCriticalSection(&state_lock);
    if (active && audible && !paused) {
        for (uint32_t frame = 0; frame < frames; ++frame) {
            int32_t dry[2] = {0}, send[2] = {0}, wet[2];
            for (unsigned i = 0; i < VOICES; ++i) {
                RRPS1Voice *v = &voices[i];
                if (!v->active) continue;
                int32_t sample = rr_ps1_voice_sample(&bank, v);
                for (unsigned side = 0; side < 2; ++side) {
                    int32_t value = rr_ps1_multiply(sample, v->gain[side]);
                    dry[side] += value;
                    if (v->tone->mode & 4) send[side] += value;
                }
            }
            rr_ps1_room_sample(&room, send, wet);
            for (unsigned side = 0; side < 2; ++side)
                stereo[frame * 2 + side] += rr_ps1_saturate(dry[side] + wet[side]) / 32768.0f;
        }
    }
    LeaveCriticalSection(&state_lock);
}

void rr95_ps1_engines_stop(void)
{
    if (mixer) rr_mixer_set_effects_generator(mixer, NULL, NULL);
    mixer = NULL;
    if (!lock_ready) return;
    EnterCriticalSection(&state_lock);
    active = audible = paused = false;
    service_phase = 0;
    memset(voices, 0, sizeof voices); memset(racers, 0, sizeof racers); memset(&room, 0, sizeof room);
    rr_ps1_bank_clear(&bank);
    LeaveCriticalSection(&state_lock);
}
void rr95_ps1_engines_shutdown(void)
{
    rr95_ps1_engines_stop();
    store = NULL; enabled = false; header_path[0] = body_path[0] = 0;
}
void rr95_ps1_engines_begin(void)
{
    rr95_ps1_engines_stop();
    if (!enabled) return;
    if (!rr_ps1_bank_load(&bank, header_path, body_path) || !valid_engines(&bank)) {
        rr_ps1_bank_clear(&bank);
        shim_log("PS1 engine sound: missing or invalid RACE_V22 bank, using PC Sound");
        return;
    }
    mixer = shim_audio_mixer();
    if (!mixer) { rr_ps1_bank_clear(&bank); return; }
    active = audible = true;
    rr_mixer_set_effects_generator(mixer, render, NULL);
    shim_log("PS1 engine sound: bank loaded, player and two nearby vehicle voices");
}
void rr95_ps1_engines_pause(bool value)
{
    if (!lock_ready) return;
    EnterCriticalSection(&state_lock); paused = value; LeaveCriticalSection(&state_lock);
}
void rr95_ps1_engines_gate(bool value)
{
    if (!lock_ready) return;
    EnterCriticalSection(&state_lock); audible = value; LeaveCriticalSection(&state_lock);
}

static RRPS1EngineRpm *racer_rpm(struct Racer *racer)
{
    for (unsigned i = 0; i < RACERS; ++i) {
        if (racers[i].racer == racer) return &racers[i].rpm;
        if (!racers[i].racer) {
            racers[i].racer = racer; racers[i].rpm.note = 5120;
            return &racers[i].rpm;
        }
    }
    return NULL;
}
static float engine_gain(int volume)
{
    /* Match ControlAudioStream's decibel curve and stopped-loop threshold. */
    int attenuation = volume * 10000 / 0x4000 - 10000;
    return attenuation <= -9000 ? 0.0f : rr_audio_attenuation_gain(attenuation);
}

static void update_voice(unsigned index, struct Entity *entity, int mix_level, bool muted)
{
    RRPS1Voice *v = &voices[index];
    if (!entity || !entity->pTile || !g_pPlayerRacer || !g_pPlayerRacer->pTile || muted || !mix_level) {
        v->active = false; return;
    }
    const struct RoadTile *tile = (const struct RoadTile *)entity->pTile;
    const struct RoadTile *player_tile = (const struct RoadTile *)g_pPlayerRacer->pTile;
    int dz = entity->nZ - g_nCameraZ, dx = entity->nLane / 256 - g_nCameraX;
    if (!(tile->bLaneFlags & player_tile->bLaneFlags & 3)) dx += GetMeanBranchGap(entity);
    int angle = dz < 768 ? ComputeVectorAngle(dz, dx) : entity->nViewAngle / 65536;
    RRPS1EngineSpatial spatial = rr95_ps1_engine_spatial(dz, dx, entity->nVelForward, g_nCameraSpeed, angle);
    if (!spatial.volume) { v->active = false; return; }
    CalculateRacerAudio(entity);
    int note, volume;
    unsigned program;
    if (entity->dwKind == ENTITY_KIND_BIKE) {
        struct Racer *racer = (struct Racer *)entity;
        RRPS1EngineRpm *rpm = racer_rpm(racer);
        if (!rpm) { v->active = false; return; }
        int gear = racer->nGear < 0 ? 0 : racer->nGear > 6 ? 6 : racer->nGear;
        note = rr95_ps1_engine_rpm(rpm, racer->nSpeed, racer->nRise, gear, racer->aanGear[gear][3]);
        note = rr95_rev_at_start_ps1_note(racer, note);
        note = (int)((int64_t)note * spatial.doppler / 256);
        if (note < 5120) note = 5120;
        if (note > 12288) note = 12288;
        volume = entity->nAudioVolume * racer->nEngineLevel / 0xef10 * mix_level;
        /* The PC audio-event flags stop updating when Effects is muted. */
        bool nitro = (g_pPlayerRacer->bFlags & RACER_NITRO_ACTIVE) != 0;
        const struct RoadTile *step_tile = (const struct RoadTile *)g_pPlayerRacer->pStepToTile;
        bool tunnel = step_tile && step_tile->bShape == 3;
        program = nitro ? 3 : tunnel ? 4 : 1;
    } else if (entity->dwKind == 0x10) {
        note = rr95_ps1_engine_car_note(entity->nVelForward, spatial.doppler);
        volume = entity->nAudioVolume * 0x4fff / 0x6400 * mix_level;
        program = 5;
    } else { v->active = false; return; }
    float gain = engine_gain(volume);
    if (!gain) { v->active = false; return; }
    unsigned pan = spatial.pan > 127 ? 127 : (unsigned)spatial.pan;
    unsigned left = pan < 64 ? 127 : 127 * (127 - pan) / 64;
    unsigned right = pan < 64 ? 127 * pan / 64 : 127;
    if (g_bSwapSpeakers) { unsigned swap = left; left = right; right = swap; }
    if (!v->active || v->program != program) rr_ps1_effect_begin(&bank, v, program, note, left, right);
    else {
        v->pitch = rr_ps1_effect_pitch(v->tone, note);
        rr_ps1_effect_volume(v, left, right);
    }
    for (unsigned side = 0; side < 2; ++side) v->gain[side] = (int32_t)(v->gain[side] * gain);
}

bool rr95_ps1_engines_service(void)
{
    if (!active) return false;
    /* Keep the PC's RPM/HUD state, but suppress all seven original engine buffers. */
    UpdateEngineRpm(g_pPlayerRacer);
    for (unsigned i = 0; i < 7; ++i)
        if (g_SoundEffectTable.apTracks[i]) StopAudioStream(g_SoundEffectTable.apTracks[i]);
    struct Entity *nearest = NULL, *second = NULL;
    if (!g_adwRaceMixLevels[7]) FindClosestAudioRacer(&nearest, &second);
    if (nearest && nearest->dwKind == ENTITY_KIND_BIKE) UpdateEngineRpm((struct Racer *)nearest);
    if (second && second->dwKind == ENTITY_KIND_BIKE) UpdateEngineRpm((struct Racer *)second);
    EnterCriticalSection(&state_lock);
    if (service_phase++ % 2 == 0) {
        update_voice(0, (struct Entity *)g_pPlayerRacer, (int)g_adwRaceMixLevels[0], g_adwRaceMixLevels[1] != 0);
        update_voice(1, nearest, (int)g_adwRaceMixLevels[6], g_adwRaceMixLevels[7] != 0);
        update_voice(2, second, (int)g_adwRaceMixLevels[6], g_adwRaceMixLevels[7] != 0);
    }
    LeaveCriticalSection(&state_lock);
    return true;
}
