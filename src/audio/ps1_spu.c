#include "ps1_spu.h"
#include "../common/byte_order.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef RRPS1Tone Tone;
typedef RRPS1Program Program;
typedef RRPS1Sample Sample;
typedef RRPS1Voice Voice;
typedef RRPS1Room Room;
enum { PROGRAMS = RR_PS1_PROGRAMS, TONES = RR_PS1_TONES, SAMPLES = RR_PS1_SAMPLES,
       ROOM_WORDS = RR_PS1_ROOM_WORDS, FIR_SIZE = RR_PS1_FIR_SIZE };
#define saturate rr_ps1_saturate
#define shift(value, bits) rr_ps1_shift(value, bits)
#define multiply rr_ps1_multiply

/* SPU interpolation ROM, documented in PSX-SPX's SPU ADPCM Pitch section. */
static const int16_t gaussian[512] = {
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0000,0x0001,
    0x0001,0x0001,0x0001,0x0002,0x0002,0x0002,0x0003,0x0003,
    0x0003,0x0004,0x0004,0x0005,0x0005,0x0006,0x0007,0x0007,
    0x0008,0x0009,0x0009,0x000a,0x000b,0x000c,0x000d,0x000e,
    0x000f,0x0010,0x0011,0x0012,0x0013,0x0015,0x0016,0x0018,
    0x0019,0x001b,0x001c,0x001e,0x0020,0x0021,0x0023,0x0025,
    0x0027,0x0029,0x002c,0x002e,0x0030,0x0033,0x0035,0x0038,
    0x003a,0x003d,0x0040,0x0043,0x0046,0x0049,0x004d,0x0050,
    0x0054,0x0057,0x005b,0x005f,0x0063,0x0067,0x006b,0x006f,
    0x0074,0x0078,0x007d,0x0082,0x0087,0x008c,0x0091,0x0096,
    0x009c,0x00a1,0x00a7,0x00ad,0x00b3,0x00ba,0x00c0,0x00c7,
    0x00cd,0x00d4,0x00db,0x00e3,0x00ea,0x00f2,0x00fa,0x0101,
    0x010a,0x0112,0x011b,0x0123,0x012c,0x0135,0x013f,0x0148,
    0x0152,0x015c,0x0166,0x0171,0x017b,0x0186,0x0191,0x019c,
    0x01a8,0x01b4,0x01c0,0x01cc,0x01d9,0x01e5,0x01f2,0x0200,
    0x020d,0x021b,0x0229,0x0237,0x0246,0x0255,0x0264,0x0273,
    0x0283,0x0293,0x02a3,0x02b4,0x02c4,0x02d6,0x02e7,0x02f9,
    0x030b,0x031d,0x0330,0x0343,0x0356,0x036a,0x037e,0x0392,
    0x03a7,0x03bc,0x03d1,0x03e7,0x03fc,0x0413,0x042a,0x0441,
    0x0458,0x0470,0x0488,0x04a0,0x04b9,0x04d2,0x04ec,0x0506,
    0x0520,0x053b,0x0556,0x0572,0x058e,0x05aa,0x05c7,0x05e4,
    0x0601,0x061f,0x063e,0x065c,0x067c,0x069b,0x06bb,0x06dc,
    0x06fd,0x071e,0x0740,0x0762,0x0784,0x07a7,0x07cb,0x07ef,
    0x0813,0x0838,0x085d,0x0883,0x08a9,0x08d0,0x08f7,0x091e,
    0x0946,0x096f,0x0998,0x09c1,0x09eb,0x0a16,0x0a40,0x0a6c,
    0x0a98,0x0ac4,0x0af1,0x0b1e,0x0b4c,0x0b7a,0x0ba9,0x0bd8,
    0x0c07,0x0c38,0x0c68,0x0c99,0x0ccb,0x0cfd,0x0d30,0x0d63,
    0x0d97,0x0dcb,0x0e00,0x0e35,0x0e6b,0x0ea1,0x0ed7,0x0f0f,
    0x0f46,0x0f7f,0x0fb7,0x0ff1,0x102a,0x1065,0x109f,0x10db,
    0x1116,0x1153,0x118f,0x11cd,0x120b,0x1249,0x1288,0x12c7,
    0x1307,0x1347,0x1388,0x13c9,0x140b,0x144d,0x1490,0x14d4,
    0x1517,0x155c,0x15a0,0x15e6,0x162c,0x1672,0x16b9,0x1700,
    0x1747,0x1790,0x17d8,0x1821,0x186b,0x18b5,0x1900,0x194b,
    0x1996,0x19e2,0x1a2e,0x1a7b,0x1ac8,0x1b16,0x1b64,0x1bb3,
    0x1c02,0x1c51,0x1ca1,0x1cf1,0x1d42,0x1d93,0x1de5,0x1e37,
    0x1e89,0x1edc,0x1f2f,0x1f82,0x1fd6,0x202a,0x207f,0x20d4,
    0x2129,0x217f,0x21d5,0x222c,0x2282,0x22da,0x2331,0x2389,
    0x23e1,0x2439,0x2492,0x24eb,0x2545,0x259e,0x25f8,0x2653,
    0x26ad,0x2708,0x2763,0x27be,0x281a,0x2876,0x28d2,0x292e,
    0x298b,0x29e7,0x2a44,0x2aa1,0x2aff,0x2b5c,0x2bba,0x2c18,
    0x2c76,0x2cd4,0x2d33,0x2d91,0x2df0,0x2e4f,0x2eae,0x2f0d,
    0x2f6c,0x2fcc,0x302b,0x308b,0x30ea,0x314a,0x31aa,0x3209,
    0x3269,0x32c9,0x3329,0x3389,0x33e9,0x3449,0x34a9,0x3509,
    0x3569,0x35c9,0x3629,0x3689,0x36e8,0x3748,0x37a8,0x3807,
    0x3867,0x38c6,0x3926,0x3985,0x39e4,0x3a43,0x3aa2,0x3b00,
    0x3b5f,0x3bbd,0x3c1b,0x3c79,0x3cd7,0x3d35,0x3d92,0x3def,
    0x3e4c,0x3ea9,0x3f05,0x3f62,0x3fbd,0x4019,0x4074,0x40d0,
    0x412a,0x4185,0x41df,0x4239,0x4292,0x42eb,0x4344,0x439c,
    0x43f4,0x444c,0x44a3,0x44fa,0x4550,0x45a6,0x45fc,0x4651,
    0x46a6,0x46fa,0x474e,0x47a1,0x47f4,0x4846,0x4898,0x48e9,
    0x493a,0x498a,0x49d9,0x4a29,0x4a77,0x4ac5,0x4b13,0x4b5f,
    0x4bac,0x4bf7,0x4c42,0x4c8d,0x4cd7,0x4d20,0x4d68,0x4db0,
    0x4df7,0x4e3e,0x4e84,0x4ec9,0x4f0e,0x4f52,0x4f95,0x4fd7,
    0x5019,0x505a,0x509a,0x50da,0x5118,0x5156,0x5194,0x51d0,
    0x520c,0x5247,0x5281,0x52ba,0x52f3,0x532a,0x5361,0x5397,
    0x53cc,0x5401,0x5434,0x5467,0x5499,0x54ca,0x54fa,0x5529,
    0x5558,0x5585,0x55b2,0x55de,0x5609,0x5632,0x565b,0x5684,
    0x56ab,0x56d1,0x56f6,0x571b,0x573e,0x5761,0x5782,0x57a3,
    0x57c3,0x57e2,0x57ff,0x581c,0x5838,0x5853,0x586d,0x5886,
    0x589e,0x58b5,0x58cb,0x58e0,0x58f4,0x5907,0x5919,0x592a,
    0x593a,0x5949,0x5958,0x5965,0x5971,0x597c,0x5986,0x598f,
    0x5997,0x599e,0x59a4,0x59a9,0x59ad,0x59b0,0x59b2,0x59b3
};

bool rr95_ps1_decode_block(const uint8_t block[16], int16_t pcm[28], int32_t history[2])
{
    static const int8_t filter[5][2] = {{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}};
    if (!block || !pcm || !history || block[0] >> 4 > 4 || (block[0] & 15) > 12 || block[1] > 7 ||
        history[0] < -32768 || history[0] > 32767 || history[1] < -32768 || history[1] > 32767) return false;
    unsigned predictor = block[0] >> 4, scale = block[0] & 15;
    for (unsigned i = 0; i < 28; ++i) {
        int32_t nibble = (block[2 + i / 2] >> (i % 2 * 4)) & 15;
        if (nibble >= 8) nibble -= 16;
        int32_t value = shift(nibble * 4096, scale) +
            shift(history[0] * filter[predictor][0] + history[1] * filter[predictor][1] + 32, 6);
        pcm[i] = saturate(value);
        history[1] = history[0];
        history[0] = pcm[i];
    }
    return true;
}

bool rr_ps1_bank_init(RRPS1Bank *song, const void *header, uint32_t size, const void *data, uint32_t bytes)
{
    const uint8_t *h = header, *body = data;
    if (!song || !h || !body || size < 32 || memcmp(h, "pBAV", 4) || (rr_le32(h + 4) != 6 && rr_le32(h + 4) != 7) ||
        !bytes || bytes > 0x7e000 || rr_le32(h + 12) != size + bytes || h[24] > 127 || h[25] > 127) return false;
    unsigned programs = rr_le16(h + 18), tones = rr_le16(h + 20), samples = rr_le16(h + 22);
    if (!programs || programs > PROGRAMS || !samples || samples >= SAMPLES || !tones || tones > programs * TONES ||
        size != 32 + PROGRAMS * 16 + programs * 512 + 512) return false;
    const uint8_t *sizes = h + size - 512;
    uint32_t offset = rr_le16(sizes) * 8u;
    if (offset > bytes) return false;
    for (unsigned i = 1; i <= samples; ++i) {
        uint32_t length = rr_le16(sizes + i * 2) * 8u;
        if (!length || length % 16 || length > bytes - offset) return false;
        bool end = false;
        for (uint32_t at = offset; at < offset + length; at += 16) {
            if (body[at] >> 4 > 4 || (body[at] & 15) > 12 || body[at + 1] > 7) return false;
            end |= (body[at + 1] & 1) != 0;
        }
        if (!end) return false;
        song->samples[i] = (Sample){offset, length};
        offset += length;
    }
    if (offset != bytes) return false;
    unsigned packed = 0, total = 0;
    for (unsigned i = 0; i < PROGRAMS; ++i) {
        const uint8_t *p = h + 32 + i * 16;
        Program *program = &song->programs[i];
        if (!p[0]) continue;
        if (p[0] > TONES || p[1] > 127 || p[4] > 127 || packed >= programs) return false;
        program->count = p[0]; program->volume = p[1]; program->pan = p[4];
        for (unsigned j = 0; j < p[0]; ++j) {
            const uint8_t *t = h + 32 + PROGRAMS * 16 + packed * 512 + j * 32;
            Tone *tone = &program->tones[j];
            if (t[0] > 127 || (t[1] != 0 && t[1] != 4) || t[2] > 127 || t[3] > 127 || t[4] > 127 ||
                t[5] > 127 || t[6] > t[7] || t[7] > 127 || t[8] || t[9] || t[10] || t[11] ||
                t[12] > 127 || t[13] > 127 || rr_le16(t + 20) != i || !rr_le16(t + 22) || rr_le16(t + 22) > samples)
                return false;
            *tone = (Tone){rr_le16(t + 16), rr_le16(t + 18), rr_le16(t + 22),
                t[0], t[1], t[2], t[3], t[4], t[5], t[6], t[7], t[12], t[13]};
        }
        total += p[0];
        ++packed;
    }
    if (packed != programs || total != tones) return false;
    song->body = malloc(bytes);
    if (!song->body) return false;
    memcpy(song->body, body, bytes);
    song->body_bytes = bytes; song->sample_count = (uint16_t)samples;
    song->volume = h[24]; song->pan = h[25];
    return true;
}

void rr_ps1_voice_release(Voice *voice)
{
    voice->held = false;
    if (voice->envelope != RELEASE) { voice->envelope = RELEASE; voice->counter = 0; }
}
static void envelope_step(Voice *v)
{
    unsigned scale, step_value;
    bool down, exponential, all_bits;
    switch (v->envelope) {
    case ATTACK:
        scale = v->tone->adsr1 >> 10 & 31; step_value = v->tone->adsr1 >> 8 & 3;
        down = false; exponential = (v->tone->adsr1 & 0x8000) != 0; all_bits = scale == 31 && step_value == 3;
        break;
    case DECAY:
        scale = v->tone->adsr1 >> 4 & 15; step_value = 0;
        down = exponential = true; all_bits = false;
        break;
    case SUSTAIN:
        scale = v->tone->adsr2 >> 8 & 31; step_value = v->tone->adsr2 >> 6 & 3;
        down = (v->tone->adsr2 & 0x4000) != 0; exponential = (v->tone->adsr2 & 0x8000) != 0;
        all_bits = scale == 31 && step_value == 3;
        break;
    default:
        scale = v->tone->adsr2 & 31; step_value = 0;
        down = true; exponential = (v->tone->adsr2 & 32) != 0; all_bits = scale == 31;
        break;
    }
    int32_t step = down ? -(8 - (int)step_value) : 7 - (int)step_value;
    if (scale < 11) step *= 1 << (11 - scale);
    uint32_t increment = 0x8000u >> (scale > 11 ? scale - 11 : 0);
    if (exponential && !down && v->level > 0x6000) {
        if (scale < 10) step = shift(step, 2);
        else if (scale >= 11) increment >>= 2;
        else { step = shift(step, 1); increment >>= 1; }
    } else if (exponential && down) step = multiply(step, v->level);
    if (!all_bits && !increment) increment = 1;
    v->counter += increment;
    if (!(v->counter & 0x8000)) return;
    v->counter &= 0x7fff;
    int32_t level = v->level + step;
    v->level = level < 0 ? 0 : level > 32767 ? 32767 : level;
    if (v->envelope == ATTACK && v->level == 32767) { v->envelope = DECAY; v->counter = 0; }
    else if (v->envelope == DECAY && v->level <= ((v->tone->adsr1 & 15) + 1) * 0x800) {
        v->envelope = SUSTAIN; v->counter = 0;
    } else if (v->envelope == RELEASE && !v->level) v->active = false;
}
static int16_t next_sample(RRPS1Bank *song, Voice *voice)
{
    if (voice->next == 28) {
        const Sample *sample = &song->samples[voice->tone->sample];
        if (voice->flags & 1) {
            if (!(voice->flags & 2)) { voice->active = false; voice->level = 0; return 0; }
            voice->block = voice->repeat;
        }
        if (voice->block >= sample->bytes) { voice->active = false; return 0; }
        const uint8_t *block = song->body + sample->offset + voice->block;
        voice->flags = block[1];
        if (voice->flags & 4) voice->repeat = voice->block;
        rr95_ps1_decode_block(block, voice->decoded, voice->history);
        voice->block += 16; voice->next = 0;
    }
    return voice->decoded[voice->next++];
}
int32_t rr_ps1_voice_sample(RRPS1Bank *song, Voice *voice)
{
    while (voice->phase >= 4096 && voice->active) {
        memmove(voice->window, voice->window + 1, 3 * sizeof voice->window[0]);
        voice->window[3] = next_sample(song, voice);
        voice->phase -= 4096;
    }
    if (!voice->active) return 0;
    unsigned i = voice->phase >> 4;
    int32_t value = multiply(gaussian[255 - i], voice->window[0]) +
        multiply(gaussian[511 - i], voice->window[1]) + multiply(gaussian[256 + i], voice->window[2]) +
        multiply(gaussian[i], voice->window[3]);
    envelope_step(voice);
    voice->phase += voice->pitch;
    return multiply(value, voice->level);
}

/* Room's 22.05 kHz reflection/comb/APF network, with the SPU's 39-tap resampling FIR. */
static const uint16_t room_registers[32] = {
    0x007d,0x005b,0x6d80,0x54b8,0xbed0,0,0,0xba80,0x5800,0x5300,
    0x04d6,0x0333,0x03f0,0x0227,0x0374,0x01ef,0x0334,0x01b5,
    0,0,0,0,0,0,0,0,0x01b4,0x0136,0x00b8,0x005c,0x8000,0x8000
};
static const int16_t fir[39] = {
    -1,0,2,0,-10,0,35,0,-103,0,266,0,-616,0,1332,0,-2960,0,10246,16384,
    10246,0,-2960,0,1332,0,-616,0,266,0,-103,0,35,0,-10,0,2,0,-1
};
static unsigned room_index(const Room *room, int32_t offset)
{
    int32_t index = (int32_t)room->address + offset;
    index %= ROOM_WORDS;
    return (unsigned)(index < 0 ? index + ROOM_WORDS : index);
}
static int32_t room_read(const Room *room, unsigned reg, int32_t offset)
{ return room->memory[room_index(room, room_registers[reg] * 4 + offset)]; }
static void room_write(Room *room, unsigned reg, int32_t value)
{ room->memory[room_index(room, room_registers[reg] * 4)] = saturate(value); }
static int32_t fir_sample(const int16_t *buffer, unsigned cursor)
{
    int64_t sum = 0;
    for (unsigned i = 0; i < 39; ++i) sum += (int32_t)buffer[(cursor - i) & (FIR_SIZE - 1)] * fir[i];
    return shift(sum, 15);
}
void rr_ps1_room_sample(Room *room, const int32_t input[2], int32_t output[2])
{
    unsigned cursor = room->cursor & (FIR_SIZE - 1), side = room->cursor & 1;
    for (unsigned c = 0; c < 2; ++c) {
        room->input[c][cursor] = saturate(input[c]);
        room->output[c][cursor] = 0;
    }
    int32_t in = multiply(fir_sample(room->input[side], cursor), (int16_t)room_registers[30 + side]);
    unsigned same = 10 + side, diff = 18 + side;
    int32_t previous = room_read(room, same, -1);
    room_write(room, same, multiply(in + multiply(room_read(room, 16 + side, 0), (int16_t)room_registers[7]) - previous,
                                   room_registers[2]) + previous);
    previous = room_read(room, diff, -1);
    room_write(room, diff, multiply(in + multiply(room_read(room, 24 + (side ^ 1), 0), (int16_t)room_registers[7]) - previous,
                                   room_registers[2]) + previous);
    int32_t wet = 0;
    for (unsigned c = 0; c < 4; ++c)
        wet += multiply(room_read(room, (c < 2 ? 12 : 20) + (c % 2) * 2 + side, 0), (int16_t)room_registers[3 + c]);
    for (unsigned apf = 0; apf < 2; ++apf) {
        unsigned reg = 26 + apf * 2 + side;
        int32_t delayed = room_read(room, reg, -(int32_t)room_registers[apf] * 4);
        int32_t stored = saturate(wet - multiply(delayed, room_registers[8 + apf]));
        room_write(room, reg, stored);
        wet = multiply(stored, room_registers[8 + apf]) + delayed;
    }
    room->output[side][cursor] = saturate(wet);
    for (unsigned c = 0; c < 2; ++c) output[c] = multiply(fir_sample(room->output[c], cursor) * 2, 50 * 32767 / 127);
    if (side) room->address = (room->address + 1) % ROOM_WORDS;
    ++room->cursor;
}

uint8_t *rr_ps1_read_file(const char *path, uint32_t *size)
{
    FILE *file = path ? fopen(path, "rb") : NULL;
    if (!file) return NULL;
    uint8_t *data = NULL;
    if (!fseek(file, 0, SEEK_END)) {
        long bytes = ftell(file);
        if (bytes > 0 && bytes <= 2 * 1024 * 1024 && !fseek(file, 0, SEEK_SET)) {
            data = malloc((size_t)bytes);
            if (data && fread(data, 1, (size_t)bytes, file) == (size_t)bytes) *size = (uint32_t)bytes;
            else { free(data); data = NULL; }
        }
    }
    fclose(file);
    return data;
}
bool rr_ps1_bank_load(RRPS1Bank *bank, const char *header, const char *body)
{
    uint32_t hsize = 0, bsize = 0;
    uint8_t *h = rr_ps1_read_file(header, &hsize), *b = rr_ps1_read_file(body, &bsize);
    bool loaded = h && b && rr_ps1_bank_init(bank, h, hsize, b, bsize);
    free(h); free(b);
    return loaded;
}
void rr_ps1_bank_clear(RRPS1Bank *bank)
{
    if (!bank) return;
    free(bank->body);
    memset(bank, 0, sizeof *bank);
}
uint32_t rr_ps1_effect_pitch(const RRPS1Tone *tone, int note)
{
    int units = note + tone->shift - tone->center * 128;
    int octave = units / 1536, remainder = units % 1536;
    if (remainder < 0) { remainder += 1536; --octave; }
    uint32_t pitch = (uint32_t)(4096 * exp2((remainder / 8) / 192.0));
    if (octave > 0) pitch = octave > 2 ? 0x3fff : pitch << octave;
    else if (octave < 0) pitch = octave < -15 ? 0 : pitch >> -octave;
    return pitch > 0x3fff ? 0x3fff : pitch;
}
void rr_ps1_effect_volume(RRPS1Voice *voice, unsigned left, unsigned right)
{
    voice->gain[0] = (int32_t)(left > 127 ? 127 : left) * 129 * 2;
    voice->gain[1] = (int32_t)(right > 127 ? 127 : right) * 129 * 2;
}
void rr_ps1_effect_begin(RRPS1Bank *bank, RRPS1Voice *voice, unsigned program, int note,
                         unsigned left, unsigned right)
{
    const RRPS1Program *p = &bank->programs[program];
    memset(voice, 0, sizeof *voice);
    voice->tone = &p->tones[0]; voice->program = (uint8_t)program;
    voice->next = 28; voice->active = true;
    voice->pitch = rr_ps1_effect_pitch(voice->tone, note);
    unsigned velocity = left > right ? left : right;
    uint32_t gain = 16383u * velocity * bank->volume / (127 * 127);
    gain = gain * voice->tone->volume * p->volume / (127 * 127);
    uint32_t gains[2] = {gain, gain};
    unsigned pan = left == right ? 64 : left > right ? right * 64 / left : 127 - left * 64 / right;
    const unsigned pans[] = {voice->tone->pan, p->pan, pan, bank->pan};
    for (unsigned i = 0; i < sizeof pans / sizeof pans[0]; ++i) {
        if (pans[i] < 64) gains[1] = gains[1] * pans[i] / 64;
        else gains[0] = gains[0] * (127 - pans[i]) / 64;
    }
    for (unsigned i = 0; i < 2; ++i) voice->gain[i] = (int32_t)(gains[i] * gains[i] / 16383) * 2;
}
