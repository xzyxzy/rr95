#include "../src/features/siren_3do.c"
#include "GAMEEVENT.H"
#include "SOUND.H"
#include <direct.h>

struct Racer *g_pCopRacer;
DWORD g_adwRaceMixLevels[10];
BYTE g_bSwapSpeakers;
SoundStreamTable g_SoundEffectTable;
void __fastcall ProcessCopSiren(struct AudioEvent *event);

static int failures, fallbacks, plays, controls, stops, replays, last_track = -1, last_volume, last_pan;
static int fake_volume, fake_pan;
static bool fake_playing[SOUND_EFFECT_SLOTS];
static RRMixer *test_mixer;
static CRITICAL_SECTION test_lock;
static SoundEffect tracks[SOUND_EFFECT_SLOTS];
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
enum { SIREN_TRACK = 30, FAST_TRACK = 31, RANGE_UNITS = 0x1e00 };

RRMixer *shim_audio_mixer(void) { return test_mixer; }
void shim_log(const char *format, ...) { if (strstr(format, "using the PC siren")) ++fallbacks; }
void __fastcall CalculateAudioProperties(struct Racer *racer, struct AudioEvent *event, int *frequency, int *volume, int *pan)
{
    (void)racer; (void)event;
    *frequency = 0x8000;
    *volume = fake_volume;
    *pan = fake_pan;
}
static int track_index(SoundEffect *track) { return track ? (int)(track - tracks) : -1; }
void __fastcall StopAudioStream(SoundEffect *track) { ++stops; if (track) fake_playing[track_index(track)] = false; }
int __fastcall CheckAudioStreamStatus(SoundEffect *track) { return track && fake_playing[track_index(track)]; }
void __fastcall PlayAudioStream(SoundEffect *track, int volume, int pan, int frequency, DWORD flags)
{
    (void)frequency; (void)flags;
    ++plays; last_track = track_index(track); last_volume = volume; last_pan = pan;
    if (track) fake_playing[last_track] = true;
}
void __fastcall ControlAudioStream(SoundEffect *track, int frequency, int volume, int pan)
{
    (void)frequency; ++controls; last_track = track_index(track); last_volume = volume; last_pan = pan;
}
static HRESULT WINAPI fake_replay(IUnknown *buffer, DWORD a, DWORD b, DWORD c)
{
    (void)a; (void)b; (void)c;
    ++replays;
    for (int i = 0; i < SOUND_EFFECT_SLOTS; ++i) if (tracks[i].pSoundBuffer == buffer) fake_playing[i] = false;
    return 0;
}
static void *fake_vtable[20];
static IUnknown buffers[SOUND_EFFECT_SLOTS];

static void mix_lock(void *user) { EnterCriticalSection(user); }
static void mix_unlock(void *user) { LeaveCriticalSection(user); }

static uint8_t *put32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = (uint8_t)v; return p + 4; }
static uint8_t *chunk(uint8_t *p, const char *id, const void *data, uint32_t bytes)
{
    memcpy(p, id, 4); p = put32(p + 4, bytes);
    memcpy(p, data, bytes); p += bytes;
    if (bytes & 1) *p++ = 0;
    return p;
}
static uint8_t *form(uint8_t *p, const char *type, const uint8_t *body, uint32_t bytes)
{
    memcpy(p, "FORM", 4); p = put32(p + 4, bytes + 4);
    memcpy(p, type, 4); memcpy(p + 4, body, bytes);
    return p + 4 + bytes;
}

typedef struct Spec { const char *name; int count, sustain_begin, sustain_end, sustain_ms, unit, frequency; const int *points; bool knob; } Spec;
static uint32_t instrument(uint8_t *out, const Spec *s)
{
    uint8_t knobs[2 * 68] = {0}, dspp[256], atnv[512], envl[256], ins[1024], header[40] = {0}, points[8 * RR_SIREN_MAX_POINTS], *p;
    put32(knobs, 68); put32(knobs + 4, 0xffff8000u); put32(knobs + 8, 0x7fff); put32(knobs + 12, 2000);
    put32(knobs + 16, 1); memcpy(knobs + 20, "Amplitude", 9);
    put32(knobs + 68, 136); put32(knobs + 72, 0x80000000u); put32(knobs + 76, 0x7fffffff); put32(knobs + 80, (uint32_t)s->frequency);
    put32(knobs + 84, 1); memcpy(knobs + 88, s->knob ? "Frequency" : "Frequenzy", 9);
    p = chunk(dspp, "DKNB", knobs, sizeof knobs);
    uint32_t dspp_bytes = (uint32_t)(p - dspp);
    put32(header, (uint32_t)s->count); put32(header + 4, (uint32_t)s->sustain_begin); put32(header + 8, (uint32_t)s->sustain_end);
    put32(header + 12, (uint32_t)s->sustain_ms); put32(header + 16, 0xffffffffu); put32(header + 20, 0xffffffffu);
    put32(header + 28, (uint32_t)s->unit); put32(header + 32, 2); put32(header + 36, 3);
    for (int i = 0; i < s->count * 2; ++i) put32(points + i * 4, (uint32_t)s->points[i]);
    p = chunk(envl, "ENVH", header, sizeof header);
    p = chunk(p, "PNTS", points, (uint32_t)s->count * 8);
    uint32_t envl_bytes = (uint32_t)(p - envl);
    p = chunk(atnv, "HOOK", "envelope-5", 10);
    p = form(p, "ENVL", envl, envl_bytes);
    uint32_t atnv_bytes = (uint32_t)(p - atnv);
    p = chunk(ins, "NAME", s->name, (uint32_t)strlen(s->name) + 1);
    p = form(p, "DSPP", dspp, dspp_bytes);
    p = form(p, "ATNV", atnv, atnv_bytes);
    uint32_t ins_bytes = (uint32_t)(p - ins);
    uint8_t ens[1200];
    uint8_t *q = chunk(ens, "IEnI", "\0\0\0\0", 4);
    q = form(q, "3INS", ins, ins_bytes);
    return (uint32_t)(form(out, "IEns", ens, (uint32_t)(q - ens)) - out);
}

static const int wail_points[] = {0, 0, 100, 10000, 1000, 30000, 2000, 8000, 2500, 0};
static const int blast_points[] = {0, 0, 20, 6000, 80, 30000, 140, 6000, 160, 0};
static const int other_points[] = {0, 0, 10, 100};
static Spec specs[3];
static void default_specs(void)
{
    specs[0] = (Spec){"RR_Siren.pch", 5, 1, 3, 100, 1000, 2400, wail_points, true};
    specs[1] = (Spec){"RR_SirenBlast.pch", 5, 1, 3, 0, 1000, 2400, blast_points, true};
    specs[2] = (Spec){"Other.pch", 2, 0, 1, 0, 1000, 900, other_points, true};
}
static uint32_t build(uint8_t *out, int skip)
{
    uint8_t body[8192], *p = body;
    for (int i = 2; i >= 0; --i) if (i != skip) p += instrument(p, &specs[i]);
    return (uint32_t)(form(out, "AMCo", body, (uint32_t)(p - body)) - out);
}

static void short_form_tests(void)
{
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    uint8_t *pages = VirtualAlloc(NULL, info.dwPageSize * 2, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    CHECK(pages != NULL);
    if (!pages) return;
    DWORD old;
    bool protected = VirtualProtect(pages + info.dwPageSize, info.dwPageSize, PAGE_NOACCESS, &old) != 0;
    CHECK(protected);
    if (protected) {
        uint8_t *data = pages + info.dwPageSize - 12;
        memcpy(data, "FORM\0\0\0\0AMCo", 12);
        RR3DOSirenPatch patches[RR_SIREN_PATCHES], saved[RR_SIREN_PATCHES];
        memset(patches, 0xa5, sizeof patches);
        memcpy(saved, patches, sizeof saved);
        for (uint32_t size = 0; size <= 4; ++size) {
            put32(data + 4, size);
            CHECK(!rr95_siren_3do_parse(data, 12, patches));
            CHECK(!memcmp(patches, saved, sizeof saved));
        }
    }
    CHECK(VirtualFree(pages, 0, MEM_RELEASE) != 0);
}

static void parse_tests(void)
{
    short_form_tests();
    static uint8_t file[16384];
    RR3DOSirenPatch patches[RR_SIREN_PATCHES];
    default_specs();
    uint32_t bytes = build(file, -1);
    CHECK(rr95_siren_3do_parse(file, bytes, patches));
    const RR3DOEnvelope *w = &patches[RR_SIREN_WAIL].envelope, *b = &patches[RR_SIREN_BLAST].envelope;
    CHECK(w->count == 5 && w->sustain_begin == 1 && w->sustain_end == 3 && w->sustain_ms == 100 && w->unit_us == 1000);
    CHECK(w->time[2] == 1000 && w->value[2] == 30000 && w->time[4] == 2500 && w->value[4] == 0);
    CHECK(b->sustain_ms == 0 && b->value[2] == 30000 && patches[RR_SIREN_BLAST].frequency == 2400);
    CHECK(rr95_siren_3do_cycle_ms(w) == 2000 && rr95_siren_3do_cycle_ms(b) == 120);
    CHECK(!rr95_siren_3do_parse(file, bytes - 1, patches));
    CHECK(!rr95_siren_3do_parse(file, 11, patches));
    CHECK(!rr95_siren_3do_parse(NULL, bytes, patches));
    CHECK(!rr95_siren_3do_parse(file, build(file, 1), patches));
    CHECK(!rr95_siren_3do_parse(file, build(file, 0), patches));
    bytes = build(file, -1); file[8] = 'X'; CHECK(!rr95_siren_3do_parse(file, bytes, patches));
    const int bad_order[] = {0, 0, 100, 10000, 50, 30000, 2000, 8000, 2500, 0};
    const int too_loud[] = {0, 0, 100, 40000, 1000, 30000, 2000, 8000, 2500, 0};
    Spec *s = &specs[0];
    s->points = bad_order; CHECK(!rr95_siren_3do_parse(file, build(file, -1), patches));
    s->points = too_loud; CHECK(!rr95_siren_3do_parse(file, build(file, -1), patches));
    default_specs(); s->sustain_end = 5; CHECK(!rr95_siren_3do_parse(file, build(file, -1), patches));
    default_specs(); s->sustain_begin = 4; CHECK(!rr95_siren_3do_parse(file, build(file, -1), patches));
    default_specs(); s->knob = false; CHECK(!rr95_siren_3do_parse(file, build(file, -1), patches));
    default_specs(); s->frequency = 0; CHECK(!rr95_siren_3do_parse(file, build(file, -1), patches));
    default_specs(); s->unit = 0; CHECK(!rr95_siren_3do_parse(file, build(file, -1), patches));
    default_specs(); specs[1].sustain_begin = specs[1].sustain_end = 2; CHECK(!rr95_siren_3do_parse(file, build(file, -1), patches));
    default_specs(); specs[2].name = "RR_Siren.pch"; CHECK(!rr95_siren_3do_parse(file, build(file, -1), patches));
    default_specs(); s->unit = 500;
    CHECK(rr95_siren_3do_parse(file, build(file, -1), patches) && rr95_siren_3do_cycle_ms(&patches[0].envelope) == 1050);
    default_specs();
    bytes = build(file, -1);
    put32(file + 4, bytes); CHECK(!rr95_siren_3do_parse(file, bytes, patches));
    puts("Envelope parsing checked, including damaged and incomplete files.");
}

static RR3DOSirenPatch parsed[RR_SIREN_PATCHES];

static void envelope_tests(void)
{
    const RR3DOEnvelope *w = &parsed[RR_SIREN_WAIL].envelope, *b = &parsed[RR_SIREN_BLAST].envelope;
    unsigned cycle;
    CHECK(rr95_siren_3do_envelope(w, 0, &cycle) == 0 && cycle == 0);
    CHECK(rr95_siren_3do_envelope(w, 50, &cycle) == 5000 && cycle == 0);
    CHECK(rr95_siren_3do_envelope(w, 1000, &cycle) == 30000 && cycle == 0);
    CHECK(rr95_siren_3do_envelope(w, 1500, &cycle) == 19000 && cycle == 0);
    CHECK(rr95_siren_3do_envelope(w, 1999.999, &cycle) > 8000 && cycle == 0);
    CHECK(rr95_siren_3do_envelope(w, 2000, &cycle) == 8000 && cycle == 1);
    CHECK(rr95_siren_3do_envelope(w, 2050, &cycle) == 9000 && cycle == 1);
    CHECK(rr95_siren_3do_envelope(w, 2100, &cycle) == 10000 && cycle == 1);
    CHECK(rr95_siren_3do_envelope(w, 2100 + 900, &cycle) == 30000 && cycle == 1);
    CHECK(rr95_siren_3do_envelope(w, 4000, &cycle) == 8000 && cycle == 2);
    CHECK(rr95_siren_3do_envelope(w, 2000 + 2000 * 50 + 50, &cycle) == 9000 && cycle == 51);
    CHECK(rr95_siren_3do_envelope(b, 140, &cycle) == 6000 && cycle == 1);
    CHECK(rr95_siren_3do_envelope(b, 200, &cycle) == 30000 && cycle == 1);
    CHECK(rr95_siren_3do_envelope(b, 260, &cycle) == 6000 && cycle == 2);
    CHECK(fabs(rr95_siren_3do_hz(&parsed[0], 16384) - 16384.0 * 2400 / 32768 * 44100 / 65536) < 1e-9);
    RR3DOSirenPatch probe = parsed[0];
    probe.frequency = 16384;
    CHECK(rr95_siren_3do_hz(&probe, 16384) == 5512.5 && rr95_siren_3do_hz(&probe, -5) == 0);
    puts("Envelope timing, sustain loop, glide back and pitch scale checked.");
}

static int crossings(const float *stereo, uint32_t frames)
{
    int count = 0;
    for (uint32_t i = 1; i < frames; ++i) if (stereo[(i - 1) * 2] < 0 && stereo[i * 2] >= 0) ++count;
    return count;
}

static void oscillator_tests(void)
{
    static float pcm[44100 * 2 * 6];
    RR3DOSirenPatch flat[RR_SIREN_PATCHES];
    memcpy(flat, parsed, sizeof flat);
    for (int i = 0; i < flat[0].envelope.count; ++i) flat[0].envelope.value[i] = 20000;
    RR3DOSirenVoice v;
    rr95_siren_3do_voice_init(&v, flat, 44100);
    rr95_siren_3do_voice_start(&v, RR_SIREN_WAIL);
    rr95_siren_3do_voice_level(&v, 1, 1);
    memset(pcm, 0, sizeof pcm);
    rr95_siren_3do_voice_render(&v, pcm, 44100);
    double expected = rr95_siren_3do_hz(&flat[0], 20000);
    CHECK(fabs(v.hz - expected) < 1e-3);
    CHECK(fabs(pcm[0]) < 1e-6 && fabs(pcm[1]) < 1e-6);
    int measured = crossings(pcm, 44100);
    CHECK(fabs(measured - expected) <= 2);
    float top = 0;
    for (uint32_t i = 22050; i < 44100; ++i) if (pcm[i * 2] > top) top = pcm[i * 2];
    CHECK(top > rr95_siren_3do_peak() * 0.98f && top <= rr95_siren_3do_peak() * 1.0001f);

    rr95_siren_3do_voice_init(&v, parsed, 44100);
    rr95_siren_3do_voice_start(&v, RR_SIREN_WAIL);
    rr95_siren_3do_voice_level(&v, 1, 1);
    memset(pcm, 0, sizeof pcm);
    uint32_t total = 44100 * 6, at = 0;
    bool switched = false;
    while (at < total) {
        uint32_t count = 1 + at % 613;
        if (count > total - at) count = total - at;
        if (!switched && at > 44100 * 3) { rr95_siren_3do_voice_switch(&v); switched = true; }
        rr95_siren_3do_voice_render(&v, pcm + at * 2, count);
        at += count;
    }
    CHECK(v.switches == 1 && v.stage == RR_SIREN_BLAST);
    double fastest = rr95_siren_3do_hz(&parsed[RR_SIREN_BLAST], 30000);
    double limit = 4.0 * fastest / 44100 * rr95_siren_3do_peak() + rr95_siren_3do_peak() / (44100 * 0.01) + 1e-5;
    double worst = 0;
    for (uint32_t i = 1; i < total; ++i) {
        double step = fabs(pcm[i * 2] - pcm[(i - 1) * 2]);
        if (step > worst) worst = step;
    }
    CHECK(worst <= limit);
    uint32_t loop_points[] = {44100 * 2, 44100 * 4};
    for (unsigned k = 0; k < 2; ++k) {
        uint32_t i = loop_points[k];
        CHECK(fabs(pcm[i * 2] - pcm[(i - 1) * 2]) <= limit);
    }
    uint32_t switch_frame = 44100 * 4;
    CHECK(fabs(pcm[switch_frame * 2] - pcm[(switch_frame - 1) * 2]) <= limit);
    printf("Oscillator: %d crossings for %.1f Hz; largest step %.5f against a %.5f click limit.\n",
           measured, expected, worst, limit);

    rr95_siren_3do_voice_stop(&v);
    memset(pcm, 0, sizeof pcm);
    rr95_siren_3do_voice_render(&v, pcm, 441);
    CHECK(!v.sounding && fabs(pcm[440 * 2]) < 1e-6);
    float sum = 0;
    memset(pcm, 0, sizeof pcm);
    rr95_siren_3do_voice_render(&v, pcm, 4410);
    for (int i = 0; i < 4410 * 2; ++i) sum += fabsf(pcm[i]);
    CHECK(sum < 1.0f);
    puts("Triangle pitch, continuity across loop points and phase switches, and stop ramp checked.");
}

static void falloff_tests(void)
{
    int quarter = (RANGE_UNITS - RANGE_UNITS / 4) * 8 / 256, half = (RANGE_UNITS - RANGE_UNITS / 2) * 8 / 256;
    CHECK(quarter == 180 && half == 120);
    double q3 = rr95_siren_3do_decibels(quarter), h3 = rr95_siren_3do_decibels(half);
    double qp = rr95_siren_pc_decibels(quarter), hp = rr95_siren_pc_decibels(half);
    printf("Falloff at 1/4 range: 3DO %.2f dB, PC %.2f dB; at 1/2 range: 3DO %.2f dB, PC %.2f dB.\n", q3, qp, h3, hp);
    CHECK(q3 > -6.5 && q3 < -5.5 && h3 > -13.6 && h3 < -12.6);
    CHECK(qp > -38.5 && qp < -37.5 && hp > -73 && hp < -72);
    CHECK(rr95_siren_3do_volume(240) == 28799 && rr95_siren_3do_volume(0) == 0 && rr95_siren_3do_volume(1) == 0);
    CHECK(rr95_siren_3do_decibels(1) == -HUGE_VAL && rr95_siren_pc_decibels(40) == -HUGE_VAL);
    CHECK(rr95_siren_3do_decibels(8) > -61 && rr95_siren_3do_decibels(24) > -42);
    for (int gain = 0; gain <= RR_SIREN_DISTANCE_GAIN_MAX; ++gain) {
        int recovered = rr95_siren_distance_gain(rr95_siren_pc_volume(gain));
        CHECK(recovered == gain || (gain == 1 && recovered == 0));
    }
    CHECK(rr95_siren_distance_gain(-5) == 0 && rr95_siren_distance_gain(99999) == 240);
    puts("3DO and PC falloff curves checked.");
}

static void reset_tracks(void)
{
    memset(tracks, 0, sizeof tracks);
    memset(fake_playing, 0, sizeof fake_playing);
    for (int i = 0; i < 20; ++i) fake_vtable[i] = NULL;
    fake_vtable[12] = (void *)fake_replay;
    for (int i = 0; i < SOUND_EFFECT_SLOTS; ++i) {
        buffers[i].lpVtbl = (void *)fake_vtable;
        tracks[i].pSoundBuffer = &buffers[i];
        g_SoundEffectTable.apTracks[i] = &tracks[i];
    }
    plays = controls = stops = replays = 0;
}

static float peak(const float *p, unsigned count)
{
    float max = 0;
    for (unsigned i = 0; i < count; ++i) if (fabsf(p[i]) > max) max = fabsf(p[i]);
    return max;
}

static void write_file(const char *file, const void *data, size_t bytes)
{
    FILE *f = fopen(file, "wb"); CHECK(f != NULL);
    if (f) { CHECK(fwrite(data, 1, bytes, f) == bytes); fclose(f); }
}

static void runtime_tests(const char *folder)
{
    static uint8_t amco[16384];
    static float pcm[4096 * 2];
    char dir[512], ini[512];
    struct AudioEvent event = {AUDIO_EVENT_COP_SIREN, 0, 0, 0, {0, 0}, 0};
    _mkdir(folder);
    snprintf(dir, sizeof dir, "%s/rr95data", folder); _mkdir(dir);
    snprintf(dir, sizeof dir, "%s/rr95data/3DO", folder); _mkdir(dir);
    snprintf(dir, sizeof dir, "%s/rr95data/3DO/AUDIO", folder); _mkdir(dir);
    snprintf(ini, sizeof ini, "%s/siren.ini", folder); remove(ini);
    RRSettings *settings = NULL;
    CHECK(rr_settings_open(ini, &settings) == RR_OK);
    CHECK(rr95_siren_3do_startup(settings, folder) && rr95_siren_choice() == RR_SIREN_PC);
    remove(rr95_siren_3do_path());
    CHECK(!rr95_siren_3do_available() && !rr95_siren_select(RR_SIREN_3DO) && rr95_siren_choice() == RR_SIREN_PC);
    InitializeCriticalSection(&test_lock);
    RRMixerLock lock = {mix_lock, mix_unlock, &test_lock};
    test_mixer = rr_mixer_create(44100, &lock);
    CHECK(test_mixer != NULL);

    reset_tracks();
    g_adwRaceMixLevels[MIX_VOLUME] = 100;
    fake_volume = rr95_siren_pc_volume(180);
    fake_pan = -980;
    rr95_siren_3do_begin();
    CHECK(!active && !rr95_siren_3do_service(&event));
    ProcessCopSiren(&event);
    CHECK(plays == 1 && last_track == SIREN_TRACK && last_volume == fake_volume && last_pan == fake_pan);
    for (int i = 0; i < 601; ++i) ProcessCopSiren(&event);
    CHECK(controls == 601 && replays == 0);
    ProcessCopSiren(&event); CHECK(replays == 1);
    ProcessCopSiren(&event); CHECK(plays == 2 && last_track == FAST_TRACK);
    fake_volume = 0;
    int stops_before = stops;
    ProcessCopSiren(&event); CHECK(stops == stops_before + 2 && plays == 2);
    rr_mixer_mix(test_mixer, pcm, 4096); CHECK(peak(pcm, 8192) == 0);
    puts("PC siren path: SIREN.WAV, the 600-frame switch and SIRENFST.WAV still play as stock.");

    default_specs();
    write_file(rr95_siren_3do_path(), amco, build(amco, -1));
    CHECK(rr95_siren_3do_available());
    CHECK(rr95_siren_select(RR_SIREN_3DO) && rr95_siren_choice() == RR_SIREN_3DO);
    reset_tracks();
    rr95_siren_3do_begin();
    CHECK(active);
    fake_volume = rr95_siren_pc_volume(180);
    ProcessCopSiren(&event);
    CHECK(plays == 0 && controls == 0 && stops == 0 && running);
    float expected = rr95_siren_3do_volume(180) / 32767.0f, left, right;
    rr_audio_pan_gains(fake_pan, &left, &right);
    CHECK(fabsf(voice.target[0] - expected * left) < 1e-6f && fabsf(voice.target[1] - expected * right) < 1e-6f);
    g_adwRaceMixLevels[MIX_VOLUME] = 50;
    ProcessCopSiren(&event);
    expected = rr95_siren_3do_volume(180) * 50 / 100 / 32767.0f;
    CHECK(fabsf(voice.target[0] - expected * left) < 1e-6f);
    g_adwRaceMixLevels[MIX_VOLUME] = 100;
    for (int i = 0; i < 10; ++i) rr_mixer_mix(test_mixer, pcm, 4096);
    CHECK(peak(pcm, 8192) > 0.05f && voice.hz > 0);
    g_bSwapSpeakers = 1; ProcessCopSiren(&event); CHECK(voice.target[1] > voice.target[0]);
    g_bSwapSpeakers = 0; ProcessCopSiren(&event); CHECK(voice.target[0] > voice.target[1]);
    for (int i = 0; i < 598; ++i) ProcessCopSiren(&event);
    CHECK(!voice.pending);
    ProcessCopSiren(&event); CHECK(voice.pending && voice.stage == RR_SIREN_WAIL);
    for (int i = 0; i < 30 && voice.stage == RR_SIREN_WAIL; ++i) rr_mixer_mix(test_mixer, pcm, 4096);
    CHECK(voice.stage == RR_SIREN_BLAST && voice.switches == 1);
    ProcessCopSiren(&event); CHECK(fast && phase_frames == 0);
    for (int i = 0; i < 122; ++i) ProcessCopSiren(&event);
    CHECK(voice.pending);
    for (int i = 0; i < 4 && voice.stage == RR_SIREN_BLAST; ++i) rr_mixer_mix(test_mixer, pcm, 4096);
    CHECK(voice.stage == RR_SIREN_WAIL && voice.switches == 2);
    rr95_siren_3do_pause(true);
    RR3DOSirenVoice saved = voice;
    rr_mixer_mix(test_mixer, pcm, 4096);
    CHECK(peak(pcm, 8192) == 0 && !memcmp(&saved, &voice, sizeof saved));
    rr95_siren_3do_pause(false);
    rr95_siren_3do_gate(false); rr_mixer_mix(test_mixer, pcm, 4096); CHECK(peak(pcm, 8192) == 0);
    rr95_siren_3do_gate(true);
    g_adwRaceMixLevels[MIX_MUTED] = 1;
    ProcessCopSiren(&event); CHECK(!running && plays == 0);
    for (int i = 0; i < 3; ++i) rr_mixer_mix(test_mixer, pcm, 4096);
    CHECK(peak(pcm, 8192) == 0 && !voice.sounding);
    g_adwRaceMixLevels[MIX_MUTED] = 0;
    fake_volume = 0;
    ProcessCopSiren(&event); CHECK(!running && plays == 0 && controls == 0);
    rr95_siren_3do_stop();
    rr_mixer_mix(test_mixer, pcm, 4096); CHECK(peak(pcm, 8192) == 0 && !active);
    CHECK(!rr95_siren_3do_service(&event));

    write_file(rr95_siren_3do_path(), amco, 40);
    rr95_siren_3do_begin(); CHECK(!active && fallbacks == 1 && rr95_siren_choice() == RR_SIREN_3DO);
    CHECK(!rr95_siren_3do_available() && !rr95_siren_select(RR_SIREN_3DO));
    reset_tracks(); fake_volume = rr95_siren_pc_volume(200);
    ProcessCopSiren(&event); CHECK(plays == 1 && last_track == SIREN_TRACK);
    write_file(rr95_siren_3do_path(), amco, build(amco, -1));
    remove(ini); CHECK(_mkdir(ini) == 0);
    CHECK(!rr95_siren_select(RR_SIREN_PC) && rr95_siren_choice() == RR_SIREN_3DO);
    _rmdir(ini);
    CHECK(rr95_siren_select(RR_SIREN_PC) && rr95_siren_choice() == RR_SIREN_PC);
    CHECK(rr_settings_flush(settings) == RR_OK);
    rr95_siren_3do_shutdown();
    CHECK(rr95_siren_3do_startup(settings, folder) && rr95_siren_choice() == RR_SIREN_PC);
    rr95_siren_3do_shutdown();
    rr_settings_close(settings);
    rr_mixer_destroy(test_mixer); test_mixer = NULL;
    DeleteCriticalSection(&test_lock);
    puts("3DO siren runtime: playback, levels, pan, PC phase timing, pause, mute, fallback and saving checked.");
}

static void wav_u32(FILE *f, uint32_t v) { fputc(v & 255, f); fputc(v >> 8 & 255, f); fputc(v >> 16 & 255, f); fputc(v >> 24 & 255, f); }
static int render_demo(const char *amco_path, const char *out_path, double seconds, double level)
{
    RR3DOSirenPatch patches[RR_SIREN_PATCHES];
    const char *why;
    if (!read_patches(amco_path, patches, &why)) { fprintf(stderr, "%s is %s\n", amco_path, why); return 1; }
    uint32_t frames = (uint32_t)(seconds * 44100);
    float *pcm = calloc((size_t)frames * 2, sizeof *pcm);
    FILE *f = fopen(out_path, "wb");
    if (!pcm || !f) return 1;
    RR3DOSirenVoice v;
    rr95_siren_3do_voice_init(&v, patches, 44100);
    rr95_siren_3do_voice_start(&v, RR_SIREN_WAIL);
    rr95_siren_3do_voice_level(&v, (float)level, (float)level);
    rr95_siren_3do_voice_switch(&v);
    uint32_t tail = 441, body = frames > tail ? frames - tail : 0;
    for (uint32_t at = 0; at < body; at += 1024) rr95_siren_3do_voice_render(&v, pcm + at * 2, body - at < 1024 ? body - at : 1024);
    rr95_siren_3do_voice_stop(&v);
    rr95_siren_3do_voice_render(&v, pcm + body * 2, frames - body);
    fputs("RIFF", f); wav_u32(f, 36 + frames * 4); fputs("WAVEfmt ", f); wav_u32(f, 16);
    wav_u32(f, 1 | 2u << 16); wav_u32(f, 44100); wav_u32(f, 44100 * 4); wav_u32(f, 4 | 16u << 16);
    fputs("data", f); wav_u32(f, frames * 4);
    for (uint32_t i = 0; i < frames * 2; ++i) {
        float s = pcm[i] < -1 ? -1 : pcm[i] > 1 ? 1 : pcm[i];
        int16_t value = (int16_t)lrintf(s * 32767);
        fputc(value & 255, f); fputc(value >> 8 & 255, f);
    }
    fclose(f);
    char csv_path[600];
    snprintf(csv_path, sizeof csv_path, "%s.csv", out_path);
    FILE *csv = fopen(csv_path, "w");
    if (csv) {
        RR3DOSirenVoice probe;
        rr95_siren_3do_voice_init(&probe, patches, 44100);
        rr95_siren_3do_voice_start(&probe, RR_SIREN_WAIL);
        rr95_siren_3do_voice_switch(&probe);
        float scratch[441 * 2];
        fprintf(csv, "ms,hz,stage\n");
        for (uint32_t at = 0; at < body; at += 441) {
            rr95_siren_3do_voice_render(&probe, scratch, 441);
            fprintf(csv, "%u,%.2f,%d\n", (at + 441) * 10 / 441, probe.hz, probe.stage);
        }
        fprintf(csv, "gain,distance_fraction,db3do,dbpc\n");
        for (int gain = 0; gain <= RR_SIREN_DISTANCE_GAIN_MAX; ++gain)
            fprintf(csv, "g,%.4f,%.3f,%.3f\n", 1.0 - gain / 240.0, rr95_siren_3do_decibels(gain), rr95_siren_pc_decibels(gain));
        fclose(csv);
    }
    free(pcm);
    printf("Rendered %.1f s of the 3DO siren to %s.\n", seconds, out_path);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 6 && !strcmp(argv[1], "--render")) return render_demo(argv[2], argv[3], atof(argv[4]), atof(argv[5]));
    if (argc != 2) return 2;
    parse_tests();
    static uint8_t file[16384];
    default_specs();
    CHECK(rr95_siren_3do_parse(file, build(file, -1), parsed));
    envelope_tests();
    oscillator_tests();
    falloff_tests();
    runtime_tests(argv[1]);
    return failures ? 1 : 0;
}
