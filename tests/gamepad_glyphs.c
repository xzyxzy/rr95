#include "../src/features/gamepad_glyphs.h"
#include "../src/features/cd_player_logic.h"
#include "../src/features/sharp_text.h"
#include "../src/settings/feature_flags.h"
#include "../src/settings/settings_schema.h"
#include "../src/shim/shim.h"
#include "../src/shim/pad_map.h"
#include "INPUT.H"
#include "MENUINPUT.H"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

ShimState g_shim;
BYTE g_aControlBindings[40], g_abControlByVk[256], g_aKeyboardDefaultBindings[RR_CONTROL_BYTES];
MenuControl g_inputControls[CONTROL_CONFIG_COUNT], *g_pFocusedDialogItem;
HWND g_hReturnDownButton, g_hSpaceDownButton, g_hEscapeDownButton;
int g_dwCurrentScreen = MENU_SCREEN_INPUT;
static int failures, detects, image_count, waiting_count;
static uint64_t clock_ms;
static BYTE keys[256];
static RRPadState pad = {.connected=true,.type=RR_PAD_TYPE_PS5,.id=7,.name="DualSense"};
static MenuControl original[CONTROL_CONFIG_COUNT];
static SDL_Surface *expected_prompt;
static int expected_left, expected_top, expected_width, expected_height;

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x); ++failures; } } while (0)
void shim_log(const char *format, ...) { (void)format; }
void __fastcall RefreshDialogFocus(HWND window) { (void)window; }
void __fastcall SetScreenDirty(BYTE flags) { (void)flags; }
void DetectJoystick(void) { ++detects; }
struct MenuControl *rr95_display_input_controls(void) { return g_inputControls; }
struct MenuControl *rr95_display_menu_control(void *window)
{
    for (int i=0; window && i<CONTROL_CONFIG_COUNT; ++i) if (g_inputControls[i].hWnd==window) return &g_inputControls[i];
    return NULL;
}
static BOOL WINAPI shim_GetWindowRect(HWND window, RECT *rect)
{
    MenuControl *c=rr95_display_menu_control(window);
    if (!c || !rect) return FALSE;
    *rect=(RECT){c->nX,c->nY,c->nX+c->nW,c->nY+c->nH}; return TRUE;
}
static BOOL WINAPI shim_GetKeyboardState(BYTE *out) { memcpy(out,keys,sizeof keys); return TRUE; }
SHIM_IMPORT(GetKeyboardState,4);
SHIM_IMPORT(GetWindowRect,8);
static uint64_t ticks(RRPlatform *platform) { (void)platform; return clock_ms; }
static const char *asset_root(const RRPlatform *platform) { (void)platform; return RR95_TEST_ASSET_ROOT; }
static const RRPlatformApi api={.ticks_ms=ticks,.executable_directory=asset_root};
void rr95_sharp_text_glyph(void *dc, const RRRect *rect, uint32_t glyph, uint32_t color, RRMenuGlyphPainter painter)
{
    (void)dc; (void)glyph; (void)color;
    CHECK(painter && rect->x==264 && rect->width==352 && rect->height==28);
    ++waiting_count;
}
void rr95_sharp_text_image(void *dc, const RRRect *rect, const uint32_t *pixels, uint32_t width, uint32_t height)
{
    (void)dc;
    CHECK(pixels && width && height && rect->width && rect->height);
    CHECK(rect->x>=260 && rect->x+(int)rect->width<=620 && rect->y>=120 && rect->y+(int)rect->height<=390);
    if (expected_prompt) {
        CHECK(width==(uint32_t)expected_width && height==(uint32_t)expected_height);
        if (pixels && width==(uint32_t)expected_width && height==(uint32_t)expected_height)
            for (uint32_t y=0; y<height; ++y) {
                const uint8_t *row=(const uint8_t *)expected_prompt->pixels+(expected_top+(int)y)*expected_prompt->pitch;
                CHECK(!memcmp(pixels+y*width,row+expected_left*4,width*4));
            }
    }
    ++image_count;
}
static void layout(void)
{
    for (int i=0; i<CONTROL_CONFIG_COUNT; ++i) {
        MenuControl *c=&g_inputControls[i]; *c=(MenuControl){0}; c->hWnd=(HWND)(uintptr_t)(i+1);
        c->nW=240; c->nH=30; c->nY=120+i*30;
        c->dwCtrlId=i<9 ? 256+i : i==9 ? 382 : i==10 ? 383 : i==11 ? 86 : 0;
        c->bEnabled=i<12;
        if (i>=13) { c->nX=260; c->nY=120+(i-13)*30; c->nW=360; c->dwCtrlId=160+i-13; c->dwFlags=0x10000; }
    }
    memcpy(original,g_inputControls,sizeof original);
}
static void defaults(void)
{
    static const uint8_t key_defaults[]={0x94,0x96,0x93,0x84,'n',0x85,13,32,'d',0x95,0x81};
    for (int i=0; i<RR_CONTROL_SLOTS; ++i) {
        g_aControlBindings[i*2]=rr_pad_default_joystick[i]; g_aControlBindings[i*2+1]=key_defaults[i];
        g_aKeyboardDefaultBindings[i*2+1]=key_defaults[i];
    }
    memset(g_aControlBindings+RR_CONTROL_BYTES,0xa5,sizeof g_aControlBindings-RR_CONTROL_BYTES);
}
static void tick(unsigned ms) { clock_ms+=ms; rr95_gamepad_glyphs_pad(&pad); }
static void release(void)
{
    for (int i=0; i<256; ++i) if (keys[i]&0x80) rr95_gamepad_glyphs_message(g_pFocusedDialogItem,WM_KEYUP,(uintptr_t)i,0);
    memset(keys,0,sizeof keys); pad.buttons=0; memset(pad.axes,0,sizeof pad.axes); tick(1); tick(101);
}
static void begin(int row, bool keyboard_opener)
{
    g_pFocusedDialogItem=&g_inputControls[row];
    if (keyboard_opener) keys[VK_RETURN]=0x80;
    else pad.buttons=1u<<RR_PAD_SOUTH;
    tick(0);
    CHECK(rr95_gamepad_glyphs_begin(g_pFocusedDialogItem)); CHECK(rr95_gamepad_glyphs_busy());
}
static void key(unsigned vk)
{
    keys[vk]=0x80; CHECK(rr95_gamepad_glyphs_message(g_pFocusedDialogItem,WM_KEYDOWN,vk,0));
}
static void stored(RRSettings *settings, const uint8_t *expected)
{
    RRSettingsKey *handle=NULL; uint8_t value[RR_CONTROL_BYTES]; size_t size=sizeof value; RRSettingType type;
    CHECK(rr_settings_open_key(settings,RR_SCHEMA_KEY,false,&handle)==RR_OK);
    CHECK(rr_settings_get(handle,"Controls",&type,value,&size)==RR_OK);
    CHECK(size==sizeof value && type==RR_SETTING_BINARY && !memcmp(value,expected,size)); rr_settings_close_key(handle);
}
static void check_prompt(uint8_t code, RRPadType type, const char *name)
{
    char path[1024]; snprintf(path,sizeof path,"%srr95data/UI/GLYPHS/%s",RR95_TEST_ASSET_ROOT,name);
    SDL_Surface *loaded=SDL_LoadPNG(path); CHECK(loaded!=NULL);
    if (!loaded) return;
    expected_prompt=SDL_ConvertSurface(loaded,SDL_PIXELFORMAT_ARGB8888); SDL_DestroySurface(loaded);
    CHECK(expected_prompt!=NULL); if (!expected_prompt) return;
    expected_left=expected_prompt->w; expected_top=expected_prompt->h;
    int right=0, bottom=0;
    for (int y=0; y<expected_prompt->h; ++y) {
        const uint32_t *row=(const uint32_t *)((const uint8_t *)expected_prompt->pixels+y*expected_prompt->pitch);
        for (int x=0; x<expected_prompt->w; ++x) if (row[x]>>24) {
            if (x<expected_left) expected_left=x;
            if (y<expected_top) expected_top=y;
            if (x+1>right) right=x+1;
            if (y+1>bottom) bottom=y+1;
        }
    }
    expected_width=right-expected_left; expected_height=bottom-expected_top;
    CHECK(expected_width>0 && expected_height>0);
    int before=image_count;
    if (expected_width>0 && expected_height>0) {
        CHECK(rr95_gamepad_glyphs_width(code,false,type,28)==(expected_width*28+expected_height/2)/expected_height);
        rr95_gamepad_glyphs_badge((void *)1,code,false,type,(RRRect){400,120,160,28},false);
        CHECK(image_count==before+1);
        const uint32_t *pixels=NULL; uint32_t width=0, height=0;
        CHECK(rr95_gamepad_glyphs_pixels(code,false,type,&pixels,&width,&height));
        CHECK(pixels && width==(uint32_t)expected_width && height==(uint32_t)expected_height);
        if (pixels && width==(uint32_t)expected_width && height==(uint32_t)expected_height)
            for (uint32_t y=0; y<height; ++y) {
                const uint8_t *row=(const uint8_t *)expected_prompt->pixels+(expected_top+(int)y)*expected_prompt->pitch;
                CHECK(!memcmp(pixels+y*width,row+expected_left*4,width*4));
            }
    }
    SDL_DestroySurface(expected_prompt); expected_prompt=NULL;
}
static void check_cd_bindings(RRSettingsKey *handle, uint8_t key_code, uint8_t standard, uint8_t classic)
{
    uint8_t expected[] = {key_code, standard, classic}, value[sizeof expected];
    size_t size = sizeof value;
    RRSettingType type;
    CHECK(rr_settings_get(handle,"RR95MusicControls",&type,value,&size)==RR_OK &&
          type==RR_SETTING_BINARY && size==sizeof value && !memcmp(value,expected,sizeof value));
    for (unsigned i=0; i<sizeof expected; ++i) CHECK(rr95_cd_binding(i)==expected[i]);
}
static void test_cd_keyboard(RRSettings *settings, const char *path)
{
    RRSettingsKey *handle=NULL;
    CHECK(rr_settings_open_key(settings,RR_SCHEMA_KEY,true,&handle)==RR_OK);
    CHECK(rr95_cd_load_bindings(handle)==RR_OK);
    check_cd_bindings(handle,0x86,RR_JOY_START,RR_JOY_START);

    uint8_t legacy[]={0,RR_JOY_X,RR_JOY_RIGHT_STICK};
    CHECK(rr_settings_set(handle,"RR95MusicControls",RR_SETTING_BINARY,legacy,sizeof legacy)==RR_OK);
    CHECK(rr95_cd_load_bindings(handle)==RR_OK);
    check_cd_bindings(handle,0x86,RR_JOY_X,RR_JOY_RIGHT_STICK);

    /* Even choosing J for the CD button while J is Dismount saves a literal J. */
    begin(8,true); key('J'); release();
    CHECK(rr95_cd_save_binding(settings,RR95_CD_KEYBOARD,'j')==RR_OK);
    begin(8,true); key('A'); release();
    CHECK(g_aControlBindings[8*2+1]=='a');
    begin(8,true); key('D'); release();
    CHECK(g_aControlBindings[8*2+1]=='d');
    CHECK(rr95_gamepad_glyphs_defaults(&g_inputControls[10])); release();
    check_cd_bindings(handle,'j',RR_JOY_X,RR_JOY_RIGHT_STICK);

    RRSettings *reopened=NULL;
    RRSettingsKey *saved=NULL;
    CHECK(rr_settings_open(path,&reopened)==RR_OK && rr_settings_open_key(reopened,RR_SCHEMA_KEY,false,&saved)==RR_OK);
    CHECK(rr95_cd_load_bindings(saved)==RR_OK);
    check_cd_bindings(saved,'j',RR_JOY_X,RR_JOY_RIGHT_STICK);
    rr_settings_close_key(saved); rr_settings_discard(reopened);

    CHECK(rr95_gamepad_glyphs_defaults(&g_inputControls[9])); release();
    check_cd_bindings(handle,0x86,RR_JOY_X,RR_JOY_RIGHT_STICK);
    rr_settings_close_key(handle);
}
static void test_prompt_families(void)
{
    static const struct { RRPadType type; const char *folder, *prefix; } families[]={
        {RR_PAD_TYPE_PS5,"ps5","PS5"}, {RR_PAD_TYPE_PS4,"ps4","PS4"},
        {RR_PAD_TYPE_XBOX,"xbox","XboxSeriesX"}, {RR_PAD_TYPE_PS5,"ps5","PS5"},
        {RR_PAD_TYPE_PS3,"ps4","PS4"}, {RR_PAD_TYPE_UNKNOWN,"xbox","XboxSeriesX"}
    };
    static const struct { uint8_t code; const char *ps, *xbox; } prompts[]={
        {1,"Cross","A"}, {2,"Circle","B"}, {3,"Square","X"}, {4,"Triangle","Y"},
        {5,"L1","LB"}, {6,"R1","RB"}, {7,"L2","LT"}, {8,"R2","RT"},
        {9,"Share","View"}, {10,"Options","Menu"},
        {11,"Left_Stick_Click","Left_Stick_Click"}, {12,"Right_Stick_Click","Right_Stick_Click"},
        {0x21,"Dpad_Up","Dpad_Up"}, {0x22,"Dpad_Right","Dpad_Right"},
        {0x23,"Dpad_Down","Dpad_Down"}, {0x24,"Dpad_Left","Dpad_Left"},
        {0x25,"Left_Stick","Left_Stick"}, {0x26,"Left_Stick","Left_Stick"},
        {0x27,"Left_Stick","Left_Stick"}, {0x28,"Left_Stick","Left_Stick"},
        {0x29,"Right_Stick","Right_Stick"}, {0x2a,"Right_Stick","Right_Stick"}, {0x30,"Dpad","Dpad"}
    };
    RRPadState previous=pad;
    for (size_t i=0; i<sizeof families/sizeof *families; ++i) {
        pad.type=families[i].type; tick(0);
        for (size_t j=0; j<sizeof prompts/sizeof *prompts; ++j) {
            bool ps=pad.type>=RR_PAD_TYPE_PS3 && pad.type<=RR_PAD_TYPE_PS5;
            char name[96]; snprintf(name,sizeof name,"%s/%s_%s.png",families[i].folder,families[i].prefix,
                                   ps ? prompts[j].ps : prompts[j].xbox);
            check_prompt(prompts[j].code,pad.type,name);
        }
    }
    CHECK(RR95_GAMEPAD_GLYPH_DPAD==0x30);
    const uint32_t *none=NULL;
    CHECK(!rr95_gamepad_glyphs_pixels(0,false,RR_PAD_TYPE_XBOX,&none,NULL,NULL) && !none);
    char name[64];
    rr95_gamepad_glyphs_format(RR_JOY_BACK,false,RR_PAD_TYPE_PS5,name,sizeof name); CHECK(!strcmp(name,"Create"));
    rr95_gamepad_glyphs_format(RR_JOY_BACK,false,RR_PAD_TYPE_PS4,name,sizeof name); CHECK(!strcmp(name,"Share"));
    rr95_gamepad_glyphs_format(RR_JOY_BACK,false,RR_PAD_TYPE_XBOX,name,sizeof name); CHECK(!strcmp(name,"View"));
    rr95_gamepad_glyphs_format(RR_JOY_START,false,RR_PAD_TYPE_PS5,name,sizeof name); CHECK(!strcmp(name,"Options"));
    rr95_gamepad_glyphs_format(RR_JOY_A,false,RR_PAD_TYPE_PS5,name,sizeof name); CHECK(!strcmp(name,"Cross"));
    pad=previous; tick(0);
}
static void test_layout(void)
{
    CHECK(!memcmp(original,g_inputControls,13*sizeof *original));
    for (int i=13; i<CONTROL_CONFIG_COUNT; ++i) {
        CHECK(g_inputControls[i].nX==original[i].nX && g_inputControls[i].nY==original[i].nY);
        CHECK(g_inputControls[i].nW==original[i].nW && g_inputControls[i].nH==original[i].nH);
        CHECK(g_inputControls[i].dwFlags==CONTROL_NO_FOCUS && g_inputControls[i].bEnabled);
    }
    HDC dc=CreateCompatibleDC(NULL); CHECK(dc!=NULL); image_count=waiting_count=0;
    for (int i=13; i<CONTROL_CONFIG_COUNT; ++i) CHECK(rr95_gamepad_glyphs_draw(g_inputControls[i].hWnd,dc,0xffffff));
    CHECK(image_count==22 && waiting_count==0);
    CHECK(!rr95_gamepad_glyphs_draw(g_inputControls[0].hWnd,dc,0xffffff));
    begin(0,true);
    image_count=waiting_count=0; CHECK(rr95_gamepad_glyphs_draw(g_inputControls[13].hWnd,dc,0xffffff));
    CHECK(image_count==2 && waiting_count==2);
    key(VK_ESCAPE); release(); DeleteDC(dc);
}
static void test_any_device(RRSettings *settings)
{
    uint8_t before[40]; memcpy(before,g_aControlBindings,sizeof before);
    begin(0,false); key('Z');
    CHECK(g_aControlBindings[1]=='z' && g_aControlBindings[0]==before[0]);
    CHECK(!memcmp(before+2,g_aControlBindings+2,sizeof before-2));
    release(); stored(settings,g_aControlBindings);
    memcpy(before,g_aControlBindings,sizeof before);
    begin(1,true); key(VK_RETURN); tick(1);
    CHECK(!memcmp(before,g_aControlBindings,sizeof before));
    pad.buttons=1u<<RR_PAD_LEFT_STICK; tick(1);
    CHECK(g_aControlBindings[2]==11 && g_aControlBindings[3]==before[3]);
    release(); stored(settings,g_aControlBindings);
    begin(4,true); release(); memcpy(before,g_aControlBindings,sizeof before);
    pad.axes[RR_PAD_RIGHT_TRIGGER]=32767; tick(1);
    CHECK(g_aControlBindings[8]==8 && g_aControlBindings[0]==0);
    CHECK(g_aControlBindings[1]==before[1] && g_aControlBindings[9]==before[9]); release();
    begin(6,true); release(); pad.buttons=1u<<RR_PAD_EAST; tick(1);
    CHECK(g_aControlBindings[12]==2); release();
    begin(3,false); key('Q');
    CHECK(rr95_gamepad_glyphs_busy()); release(); key('P');
    CHECK(g_aControlBindings[7]=='q' && g_aControlBindings[21]=='p' && g_aControlBindings[6]==5 && g_aControlBindings[20]==6); release();
    begin(2,true); pad.axes[RR_PAD_LEFT_X]=32767; tick(1);
    CHECK(g_aControlBindings[4]==0x28 && g_aControlBindings[18]==0x26); release();
    begin(2,false); pad.buttons|=1u<<RR_PAD_DPAD_UP; tick(1);
    CHECK(g_aControlBindings[4]==0x28 && g_aControlBindings[18]==0x26); release();
    stored(settings,g_aControlBindings);
}
static void test_aliases(void)
{
    defaults(); RRJoyReading reading, original_reading;
    pad.buttons=1u<<RR_PAD_DPAD_LEFT; rr_joy_from_pad(&pad,true,&reading); rr95_gamepad_glyphs_read(&pad,&reading);
    CHECK(reading.x==0);
    pad.buttons=(1u<<RR_PAD_DPAD_RIGHT)|(1u<<RR_PAD_DPAD_UP); rr_joy_from_pad(&pad,true,&reading); rr95_gamepad_glyphs_read(&pad,&reading);
    CHECK(reading.x==RR_JOY_AXIS_MAX && reading.pov==0);
    pad.buttons=0; pad.axes[RR_PAD_LEFT_X]=16000; rr_joy_from_pad(&pad,true,&reading); original_reading=reading; rr95_gamepad_glyphs_read(&pad,&reading);
    CHECK(reading.x==original_reading.x);
    g_aControlBindings[4]=0x24; g_aControlBindings[18]=0x22;
    rr_joy_from_pad(&pad,true,&reading); rr95_gamepad_glyphs_read(&pad,&reading); CHECK(reading.pov==9000);
    pad.axes[RR_PAD_LEFT_X]=-16000; rr_joy_from_pad(&pad,true,&reading); rr95_gamepad_glyphs_read(&pad,&reading); CHECK(reading.pov==27000);
    pad.axes[RR_PAD_LEFT_X]=0; pad.buttons=1u<<RR_PAD_DPAD_LEFT; rr_joy_from_pad(&pad,true,&reading); original_reading=reading;
    rr95_gamepad_glyphs_allow_pad_bindings(false); rr95_gamepad_glyphs_read(&pad,&reading); CHECK(reading.x==original_reading.x);
    rr95_gamepad_glyphs_allow_pad_bindings(true); release(); defaults();
}
static void test_cancel_and_fixed(void)
{
    uint8_t before[40]; memcpy(before,g_aControlBindings,sizeof before);
    begin(0,true); key(VK_ESCAPE); release(); CHECK(!rr95_gamepad_glyphs_busy() && !memcmp(before,g_aControlBindings,sizeof before));
    begin(0,false); rr95_gamepad_glyphs_focus(false); rr95_gamepad_glyphs_focus(true); release();
    CHECK(!rr95_gamepad_glyphs_busy() && !memcmp(before,g_aControlBindings,sizeof before));
    begin(0,true); release(); tick(10001); release(); CHECK(!rr95_gamepad_glyphs_busy() && !memcmp(before,g_aControlBindings,sizeof before));
    rr95_gamepad_glyphs_allow_pad_bindings(false); begin(0,false); release(); pad.buttons=1u<<RR_PAD_WEST; tick(1);
    CHECK(!memcmp(before,g_aControlBindings,sizeof before)); key('Z'); release();
    CHECK(g_aControlBindings[1]=='z' && g_aControlBindings[0]==before[0]);
    memcpy(before,g_aControlBindings,sizeof before); CHECK(rr95_gamepad_glyphs_defaults(&g_inputControls[10])); CHECK(!memcmp(before,g_aControlBindings,sizeof before));
    rr95_gamepad_glyphs_allow_pad_bindings(true);
}
static void test_defaults(RRSettings *settings)
{
    defaults(); uint8_t before[40]; memcpy(before,g_aControlBindings,sizeof before);
    CHECK(rr95_gamepad_glyphs_defaults(&g_inputControls[9])); release();
    for (int i=0; i<11; ++i) CHECK(g_aControlBindings[i*2]==before[i*2] && g_aControlBindings[i*2+1]==g_aKeyboardDefaultBindings[i*2+1]);
    for (int i=0; i<11; ++i) g_aControlBindings[i*2]=(uint8_t)(i+1);
    memcpy(before,g_aControlBindings,sizeof before); CHECK(rr95_gamepad_glyphs_defaults(&g_inputControls[10])); release();
    for (int i=0; i<11; ++i) CHECK(g_aControlBindings[i*2]==rr_pad_default_joystick[i] && g_aControlBindings[i*2+1]==before[i*2+1]);
    CHECK(!memcmp(before+RR_CONTROL_BYTES,g_aControlBindings+RR_CONTROL_BYTES,sizeof before-RR_CONTROL_BYTES)); stored(settings,g_aControlBindings);
}
static void test_save_failure(RRSettings *settings, const char *path)
{
    char backup[1024]; snprintf(backup,sizeof backup,"%s.saved",path); remove(backup);
    begin(8,true); key('A'); release();
    uint8_t standard=rr95_cd_binding(RR95_CD_STANDARD), classic=rr95_cd_binding(RR95_CD_CLASSIC);
    CHECK(rr95_cd_save_binding(settings,RR95_CD_KEYBOARD,'j')==RR_OK);
    CHECK(MoveFileA(path,backup)); CHECK(CreateDirectoryA(path,NULL)); uint8_t before[40]; memcpy(before,g_aControlBindings,sizeof before);
    begin(0,false); key('Z'); release(); CHECK(!memcmp(before,g_aControlBindings,sizeof before)); stored(settings,before);
    CHECK(rr95_gamepad_glyphs_defaults(&g_inputControls[9])); release();
    CHECK(!memcmp(before,g_aControlBindings,sizeof before)); stored(settings,before);
    RRSettingsKey *handle=NULL;
    CHECK(rr_settings_open_key(settings,RR_SCHEMA_KEY,false,&handle)==RR_OK);
    check_cd_bindings(handle,'j',standard,classic); rr_settings_close_key(handle);
    CHECK(RemoveDirectoryA(path)); CHECK(MoveFileA(backup,path));
}
static uint8_t classic[RR_CONTROL_SLOTS];
static const uint8_t classic_defaults[RR_CONTROL_SLOTS]={1,3,0x28,5,4,8,7,2,0,0x26,6};
static int classic_saves;
static bool classic_save_fails;
static void classic_read(uint8_t *out) { memcpy(out,classic,sizeof classic); }
static bool classic_save(const uint8_t *value)
{
    if (classic_save_fails) return false;
    memcpy(classic,value,sizeof classic);++classic_saves;return true;
}
static bool classic_reset(void) { return classic_save(classic_defaults); }
static const RRGamepadBindings classic_profile={classic_read,classic_save,classic_reset};
static void test_classic_profile(void)
{
    uint8_t before[40];memcpy(before,g_aControlBindings,sizeof before);
    memcpy(classic,classic_defaults,sizeof classic);rr95_gamepad_glyphs_bindings(&classic_profile);
    begin(7,false);key('Q');release();
    CHECK(g_aControlBindings[15]=='q'&&classic[7]==2);
    for (int i=0;i<RR_CONTROL_SLOTS;++i) CHECK(g_aControlBindings[i*2]==before[i*2]);
    memcpy(before,g_aControlBindings,sizeof before);
    begin(7,true);pad.buttons=1u<<RR_PAD_WEST;tick(1);release();
    CHECK(classic[7]==3&&classic[5]==8&&classic[6]==7&&!memcmp(before,g_aControlBindings,sizeof before));
    begin(0,false);pad.axes[RR_PAD_RIGHT_TRIGGER]=32767;tick(1);release();CHECK(classic[0]==8);
    begin(5,true);pad.buttons=1u<<RR_PAD_EAST;tick(1);release();
    begin(6,true);pad.buttons=1u<<RR_PAD_EAST;tick(1);release();
    CHECK(classic[5]==2&&classic[6]==2&&classic[7]==3);
    begin(8,false);pad.buttons|=1u<<RR_PAD_RIGHT_STICK;tick(1);release();CHECK(classic[8]==12);
    begin(2,true);pad.buttons=1u<<RR_PAD_DPAD_RIGHT;tick(1);release();CHECK(classic[2]==0x28&&classic[9]==0x26);
    classic_save_fails=true;begin(7,true);pad.buttons=1u<<RR_PAD_NORTH;tick(1);release();
    CHECK(classic[7]==3&&!memcmp(before,g_aControlBindings,sizeof before));
    CHECK(rr95_gamepad_glyphs_defaults(&g_inputControls[10]));release();CHECK(classic[7]==3);
    classic_save_fails=false;CHECK(rr95_gamepad_glyphs_defaults(&g_inputControls[10]));release();
    CHECK(!memcmp(classic,classic_defaults,sizeof classic)&&!memcmp(before,g_aControlBindings,sizeof before));
    rr95_gamepad_glyphs_bindings(NULL);CHECK(classic_saves==7);
}
static void test_classic_capabilities(void)
{
    rr95_gamepad_glyphs_bindings(&classic_profile);
    begin(7,false);pad.buttons|=1u<<RR_PAD_NORTH;tick(1);release();CHECK(classic[7]==4);
    pad.capabilities_known=true;pad.available_buttons=1u<<RR_PAD_SOUTH;pad.available_axes=0;
    begin(0,true);pad.axes[RR_PAD_RIGHT_TRIGGER]=32767;tick(1);CHECK(classic[0]==1);
    key('Z');release();pad.capabilities_known=false;pad.available_buttons=pad.available_axes=0;
    CHECK(g_aControlBindings[1]=='z');
    rr95_gamepad_glyphs_bindings(NULL);
}

int main(int argc, char **argv)
{
    const char *path=argc>1 ? argv[1] : "gamepad-glyphs-test.ini"; remove(path);
    for (int i='A'; i<='Z'; ++i) g_abControlByVk[i]=(BYTE)(i-'A'+'a');
    g_abControlByVk[VK_RETURN]=13; g_shim.platform_api=&api; g_shim.platform=(RRPlatform *)1;
    RRSettings *settings=NULL; CHECK(rr_settings_open(path,&settings)==RR_OK); layout(); defaults();
    rr95_gamepad_glyphs_startup(settings); rr95_gamepad_glyphs_prepare(MENU_SCREEN_INPUT); rr95_gamepad_glyphs_pad(&pad);
    test_cd_keyboard(settings,path); test_prompt_families(); test_layout(); test_any_device(settings); test_aliases(); test_cancel_and_fixed(); test_defaults(settings); test_save_failure(settings,path); test_classic_profile();
    test_classic_capabilities();
    uint8_t saved[RR_CONTROL_BYTES]; memcpy(saved,g_aControlBindings,sizeof saved); rr95_gamepad_glyphs_shutdown(); CHECK(rr_settings_close(settings)==RR_OK);
    CHECK(rr_settings_open(path,&settings)==RR_OK); stored(settings,saved); CHECK(rr_settings_close(settings)==RR_OK); remove(path);
    CHECK(detects>=5);
    puts("Original left menu, supplied PNGs, shared waiting bars, cross-device rebinding, steering aliases and rollback checked.");
    return failures ? 1 : 0;
}
