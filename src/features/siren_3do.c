#include "siren_3do.h"
#include "../compat/siren_3do_bridge.h"
#include "../audio/mixer.h"
#include "../settings/feature_flags.h"
#include "../settings/settings_schema.h"
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The 3DO DSP runs at 44,100 Hz with a 16-bit oscillator phase, and multiplies
 * the envelope by the Frequency knob as signed 1.15 fixed point. */
enum { DSP_RATE = 44100, PATH_SIZE = 512, FILE_LIMIT = 1 << 20,
       PC_WAIL_FRAMES = 600, PC_BLAST_FRAMES = 120, MIX_VOLUME = 8, MIX_MUTED = 9, LOG_BANDS = 8 };
static const char *const patch_names[RR_SIREN_PATCHES] = {"RR_Siren.pch", "RR_SirenBlast.pch"};
static const char *const stage_names[RR_SIREN_PATCHES] = {"wail", "blast"};
static const float PEAK = 0.45f, RAMP_SECONDS = 0.01f;

struct Racer;
struct AudioEvent;
extern struct Racer *g_pCopRacer;
extern DWORD g_adwRaceMixLevels[10];
extern BYTE g_bSwapSpeakers;
void __fastcall CalculateAudioProperties(struct Racer *racer, struct AudioEvent *event, int *frequency, int *volume, int *pan);
RRMixer *shim_audio_mixer(void);
void shim_log(const char *format, ...);

static RRSettings *store;
static int choice;
static char path[PATH_SIZE];
static bool active, audible, paused, running, fast, lock_ready;
static int phase_frames, last_band = -1;
static unsigned seen_switches;
static RR3DOSirenVoice voice;
static RRMixer *mixer;
static CRITICAL_SECTION state_lock;

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static int32_t sbe32(const uint8_t *p) { return (int32_t)be32(p); }

typedef struct Instrument {
    char name[64];
    bool knob, header, points;
    int frequency, header_count;
    RR3DOEnvelope envelope;
} Instrument;

static bool parse_knobs(const uint8_t *p, uint32_t size, Instrument *ins)
{
    uint32_t at = 0;
    while (at + 52 <= size) {
        uint32_t next = be32(p + at);
        char name[33];
        memcpy(name, p + at + 20, 32);
        name[32] = 0;
        if (!strcmp(name, "Frequency")) {
            ins->frequency = sbe32(p + at + 12);
            ins->knob = true;
        }
        if (next <= at || next > size) break;
        at = next;
    }
    return true;
}

static bool parse_header(const uint8_t *p, uint32_t size, Instrument *ins)
{
    if (size < 32) return false;
    RR3DOEnvelope *e = &ins->envelope;
    ins->header_count = sbe32(p);
    e->sustain_begin = sbe32(p + 4);
    e->sustain_end = sbe32(p + 8);
    e->sustain_ms = sbe32(p + 12);
    e->unit_us = sbe32(p + 28);
    ins->header = true;
    return true;
}

static bool parse_points(const uint8_t *p, uint32_t size, Instrument *ins)
{
    if (size % 8 || size / 8 > RR_SIREN_MAX_POINTS) return false;
    RR3DOEnvelope *e = &ins->envelope;
    e->count = (int)(size / 8);
    for (int i = 0; i < e->count; ++i) {
        e->time[i] = sbe32(p + i * 8);
        e->value[i] = sbe32(p + i * 8 + 4);
    }
    ins->points = true;
    return true;
}

static bool valid_patch(const Instrument *ins)
{
    const RR3DOEnvelope *e = &ins->envelope;
    if (!ins->knob || !ins->header || !ins->points || ins->header_count != e->count) return false;
    if (e->count < 2 || ins->frequency <= 0 || ins->frequency > 32767) return false;
    if (e->unit_us < 1 || e->unit_us > 1000000 || e->sustain_ms < 0 || e->sustain_ms > 60000) return false;
    if (e->sustain_begin < 0 || e->sustain_begin > e->sustain_end || e->sustain_end >= e->count) return false;
    for (int i = 0; i < e->count; ++i) {
        if (e->time[i] < 0 || e->time[i] > 600000 || e->value[i] < 0 || e->value[i] > 32767) return false;
        if (i && e->time[i] < e->time[i - 1]) return false;
    }
    return rr95_siren_3do_cycle_ms(e) > 0;
}

static bool walk(const uint8_t *p, uint32_t size, int depth, Instrument *ins, RR3DOSirenPatch *out, bool *found)
{
    if (depth > 8) return false;
    uint32_t at = 0;
    while (at + 8 <= size) {
        const uint8_t *chunk = p + at;
        uint32_t bytes = be32(chunk + 4);
        if (bytes > size - at - 8) return false;
        const uint8_t *body = chunk + 8;
        if (!memcmp(chunk, "FORM", 4) || !memcmp(chunk, "LIST", 4) || !memcmp(chunk, "CAT ", 4)) {
            if (bytes < 4) return false;
            if (!memcmp(chunk, "FORM", 4) && !memcmp(body, "3INS", 4)) {
                Instrument inner;
                memset(&inner, 0, sizeof inner);
                if (!walk(body + 4, bytes - 4, depth + 1, &inner, out, found)) return false;
                for (int i = 0; i < RR_SIREN_PATCHES; ++i) {
                    if (strcmp(inner.name, patch_names[i])) continue;
                    if (found[i] || !valid_patch(&inner)) return false;
                    out[i].envelope = inner.envelope;
                    out[i].frequency = inner.frequency;
                    found[i] = true;
                }
            } else if (!walk(body + 4, bytes - 4, depth + 1, ins, out, found)) return false;
        } else if (ins) {
            if (!memcmp(chunk, "NAME", 4)) {
                size_t n = bytes < sizeof ins->name - 1 ? bytes : sizeof ins->name - 1;
                memcpy(ins->name, body, n);
                ins->name[n] = 0;
            } else if (!memcmp(chunk, "DKNB", 4)) {
                if (!parse_knobs(body, bytes, ins)) return false;
            } else if (!memcmp(chunk, "ENVH", 4)) {
                if (ins->header || !parse_header(body, bytes, ins)) return false;
            } else if (!memcmp(chunk, "PNTS", 4)) {
                if (ins->points || !parse_points(body, bytes, ins)) return false;
            }
        }
        at += 8 + bytes + (bytes & 1);
    }
    return true;
}

bool rr95_siren_3do_parse(const uint8_t *data, size_t bytes, RR3DOSirenPatch patches[RR_SIREN_PATCHES])
{
    if (!data || !patches || bytes < 12 || bytes > FILE_LIMIT) return false;
    if (memcmp(data, "FORM", 4) || memcmp(data + 8, "AMCo", 4)) return false;
    uint32_t size = be32(data + 4);
    if (size < 4 || size > bytes - 8) return false;
    RR3DOSirenPatch parsed[RR_SIREN_PATCHES];
    bool found[RR_SIREN_PATCHES] = {false, false};
    memset(parsed, 0, sizeof parsed);
    if (!walk(data + 12, size - 4, 0, NULL, parsed, found)) return false;
    if (!found[RR_SIREN_WAIL] || !found[RR_SIREN_BLAST]) return false;
    memcpy(patches, parsed, sizeof parsed);
    return true;
}

static double point_ms(const RR3DOEnvelope *e, int i) { return e->time[i] * (double)e->unit_us / 1000.0; }

double rr95_siren_3do_cycle_ms(const RR3DOEnvelope *e)
{
    return point_ms(e, e->sustain_end) - point_ms(e, e->sustain_begin) + e->sustain_ms;
}

static double interpolate(const RR3DOEnvelope *e, double ms)
{
    if (ms <= point_ms(e, 0)) return e->value[0];
    for (int i = 1; i < e->count; ++i) {
        double end = point_ms(e, i);
        if (ms < end) {
            double start = point_ms(e, i - 1);
            return e->value[i - 1] + (e->value[i] - e->value[i - 1]) * (ms - start) / (end - start);
        }
    }
    return e->value[e->count - 1];
}

double rr95_siren_3do_envelope(const RR3DOEnvelope *e, double ms, unsigned *cycle)
{
    double end = point_ms(e, e->sustain_end), length = rr95_siren_3do_cycle_ms(e);
    if (ms < end) {
        if (cycle) *cycle = 0;
        return interpolate(e, ms);
    }
    double loops = floor((ms - end) / length), into = ms - end - loops * length;
    if (cycle) *cycle = (unsigned)loops + 1;
    if (into < e->sustain_ms)
        return e->value[e->sustain_end] + (e->value[e->sustain_begin] - e->value[e->sustain_end]) * into / e->sustain_ms;
    return interpolate(e, point_ms(e, e->sustain_begin) + into - e->sustain_ms);
}

double rr95_siren_3do_hz(const RR3DOSirenPatch *patch, double value)
{
    if (value < 0) value = 0;
    return value * patch->frequency / 32768.0 * DSP_RATE / 65536.0;
}

int rr95_siren_3do_volume(int gain)
{
    if (gain <= 0) return 0;
    if (gain > RR_SIREN_DISTANCE_GAIN_MAX) gain = RR_SIREN_DISTANCE_GAIN_MAX;
    return gain * (gain * 0x7fff / 256) / 256;
}

int rr95_siren_pc_volume(int gain)
{
    if (gain <= 0) return 0;
    if (gain > RR_SIREN_DISTANCE_GAIN_MAX) gain = RR_SIREN_DISTANCE_GAIN_MAX;
    return gain * gain * 0x4fff / 0x10000;
}

int rr95_siren_distance_gain(int pc_volume)
{
    if (pc_volume <= 0) return 0;
    int gain = (int)sqrt(pc_volume * 65536.0 / 0x4fff);
    if (gain > RR_SIREN_DISTANCE_GAIN_MAX) gain = RR_SIREN_DISTANCE_GAIN_MAX;
    while (gain < RR_SIREN_DISTANCE_GAIN_MAX && rr95_siren_pc_volume(gain + 1) <= pc_volume) ++gain;
    while (gain > 0 && rr95_siren_pc_volume(gain) > pc_volume) --gain;
    return gain;
}

double rr95_siren_3do_decibels(int gain)
{
    int volume = rr95_siren_3do_volume(gain);
    return volume ? 20.0 * log10(volume / 32767.0) : -HUGE_VAL;
}

double rr95_siren_pc_decibels(int gain)
{
    int volume = rr95_siren_pc_volume(gain);
    if (volume > 0x4000) volume = 0x4000;
    int hundredths = volume * 10000 / 0x4000 - 10000;
    return hundredths > -9000 ? hundredths / 100.0 : -HUGE_VAL;
}

float rr95_siren_3do_peak(void) { return PEAK; }

void rr95_siren_3do_voice_init(RR3DOSirenVoice *v, const RR3DOSirenPatch patches[RR_SIREN_PATCHES], uint32_t rate)
{
    memset(v, 0, sizeof *v);
    memcpy(v->patches, patches, sizeof v->patches);
    v->rate = rate ? rate : DSP_RATE;
}

void rr95_siren_3do_voice_start(RR3DOSirenVoice *v, int stage)
{
    v->stage = stage == RR_SIREN_BLAST ? RR_SIREN_BLAST : RR_SIREN_WAIL;
    v->frames = 0;
    v->cycle = 0;
    v->pending = v->stopping = false;
    v->sounding = true;
}

void rr95_siren_3do_voice_switch(RR3DOSirenVoice *v) { if (v->sounding && !v->stopping) v->pending = true; }

void rr95_siren_3do_voice_level(RR3DOSirenVoice *v, float left, float right)
{
    v->target[0] = left;
    v->target[1] = right;
}

void rr95_siren_3do_voice_stop(RR3DOSirenVoice *v)
{
    v->target[0] = v->target[1] = 0;
    v->pending = false;
    if (v->sounding) v->stopping = true;
}

static float triangle(uint32_t phase)
{
    float p = phase / 4294967296.0f;
    return p < 0.25f ? 4 * p : p < 0.75f ? 2 - 4 * p : 4 * p - 4;
}

void rr95_siren_3do_voice_render(RR3DOSirenVoice *v, float *stereo, uint32_t frames)
{
    float step = 1.0f / (v->rate * RAMP_SECONDS);
    for (uint32_t i = 0; i < frames && v->sounding; ++i) {
        unsigned cycle;
        double ms = v->frames * 1000.0 / v->rate;
        const RR3DOSirenPatch *patch = &v->patches[v->stage];
        double value = rr95_siren_3do_envelope(&patch->envelope, ms, &cycle);
        if (cycle != v->cycle && v->pending) {
            v->stage ^= 1;
            v->frames = 0;
            v->pending = false;
            ++v->switches;
            patch = &v->patches[v->stage];
            value = rr95_siren_3do_envelope(&patch->envelope, 0, &cycle);
        }
        v->cycle = cycle;
        double hz = rr95_siren_3do_hz(patch, value);
        v->hz = (float)hz;
        float sample = triangle(v->phase) * PEAK;
        for (int side = 0; side < 2; ++side) {
            float delta = v->target[side] - v->gain[side];
            v->gain[side] += delta > step ? step : delta < -step ? -step : delta;
            stereo[i * 2 + side] += sample * v->gain[side];
        }
        v->phase += (uint32_t)(int64_t)llround(hz / v->rate * 4294967296.0);
        ++v->frames;
        if (v->stopping && !v->gain[0] && !v->gain[1]) v->sounding = v->stopping = false;
    }
}

static void render(void *user, float *stereo, uint32_t frames)
{
    (void)user;
    EnterCriticalSection(&state_lock);
    if (active && audible && !paused) rr95_siren_3do_voice_render(&voice, stereo, frames);
    LeaveCriticalSection(&state_lock);
}

static bool read_patches(const char *file, RR3DOSirenPatch patches[RR_SIREN_PATCHES], const char **why)
{
    *why = "missing";
    FILE *f = file && *file ? fopen(file, "rb") : NULL;
    if (!f) return false;
    uint8_t *data = malloc(FILE_LIMIT + 1);
    size_t bytes = data ? fread(data, 1, FILE_LIMIT + 1, f) : 0;
    fclose(f);
    bool ok = data && bytes <= FILE_LIMIT && rr95_siren_3do_parse(data, bytes, patches);
    free(data);
    if (!ok) *why = "unreadable or without the RR_Siren and RR_SirenBlast patches";
    return ok;
}

static RRStatus put(RRSettingsKey *key, int value)
{
    return rr_feature_value_put(key, "RR95Siren", (uint32_t)value, false);
}

bool rr95_siren_3do_startup(RRSettings *settings, const char *exe_folder)
{
    rr95_siren_3do_shutdown();
    if (!settings || !exe_folder) return false;
    if (!lock_ready) { InitializeCriticalSection(&state_lock); lock_ready = true; }
    int length = snprintf(path, sizeof path, "%s/rr95data/3DO/AUDIO/RR_SFXEnginesMusic.AMCo", exe_folder);
    if (length < 0 || length >= PATH_SIZE) path[0] = 0;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    uint32_t stored = RR_SIREN_PC;
    RRStatus status = RR_OK, found = rr_feature_choice_get(key, "RR95Siren", RR_SIREN_COUNT, &stored);
    if (found != RR_OK) {
        if (found != RR_ERROR_NOT_FOUND) shim_log("siren: unreadable setting, using the PC siren");
        stored = RR_SIREN_PC;
        status = put(key, RR_SIREN_PC);
    }
    rr_settings_close_key(key);
    if (status != RR_OK || rr_settings_flush(settings) != RR_OK) return false;
    store = settings;
    choice = (int)stored;
    return true;
}

int rr95_siren_choice(void) { return choice; }
const char *rr95_siren_3do_path(void) { return path; }

bool rr95_siren_3do_available(void)
{
    RR3DOSirenPatch patches[RR_SIREN_PATCHES];
    const char *why;
    return read_patches(path, patches, &why);
}

bool rr95_siren_select(int value)
{
    if (!store || value < 0 || value >= RR_SIREN_COUNT) return false;
    if (value == RR_SIREN_3DO && !rr95_siren_3do_available()) return false;
    RRSettingsKey *key = NULL;
    if (rr_settings_open_key(store, RR_SCHEMA_KEY, true, &key) != RR_OK) return false;
    RRStatus status = put(key, value);
    if (status == RR_OK) status = rr_settings_flush(store);
    if (status != RR_OK) put(key, choice);
    rr_settings_close_key(key);
    if (status != RR_OK) return false;
    choice = value;
    shim_log("siren: %s", value == RR_SIREN_3DO ? "3DO siren" : "PC siren");
    return true;
}

void rr95_siren_3do_stop(void)
{
    if (mixer) rr_mixer_set_tone_generator(mixer, NULL, NULL);
    mixer = NULL;
    if (!lock_ready) return;
    EnterCriticalSection(&state_lock);
    active = audible = paused = running = fast = false;
    phase_frames = 0;
    last_band = -1;
    seen_switches = 0;
    memset(&voice, 0, sizeof voice);
    LeaveCriticalSection(&state_lock);
}

void rr95_siren_3do_shutdown(void)
{
    rr95_siren_3do_stop();
    store = NULL;
    choice = RR_SIREN_PC;
    path[0] = 0;
}

static void loop_range(const RR3DOSirenPatch *patch, double *low, double *high)
{
    const RR3DOEnvelope *e = &patch->envelope;
    int lo = e->value[e->sustain_begin], hi = lo;
    for (int i = e->sustain_begin; i <= e->sustain_end; ++i) {
        if (e->value[i] < lo) lo = e->value[i];
        if (e->value[i] > hi) hi = e->value[i];
    }
    *low = rr95_siren_3do_hz(patch, lo);
    *high = rr95_siren_3do_hz(patch, hi);
}

void rr95_siren_3do_begin(void)
{
    rr95_siren_3do_stop();
    if (choice != RR_SIREN_3DO) return;
    RR3DOSirenPatch patches[RR_SIREN_PATCHES];
    const char *why;
    if (!read_patches(path, patches, &why)) {
        shim_log("3DO siren: %s is %s, using the PC siren", path, why);
        return;
    }
    RRMixer *target = shim_audio_mixer();
    if (!target) return;
    EnterCriticalSection(&state_lock);
    rr95_siren_3do_voice_init(&voice, patches, DSP_RATE);
    active = audible = true;
    LeaveCriticalSection(&state_lock);
    mixer = target;
    rr_mixer_set_tone_generator(mixer, render, NULL);
    double low[RR_SIREN_PATCHES], high[RR_SIREN_PATCHES];
    for (int i = 0; i < RR_SIREN_PATCHES; ++i) loop_range(&patches[i], &low[i], &high[i]);
    shim_log("3DO siren: wail %.0f to %.0f Hz every %.0f ms, blast %.0f to %.0f Hz every %.0f ms",
             low[0], high[0], rr95_siren_3do_cycle_ms(&patches[0].envelope),
             low[1], high[1], rr95_siren_3do_cycle_ms(&patches[1].envelope));
}

void rr95_siren_3do_pause(bool value)
{
    if (!lock_ready) return;
    EnterCriticalSection(&state_lock); paused = value; LeaveCriticalSection(&state_lock);
}

void rr95_siren_3do_gate(bool value)
{
    if (!lock_ready) return;
    EnterCriticalSection(&state_lock); audible = value; LeaveCriticalSection(&state_lock);
}

static void report(const char *what, int gain, int volume)
{
    double db = volume ? 20.0 * log10(volume / 32767.0) : -HUGE_VAL;
    shim_log("3DO siren: %s, %s %.0f Hz, distance gain %d of %d, volume %.1f dB (PC %.1f dB)", what,
             stage_names[voice.stage], voice.hz, gain, RR_SIREN_DISTANCE_GAIN_MAX, db, rr95_siren_pc_decibels(gain));
}

bool rr95_siren_3do_service(struct AudioEvent *event)
{
    if (!active) return false;
    int frequency = 0x8000, pc_volume = 0, pan = 0;
    bool muted = g_adwRaceMixLevels[MIX_MUTED] != 0;
    if (!muted) CalculateAudioProperties(g_pCopRacer, event, &frequency, &pc_volume, &pan);
    int gain = rr95_siren_distance_gain(pc_volume);
    int volume = muted ? 0 : rr95_siren_3do_volume(gain) * (int)g_adwRaceMixLevels[MIX_VOLUME] / 100;
    EnterCriticalSection(&state_lock);
    if (!volume) {
        if (running) {
            rr95_siren_3do_voice_stop(&voice);
            running = fast = false;
            last_band = -1;
            report("stops", gain, 0);
        }
    } else {
        if (g_bSwapSpeakers) pan = -pan;
        float left, right, level = volume / 32767.0f;
        rr_audio_pan_gains(pan, &left, &right);
        if (!running) {
            rr95_siren_3do_voice_start(&voice, RR_SIREN_WAIL);
            seen_switches = voice.switches;
            running = true;
            fast = false;
            phase_frames = 0;
        } else if (voice.switches != seen_switches) {
            seen_switches = voice.switches;
            fast = voice.stage == RR_SIREN_BLAST;
            phase_frames = 0;
            report(fast ? "switches to the blast" : "switches to the wail", gain, volume);
        } else if (!voice.pending && phase_frames++ > (fast ? PC_BLAST_FRAMES : PC_WAIL_FRAMES)) {
            rr95_siren_3do_voice_switch(&voice);
        }
        rr95_siren_3do_voice_level(&voice, left * level, right * level);
        int band = gain * LOG_BANDS / (RR_SIREN_DISTANCE_GAIN_MAX + 1);
        if (band != last_band) {
            report(last_band < 0 ? "starts" : "distance", gain, volume);
            last_band = band;
        }
    }
    LeaveCriticalSection(&state_lock);
    return true;
}
