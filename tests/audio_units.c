#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/audio/midi_stream.h"
#include "../src/audio/mixer.h"

static int failures;

#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                         \
        }                                                                       \
    } while (0)

static bool near(float a, float b, float tolerance)
{
    return fabsf(a - b) <= tolerance;
}

static void test_level_maps(void)
{
    CHECK(rr_audio_attenuation_gain(0) == 1.0f);
    CHECK(rr_audio_attenuation_gain(250) == 1.0f);
    CHECK(rr_audio_attenuation_gain(-10000) == 0.0f);
    CHECK(rr_audio_attenuation_gain(-12000) == 0.0f);
    CHECK(near(rr_audio_attenuation_gain(-600), 0.50119f, 1e-4f));
    CHECK(near(rr_audio_attenuation_gain(-2000), 0.1f, 1e-5f));
    CHECK(near(rr_audio_attenuation_gain(-9000), 3.1623e-5f, 1e-8f));
    CHECK(near(rr_audio_attenuation_gain(-1), 0.998849f, 1e-6f));

    float left, right;
    rr_audio_pan_gains(0, &left, &right);
    CHECK(left == 1.0f && right == 1.0f);
    rr_audio_pan_gains(10000, &left, &right);
    CHECK(left == 0.0f && right == 1.0f);
    rr_audio_pan_gains(-10000, &left, &right);
    CHECK(left == 1.0f && right == 0.0f);
    rr_audio_pan_gains(600, &left, &right);
    CHECK(near(left, 0.50119f, 1e-4f) && right == 1.0f);
    rr_audio_pan_gains(-2000, &left, &right);
    CHECK(left == 1.0f && near(right, 0.1f, 1e-5f));
    rr_audio_pan_gains(30000, &left, &right);
    CHECK(left == 0.0f && right == 1.0f);

    CHECK(rr_audio_sample_u8(0) == -1.0f);
    CHECK(rr_audio_sample_u8(128) == 0.0f);
    CHECK(rr_audio_sample_u8(255) == 127.0f / 128.0f);
    CHECK(rr_audio_sample_u8(64) == -0.5f);
    CHECK(rr_audio_sample_s16(-32768) == -1.0f);
    CHECK(rr_audio_sample_s16(0) == 0.0f);
    CHECK(rr_audio_sample_s16(16384) == 0.5f);
}

static void test_lock_spans(void)
{
    uint32_t first, second;
    CHECK(rr_audio_lock_span(100, 90, 20, &first, &second) && first == 10 && second == 10);
    CHECK(rr_audio_lock_span(100, 0, 100, &first, &second) && first == 100 && second == 0);
    CHECK(rr_audio_lock_span(100, 99, 100, &first, &second) && first == 1 && second == 99);
    CHECK(rr_audio_lock_span(100, 40, 60, &first, &second) && first == 60 && second == 0);
    CHECK(!rr_audio_lock_span(100, 100, 1, &first, &second));
    CHECK(!rr_audio_lock_span(100, 0, 0, &first, &second));
    CHECK(!rr_audio_lock_span(100, 0, 101, &first, &second));
    CHECK(!rr_audio_lock_span(0, 0, 1, &first, &second));
}

static void test_formats(void)
{
    RRSoundFormat ok = {11025, 1, 8};
    RRSoundFormat stereo16 = {44100, 2, 16};
    RRSoundFormat bad_bits = {11025, 1, 12};
    RRSoundFormat bad_rate = {50, 1, 8};
    RRSoundFormat bad_channels = {11025, 6, 16};
    CHECK(rr_audio_format_valid(&ok) && rr_audio_format_valid(&stereo16));
    CHECK(!rr_audio_format_valid(&bad_bits) && !rr_audio_format_valid(&bad_rate));
    CHECK(!rr_audio_format_valid(&bad_channels) && !rr_audio_format_valid(NULL));
}

static void test_cursors(void)
{
    RRMixer *mixer = rr_mixer_create(11025, NULL);
    RRSoundFormat format = {11025, 1, 8};
    RRSound *sound = rr_sound_create(mixer, &format, 1000);
    CHECK(sound && rr_sound_bytes(sound) == 1000 && rr_sound_data(sound)[999] == 0x80);
    float out[2 * 1200];
    uint32_t play, write;
    rr_sound_position(sound, &play, &write);
    CHECK(play == 0 && write == 0);

    rr_sound_play(sound, true);
    bool looping = false;
    CHECK(rr_sound_playing(sound, &looping) && looping);
    rr_mixer_mix(mixer, out, 300);
    rr_sound_position(sound, &play, &write);
    CHECK(play == 300 && write == 410);
    rr_mixer_mix(mixer, out, 800);
    rr_sound_position(sound, &play, &write);
    CHECK(play == 100 && write == 210);
    rr_mixer_mix(mixer, out, 850);
    rr_sound_position(sound, &play, &write);
    CHECK(play == 950 && write == 60);

    CHECK(rr_sound_set_position(sound, 990));
    rr_sound_play(sound, false);
    rr_mixer_mix(mixer, out, 9);
    CHECK(rr_sound_playing(sound, NULL));
    rr_mixer_mix(mixer, out, 1);
    CHECK(!rr_sound_playing(sound, &looping) && !looping);
    rr_sound_position(sound, &play, &write);
    CHECK(play == 0 && write == 0);
    CHECK(!rr_sound_set_position(sound, 1000));

    CHECK(rr_sound_set_position(sound, 500));
    rr_sound_play(sound, true);
    rr_mixer_mix(mixer, out, 100);
    rr_sound_stop(sound);
    rr_mixer_mix(mixer, out, 100);
    rr_sound_position(sound, &play, NULL);
    CHECK(play == 600);

    rr_sound_set_frequency(sound, 22050);
    CHECK(rr_sound_frequency(sound) == 22050);
    rr_sound_play(sound, true);
    rr_mixer_mix(mixer, out, 100);
    rr_sound_position(sound, &play, &write);
    CHECK(play == 800 && write == 20);
    rr_sound_set_frequency(sound, 0);
    CHECK(rr_sound_frequency(sound) == 11025);

    RRSoundFormat stereo16 = {11025, 2, 16};
    RRSound *wide = rr_sound_create(mixer, &stereo16, 4002);
    rr_sound_play(wide, true);
    rr_mixer_mix(mixer, out, 1100);
    rr_sound_position(wide, &play, &write);
    CHECK(play == 400 && write == 840);
    CHECK(rr_mixer_playing(mixer) == 2);
    rr_sound_release(wide);
    CHECK(rr_mixer_playing(mixer) == 1);
    rr_sound_release(sound);
    rr_mixer_destroy(mixer);
}

static void test_mixed_values(void)
{
    RRMixer *mixer = rr_mixer_create(22050, NULL);
    RRSoundFormat format = {22050, 1, 8};
    RRSound *sound = rr_sound_create(mixer, &format, 64);
    memset(rr_sound_data(sound), 0xc0, 64);
    float out[2 * 4];
    rr_sound_play(sound, true);
    rr_mixer_mix(mixer, out, 4);
    CHECK(out[0] == 0.5f && out[1] == 0.5f && out[6] == 0.5f && out[7] == 0.5f);
    rr_sound_set_volume(sound, -600);
    CHECK(rr_sound_volume(sound) == -600);
    rr_mixer_mix(mixer, out, 4);
    CHECK(near(out[0], 0.2506f, 1e-4f) && near(out[1], 0.2506f, 1e-4f));
    rr_sound_set_volume(sound, 0);
    rr_sound_set_pan(sound, 10000);
    CHECK(rr_sound_pan(sound) == 10000);
    rr_mixer_mix(mixer, out, 4);
    CHECK(out[0] == 0.0f && out[1] == 0.5f);
    rr_sound_set_pan(sound, -2000);
    rr_mixer_mix(mixer, out, 4);
    CHECK(out[0] == 0.5f && near(out[1], 0.05f, 1e-5f));
    rr_sound_set_pan(sound, 0);
    rr_sound_set_volume(sound, -10000);
    rr_mixer_mix(mixer, out, 4);
    CHECK(out[0] == 0.0f && out[1] == 0.0f);
    rr_sound_set_volume(sound, 0);

    RRSoundFormat stereo16 = {22050, 2, 16};
    RRSound *wide = rr_sound_create(mixer, &stereo16, 16);
    int16_t frame[2] = {16384, -16384};
    for (int i = 0; i < 4; ++i) {
        memcpy(rr_sound_data(wide) + 4 * i, frame, 4);
    }
    rr_sound_stop(sound);
    rr_sound_play(wide, true);
    rr_mixer_mix(mixer, out, 2);
    CHECK(out[0] == 0.5f && out[1] == -0.5f);

    rr_sound_play(sound, true);
    memset(rr_sound_data(sound), 0xff, 64);
    rr_sound_stop(wide);
    RRSound *copy = rr_sound_duplicate(sound);
    CHECK(copy && rr_sound_data(copy) == rr_sound_data(sound));
    CHECK(rr_sound_set_position(sound, 0));
    rr_sound_play(copy, true);
    rr_mixer_mix(mixer, out, 2);
    CHECK(out[0] == 1.0f && out[1] == 1.0f);
    uint32_t play_a, play_b;
    rr_sound_position(sound, &play_a, NULL);
    rr_sound_position(copy, &play_b, NULL);
    CHECK(play_a == play_b);
    rr_sound_stop(copy);
    rr_mixer_mix(mixer, out, 3);
    rr_sound_position(sound, &play_a, NULL);
    rr_sound_position(copy, &play_b, NULL);
    CHECK(play_a == play_b + 3);
    rr_sound_release(sound);
    CHECK(rr_sound_data(copy)[0] == 0xff);
    rr_sound_release(copy);
    rr_sound_release(wide);

    RRSoundFormat slow = {11025, 1, 8};
    RRSound *ramp = rr_sound_create(mixer, &slow, 2);
    rr_sound_data(ramp)[0] = 0x80;
    rr_sound_data(ramp)[1] = 0xc0;
    rr_sound_play(ramp, true);
    rr_mixer_mix(mixer, out, 4);
    CHECK(out[0] == 0.0f && out[2] == 0.25f && out[4] == 0.5f && out[6] == 0.25f);
    rr_sound_release(ramp);
    rr_mixer_destroy(mixer);
}

static uint8_t stream_byte(uint32_t index)
{
    return (uint8_t)(1 + index % 251);
}

static void test_music_stream_refill(void)
{
    enum { RATE = 22050, SEGMENTS = 11, SEGMENT = 8000, TICK_FRAMES = RATE / 20 };
    RRMixer *mixer = rr_mixer_create(RATE, NULL);
    RRSoundFormat format = {RATE, 2, 8};
    uint32_t size = SEGMENT * SEGMENTS;
    RRSound *sound = rr_sound_create(mixer, &format, size + 1);
    uint8_t *data = rr_sound_data(sound);
    uint32_t file = 0;
    for (uint32_t i = 0; i < size; ++i) {
        data[i] = stream_byte(file++ / 2);
    }
    uint32_t next_write = 0;
    uint32_t heard = 0;
    uint32_t mismatches = 0;
    uint32_t refills = 0;
    float out[2 * (TICK_FRAMES + 64)];
    rr_sound_set_position(sound, 0);
    rr_sound_play(sound, true);
    for (int tick = 0; tick < 400; ++tick) {
        uint32_t frames = TICK_FRAMES - 37 + (uint32_t)(tick * 7919 % 75);
        rr_mixer_mix(mixer, out, frames);
        for (uint32_t i = 0; i < frames; ++i) {
            uint8_t expected = stream_byte(heard++);
            uint8_t got = (uint8_t)lrintf(out[2 * i] * 128.0f + 128.0f);
            mismatches += got != expected;
        }
        uint32_t play;
        rr_sound_position(sound, &play, NULL);
        if (next_write <= play && next_write + SEGMENT > play) {
            continue;
        }
        uint32_t first, second;
        CHECK(rr_audio_lock_span(size + 1, next_write, SEGMENT, &first, &second) && first == SEGMENT && !second);
        for (uint32_t i = 0; i < SEGMENT; ++i) {
            data[next_write + i] = stream_byte(file++ / 2);
        }
        ++refills;
        next_write += SEGMENT;
        if (next_write >= size) {
            next_write -= size;
        }
    }
    CHECK(heard > 3 * size / 2);
    CHECK(refills > 2 * SEGMENTS);
    CHECK(mismatches == 0);
    if (mismatches) {
        fprintf(stderr, "music stream: %u of %u frames differed\n", mismatches, heard);
    }
    rr_mixer_destroy(mixer);
}

static void put_event(uint8_t *buffer, uint32_t *at, uint32_t delta, uint32_t event)
{
    uint32_t words[3] = {delta, 0, event};
    memcpy(buffer + *at, words, 12);
    *at += 12;
}

typedef struct Capture {
    uint32_t messages[256];
    uint32_t count;
    uint32_t long_bytes;
} Capture;

static void capture_short(void *user, uint32_t message)
{
    Capture *capture = user;
    if (capture->count < 256) {
        capture->messages[capture->count++] = message;
    }
}

static void capture_long(void *user, const uint8_t *data, uint32_t bytes)
{
    Capture *capture = user;
    capture->long_bytes += bytes;
    (void)data;
}

static void test_midi_parsing(void)
{
    uint8_t buffer[64];
    uint32_t at = 0;
    put_event(buffer, &at, 0, 0x00403c90u);
    put_event(buffer, &at, 10, 0x01000000u | 250000u);
    put_event(buffer, &at, 0, 0x80000005u);
    memcpy(buffer + at, "\xf0\x7e\x7f\x09\x01", 5);
    at += 8;
    put_event(buffer, &at, 3, 0x40000000u | 0x02000000u);
    RRMidiEvent event;
    CHECK(rr_midi_parse_event(buffer, at, 0, &event));
    CHECK(event.delta == 0 && event.type == RR_MEVT_SHORTMSG && event.event == 0x00403c90u && event.next == 12);
    CHECK(rr_midi_parse_event(buffer, at, 12, &event));
    CHECK(event.delta == 10 && event.type == RR_MEVT_TEMPO && (event.event & 0xffffff) == 250000u);
    CHECK(rr_midi_parse_event(buffer, at, 24, &event));
    CHECK(event.type == RR_MEVT_LONGMSG && event.payload_bytes == 5 && event.payload == buffer + 36);
    CHECK(event.next == 44 && !event.callback);
    CHECK(rr_midi_parse_event(buffer, at, 44, &event));
    CHECK(event.type == RR_MEVT_NOP && event.callback && event.delta == 3 && event.next == 56);
    CHECK(!rr_midi_parse_event(buffer, at, 56, &event));
    CHECK(!rr_midi_parse_event(buffer, 50, 44, &event));
    CHECK(!rr_midi_parse_event(buffer, 40, 24, &event));
    CHECK(!rr_midi_parse_event(buffer, at, 200, &event));
}

static void test_midi_timing(void)
{
    RRMidiSequencer sequencer;
    rr_midi_init(&sequencer);
    sequencer.division = 480;
    Capture capture = {{0}, 0, 0};
    RRMidiOutput output = {capture_short, capture_long, NULL, &capture};
    uint8_t first[48], second[48];
    uint32_t a = 0, b = 0;
    put_event(first, &a, 0, 0x00403c90u);
    put_event(first, &a, 480, 0x00003c80u);
    put_event(first, &a, 0, 0x01000000u | 250000u);
    put_event(second, &b, 480, 0x00403e90u);
    put_event(second, &b, 960, 0x00003e80u);
    int tag_a = 1, tag_b = 2;
    CHECK(rr_midi_queue(&sequencer, first, a, &tag_a));
    CHECK(rr_midi_queue(&sequencer, second, b, &tag_b));
    void *done[4];
    CHECK(rr_midi_advance(&sequencer, 0, &output, done, 4) == 0);
    CHECK(capture.count == 1 && capture.messages[0] == 0x00403c90u);
    CHECK(rr_midi_advance(&sequencer, 499999, &output, done, 4) == 0 && capture.count == 1);
    CHECK(rr_midi_advance(&sequencer, 1, &output, done, 4) == 1 && done[0] == &tag_a);
    CHECK(capture.count == 2 && capture.messages[1] == 0x00003c80u && sequencer.tempo == 250000u);
    CHECK(rr_midi_advance(&sequencer, 249999, &output, done, 4) == 0 && capture.count == 2);
    CHECK(rr_midi_advance(&sequencer, 1, &output, done, 4) == 0 && capture.count == 3);
    CHECK(rr_midi_advance(&sequencer, 499999, &output, done, 4) == 0 && capture.count == 3);
    CHECK(rr_midi_advance(&sequencer, 1, &output, done, 4) == 1 && done[0] == &tag_b && capture.count == 4);
    CHECK(sequencer.ticks == 480 + 480 + 960);
    CHECK(rr_midi_advance(&sequencer, 5000000, &output, done, 4) == 0 && sequencer.budget == 0);

    CHECK(rr_midi_queue(&sequencer, first, a, &tag_a));
    CHECK(rr_midi_queue(&sequencer, second, b, &tag_b));
    CHECK(rr_midi_advance(&sequencer, 10, &output, done, 4) == 0);
    CHECK(rr_midi_take_all(&sequencer, done, 4) == 2 && done[0] == &tag_a && done[1] == &tag_b);
    CHECK(sequencer.count == 0 && sequencer.budget == 0 && !sequencer.have_event);

    uint8_t sysex[32];
    uint32_t c = 0;
    put_event(sysex, &c, 0, 0x80000003u);
    memcpy(sysex + c, "\xf0\x01\xf7\x00", 4);
    c += 4;
    put_event(sysex, &c, 0, 0x00007fb0u);
    CHECK(rr_midi_queue(&sequencer, sysex, c, &tag_a));
    CHECK(rr_midi_advance(&sequencer, 0, &output, done, 4) == 1 && capture.long_bytes == 3);

    int tags[RR_MIDI_QUEUE + 1];
    for (int i = 0; i < RR_MIDI_QUEUE; ++i) {
        CHECK(rr_midi_queue(&sequencer, first, a, &tags[i]));
    }
    CHECK(!rr_midi_queue(&sequencer, first, a, &tags[RR_MIDI_QUEUE]));
    void *all[RR_MIDI_QUEUE];
    CHECK(rr_midi_take_all(&sequencer, all, RR_MIDI_QUEUE) == RR_MIDI_QUEUE && all[5] == &tags[5]);
}

static void test_midi_volume(void)
{
    CHECK(rr_midi_scale_volume(100, RR_MIDI_FULL_VOLUME) == 100);
    CHECK(rr_midi_scale_volume(127, 0) == 0);
    CHECK(rr_midi_scale_volume(100, 0x8000) == 50);
    CHECK(rr_midi_scale_volume(200, RR_MIDI_FULL_VOLUME) == 127);
    uint32_t level = 50u * 100u / 100u * 255u / 100u;
    uint32_t winmm = ((level << 16) | level) << 8;
    CHECK(winmm == 0x7f007f00u);
    CHECK(rr_midi_volume_from_winmm(winmm) == 0x7f00);
    CHECK(rr_midi_volume_from_winmm(0x12340000u) == 0x1234);
    CHECK(rr_midi_scale_volume(100, rr_midi_volume_from_winmm(winmm)) == 50);

    RRMidiSequencer sequencer;
    rr_midi_init(&sequencer);
    Capture capture = {{0}, 0, 0};
    RRMidiOutput output = {capture_short, NULL, NULL, &capture};
    uint8_t buffer[24];
    uint32_t at = 0;
    put_event(buffer, &at, 0, 0x007807b3u);
    put_event(buffer, &at, 0, 0x007808b3u);
    int tag = 0;
    rr_midi_set_volume(&sequencer, 0x8000, &output);
    CHECK(capture.count == 16 && capture.messages[0] == 0x003207b0u && capture.messages[15] == 0x003207bfu);
    CHECK(rr_midi_queue(&sequencer, buffer, at, &tag));
    void *done[2];
    CHECK(rr_midi_advance(&sequencer, 0, &output, done, 2) == 1);
    CHECK(capture.count == 18 && capture.messages[16] == 0x003c07b3u && capture.messages[17] == 0x007808b3u);
    CHECK(sequencer.channel_volume[3] == 0x78);
    capture.count = 0;
    rr_midi_set_volume(&sequencer, RR_MIDI_FULL_VOLUME, &output);
    CHECK(capture.count == 16 && capture.messages[3] == 0x007807b3u && capture.messages[4] == 0x006407b4u);
    capture.count = 0;
    rr_midi_silence(&output);
    CHECK(capture.count == 48 && capture.messages[0] == 0x000040b0u && capture.messages[1] == 0x00007bb0u);
    CHECK(capture.messages[47] == 0x000078bfu);
}

int main(void)
{
    test_level_maps();
    test_lock_spans();
    test_formats();
    test_cursors();
    test_mixed_values();
    test_music_stream_refill();
    test_midi_parsing();
    test_midi_timing();
    test_midi_volume();
    if (failures) {
        fprintf(stderr, "%d audio checks failed\n", failures);
        return 1;
    }
    puts("Audio level maps, cursors, wraparound, sample conversion, streaming refill and MIDI streams passed.");
    return 0;
}
