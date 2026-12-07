#include "../src/features/ps1_controls.h"
#include "../src/settings/settings_schema.h"
#include "../src/shim/shim.h"
#include "../src/shim/pad_map.h"
#include "../src/features/gamepad_glyphs.h"
#include "../src/compat/race_music_bridge.h"
#include "../src/compat/race_pause_bridge.h"
#include "../src/app/display_strings.h"
#include "RACEINPUT.H"
#include "RACERFLOW.H"
#include "RACERMOUNT.H"
#include "RACERVIS.H"
#include "AISTEER.H"
#include "ANIMCHAN.H"
#include "GAMEEVENT.H"
#include "ATTACKANIM.H"
#include "BIKEIMPACT.H"
#include "SOUND.H"
#include "RACEFADE.H"
#include "MENUINPUT.H"
#define RR95_NATIVE120_STUB_STATE_MACHINE
#include "native_120hz_stubs.h"

#include <stdio.h>
#include "vibration_stubs.h"
#include "rider_aggression_stubs.h"
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x); ++failures; } } while (0)
#define PAD(x) (1u << RR_PAD_##x)
enum { THROTTLE=1, BRAKE=2, LEFT=4, LEAN_LEFT=8, NITRO=16, SWING=32, KICK=64, BACKHAND=128, DISMOUNT=256, RIGHT=512, LEAN_RIGHT=1024 };

ShimState g_shim;
BYTE g_aControlBindings[40], g_bGamePaused, g_bRaceOver, g_bDemoMode;
DWORD g_dwRaceLoopActive, g_dwFrameCounter, g_dwInputMask, g_dwControlBindingCount, g_dwGameMode=1;
int g_nCountdownRemaining, g_nCountdownStart=180;
int g_nJoyThrottleAxis, g_nJoySteerAxis, g_nGameRaceState = 1;
struct Racer *g_pPlayerRacer;
MenuControl g_inputControls[22], *g_pRebindingItem;
HWND g_dwMainWindow;
HFONT g_pFontSmallArial;
static char *locale_strings[600];
char **g_pLocaleStrings = locale_strings;
int g_dwCurrentScreen = 18;
char g_szChatDraftText[60], g_szHudRaceMessage[256];
SoundStreamTable g_SoundEffectTable;
LPDIRECTDRAWPALETTE g_pScreenPalette;
BYTE g_abHalfBrightPalette[1024], g_abFullBrightPalette[1024];
signed char g_bMiniDash;
BYTE g_bSnapshotRequest, g_bSuppressFramesCatchUp;
int g_anRiderAnimMap[ANIMATION_MAP_WORDS];
static int pause_mode, pauses, resumes, releases;
int rr95_race_music_pause(void) { return 0; }
int rr95_race_music_resume(void) { return 0; }
void PauseMidiStream(void) {}
void rr95_race_pause_begin(int choice, const char *format) { (void)choice; (void)format; }
void rr95_race_pause_end(void) {}
int rr95_race_pause_poll(void) { return 0; }
bool rr95_race_pause_legacy_pad(void) { return true; }
bool rr95_race_pause_accelerate_press(uintptr_t key) { (void)key; return false; }
int rr95_race_pause_key(int choice, uintptr_t key) { return choice && key == VK_ESCAPE ? 1 : 2; }
void ResumeMidiStream(void) {}
void PauseAudioStreams(void) { ++pauses; }
void ResumeAudioStreams(void) { ++resumes; }
void __fastcall CaptureJoystick(HWND window, UINT id) { (void)window;(void)id; }
void __fastcall ReleaseJoystick(UINT id) { (void)id; ++releases; }
static RRPadState pad = {.connected=true,.id=1,.type=RR_PAD_TYPE_PS4};
void RenderGameScreen(void)
{
    if (pause_mode==1) PostThreadMessageA(GetCurrentThreadId(),WM_KEYUP,VK_PAUSE,0);
    else {
        uint32_t game,capture;
        pad.buttons=PAD(BACK);
        rr95_ps1_controls_policy(&pad,&game,&capture);
    }
}
static int failures, nitro_attempts, drives[4], drive_count, steer, lean, attacks, attack_backhand, dismounts;
static int hits, random_value=1, handed_over, ai_updates;
static bool playing, busy;
static uint32_t keyboard;
static struct Racer bike, victim;
static struct Rider rider, victim_rider;
static struct RiderStats stats, victim_stats;
static struct RacerSpec spec, victim_spec;
static AnimFrame frames[32][5];
static AnimFrame *sequences[32];
static DWORD flags[] = {1,0x200000}, empty_flags[] = {1,0};

bool shim_joystick_state(RRPadState *out) { *out=pad; return pad.connected; }
void shim_log(const char *format, ...) { (void)format; }
static const RRGamepadBindings *profile;
static RRGamepadPromptPainter prompt_painter;
void rr95_gamepad_glyphs_bindings(const RRGamepadBindings *bindings) { profile = bindings; }
void rr95_gamepad_glyphs_pad_painter(RRGamepadPromptPainter painter) { prompt_painter = painter; }
bool rr95_gamepad_glyphs_busy(void) { return busy; }
static uint8_t badge_codes[32];
static size_t badge_count;
void rr95_gamepad_glyphs_badge(void *dc,uint8_t code,bool key,RRPadType type,RRRect rect,bool selected)
{
    (void)dc;(void)key;(void)type;(void)selected;
    CHECK(rect.x>=0&&rect.x+(int)rect.width<=164&&rect.height>0);
    if (badge_count<sizeof badge_codes) badge_codes[badge_count++]=code;
}
void rr95_gamepad_glyphs_format(uint8_t code,bool key,RRPadType type,char *out,size_t size)
{ (void)key;(void)type; snprintf(out,size,"%u",code); }
struct MenuControl *rr95_display_input_controls(void) { return g_inputControls; }
struct MenuControl *rr95_display_menu_control(void *window) { (void)window; return NULL; }
void rr95_gamepad_glyphs_waiting(void *window,void *dc) { (void)window;(void)dc; }
static int divider_draws, wide_clears;
static RECT divider_rect;
LPDIRECTDRAWSURFACE g_pOverlaySurface;
void rr95_wide_menu_clear(void) { ++wide_clears; }
void __fastcall InvalidateWindowArea(HWND window,LPDIRECTDRAWSURFACE source,const RECT *rect)
{ (void)window; CHECK(source==g_pOverlaySurface&&rect!=NULL); if (rect) divider_rect=*rect; ++divider_draws; }
void __fastcall RefreshDialogFocus(HWND window) { (void)window; }
void __fastcall SetScreenDirty(BYTE value) { (void)value; }
DWORD ReadKeyboardInput(void) { return keyboard; }
char __fastcall ProcessJoystickInput(int control, JOYINFOEX *info) { (void)control;(void)info; return 0; }
void __fastcall ApplyRacerDriveInput(struct Racer *p,int command)
{ (void)p; if (drive_count<4) drives[drive_count++]=command; }
void __fastcall ActivateNitroBoost(struct Racer *p) { (void)p; ++nitro_attempts; }
void __fastcall DeactivateNitroBoost(struct Racer *p) { p->bFlags &= ~0x20; }
void __fastcall ApplyRacerJoystickThrottle(struct Racer *p) { ApplyRacerDriveInput(p,DRIVE_THROTTLE); }
void __fastcall ApplyRacerSteering(struct Racer *p,int direction,int value) { (void)p; steer=direction;lean=value; }
void __fastcall UpdateRacerStateMachine(struct Rider *p) { (void)p; ++ai_updates; }
void __fastcall MarkRacerFinished(struct Rider *p) { (void)p; }
void __fastcall EndRaceWithOutcome(int state,int delay) { (void)state;(void)delay; }
void __fastcall ThrowRiderFromBike(struct Racer *p,const int *r,const int *b,int reason)
{ (void)p;(void)r;(void)b;(void)reason; ++dismounts; }
void __fastcall UpdateRiderPoseAnimation(struct Racer *p) { (void)p; }
char __fastcall IsAttackAnimPlaying(struct Racer *p) { (void)p; return playing; }
struct Entity *__fastcall FindCombatTarget(struct Racer *p) { (void)p; return NULL; }
void __fastcall StartRiderAttack(struct Racer *p,struct Entity *target,BYTE backhand)
{ (void)p;(void)target; ++attacks; attack_backhand=backhand; }
char __fastcall SetRiderAnimNext(AnimChannel *c,char seq) { c->bNextSeq=seq; return 1; }
char __fastcall SetRacerAnimation(AnimChannel *c,signed char seq) { c->bSeq=seq; return 1; }
char __fastcall SetRacerNextAnimation(AnimChannel *c,signed char seq) { c->bNextSeq=seq; return 1; }
void __fastcall QueueAudioEvent(DWORD event,const DWORD *position,const DWORD *velocity)
{ (void)event;(void)position;(void)velocity; }
char __fastcall ValidateCombatHit(struct Entity *a,struct Entity *b,BYTE right,int type)
{ (void)a;(void)b;(void)right;(void)type; return 1; }
char __fastcall IsAttackAnimRightSide(struct Racer *p) { (void)p; return 1; }
char __fastcall IsAttackAnimLeftSide(struct Racer *p) { (void)p; return 0; }
char __fastcall IsAttackAnimBackhandOrKick(struct Racer *p) { (void)p; return 1; }
void __fastcall ApplyAttackHitDamage(struct Racer *a,struct Racer *b) { (void)a;(void)b; ++hits; }
void __fastcall ApplyAttitudeDelta(struct Racer *a,struct Racer *b,int event) { (void)a;(void)b;(void)event; }
void __fastcall PublishWeaponHandover(struct Racer *a,struct Racer *b) { (void)a;(void)b; ++handed_over; }
int GetRandomInt(void) { return random_value; }
BYTE g_abLocalPlayer[32];

void __fastcall HandlePlayerRacerInput(struct Rider *p);
void __fastcall ProcessCombatInteraction(struct Racer *p);

static AnimChannel *channel(void) { return (AnimChannel *)&rider.dwAnimCans; }
static void fixture(void)
{
    memset(&bike,0,sizeof bike); memset(&rider,0,sizeof rider); memset(&stats,0,sizeof stats); memset(&spec,0,sizeof spec);
    memset(&victim,0,sizeof victim); memset(&victim_rider,0,sizeof victim_rider); memset(&victim_stats,0,sizeof victim_stats);
    memset(&victim_spec,0,sizeof victim_spec); memset(frames,0,sizeof frames);
    bike.pRider=&rider; rider.pBike=&bike; rider.pStats=&stats; rider.pSpec=&spec;
    victim.pRider=&victim_rider; victim_rider.pBike=&victim; victim_rider.pStats=&victim_stats; victim_rider.pSpec=&victim_spec;
    bike.nMountState=0; bike.nSpeed=2000; bike.nLeanLimit=victim.nLeanLimit=40000; g_pPlayerRacer=&bike;
    for (int i=0;i<32;++i) {
        sequences[i]=frames[i];
        for (int j=0;j<5;++j) { frames[i][j].bTicks=12;frames[i][j].bTransition=j==1?2:0;frames[i][j].pFlagList=empty_flags; }
    }
    channel()->ppSequences=sequences;channel()->pFrame=frames[2];channel()->bSeq=2;channel()->bNextSeq=0xff;
    channel()->dwDeadline=(DWORD)-1;
    ((AnimChannel *)&victim_rider.dwAnimCans)->pFrame=frames[2];
    ((AnimChannel *)&victim_rider.dwAnimCans)->bSeq=2;
    pad.buttons=0;memset(pad.axes,0,sizeof pad.axes);pad.connected=true;pad.id=1;
    pad.capabilities_known=false;pad.available_buttons=pad.available_axes=0;
    g_dwFrameCounter=100;g_bGamePaused=g_bDemoMode=g_bRaceOver=0;g_nGameRaceState=1;
    g_dwRaceLoopActive=1;keyboard=0;drive_count=attacks=nitro_attempts=dismounts=hits=handed_over=ai_updates=0;
    playing=false;busy=false;rr95_ps1_controls_reset();
}
static void player(uint32_t buttons,unsigned tick)
{
    pad.buttons=buttons;g_dwFrameCounter=tick;drive_count=0;
    g_dwInputMask=PollInput();HandlePlayerRacerInput(&rider);
}

static void mapping(void)
{
    fixture();
    const struct {uint32_t buttons,mask;} rows[] = {
        {PAD(SOUTH),THROTTLE},{PAD(WEST),BRAKE},{PAD(DPAD_LEFT),LEFT},{PAD(DPAD_RIGHT),RIGHT},
        {PAD(LEFT_SHOULDER),LEAN_LEFT},{PAD(RIGHT_SHOULDER),LEAN_RIGHT},
        {PAD(LEFT_SHOULDER)|PAD(RIGHT_SHOULDER),0},
        {PAD(DPAD_DOWN)|PAD(LEFT_SHOULDER)|PAD(RIGHT_SHOULDER),DISMOUNT},
        {PAD(EAST),SWING},{PAD(EAST)|PAD(DPAD_UP),BACKHAND},{PAD(EAST)|PAD(DPAD_DOWN),KICK},
        {PAD(EAST)|PAD(DPAD_UP)|PAD(DPAD_DOWN),KICK},{PAD(DPAD_LEFT)|PAD(DPAD_RIGHT),LEFT}
    };
    for (size_t i=0;i<sizeof rows/sizeof *rows;++i) {pad.buttons=rows[i].buttons;CHECK(rr95_ps1_controls_map(&pad)==rows[i].mask);}
    pad.buttons=PAD(EAST)|PAD(DPAD_UP)|PAD(DPAD_DOWN);pad.axes[RR_PAD_RIGHT_TRIGGER]=32767;
    CHECK(rr95_ps1_controls_map(&pad)==SWING);
    pad.axes[RR_PAD_LEFT_TRIGGER]=32767;CHECK(rr95_ps1_controls_map(&pad)==KICK);
    pad.axes[RR_PAD_LEFT_TRIGGER]=RR_PAD_TRIGGER_PRESSED-1;CHECK(rr95_ps1_controls_map(&pad)==SWING);
    pad.axes[RR_PAD_LEFT_TRIGGER]=RR_PAD_TRIGGER_PRESSED;CHECK(rr95_ps1_controls_map(&pad)==SWING);
    pad.axes[RR_PAD_LEFT_TRIGGER]=RR_PAD_TRIGGER_PRESSED+1;CHECK(rr95_ps1_controls_map(&pad)==KICK);
    pad.connected=false;CHECK(!rr95_ps1_controls_map(&pad));
    fixture();keyboard=BRAKE;player(PAD(SOUTH)|PAD(DPAD_RIGHT),100);
    CHECK(g_dwInputMask==(THROTTLE|RIGHT|BRAKE));CHECK(g_nJoyThrottleAxis==0&&g_nJoySteerAxis==32);
    CHECK(steer==STEER_RIGHT&&lean==0&&drives[drive_count-1]==DRIVE_BRAKE);
    strcpy(g_szChatDraftText,"|");CHECK(PollInput()==(THROTTLE|RIGHT));*g_szChatDraftText=0;
    player(PAD(LEFT_SHOULDER)|PAD(RIGHT_SHOULDER),101);CHECK(lean==0);
}

static void timing(void)
{
    for (unsigned delta=14;delta<=16;++delta) {
        fixture();player(PAD(SOUTH),100);CHECK(!nitro_attempts);
        player(0,101);player(PAD(SOUTH),100+delta);CHECK(nitro_attempts==(delta<15));
        player(PAD(SOUTH),140);CHECK(nitro_attempts==(delta<15));
    }
    fixture();player(PAD(NORTH),100);CHECK(nitro_attempts==1);
    CHECK(drive_count==1&&drives[0]==DRIVE_THROTTLE);
    player(PAD(NORTH),101);CHECK(nitro_attempts==1);
    player(0,102);player(PAD(NORTH)|PAD(WEST),103);CHECK(nitro_attempts==2&&drives[1]==DRIVE_BRAKE);
    fixture();player(PAD(SOUTH)|PAD(NORTH),100);CHECK(nitro_attempts==1);
    player(PAD(NORTH),101);CHECK(nitro_attempts==1);
    fixture();player(PAD(SOUTH),100);player(PAD(SOUTH)|PAD(NORTH),101);CHECK(nitro_attempts==1);
    fixture();player(PAD(SOUTH),100);player(0,101);pad.id=2;player(PAD(SOUTH),102);CHECK(!nitro_attempts);
    fixture();player(PAD(SOUTH),100);rr95_ps1_controls_focus(false);player(0,101);
    rr95_ps1_controls_focus(true);player(PAD(SOUTH),102);CHECK(!nitro_attempts);
    fixture();keyboard=THROTTLE|NITRO;player(0,100);CHECK(nitro_attempts==1);
    fixture();player(PAD(SOUTH),0xfffffff8);player(0,0xfffffff9);player(PAD(SOUTH),2);CHECK(nitro_attempts==1);
}

static void attacks_and_dismount(void)
{
    fixture();rider.nWeapon=2;player(PAD(EAST)|PAD(DPAD_UP),100);
    CHECK(rider.nAttack==2&&attack_backhand==1);
    playing=true;channel()->bSeq=10;channel()->bNextSeq=0xff;
    player(PAD(EAST)|PAD(DPAD_DOWN),101);CHECK(channel()->bNextSeq==10);
    pad.axes[RR_PAD_RIGHT_TRIGGER]=32767;player(0,102);CHECK(channel()->bNextSeq==0xff);
    channel()->bSeq=0x12;player(PAD(EAST),103);CHECK(attack_backhand==1&&attacks==2);
    fixture();playing=true;channel()->bSeq=10;keyboard=SWING;player(0,100);CHECK(channel()->bNextSeq==10);
    for (int speed=999;speed<=1001;++speed) {
        fixture();bike.nSpeed=speed;player(PAD(DPAD_DOWN)|PAD(LEFT_SHOULDER)|PAD(RIGHT_SHOULDER),100);
        CHECK(dismounts==(speed<1000));CHECK(lean==0);
    }
    fixture();bike.nMountState=2;player(PAD(DPAD_DOWN)|PAD(LEFT_SHOULDER)|PAD(RIGHT_SHOULDER),100);CHECK(!dismounts&&ai_updates==1);
    fixture();g_bDemoMode=1;player(PAD(EAST),100);CHECK(!attacks&&ai_updates==1);
    fixture();channel()->bSeq=26;channel()->bFrame=0;channel()->dwDeadline=112;
    TickAnimSequenceState(channel());CHECK(channel()->bFrame==0);
    g_dwFrameCounter=112;TickAnimSequenceState(channel());CHECK(channel()->bFrame==1);
    g_dwFrameCounter=124;TickAnimSequenceState(channel());CHECK(channel()->bSeq==0xff&&channel()->bFrame==0);
    playing=false;player(PAD(EAST)|PAD(DPAD_DOWN),125);CHECK(attacks==1&&rider.nAttack==3);
}

static void walk_after_dismount(void)
{
    fixture();bike.nSpeed=0;
    player(PAD(DPAD_DOWN)|PAD(LEFT_SHOULDER)|PAD(RIGHT_SHOULDER),100);
    CHECK(dismounts==1&&bike.nMountState==BIKE_FALLEN&&g_dwInputMask==DISMOUNT);

    pad.buttons=PAD(DPAD_UP)|PAD(DPAD_LEFT);
    CHECK(PollInput()==(RIDER_WALK_FORWARD|RIDER_WALK_LEFT));
    pad.buttons=PAD(DPAD_DOWN)|PAD(DPAD_RIGHT);
    CHECK(PollInput()==(RIDER_WALK_BACKWARD|RIDER_WALK_RIGHT));
    pad.buttons=0;
    pad.axes[RR_PAD_LEFT_X]=24000;pad.axes[RR_PAD_LEFT_Y]=-24000;
    CHECK(PollInput()==(RIDER_WALK_FORWARD|RIDER_WALK_RIGHT));
    pad.axes[RR_PAD_LEFT_X]=-24000;pad.axes[RR_PAD_LEFT_Y]=24000;
    CHECK(PollInput()==(RIDER_WALK_BACKWARD|RIDER_WALK_LEFT));
    pad.axes[RR_PAD_LEFT_X]=1000;pad.axes[RR_PAD_LEFT_Y]=0;
    CHECK(PollInput()==0);

    keyboard=RIDER_WALK_FORWARD;pad.buttons=PAD(DPAD_RIGHT);
    CHECK(PollInput()==(RIDER_WALK_FORWARD|RIDER_WALK_RIGHT));
    pad.connected=false;CHECK(PollInput()==keyboard);
    pad.connected=true;keyboard=0;bike.nMountState=BIKE_MOUNTED;
    CHECK(PollInput()==RIGHT);
}

static void contact(void)
{
    fixture();spec.pTarget=&victim;channel()->pFrame=frames[26]+1;channel()->pFrame->pFlagList=flags;
    rider.nAttack=3;victim_rider.dwHitGuard=99;
    ProcessCombatInteraction(&bike);
    CHECK(hits==1&&victim.nSpeed==-300&&bike.nSpeed==2300);
    CHECK(victim.nSteerLean==11000&&bike.nSteerLean==-1000);
    ProcessCombatInteraction(&bike);CHECK(hits==1&&victim.nSteerLean==19000&&bike.nSpeed==2300);
    channel()->pFrame=frames[26];ProcessCombatInteraction(&bike);CHECK(victim.nSteerLean==19000);
    fixture();spec.pTarget=&victim;channel()->pFrame->pFlagList=flags;
    victim_rider.nAttack=victim_rider.nWeapon=2;victim_rider.dwWeaponGuard=99;
    random_value=3;playing=true;ProcessCombatInteraction(&bike);
    CHECK(handed_over==1&&rider.nWeapon==2&&victim_rider.nWeapon==0&&rider.dwWeaponGuard==400);
    random_value=1;frames[2][0].pFlagList=empty_flags;
}

static void system_controls(void)
{
    fixture();uint32_t game,capture;
    rr95_ps1_controls_policy(&pad,&game,&capture);CHECK(!game&&!capture);
    pad.buttons=PAD(START);rr95_ps1_controls_policy(&pad,&game,&capture);
    g_bGamePaused=1;rr95_ps1_controls_policy(&pad,&game,&capture);CHECK(!game);
    pad.buttons=0;rr95_ps1_controls_policy(&pad,&game,&capture);
    pad.buttons=PAD(START);rr95_ps1_controls_policy(&pad,&game,&capture);CHECK(game==RR_JOY_BIT(RR_JOY_START));
    pad.buttons=PAD(START)|PAD(BACK);rr95_ps1_controls_policy(&pad,&game,&capture);
    CHECK(rr95_ps1_controls_pause_abort()&&g_bRaceOver&&g_nGameRaceState==5);
    CHECK(!rr95_ps1_controls_pause_abort());
    fixture();rr95_ps1_controls_policy(&pad,&game,&capture);
    pad.buttons=PAD(START)|PAD(BACK);rr95_ps1_controls_policy(&pad,&game,&capture);
    CHECK(rr95_ps1_controls_pause_abort());
    fixture();rr95_ps1_controls_policy(&pad,&game,&capture);
    pad.buttons=PAD(BACK);rr95_ps1_controls_policy(&pad,&game,&capture);
    pad.buttons=0;rr95_ps1_controls_policy(&pad,&game,&capture);
    CHECK(!game&&!rr95_ps1_controls_pause_abort()&&!g_bRaceOver&&g_nGameRaceState==1);
    fixture();g_dwRaceLoopActive=0;rr95_ps1_controls_policy(&pad,&game,&capture);
    CHECK(capture==(RR_JOY_BIT(RR_JOY_A)|RR_JOY_BIT(RR_JOY_B)));
    busy=true;rr95_ps1_controls_policy(&pad,&game,&capture);CHECK(!game&&!capture);busy=false;
}

static int escapes_down, escapes_up;
static RRStatus count_escape(RRPlatform *platform, RRWindow *window, RRKey key, bool down, bool from_pad)
{
    (void)platform; CHECK(window!=NULL&&key==RR_KEY_ESCAPE&&from_pad);
    if (down) ++escapes_down; else ++escapes_up;
    return RR_OK;
}

static void press_in_menu(uint32_t buttons)
{
    uint32_t game,capture;
    pad.buttons=0;rr95_ps1_controls_policy(&pad,&game,&capture);
    pad.buttons=buttons;rr95_ps1_controls_policy(&pad,&game,&capture);
    pad.buttons=0;rr95_ps1_controls_policy(&pad,&game,&capture);
}

static void popup_back(void)
{
    static int window;
    fixture();g_dwRaceLoopActive=0;g_bGamePaused=0;
    g_shim.inject_key=count_escape;g_shim.window=(RRWindow *)&window;
    escapes_down=escapes_up=0;
    press_in_menu(PAD(EAST));CHECK(escapes_down==0&&escapes_up==0);
    press_in_menu(PAD(BACK));CHECK(escapes_down==1&&escapes_up==1);
    g_shim.modal_panel=true;
    press_in_menu(PAD(EAST));CHECK(escapes_down==2&&escapes_up==2);
    press_in_menu(PAD(BACK));CHECK(escapes_down==3&&escapes_up==3);
    press_in_menu(PAD(EAST)|PAD(BACK));CHECK(escapes_down==4&&escapes_up==4);
    press_in_menu(PAD(SOUTH));CHECK(escapes_down==4);
    g_dwRaceLoopActive=1;press_in_menu(PAD(EAST));CHECK(escapes_down==4);g_dwRaceLoopActive=0;
    g_shim.modal_panel=false;
    press_in_menu(PAD(EAST));CHECK(escapes_down==4);
    for (int screen=MENU_SCREEN_CREDITS;screen<=MENU_SCREEN_END_CREDITS;screen+=28) {
        uint32_t game,capture;
        g_dwCurrentScreen=screen;
        pad.buttons=PAD(BACK);rr95_ps1_controls_consume_pad(&pad);
        g_dwCurrentScreen=9;
        rr95_ps1_controls_policy(&pad,&game,&capture);
        CHECK(escapes_down==4&&escapes_up==4);
        pad.buttons=0;rr95_ps1_controls_policy(&pad,&game,&capture);
    }
    press_in_menu(PAD(BACK));CHECK(escapes_down==5&&escapes_up==5);
    g_dwCurrentScreen=MENU_SCREEN_INPUT;
    g_shim.inject_key=NULL;g_shim.window=NULL;
}

static void prompt_dc_state(void)
{
    HDC dc=CreateCompatibleDC(NULL);
    CHECK(dc!=NULL);
    g_pFontSmallArial=CreateFontA(-16,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,ANSI_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,DEFAULT_QUALITY,DEFAULT_PITCH,"Arial");
    SetBkMode(dc,OPAQUE);SetTextColor(dc,RGB(12,34,56));
    HGDIOBJ font=GetCurrentObject(dc,OBJ_FONT);
    for (int row=0;row<9;++row) {
        CHECK(prompt_painter(dc,row,&pad,(RRRect){0,0,164,30}));
        CHECK(GetBkMode(dc)==OPAQUE&&GetTextColor(dc)==RGB(12,34,56));
        CHECK(GetCurrentObject(dc,OBJ_FONT)==font);
    }
    DeleteObject(g_pFontSmallArial);g_pFontSmallArial=NULL;DeleteDC(dc);
}

static void save_failure(RRSettings *settings,const char *path)
{
    uint8_t before[11], after[11], stored_before[11];
    profile->read(before);
    RRSettingsKey *key=NULL;RRSettingType type;size_t size=sizeof stored_before;
    CHECK(rr_settings_open_key(settings,RR_SCHEMA_KEY,false,&key)==RR_OK);
    RRStatus existed=rr_settings_get(key,"RR95ClassicControls",&type,stored_before,&size);
    char backup[1024];
    snprintf(backup,sizeof backup,"%s.ps1-save-%lu",path,(unsigned long)GetCurrentProcessId());
    CHECK(MoveFileA(path,backup));
    CHECK(CreateDirectoryA(path,NULL));
    memcpy(after,before,sizeof after);after[7]=11;
    CHECK(!profile->save(after));CHECK(!profile->defaults());
    profile->read(after);CHECK(!memcmp(before,after,sizeof before));
    CHECK(!rr95_ps1_controls_set(false));
    CHECK(rr95_ps1_controls_enabled()&&profile!=NULL);
    uint8_t value=0;size=1;
    CHECK(rr_settings_get(key,"RR95PS1Controls",&type,&value,&size)==RR_OK&&value==1);
    size=sizeof after;
    CHECK(rr_settings_get(key,"RR95ClassicControls",&type,after,&size)==existed);
    if (existed==RR_OK) CHECK(size==sizeof after&&!memcmp(stored_before,after,size));
    rr_settings_close_key(key);
    CHECK(RemoveDirectoryA(path));CHECK(MoveFileA(backup,path));
}

static void pause_loop(void)
{
    int __cdecl PauseGameLoop(int choice,const char *format,...);
    MSG message;
    while (PeekMessageA(&message,NULL,0,0,PM_REMOVE)) {}
    fixture();g_nCountdownRemaining=1;
    pause_mode=1;pauses=resumes=releases=0;
    CHECK(PauseGameLoop(0,"Paused")==2);
    CHECK(pauses==1&&resumes==1&&releases==1&&!g_bGamePaused);
    fixture();g_nCountdownRemaining=1;
    uint32_t game,capture;
    rr95_ps1_controls_policy(&pad,&game,&capture);
    pause_mode=2;pauses=resumes=releases=0;
    CHECK(PauseGameLoop(0,"Paused")==1);
    CHECK(pauses==1&&!resumes&&releases==1&&!g_bGamePaused&&g_bRaceOver&&g_nGameRaceState==5);
    g_nCountdownRemaining=0;
}

static void editable_profile(RRSettings *settings,const char *path)
{
    static const uint8_t remapped[11]={8,3,0x28,11,1,5,6,4,2,0x26,12};
    CHECK(profile->save(remapped));
    fixture();
    const struct {uint32_t buttons,mask;} actions[]={
        {PAD(NORTH),SWING},{PAD(NORTH)|PAD(DPAD_DOWN),KICK},{PAD(NORTH)|PAD(DPAD_UP),BACKHAND},
        {PAD(LEFT_SHOULDER),SWING},{PAD(RIGHT_SHOULDER),KICK},{PAD(EAST),DISMOUNT},
        {PAD(LEFT_STICK),LEAN_LEFT},{PAD(RIGHT_STICK),LEAN_RIGHT},
        {PAD(DPAD_DOWN)|PAD(LEFT_STICK)|PAD(RIGHT_STICK),DISMOUNT},
        {PAD(DPAD_UP)|PAD(LEFT_STICK)|PAD(RIGHT_STICK),0}
    };
    for (size_t i=0;i<sizeof actions/sizeof *actions;++i) {
        pad.buttons=actions[i].buttons;CHECK(rr95_ps1_controls_map(&pad)==actions[i].mask);
    }
    pad.buttons=PAD(NORTH)|PAD(DPAD_DOWN);
    rr95_ps1_controls_poll(0);CHECK(rr95_ps1_controls_repeat(KICK)&&!rr95_ps1_controls_backhand(KICK));
    pad.buttons=PAD(NORTH);rr95_ps1_controls_poll(0);CHECK(rr95_ps1_controls_backhand(SWING));
    pad.buttons=PAD(LEFT_SHOULDER);rr95_ps1_controls_poll(0);CHECK(!rr95_ps1_controls_repeat(SWING));
    for (unsigned delta=14;delta<=16;++delta) {
        fixture();pad.axes[RR_PAD_RIGHT_TRIGGER]=32767;player(0,100);CHECK(!nitro_attempts&&g_dwInputMask==THROTTLE);
        pad.axes[RR_PAD_RIGHT_TRIGGER]=0;player(0,101);
        pad.axes[RR_PAD_RIGHT_TRIGGER]=32767;player(0,100+delta);CHECK(nitro_attempts==(delta<15));
        player(0,140);CHECK(nitro_attempts==(delta<15));
    }
    fixture();pad.axes[RR_PAD_RIGHT_TRIGGER]=32767;player(0,100);player(PAD(SOUTH),101);CHECK(nitro_attempts==1);
    player(PAD(SOUTH),102);CHECK(nitro_attempts==1);
    fixture();bike.nSpeed=999;player(PAD(EAST),100);CHECK(dismounts==1);
    fixture();bike.nSpeed=1000;player(PAD(DPAD_DOWN)|PAD(LEFT_STICK)|PAD(RIGHT_STICK),100);CHECK(!dismounts);
    fixture();pad.axes[RR_PAD_LEFT_X]=16000;rr95_ps1_controls_poll(0);
    CHECK(rr95_ps1_controls_map(&pad)==RIGHT&&g_nJoySteerAxis>16&&g_nJoySteerAxis<32);
    pad.axes[RR_PAD_LEFT_X]=-16000;rr95_ps1_controls_poll(0);CHECK(g_nJoySteerAxis>0&&g_nJoySteerAxis<16);
    uint8_t read[11];
    CHECK(rr95_ps1_controls_set(false)&&profile==NULL);CHECK(rr95_ps1_controls_set(true));
    profile->read(read);CHECK(!memcmp(read,remapped,sizeof read));
    RRSettings *reloaded=NULL;CHECK(rr_settings_open(path,&reloaded)==RR_OK);
    CHECK(rr95_ps1_controls_startup(reloaded));profile->read(read);CHECK(!memcmp(read,remapped,sizeof read));
    rr95_ps1_controls_shutdown();CHECK(rr_settings_close(reloaded)==RR_OK);
    CHECK(rr95_ps1_controls_startup(settings));
    HDC dc=CreateCompatibleDC(NULL);CHECK(dc!=NULL);
    badge_count=0;CHECK(prompt_painter(dc,4,&pad,(RRRect){0,0,164,30}));
    CHECK(badge_count==2&&badge_codes[0]==8&&badge_codes[1]==1);
    badge_count=0;CHECK(prompt_painter(dc,5,&pad,(RRRect){0,0,164,30}));
    CHECK(badge_count==2&&badge_codes[0]==4&&badge_codes[1]==5);
    badge_count=0;CHECK(prompt_painter(dc,6,&pad,(RRRect){0,0,164,30}));
    CHECK(badge_count==3&&badge_codes[0]==6&&badge_codes[1]==4&&badge_codes[2]==0x23);
    badge_count=0;CHECK(prompt_painter(dc,8,&pad,(RRRect){0,0,164,30}));
    CHECK(badge_count==4&&badge_codes[0]==0x23&&badge_codes[1]==11&&badge_codes[2]==12&&badge_codes[3]==2);
    DeleteDC(dc);
    save_failure(settings,path);
    CHECK(profile->defaults());profile->read(read);
    CHECK(!memcmp(read,(uint8_t[]){1,3,0x28,5,4,8,7,2,0,0x26,6},sizeof read));
}
static void shared_aliases(void)
{
    uint8_t value[11];profile->read(value);
    value[0]=4;value[4]=4;value[5]=value[6]=value[7];
    CHECK(profile->save(value));fixture();
    pad.buttons=PAD(EAST);CHECK(rr95_ps1_controls_map(&pad)==SWING);
    pad.buttons=PAD(EAST)|PAD(DPAD_DOWN);CHECK(rr95_ps1_controls_map(&pad)==KICK);
    pad.buttons=PAD(EAST)|PAD(DPAD_UP);CHECK(rr95_ps1_controls_map(&pad)==BACKHAND);
    player(PAD(NORTH),100);CHECK(!nitro_attempts);
    player(0,101);player(PAD(NORTH),110);CHECK(nitro_attempts==1);
    CHECK(profile->defaults());profile->read(value);
    value[0]=8;value[7]=4;
    CHECK(profile->save(value));fixture();
    pad.axes[RR_PAD_RIGHT_TRIGGER]=32767;player(0,100);
    CHECK(g_dwInputMask==THROTTLE&&!attacks&&!nitro_attempts);
    pad.axes[RR_PAD_RIGHT_TRIGGER]=0;player(PAD(NORTH),101);
    CHECK(g_dwInputMask==SWING&&!nitro_attempts);
    CHECK(profile->defaults());
}
static void fewer_buttons(void)
{
    fixture();pad.capabilities_known=true;
    pad.available_buttons=PAD(SOUTH)|PAD(EAST)|PAD(WEST)|PAD(LEFT_SHOULDER)|PAD(RIGHT_SHOULDER)|
        PAD(DPAD_UP)|PAD(DPAD_DOWN)|PAD(DPAD_LEFT)|PAD(DPAD_RIGHT);
    pad.available_axes=0;
    pad.axes[RR_PAD_LEFT_TRIGGER]=pad.axes[RR_PAD_RIGHT_TRIGGER]=32767;
    pad.buttons=PAD(EAST);CHECK(rr95_ps1_controls_map(&pad)==SWING);
    pad.buttons=PAD(EAST)|PAD(DPAD_DOWN);CHECK(rr95_ps1_controls_map(&pad)==KICK);
    pad.buttons=PAD(EAST)|PAD(DPAD_UP);CHECK(rr95_ps1_controls_map(&pad)==BACKHAND);
    pad.buttons=PAD(DPAD_DOWN)|PAD(LEFT_SHOULDER)|PAD(RIGHT_SHOULDER);CHECK(rr95_ps1_controls_map(&pad)==DISMOUNT);
    player(PAD(SOUTH),100);player(0,101);player(PAD(SOUTH),114);CHECK(nitro_attempts==1);
    player(PAD(SOUTH)|PAD(NORTH),115);CHECK(nitro_attempts==1);
    HDC dc=CreateCompatibleDC(NULL);CHECK(dc!=NULL);
    badge_count=0;CHECK(prompt_painter(dc,4,&pad,(RRRect){0,0,164,30}));CHECK(badge_count==1&&badge_codes[0]==1);
    badge_count=0;CHECK(prompt_painter(dc,5,&pad,(RRRect){0,0,164,30}));CHECK(badge_count==1&&badge_codes[0]==2);
    badge_count=0;CHECK(prompt_painter(dc,6,&pad,(RRRect){0,0,164,30}));CHECK(badge_count==2&&badge_codes[0]==2&&badge_codes[1]==0x23);
    DeleteDC(dc);fixture();
}
static void invalid_profile(RRSettings *settings)
{
    RRSettingsKey *key=NULL;CHECK(rr_settings_open_key(settings,RR_SCHEMA_KEY,true,&key)==RR_OK);
    uint8_t invalid[12]={1,3,0x28,5,4,8,7,2,0,0x26,6,0};
    CHECK(rr_settings_set(key,"RR95ClassicControls",RR_SETTING_BINARY,invalid,sizeof invalid)==RR_OK);
    CHECK(rr95_ps1_controls_startup(settings));uint8_t read[11];profile->read(read);CHECK(read[7]==2&&read[8]==0);
    invalid[7]=0xff;
    CHECK(!profile->save(invalid));
    CHECK(rr_settings_set(key,"RR95ClassicControls",RR_SETTING_BINARY,invalid,11)==RR_OK);
    CHECK(rr95_ps1_controls_startup(settings));profile->read(read);CHECK(read[7]==2&&read[8]==0);
    rr_settings_close_key(key);CHECK(profile->defaults());
}
static void divider(void)
{
    g_inputControls[12]=(MenuControl){.nX=0,.nY=114,.nW=240,.nH=6};
    rr95_ps1_controls_prepare(MENU_SCREEN_INPUT);
    CHECK(g_inputControls[12].nX==260&&g_inputControls[12].nY==390);
    CHECK(strstr(rr95_ps1_controls_text(g_inputControls[12].dwCtrlId),"Classic controls:")!=NULL);
    divider_draws=wide_clears=0;
    rr95_ps1_controls_divider(&g_inputControls[0]);CHECK(!divider_draws);
    rr95_ps1_controls_divider(&g_inputControls[12]);CHECK(divider_draws==1&&wide_clears==1);
    CHECK(divider_rect.left==0&&divider_rect.top==114&&divider_rect.right==240&&divider_rect.bottom==120);
    rr95_ps1_controls_shutdown();
    CHECK(g_inputControls[12].nX==0&&g_inputControls[12].nY==114&&g_inputControls[12].nH==6);
}

int main(int argc,char **argv)
{
    const char *path=argc>1?argv[1]:"ps1-controls-test.ini";
    remove(path);RRSettings *settings=NULL;CHECK(rr_settings_open(path,&settings)==RR_OK);
    CHECK(rr95_ps1_controls_startup(settings)&&!rr95_ps1_controls_enabled());
    CHECK(rr95_ps1_controls_set(true));
    memset(g_aControlBindings,0xa5,sizeof g_aControlBindings);
    save_failure(settings,path);
    mapping();timing();attacks_and_dismount();walk_after_dismount();contact();system_controls();pause_loop();popup_back();
    CHECK(profile!=NULL&&prompt_painter!=NULL);
    prompt_dc_state();
    editable_profile(settings,path);shared_aliases();fewer_buttons();invalid_profile(settings);
    for (size_t i=0;i<sizeof g_aControlBindings;++i) CHECK(g_aControlBindings[i]==0xa5);
    CHECK(rr95_ps1_controls_set(false));fixture();keyboard=SWING;pad.buttons=PAD(SOUTH);
    CHECK(PollInput()==SWING);CHECK(rr95_ps1_controls_repeat(SWING));CHECK(!rr95_ps1_controls_repeat(KICK));
    CHECK(rr95_ps1_controls_backhand(BACKHAND)&&!rr95_ps1_controls_backhand(BACKHAND|KICK));
    CHECK(!rr95_ps1_controls_drive(&bike));
    CHECK(rr95_ps1_controls_startup(settings)&&!rr95_ps1_controls_enabled());
    divider();
    CHECK(rr_settings_close(settings)==RR_OK);remove(path);
    puts("Classic profiles, shared combat, B as back in popups, direct shortcuts, rebound double taps, Down dismount, fewer-button pads, persistence, rollback and divider checked.");
    return failures?1:0;
}
