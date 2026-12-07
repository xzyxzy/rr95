#include "ps1_music.h"
#include "../audio/ps1_spu.h"
#include "../settings/feature_flags.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Road Rash's libsnds setup: SS_TICK240, sequence volume 100, Room reverb 50/50.
 * This is a music-only SPU, sharing the port's 44.1 kHz mixer, not a PS1 emulator. */
enum { RATE = 44100, CLOCK = 240, VOICES = 24, PROGRAMS = 128, TONES = 16,
       SAMPLES = 256, MAX_EVENTS = 65536, MAX_SECONDS = 3600, PATH_SIZE = 512,
       ROOM_WORDS = 0x26c0 / 2, FIR_SIZE = 64 };

typedef RRPS1Tone Tone;
typedef RRPS1Program Program;
typedef RRPS1Voice Voice;
typedef struct Event { uint32_t clock; uint8_t status, a, b; } Event;
typedef struct Channel {
    uint8_t program, volume, expression, pan;
    uint16_t bend;
    bool sustain;
} Channel;
struct RRPS1Song {
    RRPS1Bank bank;
    uint32_t event_count, loop_clock, clock, clock_phase, event_index;
    Event *events;
    Channel channels[16];
    Voice voices[VOICES];
    RRPS1Room room;
};

static uint32_t be24(const uint8_t *p) { return (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2]; }
#define saturate rr_ps1_saturate
#define multiply rr_ps1_multiply

static bool vlq(const uint8_t **p, const uint8_t *end, uint32_t *value)
{
    *value = 0;
    for (unsigned i = 0; i < 4 && *p < end; ++i) {
        uint8_t b = *(*p)++;
        *value = *value << 7 | (b & 127);
        if (!(b & 128)) return true;
    }
    return false;
}
static bool control_supported(uint8_t control)
{ return control == 7 || control == 10 || control == 11 || control == 64 || control == 120 || control == 121 || control == 123; }

static bool sequence(RRPS1Song *song, const uint8_t *data, uint32_t bytes)
{
    if (!data || bytes < 18 || bytes > 2 * 1024 * 1024 || memcmp(data, "pQES\0\0\0\1", 8)) return false;
    unsigned ppqn = (unsigned)data[8] << 8 | data[9];
    uint32_t tempo = be24(data + 10);
    if (!ppqn || ppqn > 9600 || !tempo || data[13] == 0 || data[14] > 7) return false;
    const uint8_t *p = data + 15, *end = data + bytes;
    uint64_t time = 0, divisor = (uint64_t)ppqn * 1000000;
    uint32_t capacity = 0, count = 0, notes = 0;
    uint8_t status = 0, programs[16] = {0};
    bool eof = false;
    while (p < end) {
        uint32_t delta;
        if (!vlq(&p, end, &delta) || p == end) return false;
        uint64_t advance = (uint64_t)delta * tempo * CLOCK;
        if (advance > divisor * MAX_SECONDS * CLOCK - time) return false;
        time += advance;
        Event event = {(uint32_t)((time + divisor - 1) / divisor), 0, 0, 0};
        if (*p & 128) status = *p++;
        if (!status || p == end) return false;
        if (status == 0xff) {
            uint8_t type = *p++;
            if (type == 0x2f) {
                if (p == end || *p++ != 0 || p != end || !event.clock) return false;
                song->loop_clock = event.clock;
                eof = true;
                break;
            }
            /* PS1 tempo meta events store three bytes directly, without an SMF length. */
            if (type != 0x51 || end - p < 3 || !(tempo = be24(p))) return false;
            p += 3; status = 0;
            continue;
        }
        unsigned kind = status >> 4, channel = status & 15;
        if (kind != 8 && kind != 9 && kind != 11 && kind != 12 && kind != 14) return false;
        unsigned size = kind == 12 ? 1 : 2;
        if ((size_t)(end - p) < size || p[0] > 127 || (size == 2 && p[1] > 127)) return false;
        event.status = status; event.a = *p++;
        if (size == 2) event.b = *p++;
        if (kind == 12) {
            if (!song->bank.programs[event.a].count) return false;
            programs[channel] = event.a;
        } else if (kind == 9 && event.b) {
            const Program *program = &song->bank.programs[programs[channel]];
            bool found = false;
            for (unsigned i = 0; i < program->count; ++i)
                found |= event.a >= program->tones[i].low && event.a <= program->tones[i].high;
            if (!found) return false;
            ++notes;
        } else if (kind == 11 && !control_supported(event.a)) return false;
        if (count == MAX_EVENTS) return false;
        if (count == capacity) {
            capacity = capacity ? capacity * 2 : 1024;
            Event *grown = realloc(song->events, capacity * sizeof *grown);
            if (!grown) return false;
            song->events = grown;
        }
        song->events[count++] = event;
    }
    song->event_count = count;
    return eof && notes != 0;
}

static void voice_parameters(RRPS1Song *song, Voice *voice)
{
    const Tone *tone = voice->tone;
    const Channel *channel = &song->channels[voice->channel];
    const Program *program = &song->bank.programs[voice->program];
    double bend = ((int)channel->bend - 8192) / 8192.0 *
        (channel->bend < 8192 ? tone->bend_down : tone->bend_up);
    double pitch = 4096 * exp2((voice->note - tone->center - tone->shift / 128.0 + bend) / 12);
    voice->pitch = pitch < 1 ? 1 : pitch > 0x4000 ? 0x4000 : (uint32_t)(pitch + 0.5);
    /* libsnds attenuates each pan stage separately, then squares the volume. */
    uint32_t velocity = voice->velocity * channel->volume / 127;
    uint32_t gain = 16383u * velocity * song->bank.volume / (127 * 127);
    gain = gain * tone->volume * program->volume / (127 * 127);
    gain = gain * 100 / 127 * channel->expression / 127;
    uint32_t left = gain, right = gain;
    const uint8_t pans[] = {tone->pan, program->pan, channel->pan, song->bank.pan};
    for (unsigned i = 0; i < sizeof pans; ++i) {
        if (pans[i] < 64) right = right * pans[i] / 64;
        else left = left * (127 - pans[i]) / 64;
    }
    voice->gain[0] = (int32_t)(left * left / 16383) * 2;
    voice->gain[1] = (int32_t)(right * right / 16383) * 2;
}
static Voice *allocate_voice(RRPS1Song *song, const Tone *tone)
{
    Voice *best = NULL;
    for (unsigned i = 0; i < VOICES; ++i) {
        Voice *v = &song->voices[i];
        if (!v->active) return v;
        if (v->tone->priority > tone->priority) continue;
        if (!best || v->tone->priority < best->tone->priority ||
            (v->tone->priority == best->tone->priority && v->level < best->level)) best = v;
    }
    return best;
}
static void note_on(RRPS1Song *song, const Event *event)
{
    unsigned channel = event->status & 15;
    const Program *program = &song->bank.programs[song->channels[channel].program];
    for (unsigned i = 0; i < program->count; ++i) {
        const Tone *tone = &program->tones[i];
        if (event->a < tone->low || event->a > tone->high) continue;
        Voice *voice = allocate_voice(song, tone);
        if (!voice) continue;
        memset(voice, 0, sizeof *voice);
        voice->tone = tone; voice->channel = (uint8_t)channel; voice->note = event->a;
        voice->next = 28; voice->active = true;
        voice->program = song->channels[channel].program; voice->velocity = event->b;
        voice_parameters(song, voice);
    }
}
static void note_off(RRPS1Song *song, unsigned channel, unsigned note)
{
    for (unsigned i = 0; i < VOICES; ++i) {
        Voice *v = &song->voices[i];
        if (v->active && v->channel == channel && v->note == note) {
            if (song->channels[channel].sustain) v->held = true;
            else rr_ps1_voice_release(v);
        }
    }
}
static void channel_control(RRPS1Song *song, unsigned index, unsigned control, unsigned value)
{
    Channel *channel = &song->channels[index];
    if (control == 7) channel->volume = (uint8_t)value;
    if (control == 10) channel->pan = (uint8_t)value;
    if (control == 11) channel->expression = (uint8_t)value;
    if (control == 64) channel->sustain = value >= 64;
    if (control == 121) { channel->expression = 127; channel->bend = 8192; channel->sustain = false; }
    for (unsigned i = 0; i < VOICES; ++i) {
        Voice *v = &song->voices[i];
        if (!v->active || v->channel != index) continue;
        if (control == 120) v->active = false;
        else if (control == 123 || (v->held && !channel->sustain)) rr_ps1_voice_release(v);
        else voice_parameters(song, v);
    }
}
static void clock_events(RRPS1Song *song)
{
    while (song->event_index < song->event_count && song->events[song->event_index].clock <= song->clock) {
        const Event *event = &song->events[song->event_index++];
        unsigned channel = event->status & 15;
        switch (event->status >> 4) {
        case 8: note_off(song, channel, event->a); break;
        case 9:
            if (event->b) note_on(song, event);
            else note_off(song, channel, event->a);
            break;
        case 11: channel_control(song, channel, event->a, event->b); break;
        case 12: song->channels[channel].program = event->a; break;
        case 14:
            song->channels[channel].bend = event->a | (uint16_t)event->b << 7;
            for (unsigned i = 0; i < VOICES; ++i)
                if (song->voices[i].active && song->voices[i].channel == channel) voice_parameters(song, &song->voices[i]);
            break;
        }
    }
}

RRPS1Song *rr95_ps1_load_memory(const void *header, uint32_t header_bytes, const void *body, uint32_t body_bytes,
                              const void *score, uint32_t score_bytes)
{
    RRPS1Song *song = calloc(1, sizeof *song);
    if (!song) return NULL;
    if (!rr_ps1_bank_init(&song->bank, header, header_bytes, body, body_bytes) || !sequence(song, score, score_bytes)) {
        rr95_ps1_free(song);
        return NULL;
    }
    rr95_ps1_rewind(song);
    return song;
}
RRPS1Song *rr95_ps1_load(const char *header, const char *body, const char *score)
{
    uint32_t hsize = 0, bsize = 0, ssize = 0;
    uint8_t *h = rr_ps1_read_file(header, &hsize), *b = rr_ps1_read_file(body, &bsize), *s = rr_ps1_read_file(score, &ssize);
    RRPS1Song *song = h && b && s ? rr95_ps1_load_memory(h, hsize, b, bsize, s, ssize) : NULL;
    free(h); free(b); free(s);
    return song;
}
void rr95_ps1_free(RRPS1Song *song)
{
    if (!song) return;
    rr_ps1_bank_clear(&song->bank); free(song->events); free(song);
}
void rr95_ps1_rewind(RRPS1Song *song)
{
    if (!song) return;
    song->clock = song->clock_phase = song->event_index = 0;
    memset(song->voices, 0, sizeof song->voices);
    memset(&song->room, 0, sizeof song->room);
    for (unsigned i = 0; i < 16; ++i) song->channels[i] = (Channel){0, 127, 127, 64, 8192, false};
    clock_events(song);
}
uint32_t rr95_ps1_loop_ticks(const RRPS1Song *song) { return song ? song->loop_clock : 0; }
int rr95_ps1_loop_frames(const RRPS1Song *song)
{ return song ? (int)(((uint64_t)song->loop_clock * RATE + CLOCK - 1) / CLOCK) : 0; }
void rr95_ps1_render(RRPS1Song *song, int16_t *stereo, int frames)
{
    if (!stereo || frames <= 0) return;
    if (!song) { memset(stereo, 0, (size_t)frames * 2 * sizeof *stereo); return; }
    for (int frame = 0; frame < frames; ++frame) {
        int32_t dry[2] = {0}, send[2] = {0}, wet[2];
        for (unsigned i = 0; i < VOICES; ++i) {
            Voice *voice = &song->voices[i];
            if (!voice->active) continue;
            int32_t sample = rr_ps1_voice_sample(&song->bank, voice);
            for (unsigned c = 0; c < 2; ++c) {
                int32_t value = multiply(sample, voice->gain[c]);
                dry[c] += value;
                if (voice->tone->mode & 4) send[c] += value;
            }
        }
        rr_ps1_room_sample(&song->room, send, wet);
        stereo[frame * 2] = saturate(dry[0] + wet[0]);
        stereo[frame * 2 + 1] = saturate(dry[1] + wet[1]);
        song->clock_phase += CLOCK;
        if (song->clock_phase >= RATE) {
            song->clock_phase -= RATE;
            ++song->clock;
            clock_events(song);
            if (song->clock >= song->loop_clock) {
                for (unsigned i = 0; i < VOICES; ++i) if (song->voices[i].active) rr_ps1_voice_release(&song->voices[i]);
                song->clock = song->event_index = 0;
                clock_events(song);
            }
        }
    }
}

static bool enabled;
static char directory[PATH_SIZE];
static const char *const names[] = {"CITY", "HIWAY", "MEDLY", "NAPA", "CANYN"};
bool rr95_ps1_music_startup(RRSettings *settings, const char *exe_folder)
{
    rr95_ps1_music_shutdown();
    if (!settings || !exe_folder) return false;
    int length = snprintf(directory, sizeof directory, "%s/rr95data/PS1/MUSIC", exe_folder);
    if (length < 0 || length >= (int)sizeof directory) return false;
    return rr_feature_flag_load_default(settings, "RR95PS1Music", true, &enabled);
}
void rr95_ps1_music_shutdown(void) { enabled = false; directory[0] = 0; }
bool rr95_ps1_music_enabled(void) { return enabled; }
static bool file_path(char *path, const char *name, const char *extension)
{
    int length = snprintf(path, PATH_SIZE, "%s/%s.%s", directory, name, extension);
    return length >= 0 && length < PATH_SIZE;
}
bool rr95_ps1_music_available(void)
{
    if (!enabled) return false;
    for (unsigned i = 0; i < 7; ++i) {
        char path[PATH_SIZE];
        if (!file_path(path, i < 5 ? names[i] : "RACE_V22", i < 5 ? "SEQ" : i == 5 ? "VH" : "VB")) return false;
        FILE *file = fopen(path, "rb");
        if (!file) return false;
        fclose(file);
    }
    return true;
}
const char *rr95_ps1_music_name(int course) { return course >= 0 && course < 5 ? names[course] : NULL; }
RRPS1Song *rr95_ps1_music_load(int course)
{
    const char *name = rr95_ps1_music_name(course);
    char header[PATH_SIZE], body[PATH_SIZE], score[PATH_SIZE];
    if (!enabled || !name || !file_path(header, "RACE_V22", "VH") || !file_path(body, "RACE_V22", "VB") ||
        !file_path(score, name, "SEQ")) return NULL;
    return rr95_ps1_load(header, body, score);
}
