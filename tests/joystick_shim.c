#include <SDL3/SDL.h>
#include <windows.h>
#include <mmsystem.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "../src/platform/sdl3/platform_sdl3.h"
#include "../src/shim/pad_map.h"
#include "../src/shim/shim.h"

ShimState g_shim;

static int failures;
static int log_lines;
static char last_log[256];

#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                         \
        }                                                                       \
    } while (0)

void shim_log(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(last_log, sizeof last_log, format, args);
    va_end(args);
    ++log_lines;
    fprintf(stderr, "%s\n", last_log);
}

void shim_trace(const char *format, ...)
{
    (void)format;
}

static uint32_t hidden_game_buttons;
static uint32_t capture_buttons = RR_JOY_BIT(RR_JOY_A);
static bool block_capture;

static ShimPadView test_policy(const RRPadState *pad, uint32_t buttons)
{
    (void)pad; (void)buttons;
    ShimPadView view = {~hidden_game_buttons, block_capture ? 0 : capture_buttons};
    return view;
}

static MMRESULT read_pos(JOYINFOEX *info, DWORD flags)
{
    memset(info, 0xcd, sizeof *info);
    info->dwSize = sizeof *info;
    info->dwFlags = flags;
    return joyGetPosEx(0, info);
}

typedef struct Messages {
    int moves, downs, ups;
    WPARAM last_down, last_up, last_move_buttons;
    LPARAM last_move;
} Messages;

static void pad_events(void)
{
    RREvent event;
    bool available=false;
    while (g_shim.platform_api->poll_event(g_shim.platform,&event,&available)==RR_OK&&available)
        if (event.type==RR_EVENT_PAD_INPUT) shim_joystick_event(&event);
}
static void pad_pump(void) { shim_joystick_pump();pad_events(); }

static void pump(Messages *seen, DWORD milliseconds)
{
    memset(seen, 0, sizeof *seen);
    DWORD end = GetTickCount() + milliseconds;
    while ((int)(end - GetTickCount()) > 0) {
        pad_events();
        MSG msg;
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            switch (msg.message) {
            case MM_JOY1MOVE: ++seen->moves; seen->last_move = msg.lParam; seen->last_move_buttons = msg.wParam; break;
            case MM_JOY1BUTTONDOWN: ++seen->downs; seen->last_down = msg.wParam; break;
            case MM_JOY1BUTTONUP: ++seen->ups; seen->last_up = msg.wParam; break;
            default: DispatchMessageA(&msg); break;
            }
        }
        Sleep(5);
    }
}

static void test_without_pad(void)
{
    JOYINFOEX info;
    CHECK(read_pos(&info, JOY_RETURNALL) == JOYERR_UNPLUGGED);
    CHECK(strstr(last_log, "no game controller connected"));
    JOYCAPSA caps;
    CHECK(joyGetDevCapsA(0, &caps, sizeof caps) == JOYERR_NOERROR);
    CHECK(caps.wNumButtons == 12 && caps.wNumAxes == 4);
    CHECK(caps.wCaps == (JOYCAPS_HASZ | JOYCAPS_HASR | JOYCAPS_HASPOV | JOYCAPS_POV4DIR));
    CHECK(caps.wXmax == 65535 && caps.wRmax == 65535 && caps.wXmin == 0);
    CHECK(joyGetDevCapsA(1, &caps, sizeof caps) == JOYERR_PARMS);
    CHECK(joyGetPosEx(1, &info) == JOYERR_PARMS);
    info.dwSize = 8;
    CHECK(joyGetPosEx(0, &info) == MMSYSERR_INVALPARAM);
}

static void test_with_pad(RRPlatform *platform)
{
    JOYINFOEX info;
    CHECK(read_pos(&info, JOY_RETURNALL) == JOYERR_NOERROR);
    CHECK(strstr(last_log, "\"rr95 virtual pad\" connected"));
    RRPadState state;
    CHECK(g_shim.platform_api->pad_state(platform, &state) == RR_OK);
    char *mapping = SDL_GetGamepadMappingForID(state.id);
    printf("Virtual gamepad mapping: %s\n", mapping ? mapping : "missing");
    SDL_free(mapping);
    CHECK(info.dwXpos == 32767 && info.dwYpos == 32767 && info.dwZpos == 32767 && info.dwRpos == 32767);
    CHECK(info.dwButtons == 0 && info.dwButtonNumber == 0 && info.dwPOV == JOY_POVCENTERED);

    rr_platform_sdl3_set_virtual_pad_button(platform, RR_PAD_SOUTH, true);
    rr_platform_sdl3_set_virtual_pad_button(platform, RR_PAD_WEST, true);
    rr_platform_sdl3_set_virtual_pad_axis(platform, RR_PAD_RIGHT_TRIGGER, 32767);
    rr_platform_sdl3_set_virtual_pad_axis(platform, RR_PAD_LEFT_TRIGGER, 3000);
    CHECK(read_pos(&info, JOY_RETURNBUTTONS) == JOYERR_NOERROR);
    CHECK(info.dwButtons == (JOY_BUTTON1 | JOY_BUTTON3 | JOY_BUTTON8) && info.dwButtonNumber == 3);
    CHECK(info.dwXpos == 0xcdcdcdcd);
    hidden_game_buttons = JOY_BUTTON3;
    CHECK(read_pos(&info, JOY_RETURNBUTTONS) == JOYERR_NOERROR);
    CHECK(info.dwButtons == (JOY_BUTTON1 | JOY_BUTTON8));
    hidden_game_buttons = 0;
    rr_platform_sdl3_set_virtual_pad_axis(platform, RR_PAD_LEFT_TRIGGER, 32767);
    CHECK(read_pos(&info, JOY_RETURNBUTTONS) == JOYERR_NOERROR);
    CHECK(info.dwButtons == (JOY_BUTTON1 | JOY_BUTTON3 | JOY_BUTTON7 | JOY_BUTTON8));
    rr_platform_sdl3_set_virtual_pad_button(platform, RR_PAD_SOUTH, false);
    rr_platform_sdl3_set_virtual_pad_button(platform, RR_PAD_WEST, false);
    rr_platform_sdl3_set_virtual_pad_axis(platform, RR_PAD_RIGHT_TRIGGER, 0);
    rr_platform_sdl3_set_virtual_pad_axis(platform, RR_PAD_LEFT_TRIGGER, 0);
    CHECK(read_pos(&info, JOY_RETURNBUTTONS) == JOYERR_NOERROR && info.dwButtons == 0);

    rr_platform_sdl3_set_virtual_pad_axis(platform, RR_PAD_LEFT_X, -32768);
    rr_platform_sdl3_set_virtual_pad_axis(platform, RR_PAD_LEFT_Y, 32767);
    rr_platform_sdl3_set_virtual_pad_axis(platform, RR_PAD_RIGHT_Y, -32768);
    CHECK(read_pos(&info, JOY_RETURNX | JOY_RETURNY | JOY_RETURNR | JOY_USEDEADZONE) == JOYERR_NOERROR);
    CHECK(info.dwXpos == 0 && info.dwYpos == 65535 && info.dwRpos == 0);
    rr_platform_sdl3_set_virtual_pad_axis(platform, RR_PAD_LEFT_X, 5000);
    CHECK(read_pos(&info, JOY_RETURNX | JOY_USEDEADZONE) == JOYERR_NOERROR && info.dwXpos == 32767);
    CHECK(read_pos(&info, JOY_RETURNX) == JOYERR_NOERROR && info.dwXpos == rr_joy_axis(5000, 0));
    rr_platform_sdl3_set_virtual_pad_axis(platform, RR_PAD_LEFT_X, 0);
    rr_platform_sdl3_set_virtual_pad_axis(platform, RR_PAD_LEFT_Y, 0);
    rr_platform_sdl3_set_virtual_pad_axis(platform, RR_PAD_RIGHT_Y, 0);

    rr_platform_sdl3_set_virtual_pad_button(platform, RR_PAD_DPAD_LEFT, true);
    CHECK(read_pos(&info, JOY_RETURNPOV | JOY_RETURNX) == JOYERR_NOERROR);
    CHECK(info.dwPOV == 27000 && info.dwXpos == 32767);
    rr_platform_sdl3_set_virtual_pad_button(platform, RR_PAD_DPAD_LEFT, false);

    rr_platform_sdl3_set_virtual_pad_button(platform, RR_PAD_SOUTH, true);
    rr_platform_sdl3_set_virtual_pad_button(platform, RR_PAD_DPAD_UP, true);
    rr_platform_sdl3_set_virtual_pad_axis(platform, RR_PAD_LEFT_X, -32768);
    rr_platform_sdl3_set_virtual_pad_axis(platform, RR_PAD_RIGHT_TRIGGER, 32767);
    g_shim.pad_blocked = true;
    CHECK(read_pos(&info, JOY_RETURNALL) == JOYERR_NOERROR);
    CHECK(info.dwButtons == 0 && info.dwButtonNumber == 0 && info.dwPOV == JOY_POVCENTERED);
    CHECK(info.dwXpos == 32767 && info.dwYpos == 32767 && info.dwZpos == 32767);
    RRPadState blocked;
    CHECK(shim_joystick_state(&blocked) && blocked.connected && blocked.id == state.id && !blocked.buttons);
    g_shim.pad_blocked = false;
    CHECK(read_pos(&info, JOY_RETURNBUTTONS | JOY_RETURNX | JOY_RETURNPOV) == JOYERR_NOERROR);
    CHECK((info.dwButtons & JOY_BUTTON1) && info.dwXpos == 0 && info.dwPOV == 0);
    rr_platform_sdl3_set_virtual_pad_button(platform, RR_PAD_SOUTH, false);
    rr_platform_sdl3_set_virtual_pad_button(platform, RR_PAD_DPAD_UP, false);
    rr_platform_sdl3_set_virtual_pad_axis(platform, RR_PAD_LEFT_X, 0);
    rr_platform_sdl3_set_virtual_pad_axis(platform, RR_PAD_RIGHT_TRIGGER, 0);
}

static void test_capture(RRPlatform *platform, HWND hwnd)
{
    Messages seen;
    pad_events();
    CHECK(joySetCapture(hwnd, 1, 20, FALSE) == JOYERR_PARMS);
    CHECK(joySetCapture(hwnd, 0, 20, FALSE) == JOYERR_NOERROR);
    pump(&seen, 250);
    CHECK(seen.moves >= 5 && seen.downs == 0 && seen.ups == 0);
    CHECK(LOWORD(seen.last_move) == 32767 && HIWORD(seen.last_move) == 32767);

    rr_platform_sdl3_set_virtual_pad_button(platform, RR_PAD_DPAD_LEFT, true);
    rr_platform_sdl3_set_virtual_pad_button(platform, RR_PAD_SOUTH, true);
    rr_platform_sdl3_set_virtual_pad_button(platform, RR_PAD_EAST, true);
    pump(&seen, 120);
    CHECK(seen.downs == 1 && seen.last_down == (JOY_BUTTON1CHG | JOY_BUTTON1));
    CHECK(LOWORD(seen.last_move) == 0 && HIWORD(seen.last_move) == 32767);
    CHECK(seen.last_move_buttons == JOY_BUTTON1);
    rr_platform_sdl3_set_virtual_pad_button(platform, RR_PAD_SOUTH, false);
    rr_platform_sdl3_set_virtual_pad_button(platform, RR_PAD_EAST, false);
    rr_platform_sdl3_set_virtual_pad_button(platform, RR_PAD_DPAD_LEFT, false);
    rr_platform_sdl3_set_virtual_pad_button(platform, RR_PAD_DPAD_DOWN, true);
    pump(&seen, 120);
    CHECK(seen.ups == 1 && seen.last_up == JOY_BUTTON1CHG && seen.downs == 0);
    CHECK(LOWORD(seen.last_move) == 32767 && HIWORD(seen.last_move) == 65535);
    rr_platform_sdl3_set_virtual_pad_button(platform, RR_PAD_DPAD_DOWN, false);

    CHECK(joySetCapture(hwnd, 0, 20, TRUE) == JOYERR_NOERROR);
    pump(&seen, 200);
    CHECK(seen.moves == 1);

    CHECK(rr_platform_sdl3_detach_virtual_pad(platform) == RR_OK);
    CHECK(joySetCapture(hwnd, 0, 20, FALSE) == JOYERR_NOERROR);
    pump(&seen, 150);
    CHECK(seen.moves == 0);
    CHECK(strstr(last_log, "disconnected"));
    JOYINFOEX info;
    CHECK(read_pos(&info, JOY_RETURNALL) == JOYERR_UNPLUGGED);

    CHECK(rr_platform_sdl3_attach_virtual_pad(platform) == RR_OK);
    CHECK(read_pos(&info, JOY_RETURNALL) == JOYERR_NOERROR);
    pump(&seen, 250);
    CHECK(seen.moves >= 3);
    CHECK(strstr(last_log, "connected") && !strstr(last_log, "disconnected"));
    CHECK(read_pos(&info, JOY_RETURNALL) == JOYERR_NOERROR);

    CHECK(joyReleaseCapture(0) == JOYERR_NOERROR);
    pump(&seen, 120);
    CHECK(seen.moves == 0);
}

static void test_immediate_capture(RRPlatform *platform, HWND hwnd)
{
    Messages seen;
    CHECK(joySetCapture(hwnd,0,1000,TRUE)==JOYERR_NOERROR);
    pad_pump();pump(&seen,1);CHECK(seen.moves==1);
    for (int i=0;i<6;++i) {
        CHECK(rr_platform_sdl3_set_virtual_pad_button(platform,RR_PAD_DPAD_DOWN,true)==RR_OK);
        pad_pump();
        CHECK(rr_platform_sdl3_set_virtual_pad_button(platform,RR_PAD_DPAD_DOWN,false)==RR_OK);
        pad_pump();
    }
    pump(&seen,1);CHECK(seen.moves==12&&HIWORD(seen.last_move)==32767);
    for (int i=0;i<6;++i) {
        CHECK(rr_platform_sdl3_set_virtual_pad_button(platform,RR_PAD_DPAD_DOWN,true)==RR_OK);
        CHECK(rr_platform_sdl3_set_virtual_pad_button(platform,RR_PAD_DPAD_DOWN,false)==RR_OK);
    }
    pad_pump();pump(&seen,1);CHECK(seen.moves==12&&HIWORD(seen.last_move)==32767);
    g_shim.set_pad_button=rr_platform_sdl3_set_virtual_pad_button;
    g_shim.set_pad_axis=rr_platform_sdl3_set_virtual_pad_axis;
    g_shim.config.pad_press_count=2;
    for (int i=0;i<2;++i) g_shim.config.pad_presses[i]=(ShimPadPress){.index=RR_PAD_DPAD_DOWN};
    pad_pump();pump(&seen,1);CHECK(seen.moves==4);
    for (int i=0;i<2;++i) CHECK(g_shim.config.pad_presses[i].sent&&g_shim.config.pad_presses[i].released);
    g_shim.config.pad_press_count=0;g_shim.set_pad_button=NULL;g_shim.set_pad_axis=NULL;
    CHECK(rr_platform_sdl3_set_virtual_pad_button(platform,RR_PAD_DPAD_LEFT,true)==RR_OK);
    pad_pump();pump(&seen,1);CHECK(seen.moves==1&&LOWORD(seen.last_move)==0);
    CHECK(rr_platform_sdl3_set_virtual_pad_button(platform,RR_PAD_DPAD_LEFT,false)==RR_OK);
    CHECK(rr_platform_sdl3_set_virtual_pad_button(platform,RR_PAD_DPAD_RIGHT,true)==RR_OK);
    pad_pump();pump(&seen,1);CHECK(seen.moves==2&&LOWORD(seen.last_move)==65535);
    CHECK(rr_platform_sdl3_set_virtual_pad_button(platform,RR_PAD_DPAD_RIGHT,false)==RR_OK);
    pad_pump();pump(&seen,1);CHECK(seen.moves==1);
    CHECK(rr_platform_sdl3_set_virtual_pad_axis(platform,RR_PAD_LEFT_X,-32768)==RR_OK);
    CHECK(rr_platform_sdl3_set_virtual_pad_axis(platform,RR_PAD_LEFT_X,32767)==RR_OK);
    pad_pump();pump(&seen,1);CHECK(seen.moves==2&&LOWORD(seen.last_move)==65535);
    CHECK(rr_platform_sdl3_set_virtual_pad_axis(platform,RR_PAD_LEFT_X,0)==RR_OK);
    pad_pump();pump(&seen,1);CHECK(seen.moves==1&&LOWORD(seen.last_move)==32767);
    CHECK(joySetCapture(hwnd,0,10,FALSE)==JOYERR_NOERROR);
    pad_pump();pump(&seen,30);
    CHECK(rr_platform_sdl3_set_virtual_pad_button(platform,RR_PAD_SOUTH,true)==RR_OK);
    pad_pump();pad_pump();pump(&seen,30);CHECK(seen.downs==1&&!seen.ups);
    CHECK(rr_platform_sdl3_set_virtual_pad_button(platform,RR_PAD_SOUTH,false)==RR_OK);
    pad_pump();pad_pump();pump(&seen,30);CHECK(seen.ups==1&&!seen.downs);
    block_capture=true;
    CHECK(rr_platform_sdl3_set_virtual_pad_button(platform,RR_PAD_DPAD_UP,true)==RR_OK);
    pad_pump();pump(&seen,30);CHECK(!seen.moves&&!seen.downs&&!seen.ups);
    CHECK(rr_platform_sdl3_set_virtual_pad_button(platform,RR_PAD_DPAD_UP,false)==RR_OK);
    pad_pump();pump(&seen,30);CHECK(!seen.moves);
    block_capture=false;
    CHECK(joyReleaseCapture(0)==JOYERR_NOERROR);
    pad_pump();pump(&seen,15);CHECK(!seen.moves&&!seen.downs&&!seen.ups);
    const RRPlatformApi *original=g_shim.platform_api;
    RRPlatformApi polling=*original;polling.pad_input_events=false;g_shim.platform_api=&polling;
    CHECK(joySetCapture(hwnd,0,1000,TRUE)==JOYERR_NOERROR);
    pad_pump();pump(&seen,1);CHECK(seen.moves==1);
    CHECK(rr_platform_sdl3_set_virtual_pad_button(platform,RR_PAD_DPAD_UP,true)==RR_OK);
    pad_pump();pump(&seen,1);CHECK(seen.moves==1&&HIWORD(seen.last_move)==0);
    CHECK(rr_platform_sdl3_set_virtual_pad_button(platform,RR_PAD_DPAD_UP,false)==RR_OK);
    pad_pump();pump(&seen,1);CHECK(seen.moves==1&&HIWORD(seen.last_move)==32767);
    CHECK(joyReleaseCapture(0)==JOYERR_NOERROR);g_shim.platform_api=original;
}

static void test_capture_handoff(RRPlatform *platform, HWND hwnd)
{
    const RRPlatformApi *original = g_shim.platform_api;
    RRPlatformApi polling = *original;
    polling.pad_input_events = false;
    Messages seen;
    for (int events = 0; events < 2; ++events) {
        g_shim.platform_api = events ? original : &polling;
        for (int classic = 0; classic < 2; ++classic) {
            capture_buttons = RR_JOY_BIT(RR_JOY_A) | (classic ? RR_JOY_BIT(RR_JOY_B) : 0);
            for (int button = RR_PAD_SOUTH; button <= (classic ? RR_PAD_EAST : RR_PAD_SOUTH); ++button) {
                CHECK(joySetCapture(hwnd, 0, 1000, TRUE) == JOYERR_NOERROR);
                block_capture = true;
                pad_pump(); pump(&seen, 10);
                CHECK(!seen.moves && !seen.downs && !seen.ups);
                CHECK(rr_platform_sdl3_set_virtual_pad_button(platform, (RRPadButton)button, true) == RR_OK);
                pad_pump(); pump(&seen, 10);
                CHECK(!seen.moves && !seen.downs && !seen.ups);

                block_capture = false;
                pad_pump(); pump(&seen, 10);
                CHECK(!seen.downs && !seen.ups && !seen.last_move_buttons);
                pad_pump(); pump(&seen, 10);
                CHECK(!seen.downs && !seen.ups);
                CHECK(rr_platform_sdl3_set_virtual_pad_button(platform, (RRPadButton)button, false) == RR_OK);
                pad_pump(); pump(&seen, 10);
                CHECK(!seen.downs && !seen.ups);

                CHECK(rr_platform_sdl3_set_virtual_pad_button(platform, (RRPadButton)button, true) == RR_OK);
                pad_pump(); pump(&seen, 10);
                CHECK(seen.downs == 1 && !seen.ups);
                CHECK(rr_platform_sdl3_set_virtual_pad_button(platform, (RRPadButton)button, false) == RR_OK);
                pad_pump(); pump(&seen, 10);
                CHECK(seen.ups == 1 && !seen.downs);
                CHECK(joyReleaseCapture(0) == JOYERR_NOERROR);
            }
        }
    }
    capture_buttons = RR_JOY_BIT(RR_JOY_A);
    g_shim.platform_api = original;
}

static void test_controller_types(RRPlatform *platform)
{
    static const struct { const char *mapping; RRPadType type; } types[] = {
        {"xboxone", RR_PAD_TYPE_XBOX}, {"ps4", RR_PAD_TYPE_PS4},
        {"ps5", RR_PAD_TYPE_PS5}, {"standard", RR_PAD_TYPE_UNKNOWN}
    };
    for (size_t i = 0; i < sizeof types / sizeof *types; ++i) {
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_MISC1;
        desc.vendor_id = 0x9999;
        desc.product_id = (Uint16)(0x100 + i);
        desc.name = "controller metadata fixture";
        SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
        CHECK(id != 0);
        SDL_Joystick *joystick = SDL_OpenJoystick(id);
        CHECK(joystick != NULL);
        if (!joystick) continue;
        char guid[33], mapping[512];
        SDL_GUIDToString(SDL_GetJoystickGUID(joystick), guid, sizeof guid);
        snprintf(mapping, sizeof mapping,
                 "%s,controller metadata fixture,a:b0,b:b1,x:b2,y:b3,back:b4,guide:b5,start:b6,"
                 "leftstick:b7,rightstick:b8,leftshoulder:b9,rightshoulder:b10,dpup:b11,dpdown:b12,"
                 "dpleft:b13,dpright:b14,leftx:a0,lefty:a1,rightx:a2,righty:a3,lefttrigger:a4,righttrigger:a5,type:%s,",
                 guid, types[i].mapping);
        CHECK(SDL_SetGamepadMapping(id, mapping));
        CHECK(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768));
        CHECK(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768));
        SDL_UpdateJoysticks();
        RRPadState state;
        CHECK(g_shim.platform_api->pad_state(platform, &state) == RR_OK);
        CHECK(state.connected && state.id == id && state.type == types[i].type);
        CHECK(state.capabilities_known && state.available_buttons == (1u << RR_PAD_BUTTON_COUNT) - 1);
        CHECK(state.available_axes == (1u << RR_PAD_AXIS_COUNT) - 1);
        CHECK(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767));
        CHECK(SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_SOUTH, true));
        SDL_UpdateJoysticks();
        CHECK(g_shim.platform_api->pad_state(platform, &state) == RR_OK);
        CHECK(state.buttons & (1u << RR_PAD_SOUTH));
        CHECK(state.axes[RR_PAD_RIGHT_TRIGGER] == 32767 && state.axes[RR_PAD_LEFT_TRIGGER] == 0);
        JOYINFOEX info;
        CHECK(read_pos(&info, JOY_RETURNALL) == JOYERR_NOERROR);
        CHECK(info.dwButtons == (JOY_BUTTON1 | JOY_BUTTON8));
        SDL_CloseJoystick(joystick);
        CHECK(SDL_DetachVirtualJoystick(id));
        SDL_UpdateJoysticks();
        CHECK(read_pos(&info, JOY_RETURNALL) == JOYERR_UNPLUGGED);
    }
}

static void test_fewer_buttons(RRPlatform *platform)
{
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.nbuttons = 5;
    desc.nhats = 1;
    desc.vendor_id = 0x9999;
    desc.product_id = 0x200;
    desc.name = "five-button controller";
    SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    CHECK(id != 0);
    SDL_Joystick *joystick = SDL_OpenJoystick(id);
    CHECK(joystick != NULL);
    if (!joystick) return;
    char guid[33], mapping[512];
    SDL_GUIDToString(SDL_GetJoystickGUID(joystick),guid,sizeof guid);
    snprintf(mapping,sizeof mapping,"%s,five-button controller,a:b0,b:b1,x:b2,leftshoulder:b3,rightshoulder:b4,"
        "dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,type:standard,",guid);
    CHECK(SDL_SetGamepadMapping(id,mapping));
    SDL_UpdateJoysticks();
    RRPadState state;
    CHECK(g_shim.platform_api->pad_state(platform,&state)==RR_OK);
    uint32_t buttons=(1u<<RR_PAD_SOUTH)|(1u<<RR_PAD_EAST)|(1u<<RR_PAD_WEST)|
        (1u<<RR_PAD_LEFT_SHOULDER)|(1u<<RR_PAD_RIGHT_SHOULDER)|(1u<<RR_PAD_DPAD_UP)|
        (1u<<RR_PAD_DPAD_DOWN)|(1u<<RR_PAD_DPAD_LEFT)|(1u<<RR_PAD_DPAD_RIGHT);
    CHECK(state.connected&&state.capabilities_known&&state.available_buttons==buttons&&!state.available_axes);
    CHECK(SDL_SetJoystickVirtualButton(joystick,1,true));
    CHECK(SDL_SetJoystickVirtualHat(joystick,0,SDL_HAT_DOWN));
    SDL_UpdateJoysticks();
    CHECK(g_shim.platform_api->pad_state(platform,&state)==RR_OK);
    CHECK(state.buttons==((1u<<RR_PAD_EAST)|(1u<<RR_PAD_DPAD_DOWN)));
    SDL_CloseJoystick(joystick);CHECK(SDL_DetachVirtualJoystick(id));SDL_UpdateJoysticks();
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_DIRECTINPUT, "0");
    SDL_SetHint(SDL_HINT_XINPUT_ENABLED, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_WGI, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_GAMEINPUT, "0");
    const RRPlatformApi *api = rr_platform_sdl3();
    RRPlatform *platform = NULL;
    RRPlatformDesc desc = {""};
    if (api->initialize(&desc, &platform) != RR_OK) {
        fprintf(stderr, "offscreen SDL3 platform failed to start\n");
        return 1;
    }
    g_shim.platform_api = api;
    g_shim.platform = platform;
    g_shim.main_thread = GetCurrentThreadId();
    g_shim.pad_hook = test_policy;

    test_without_pad();
    CHECK(rr_platform_sdl3_attach_virtual_pad(platform) == RR_OK);
    test_with_pad(platform);

    HWND hwnd = CreateWindowExA(0, "STATIC", "joystick", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
    CHECK(hwnd != NULL);
    if (hwnd) {
        test_capture(platform, hwnd);
        test_immediate_capture(platform, hwnd);
        test_capture_handoff(platform, hwnd);
        DestroyWindow(hwnd);
    }
    rr_platform_sdl3_detach_virtual_pad(platform);
    test_controller_types(platform);
    test_fewer_buttons(platform);
    api->shutdown(platform);
    if (failures) {
        fprintf(stderr, "%d joystick check(s) failed\n", failures);
        return 1;
    }
    printf("WINMM joystick on SDL3: unplugged, caps, axes, buttons, POV, capture messages and hot-plug "
           "passed (%d log lines).\n", log_lines);
    return 0;
}
