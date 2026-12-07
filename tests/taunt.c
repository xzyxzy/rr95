#include "../src/features/taunt.h"
#include "../src/features/sharp_text.h"
#include "../src/settings/settings_schema.h"
#include "../src/shim/shim.h"
#include "../src/shim/pad_map.h"
#include "../src/shim/input_source.h"
#include "../src/app/display_strings.h"
#include "RECORDS.H"
#include "RENDERREC.H"
#include "ANIMCHAN.H"
#include "RACERFLOW.H"
#include "RACERCONTROL.H"
#include "SOUND.H"
#include "INPUT.H"
#include "MENUINPUT.H"
#include "SCREENSTATE.H"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
ShimState g_shim;
MenuScreenState g_aMenuScreens[MENU_SCREEN_COUNT];
MenuControl g_inputControls[CONTROL_CONFIG_COUNT];
static MenuControl rows[CONTROL_CONFIG_COUNT + 4];
int g_dwCurrentScreen = MENU_SCREEN_INPUT, g_nGameRaceState = 1, g_bRaceSfxReady = 1;
DWORD g_dwRaceLoopActive = 1, g_dwFrameCounter = 100, g_dwPlayerVoiceOffset, g_adwRaceMixLevels[10], g_aMixerRows[7][6];
BYTE g_bGamePaused, g_bDemoMode, g_bRaceOver, g_bHasJoinedNetwork, g_bIsNetworkHost, g_abControlByVk[256];
signed char g_abNetworkRacerOwner[RACER_SLOT_COUNT];
char g_szChatDraftText[60];
int g_anRiderAnimMap[64];
SoundStreamTable g_SoundEffectTable;
HFONT g_pFontSmallArial;
struct Racer *g_pPlayerRacer, *g_pCopRacer;

enum { SEQUENCES = 40, RIDERS = 4 };
static struct Racer bikes[RIDERS];
static struct Rider riders[RIDERS];
static struct RacerSpec specs[RIDERS];
static struct RoadTile tile;
static AnimFrame frames[SEQUENCES][2], *sequences[SEQUENCES];
static DWORD flags[2] = {1, 0}, taunt_flags[6] = {5, 0x91, 1, 0, 0, 0};
static RRPadState pad = {.connected = true, .id = 3, .type = RR_PAD_TYPE_XBOX};
static BYTE keys[256];
static bool classic, fail_save;
static int failures, yells, yell_volume;
static SoundEffect *yell_track;
static uint64_t clock_ms;

RRStatus __real_rr_settings_flush(RRSettings *settings);
RRStatus __wrap_rr_settings_flush(RRSettings *settings) { return fail_save ? RR_ERROR_IO : __real_rr_settings_flush(settings); }
void shim_log(const char *format, ...) { (void)format; }
void shim_trace(const char *format, ...) { (void)format; }
bool shim_joystick_state(RRPadState *out) { *out = pad; return pad.connected; }
bool rr95_ps1_controls_enabled(void) { return classic; }
void __fastcall RefreshDialogFocus(HWND window) { (void)window; }
void __fastcall SetScreenDirty(BYTE flags_) { (void)flags_; }
struct MenuControl *rr95_display_input_controls(void) { return rows; }
struct MenuControl *rr95_display_menu_control(void *window) { (void)window; return NULL; }
int rr95_gamepad_glyphs_width(uint8_t code, bool keyboard, RRPadType type, uint32_t height)
{ (void)code; (void)keyboard; (void)type; (void)height; return 0; }
void rr95_gamepad_glyphs_badge(void *dc, uint8_t code, bool keyboard, RRPadType type, RRRect rect, bool selected)
{ (void)dc; (void)code; (void)keyboard; (void)type; (void)rect; (void)selected; }
void rr95_gamepad_glyphs_format(uint8_t code, bool keyboard, RRPadType type, char *out, size_t size)
{ (void)code; (void)keyboard; (void)type; if (size) *out = 0; }
void rr95_sharp_text_glyph(void *dc, const RRRect *rect, uint32_t glyph, uint32_t color, RRMenuGlyphPainter painter)
{ (void)dc; (void)rect; (void)glyph; (void)color; (void)painter; }
void __fastcall PlayAudioStream(SoundEffect *track, int volume, int pan, int frequency, DWORD dwFlags)
{
    (void)pan; (void)dwFlags;
    CHECK(frequency == 0x2b11);
    ++yells; yell_track = track; yell_volume = volume;
}
static BOOL WINAPI shim_GetKeyboardState(BYTE *out) { memcpy(out, keys, sizeof keys); return TRUE; }
SHIM_IMPORT(GetKeyboardState, 4);
static uint64_t ticks(RRPlatform *platform) { (void)platform; return clock_ms; }
static const RRPlatformApi api = {.ticks_ms = ticks};

struct Entity *__fastcall FindEntityOfKindAheadOrBehind(struct Entity *from, DWORD mask, char ahead, int range)
{
    CHECK(mask == 8 && range == RR95_TAUNT_RANGE);
    struct Rider *best = NULL;
    for (int i = 0; i < RIDERS; ++i) {
        int distance = riders[i].nZ - ((struct Rider *)from)->nZ;
        if (&riders[i] == (struct Rider *)from || (ahead ? distance <= 0 : distance >= 0) || abs(distance) > range) continue;
        if (!best || abs(distance) < abs(best->nZ - ((struct Rider *)from)->nZ)) best = &riders[i];
    }
    return (struct Entity *)best;
}

static AnimChannel *channel(int i) { return (AnimChannel *)&riders[i].dwAnimCans; }
static int gap(int target, int biker)
{
    const int *row = specs[target].aanAttitude[biker];
    return row[1] - row[0] + row[2];
}
static void stage(void)
{
    memset(bikes, 0, sizeof bikes); memset(riders, 0, sizeof riders); memset(specs, 0, sizeof specs);
    tile.anRoadEdge[0] = -1000; tile.anRoadEdge[1] = 1000;
    for (int s = 0; s < SEQUENCES; ++s) {
        frames[s][0] = (AnimFrame){.bTicks = 4, .bTransition = 0, .pFlagList = flags};
        frames[s][1] = (AnimFrame){.bTicks = 4, .bTransition = 1, .pFlagList = flags};
        sequences[s] = frames[s];
    }
    for (int f = 0; f < 2; ++f) {
        frames[6][f].bYawSteps = 5;
        frames[6][f].pFlagList = taunt_flags;
    }
    for (int i = 0; i < RIDERS; ++i) {
        bikes[i].pRider = &riders[i]; bikes[i].bSlot = (signed char)i; bikes[i].nZ = i * 0x400;
        bikes[i].nRacerKind = i ? RACER_KIND_OPPONENT : RACER_KIND_PLAYER;
        riders[i].pBike = &bikes[i]; riders[i].pSpec = &specs[i]; riders[i].pTile = (BYTE *)&tile;
        riders[i].nZ = bikes[i].nZ;
        specs[i].bBikerId = (signed char)i;
        int deltas[3] = {100 * (i + 1), 600 * (i + 1), 50 * (i + 1)};
        memcpy(specs[i].aanAttitudeDelta[0], deltas, sizeof deltas);
        channel(i)->ppSequences = sequences;
        channel(i)->bSeq = 2; channel(i)->bNextSeq = 0xff;
    }
    for (int i = 0; i < RIDERS; ++i) rr95_taunt_yaw(&riders[i], &frames[2][0], 0);
    g_pPlayerRacer = &bikes[0]; g_pCopRacer = NULL;
    g_dwRaceLoopActive = 1; g_nGameRaceState = 1; g_bGamePaused = g_bDemoMode = g_bRaceOver = 0;
    g_bHasJoinedNetwork = g_bIsNetworkHost = 0;
    memset(g_abNetworkRacerOwner, 0, sizeof g_abNetworkRacerOwner);
}
static void place(int rider, int z) { riders[rider].nZ = bikes[rider].nZ = z; }

static void defaults(RRSettings *settings)
{
    CHECK(rr95_taunt_startup(settings) && rr95_taunt_angers());
    CHECK(rr95_taunt_binding(RR95_TAUNT_KEYBOARD) == 't');
    CHECK(rr95_taunt_binding(RR95_TAUNT_STANDARD) == RR_JOY_BACK);
    CHECK(rr95_taunt_binding(RR95_TAUNT_CLASSIC) == RR_JOY_BACK);
}

static uint32_t poll_frames(int frames_, int *set)
{
    uint32_t last = 0;
    *set = 0;
    for (int i = 0; i < frames_; ++i) { last = rr95_taunt_poll(0x1); if (last & RR95_TAUNT_INPUT) ++*set; }
    return last;
}
static void input_bit(void)
{
    int set;
    g_abControlByVk['T'] = 't';
    memset(keys, 0, sizeof keys); pad.buttons = 0;
    CHECK(rr95_taunt_poll(0x1) == 0x1);
    keys['T'] = 0x80;
    CHECK(rr95_taunt_poll(0x1) == (0x1 | RR95_TAUNT_INPUT));
    poll_frames(20, &set); CHECK(set == 20);
    keys['T'] = 0;
    poll_frames(20, &set); CHECK(set == 0);
    keys['T'] = 0x80; rr95_taunt_poll(0); keys['T'] = 0;
    poll_frames(20, &set); CHECK(set == RR95_TAUNT_HOLD_FRAMES - 1);
    strcpy(g_szChatDraftText, "hi"); keys['T'] = 0x80;
    poll_frames(3, &set); CHECK(set == 0);
    g_szChatDraftText[0] = 0; keys['T'] = 0;
    poll_frames(20, &set);
    pad.buttons = 1u << RR_PAD_BACK;
    CHECK(rr95_taunt_poll(0) == RR95_TAUNT_INPUT);
    pad.buttons = 0; poll_frames(20, &set); CHECK(set == RR95_TAUNT_HOLD_FRAMES - 1);
    pad.buttons = 1u << RR_PAD_DPAD_UP; poll_frames(3, &set); CHECK(set == 0);
    pad.buttons = 1u << RR_PAD_LEFT_STICK; poll_frames(3, &set); CHECK(set == 0);
    pad.buttons = 0; poll_frames(20, &set);
    classic = true;
    pad.buttons = 1u << RR_PAD_BACK;
    CHECK(rr95_taunt_poll(0) == RR95_TAUNT_INPUT);
    pad.buttons = 0; poll_frames(20, &set); CHECK(set == RR95_TAUNT_HOLD_FRAMES - 1);
    pad.buttons = 1u << RR_PAD_LEFT_STICK; poll_frames(3, &set); CHECK(set == 0);
    pad.buttons = 1u << RR_PAD_DPAD_UP; poll_frames(3, &set); CHECK(set == 0);
    classic = false; pad.buttons = 0; poll_frames(20, &set);
    rr95_taunt_focus(false); rr95_taunt_pad_focus(true);
    pad.buttons = 1u << RR_PAD_BACK; CHECK(rr95_taunt_poll(0) == RR95_TAUNT_INPUT);
    pad.buttons = 0; poll_frames(20, &set);
    keys['T'] = 0x80; poll_frames(3, &set); CHECK(set == 0); keys['T'] = 0;
    rr95_taunt_pad_focus(false);
    pad.buttons = 1u << RR_PAD_BACK; poll_frames(3, &set); CHECK(set == 0);
    pad.buttons = 0; rr95_taunt_focus(true); poll_frames(20, &set);
    CHECK(rr95_taunt_pad_held(&(RRPadState){.connected = true, .axes = {[RR_PAD_RIGHT_Y] = -32768}}, 0x2a));
    CHECK(!rr95_taunt_pad_held(&(RRPadState){.connected = true, .axes = {[RR_PAD_RIGHT_Y] = -32768}}, 0x29));
    CHECK(!rr95_taunt_pad_held(&(RRPadState){.connected = false, .buttons = 1u << RR_PAD_DPAD_UP}, 0x21));
}

static void gates(void)
{
    stage();
    rr95_taunt_player(&bikes[0], 0); CHECK(channel(0)->bSeq == 2);
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT); CHECK(channel(0)->bSeq == 6);
    static const struct { int field; int value; } blocked[] = {{0, 0}, {1, 0}, {2, 1}, {3, 1}, {4, 1}, {5, BIKE_FALLEN},
        {6, 10}, {7, 9}, {8, RACER_FLOW_FINISHED}, {9, 0x18}};
    for (size_t i = 0; i < sizeof blocked / sizeof *blocked; ++i) {
        stage();
        switch (blocked[i].field) {
        case 0: g_dwRaceLoopActive = 0; break;
        case 1: g_nGameRaceState = 0; break;
        case 2: g_bGamePaused = 1; break;
        case 3: g_bDemoMode = 1; break;
        case 4: g_bRaceOver = 1; break;
        case 5: bikes[0].nMountState = blocked[i].value; break;
        case 6: case 7: case 9: channel(0)->bSeq = (BYTE)blocked[i].value; break;
        case 8: bikes[0].bFlags = RACER_FLOW_FINISHED; break;
        }
        BYTE before = channel(0)->bSeq;
        rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
        CHECK(channel(0)->bSeq == before);
        CHECK(gap(1, 0) == 0);
    }
    for (int pose = -1; pose <= 8; ++pose) {
        stage();
        channel(0)->bSeq = (BYTE)pose;
        rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
        bool free = pose == -1 || pose == 0 || pose == 1 || pose == 2 || pose == 3 || pose == 4 || pose == 8;
        CHECK((channel(0)->bSeq == 6) == (free || pose == 6));
    }
}

static void no_restart(void)
{
    stage();
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
    int first = gap(1, 0);
    channel(0)->bFrame = 1; channel(0)->bLoops = 2;
    for (int i = 0; i < 10; ++i) rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
    CHECK(channel(0)->bSeq == 6 && channel(0)->bFrame == 1 && channel(0)->bLoops == 2);
    CHECK(gap(1, 0) == first);
    channel(0)->bLoops = RR95_TAUNT_LOOPS;
    rr95_taunt_player(&bikes[0], 0);
    CHECK(channel(0)->bSeq == 2);
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
    CHECK(channel(0)->bSeq == 6 && gap(1, 0) == 2 * first);
}

static void nudge(void)
{
    stage();
    place(0, 0x1000); place(1, 0x1300); place(2, 0x0e00); place(3, 0x1000 + 0x900);
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
    CHECK(gap(2, 0) == 3 * (600 - 100 + 50));
    CHECK(gap(1, 0) == 0 && gap(3, 0) == 0);
    stage();
    place(0, 0x1000); place(1, 0x1000 + 0xa00); place(2, 0x1000 - 0xa01); place(3, 0x5000);
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
    CHECK(gap(1, 0) == 2 * 550 && gap(2, 0) == 0 && gap(3, 0) == 0);
    stage();
    place(0, 0x1000); place(1, 0x5000); place(2, 0x6000); place(3, 0x7000);
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
    CHECK(channel(0)->bSeq == 6 && !gap(1, 0) && !gap(2, 0) && !gap(3, 0));
    stage();
    place(0, 0x1000); place(1, 0x1100); g_pCopRacer = &bikes[1];
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
    CHECK(!gap(1, 0));
    stage();
    place(0, 0x1000); place(1, 0x1100); bikes[1].nRacerKind = RACER_KIND_REMOTE;
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
    CHECK(!gap(1, 0));
    stage();
    place(0, 0x1000); place(1, 0x1100); g_bIsNetworkHost = 1; g_abNetworkRacerOwner[1] = 2;
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
    CHECK(channel(0)->bSeq == 6 && !gap(1, 0));
    stage();
    place(0, 0x1000); place(1, 0x1100); g_bHasJoinedNetwork = 1; bikes[0].bSlot = 2; g_abNetworkRacerOwner[1] = 2;
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
    CHECK(gap(1, 0) == 2 * 550);
}

static int mirror(int yaw) { return (int)(taunt_flags[1 + yaw] & 1); }
static bool side(int rider) { bool right = false; CHECK(rr95_taunt_side(&riders[rider], &right)); return right; }
static void arm(void)
{
    stage();
    place(0, 0x1000); place(1, 0x1200); place(2, 0x1800);
    riders[1].nLane = bikes[1].nLane = 3000; bikes[0].nLean = -500;
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
    CHECK(side(0));
    stage();
    place(0, 0x1000); place(1, 0x1200);
    riders[1].nLane = bikes[1].nLane = -3000; bikes[0].nLean = 500;
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
    CHECK(!side(0));
    stage();
    place(0, 0x1000); place(1, 0x5000); place(2, 0x6000); place(3, 0x7000); bikes[0].nLean = -1;
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
    CHECK(!side(0));
    stage();
    place(0, 0x1000); place(1, 0x5000); place(2, 0x6000); place(3, 0x7000); bikes[0].nLean = 0;
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
    CHECK(side(0));
    stage();
    for (int right = 0; right < 2; ++right) {
        stage();
        place(0, 0x1000); place(1, 0x1100); place(2, 0x1400); g_pCopRacer = &bikes[1]; bikes[1].nRacerKind = RACER_KIND_COP;
        riders[1].nLane = bikes[1].nLane = right ? 3000 : -3000; bikes[0].nLean = right ? -500 : 500;
        rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
        CHECK(side(0) == (bool)right && !gap(1, 0) && !gap(2, 0));
        stage();
        place(0, 0x1000); place(1, 0x1100); place(2, 0x1400); bikes[1].nRacerKind = RACER_KIND_REMOTE;
        g_bIsNetworkHost = 1; g_abNetworkRacerOwner[1] = 2; g_abNetworkRacerOwner[2] = 0;
        riders[1].nLane = bikes[1].nLane = right ? 3000 : -3000; bikes[0].nLean = right ? -500 : 500;
        rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
        CHECK(side(0) == (bool)right && !gap(1, 0) && !gap(2, 0));
        stage();
        place(0, 0x1000); place(1, 0x1100);
        riders[1].nLane = bikes[1].nLane = right ? 3000 : -3000; bikes[0].nLean = right ? -500 : 500;
        rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
        CHECK(side(0) == (bool)right && gap(1, 0) == 2 * 550);
    }

    for (int locked = 0; locked < 2; ++locked) {
        stage();
        place(0, 0x1000); place(1, 0x1200);
        riders[1].nLane = bikes[1].nLane = locked ? 3000 : -3000;
        rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
        int want = locked ? RR95_TAUNT_RIGHT_MIRROR : !RR95_TAUNT_RIGHT_MIRROR;
        for (int tick = 0; tick < 200; ++tick) {
            int steer = (tick / 7) % 5;
            riders[1].nLane = bikes[1].nLane = tick & 1 ? 3000 : -3000;
            bikes[0].nLean = tick & 2 ? 4000 : -4000;
            rr95_taunt_player(&bikes[0], tick % 3 ? RR95_TAUNT_INPUT : 0);
            int yaw = rr95_taunt_yaw(&riders[0], &frames[6][tick & 1], steer);
            CHECK(yaw >= 0 && yaw < 5 && yaw != 2 && mirror(yaw) == want);
        }
        CHECK(rr95_taunt_yaw(&riders[0], &frames[2][0], 0) == 0);
        CHECK(rr95_taunt_yaw(&riders[1], &frames[6][0], 0) == 0 && rr95_taunt_yaw(&riders[1], &frames[6][0], 4) == 4);
    }
    channel(0)->bLoops = RR95_TAUNT_LOOPS;
    rr95_taunt_player(&bikes[0], 0);
    CHECK(channel(0)->bSeq == 2);
    for (int yaw = 0; yaw < 5; ++yaw) CHECK(mirror(rr95_taunt_yaw(&riders[0], &frames[6][1], yaw)) == RR95_TAUNT_RIGHT_MIRROR);
    CHECK(rr95_taunt_yaw(&riders[0], &frames[2][0], 3) == 3 && !rr95_taunt_side(&riders[0], NULL));
    for (int yaw = 0; yaw < 5; ++yaw) CHECK(rr95_taunt_yaw(&riders[0], &frames[6][0], yaw) == yaw);

    stage();
    place(0, 0x1000); place(1, 0x1200); riders[1].nLane = bikes[1].nLane = 3000;
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
    channel(0)->bSeq = 10;
    CHECK(mirror(rr95_taunt_yaw(&riders[0], &frames[6][0], 2)) == RR95_TAUNT_RIGHT_MIRROR && rr95_taunt_side(&riders[0], NULL));
    CHECK(rr95_taunt_yaw(&riders[0], &frames[10][0], 0) == 0 && !rr95_taunt_side(&riders[0], NULL));

    stage();
    place(0, 0x0000); place(1, 0x1000); place(2, 0x1200); bikes[1].nRacerKind = RACER_KIND_REMOTE;
    riders[2].nLane = bikes[2].nLane = -3000;
    rr95_taunt_remote(&bikes[1], RR95_TAUNT_INPUT);
    CHECK(!side(1));
    for (int yaw = 0; yaw < 5; ++yaw) {
        int locked = rr95_taunt_yaw(&riders[1], &frames[6][1], yaw);
        CHECK(locked != 2 && mirror(locked) == !RR95_TAUNT_RIGHT_MIRROR);
    }
}

static void release_walk(void)
{
    for (int locked = 0; locked < 2; ++locked) {
        stage();
        place(0, 0x1000); place(1, 0x1200);
        riders[1].nLane = bikes[1].nLane = locked ? 3000 : -3000;
        rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
        CHECK(channel(0)->bSeq == 6);
        int want = locked ? RR95_TAUNT_RIGHT_MIRROR : !RR95_TAUNT_RIGHT_MIRROR;
        int taunt_draws = 0, ride_tick = -1, max_loops = 0;
        const AnimFrame *drawn = &frames[2][0];
        TickAnimSequenceState(channel(0));
        for (int tick = 0; tick < 200; ++tick) {
            const AnimFrame *lagging = drawn;
            drawn = channel(0)->pFrame;
            for (int pass = 0; pass < 2; ++pass) {
                const AnimFrame *frame = pass ? drawn : lagging;
                bool taunt = frame >= frames[6] && frame < frames[6] + 2;
                for (int yaw = 0; yaw < 5; ++yaw) {
                    int shown = rr95_taunt_yaw(&riders[0], frame, yaw);
                    if (taunt) CHECK(shown != 2 && mirror(shown) == want);
                    else CHECK(shown == yaw);
                }
                if (taunt) ++taunt_draws;
                else if (ride_tick < 0 && tick) ride_tick = tick;
            }
            if ((signed char)channel(0)->bLoops > max_loops) max_loops = (signed char)channel(0)->bLoops;
            riders[1].nLane = bikes[1].nLane = tick & 1 ? 3000 : -3000;
            bikes[0].nLean = tick & 2 ? 4000 : -4000;
            rr95_taunt_player(&bikes[0], 0);
            ++g_dwFrameCounter;
            TickAnimSequenceState(channel(0));
        }
        CHECK(taunt_draws > 20 && max_loops >= RR95_TAUNT_LOOPS - 1 && ride_tick > 0);
        CHECK(channel(0)->bSeq == 2 && !rr95_taunt_side(&riders[0], NULL));
        for (int yaw = 0; yaw < 5; ++yaw) CHECK(rr95_taunt_yaw(&riders[0], &frames[6][0], yaw) == yaw);
    }
}

static void remote(void)
{
    stage();
    yells = 0;
    place(0, 0x0000); place(1, 0x1000); place(2, 0x1200); bikes[1].nRacerKind = RACER_KIND_REMOTE;
    g_bIsNetworkHost = 1;
    rr95_taunt_remote(&bikes[1], 0); CHECK(channel(1)->bSeq == 2);
    rr95_taunt_remote(&bikes[1], RR95_TAUNT_INPUT);
    CHECK(channel(1)->bSeq == 6 && gap(2, 1) == 3 * 550);
    rr95_taunt_remote(&bikes[0], RR95_TAUNT_INPUT); CHECK(channel(0)->bSeq == 2);
    rr95_taunt_player(&bikes[0], 0); CHECK(!yells);
    stage();
    place(1, 0x1000); place(2, 0x1200); bikes[1].nRacerKind = RACER_KIND_REMOTE;
    g_bHasJoinedNetwork = 1; g_abNetworkRacerOwner[2] = 3;
    rr95_taunt_remote(&bikes[1], RR95_TAUNT_INPUT);
    CHECK(channel(1)->bSeq == 6 && !gap(2, 1));

    stage();
    g_bIsNetworkHost = 1;
    bikes[1].nRacerKind = RACER_KIND_REMOTE;
    riders[1].nLane = bikes[1].nLane = 3000;
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
    rr95_taunt_remote(&bikes[1], RR95_TAUNT_INPUT);
    CHECK(side(0));
    CHECK(!side(1));
    CHECK(mirror(rr95_taunt_yaw(&riders[0], &frames[6][0], 4)) == RR95_TAUNT_RIGHT_MIRROR);
}

static void yell(void)
{
    SoundEffect male, female;
    g_SoundEffectTable.apTracks[7] = &male; g_SoundEffectTable.apTracks[8] = &female;
    g_adwRaceMixLevels[2] = 80;
    stage(); yells = 0;
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
    CHECK(yells == 1 && yell_track == &male && yell_volume == 80 * 160);
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT); CHECK(yells == 1);
    stage(); g_dwPlayerVoiceOffset = 1;
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
    CHECK(yells == 2 && yell_track == &female);
    g_dwPlayerVoiceOffset = 0;
    stage(); g_adwRaceMixLevels[3] = 1;
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT); CHECK(yells == 2 && channel(0)->bSeq == 6);
    g_adwRaceMixLevels[3] = 0;
    stage(); g_aMixerRows[0][5] = 1;
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT); CHECK(yells == 2);
    g_aMixerRows[0][5] = 0;
}

static void setting_off(RRSettings *settings)
{
    RRSettingsKey *key = NULL;
    uint8_t off = 0;
    CHECK(rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) == RR_OK);
    CHECK(rr_settings_set(key, "RR95TauntAngersRiders", RR_SETTING_BINARY, &off, 1) == RR_OK);
    rr_settings_close_key(key);
    CHECK(rr95_taunt_startup(settings) && !rr95_taunt_angers());
    stage(); place(0, 0x1000); place(1, 0x1100);
    rr95_taunt_player(&bikes[0], RR95_TAUNT_INPUT);
    CHECK(channel(0)->bSeq == 6 && !gap(1, 0));
    CHECK(rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) == RR_OK);
    CHECK(rr_settings_delete_value(key, "RR95TauntAngersRiders") == RR_OK);
    rr_settings_close_key(key);
    CHECK(rr95_taunt_startup(settings) && rr95_taunt_angers());
}

static void binding(RRSettings *settings)
{
    CHECK(rr95_taunt_bind(RR95_TAUNT_KEYBOARD, 'y') && rr95_taunt_bind(RR95_TAUNT_STANDARD, 4));
    CHECK(!rr95_taunt_bind(RR95_TAUNT_CLASSIC, 0x40) && rr95_taunt_binding(RR95_TAUNT_CLASSIC) == RR_JOY_BACK);
    fail_save = true;
    CHECK(!rr95_taunt_bind(RR95_TAUNT_CLASSIC, 3) && rr95_taunt_binding(RR95_TAUNT_CLASSIC) == RR_JOY_BACK);
    fail_save = false;
    CHECK(rr95_taunt_startup(settings));
    CHECK(rr95_taunt_binding(RR95_TAUNT_KEYBOARD) == 'y' && rr95_taunt_binding(RR95_TAUNT_STANDARD) == 4 &&
          rr95_taunt_binding(RR95_TAUNT_CLASSIC) == RR_JOY_BACK);
    uint8_t saved[8] = {0};
    size_t size = sizeof saved;
    RRSettingType type = RR_SETTING_BINARY;
    RRSettingsKey *key = NULL;
    CHECK(rr_settings_open_key(settings, RR_SCHEMA_KEY, true, &key) == RR_OK);
    CHECK(rr_settings_get(key, "RR95TauntControls", &type, saved, &size) == RR_OK && size == 4 &&
          !memcmp(saved, "\x79\x04\x09\x01", 4));
    static const struct { const char *stored; size_t bytes; uint8_t standard, classic; } cases[] = {
        {"\x74\x21\x0b", 3, RR_JOY_BACK, RR_JOY_BACK},
        {"\x74\x04\x0b", 3, 4, RR_JOY_BACK},
        {"\x74\x21\x05", 3, RR_JOY_BACK, 5},
        {"\x74\x02\x03", 3, 2, 3},
        {"\x74\x21\x0b\x01", 4, 0x21, RR_JOY_LEFT_STICK},
        {"\x74\x09\x02\x01", 4, RR_JOY_BACK, 2},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        CHECK(rr_settings_set(key, "RR95TauntControls", RR_SETTING_BINARY, cases[i].stored, cases[i].bytes) == RR_OK);
        CHECK(rr95_taunt_startup(settings));
        CHECK(rr95_taunt_binding(RR95_TAUNT_KEYBOARD) == 't' && rr95_taunt_binding(RR95_TAUNT_STANDARD) == cases[i].standard &&
              rr95_taunt_binding(RR95_TAUNT_CLASSIC) == cases[i].classic);
    }
    CHECK(rr_settings_set(key, "RR95TauntControls", RR_SETTING_BINARY, "\x74\x21\x0b\x07", 4) == RR_OK);
    CHECK(rr95_taunt_startup(settings) && rr95_taunt_binding(RR95_TAUNT_STANDARD) == RR_JOY_BACK);
    CHECK(rr_settings_set(key, "RR95TauntControls", RR_SETTING_BINARY, "\x74\x99\x0b", 3) == RR_OK);
    rr_settings_close_key(key);
    defaults(settings);
}

enum { LEFT, RIGHT, UP, DOWN, NEXT, PREVIOUS, CLASSIC = 12, VIBRATION = CONTROL_CONFIG_COUNT, TAUNT, CELL, FILL };
static int go(int row, int direction) { return rows[row].abNav[direction]; }
static void stage_input(void)
{
    memset(rows, 0, sizeof rows);
    for (int i = 0; i < 12; ++i) {
        rows[i] = (MenuControl){.nY = 120 + 30 * i, .nW = 240, .nH = 30, .bEnabled = true};
        BYTE up = (BYTE)(i ? i - 1 : 11), down = (BYTE)(i < 11 ? i + 1 : 0);
        memcpy(rows[i].abNav, (BYTE[8]){(BYTE)i, (BYTE)i, up, down, down, up, 0, 0}, 8);
    }
    for (int i = 0; i < 9; ++i) rows[13 + i] = (MenuControl){.nX = 260, .nY = 120 + 30 * i, .nW = 360, .nH = 30};
    rows[CLASSIC] = (MenuControl){.nX = 260, .nY = 390, .nW = 360, .nH = 30, .abNav = {10, 12, 8, VIBRATION, VIBRATION, 8}};
    rows[VIBRATION] = (MenuControl){.nX = 260, .nY = 420, .nW = 360, .nH = 30, .abNav = {10, VIBRATION, CLASSIC, 11, 11, CLASSIC}};
    rows[9].abNav[RIGHT] = CLASSIC; rows[10].abNav[RIGHT] = VIBRATION;
    g_aMenuScreens[MENU_SCREEN_INPUT] = (MenuScreenState){.pControls = rows, .nCount = CONTROL_CONFIG_COUNT + 4};
}
static void layout(void)
{
    stage_input();
    rr95_taunt_prepare(MENU_SCREEN_INPUT);
    for (int i = 0; i < 9; ++i)
        CHECK(rows[i].nY == 114 + 28 * i && rows[i].nH == 28 && rows[13 + i].nY == rows[i].nY && rows[13 + i].nH == 28);
    CHECK(rows[TAUNT].nX == 0 && rows[TAUNT].nY == 366 && rows[TAUNT].nW == 240 && rows[TAUNT].bEnabled && rows[TAUNT].pCallback);
    CHECK(rows[CELL].nX == 260 && rows[CELL].nY == 366 && rows[CELL].nW == 360 && rows[CELL].pCallback);
    CHECK((rows[CELL].dwFlags & CONTROL_NO_FOCUS) && rows[CELL].dwHelpId == rows[TAUNT].dwHelpId);
    CHECK(rows[9].nY == 394 && rows[10].nY == 422 && rows[11].nY == 450 && rows[11].nY + rows[11].nH == 480);
    CHECK(rows[CLASSIC].nY == rows[9].nY && rows[VIBRATION].nY == rows[10].nY);
    CHECK(rows[FILL].nX == 260 && rows[FILL].nW == 360 && rows[FILL].nY == 450 && rows[FILL].nY + rows[FILL].nH == 480);
    CHECK(!rows[FILL].bEnabled && !rows[FILL].dwCtrlId && !rows[FILL].pCallback);
    for (int i = 0; i < CONTROL_CONFIG_COUNT + 4; ++i) for (int d = 0; d < 6; ++d) CHECK(i == FILL || go(i, d) != FILL);

    CHECK(go(8, DOWN) == TAUNT && go(TAUNT, DOWN) == 9 && go(VIBRATION, DOWN) == 11 && go(CLASSIC, LEFT) == 9);
    CHECK(go(TAUNT, UP) == 8 && go(9, UP) == TAUNT && go(11, UP) == 10 && go(9, RIGHT) == CLASSIC);
    CHECK(go(8, NEXT) == TAUNT && go(TAUNT, NEXT) == 9 && go(TAUNT, PREVIOUS) == 8 && go(9, PREVIOUS) == TAUNT);
    CHECK(go(CLASSIC, UP) == TAUNT && go(CLASSIC, DOWN) == VIBRATION && go(VIBRATION, UP) == CLASSIC);
    CHECK(go(VIBRATION, LEFT) == 10 && go(10, RIGHT) == VIBRATION && go(TAUNT, LEFT) == TAUNT && go(TAUNT, RIGHT) == TAUNT);
    CHECK(go(CELL, UP) == 8 && go(CELL, DOWN) == 9 && go(CELL, LEFT) == TAUNT && go(CELL, RIGHT) == TAUNT);
    static const int column[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, TAUNT, 9, 10, 11};
    for (int i = 0; i < 13; ++i) {
        CHECK(go(column[i], DOWN) == column[(i + 1) % 13]);
        CHECK(go(column[(i + 1) % 13], UP) == column[i]);
    }
}

static void menu(void)
{
    layout();
    MenuControl *row = &rows[TAUNT];
    static const uint32_t locales[] = {0x409, 0x407, 0x40c, 0x410, 0x40a, 0x40b};
    for (int language = 0; language < 6; ++language) {
        rr95_display_locale_loaded(locales[language], (void *)1);
        char label[64];
        snprintf(label, sizeof label, "%s", rr95_taunt_text(row->dwCtrlId));
        CHECK(*label && strlen(rr95_taunt_text(row->dwHelpId)) <= 80);
    }
    rr95_display_locale_loaded(0x409, (void *)1);
    CHECK(!strcmp(rr95_taunt_text(row->dwCtrlId), "Taunt") && !rr95_taunt_text(0x7a000003));

    int (__fastcall *select)(MenuControl *) = (int (__fastcall *)(MenuControl *))row->pCallback;
    g_shim.platform_api = &api; g_shim.platform = (RRPlatform *)1;
    g_abControlByVk['G'] = 'g';
    memset(keys, 0, sizeof keys); keys[VK_RETURN] = 0x80;
    pad = (RRPadState){.connected = true, .id = 3, .type = RR_PAD_TYPE_XBOX};
    rr95_taunt_pad(&pad);
    select(row); CHECK(rr95_taunt_busy());
    CHECK(rr95_taunt_message(row, WM_KEYDOWN, VK_RETURN, 0) && rr95_taunt_binding(RR95_TAUNT_KEYBOARD) == 't');
    CHECK(rr95_taunt_message(row, WM_KEYUP, VK_RETURN, 0));
    keys[VK_RETURN] = 0;
    CHECK(rr95_taunt_message(row, WM_KEYDOWN, 'G', 0) && rr95_taunt_binding(RR95_TAUNT_KEYBOARD) == 'g');
    keys['G'] = 0x80; rr95_taunt_pad(&pad); clock_ms += 200; rr95_taunt_pad(&pad); CHECK(rr95_taunt_busy());
    keys['G'] = 0; rr95_taunt_pad(&pad); clock_ms += 50; rr95_taunt_pad(&pad); CHECK(rr95_taunt_busy());
    clock_ms += 60; rr95_taunt_pad(&pad); CHECK(!rr95_taunt_busy());
    CHECK(!rr95_taunt_message(row, WM_KEYDOWN, 'G', 0));

    pad.buttons = 1u << RR_PAD_SOUTH; rr95_taunt_pad(&pad);
    select(row);
    rr95_taunt_pad(&pad); CHECK(rr95_taunt_binding(RR95_TAUNT_STANDARD) == RR_JOY_BACK);
    pad.buttons = (1u << RR_PAD_SOUTH) | (1u << RR_PAD_RIGHT_STICK); rr95_taunt_pad(&pad);
    CHECK(rr95_taunt_binding(RR95_TAUNT_STANDARD) == RR_JOY_RIGHT_STICK);
    pad.buttons = 0; rr95_taunt_pad(&pad); clock_ms += 200; rr95_taunt_pad(&pad); CHECK(!rr95_taunt_busy());

    classic = true;
    select(row);
    pad.axes[RR_PAD_RIGHT_Y] = -32768; rr95_taunt_pad(&pad);
    CHECK(rr95_taunt_binding(RR95_TAUNT_CLASSIC) == 0x2a && rr95_taunt_binding(RR95_TAUNT_STANDARD) == RR_JOY_RIGHT_STICK);
    pad.axes[RR_PAD_RIGHT_Y] = 0; rr95_taunt_pad(&pad); clock_ms += 200; rr95_taunt_pad(&pad);
    classic = false;

    select(row);
    CHECK(rr95_taunt_message(row, WM_KEYDOWN, VK_ESCAPE, 0) && rr95_taunt_binding(RR95_TAUNT_KEYBOARD) == 'g');
    rr95_taunt_pad(&pad); clock_ms += 200; rr95_taunt_pad(&pad); CHECK(!rr95_taunt_busy());
    select(row); clock_ms += 10000; rr95_taunt_pad(&pad); rr95_taunt_pad(&pad); clock_ms += 200; rr95_taunt_pad(&pad);
    CHECK(!rr95_taunt_busy());
    select(row); rr95_taunt_focus(false); CHECK(rr95_taunt_busy()); rr95_taunt_focus(true);
    rr95_taunt_pad(&pad); clock_ms += 200; rr95_taunt_pad(&pad); CHECK(!rr95_taunt_busy());

    int (__fastcall *cell)(MenuControl *) = (int (__fastcall *)(MenuControl *))rows[CELL].pCallback;
    cell(&rows[CELL]); CHECK(rr95_taunt_busy());
    CHECK(rr95_taunt_message(&rows[CELL], WM_KEYDOWN, 'G', 0) && rr95_taunt_binding(RR95_TAUNT_KEYBOARD) == 'g');
    g_abControlByVk['H'] = 'h';
    rr95_taunt_pad(&pad); clock_ms += 200; rr95_taunt_pad(&pad); CHECK(!rr95_taunt_busy());
    cell(&rows[CELL]); CHECK(rr95_taunt_message(&rows[CELL], WM_KEYDOWN, 'H', 0) && rr95_taunt_binding(RR95_TAUNT_KEYBOARD) == 'h');
    rr95_taunt_pad(&pad); clock_ms += 200; rr95_taunt_pad(&pad); CHECK(!rr95_taunt_busy());
    CHECK(!strcmp(rr95_taunt_text(rows[CELL].dwCtrlId), ""));
}

static void input_source(void)
{
    rr_input_source_reset();
    RRPadState up = {.connected = true, .id = 3, .type = RR_PAD_TYPE_XBOX};
    rr_input_source_pad(&up);
    up.buttons = 1u << RR_PAD_BACK; rr_input_source_pad(&up); CHECK(rr_input_source_controller());
    RREvent key = {.type = RR_EVENT_KEY_DOWN};
    key.data.key.key = RR_KEY_T;
    rr_input_source_event(&key); CHECK(!rr_input_source_controller());
    up.buttons = 0; rr_input_source_pad(&up);
    up.buttons = 1u << RR_PAD_BACK; rr_input_source_pad(&up); CHECK(rr_input_source_controller());
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "taunt-test.ini";
    remove(path);
    RRSettings *settings = NULL;
    CHECK(rr_settings_open(path, &settings) == RR_OK);
    defaults(settings);
    input_bit();
    gates();
    no_restart();
    nudge();
    remote();
    arm();
    release_walk();
    yell();
    setting_off(settings);
    binding(settings);
    menu();
    input_source();
    rr95_taunt_shutdown();
    CHECK(rr_settings_close(settings) == RR_OK);
    remove(path);
    if (failures) fprintf(stderr, "%d taunt checks failed\n", failures);
    return failures != 0;
}
