#include "gamepad_glyphs.h"
#include "cd_player_logic.h"
#include "sharp_text.h"
#include "feature_files.h"
#include "../settings/settings_schema.h"
#include "../shim/shim.h"
#include "../shim/pad_map.h"
#include "../compat/display_menu_bridge.h"
#include "INPUT.H"
#include "MENUINPUT.H"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern BYTE g_abControlByVk[256], g_aKeyboardDefaultBindings[RR_CONTROL_BYTES];
extern HWND g_hReturnDownButton, g_hSpaceDownButton, g_hEscapeDownButton;
void __fastcall SetScreenDirty(BYTE flags);
void DetectJoystick(void);

enum { BINDING_BASE = 13, KEY_COLUMN = 1, PAD_COLUMN = 0, RELEASE_MS = 100, TIMEOUT_MS = 10000 };
enum { IDLE, CAPTURE, DRAIN };
enum { DPAD_PROMPT = RR95_GAMEPAD_GLYPH_DPAD, IMAGE_HEIGHT = 28 };
static RRSettings *store;
static bool configured, focused = true, neutral_seen, pad_bindings_allowed = true;
static MenuControl original_bindings[CONTROL_LABEL_COUNT];
static RRPadState current_pad, ignored_pad;
static BYTE ignored_keys[256];
static int phase, active_row = -1, capture_column = -1, stage;
static uint32_t capture_id;
static uint64_t started, neutral_since;
static uint8_t pending[RR_CONTROL_BYTES];
static bool touched[RR_CONTROL_SLOTS];

typedef struct PromptImage {
    char name[96];
    uint32_t *pixels;
    uint32_t width, height;
    struct PromptImage *next;
} PromptImage;
static PromptImage *prompts;
static size_t prompt_bytes;
static RRGamepadPromptPainter pad_painter;
static const RRGamepadBindings *pad_bindings;
static void configure_bindings(bool use_capture);
void rr95_gamepad_glyphs_pad_painter(RRGamepadPromptPainter painter) { pad_painter = painter; }

static bool active(void) { return g_dwCurrentScreen == MENU_SCREEN_INPUT; }
bool rr95_gamepad_glyphs_busy(void) { return active() && phase != IDLE; }
static uint64_t now_ms(void)
{
    return g_shim.platform && g_shim.platform_api ? g_shim.platform_api->ticks_ms(g_shim.platform) : GetTickCount64();
}
static void redraw(void)
{
    if (active()) { RefreshDialogFocus(NULL); SetScreenDirty(2); }
}
static int control_row(const MenuControl *control)
{
    if (!control) return -1;
    if (control->dwCtrlId >= 256 && control->dwCtrlId < 265) return (int)control->dwCtrlId - 256;
    if (control->dwCtrlId >= 160 && control->dwCtrlId < 169) return (int)control->dwCtrlId - 160;
    return -1;
}
static bool paired(void) { return active_row == 2 || active_row == 3; }
static void drain(const char *reason)
{
    if (reason) shim_log("input: %s",reason);
    phase = DRAIN;
    neutral_seen = false;
    g_hReturnDownButton = g_hSpaceDownButton = g_hEscapeDownButton = NULL;
    redraw();
}
static bool save(const uint8_t bindings[RR_CONTROL_BYTES], bool reset_cd_key)
{
    RRSettingsKey *key = NULL;
    if (!store || rr_settings_open_key(store,RR_SCHEMA_KEY,true,&key) != RR_OK) return false;
    size_t size = 0;
    RRSettingType type = RR_SETTING_BINARY;
    RRStatus old = rr_settings_get(key,"Controls",&type,NULL,&size);
    uint8_t *previous = old == RR_OK ? malloc(size ? size : 1) : NULL;
    if ((old != RR_OK && old != RR_ERROR_NOT_FOUND) ||
        (old == RR_OK && (!previous || rr_settings_get(key,"Controls",&type,previous,&size) != RR_OK))) {
        free(previous); rr_settings_close_key(key); return false;
    }
    RRStatus result = rr_settings_set(key,"Controls",RR_SETTING_BINARY,bindings,RR_CONTROL_BYTES);
    /* Keyboard Defaults saves the staged riding controls and the CD key in one flush. */
    if (result == RR_OK)
        result = reset_cd_key ? rr95_cd_save_binding(store, RR95_CD_KEYBOARD, RR95_CD_DEFAULT_KEY) : rr_settings_flush(store);
    if (result != RR_OK) {
        if (old == RR_OK) rr_settings_set(key,"Controls",type,previous,size);
        else rr_settings_delete_value(key,"Controls");
    }
    free(previous);
    rr_settings_close_key(key);
    if (result != RR_OK) return false;
    memcpy(g_aControlBindings,bindings,RR_CONTROL_BYTES);
    DetectJoystick();
    shim_log("input: saved keyboard and gamepad bindings");
    return true;
}
static void snapshot(void)
{
    memcpy(pending,g_aControlBindings,sizeof pending);
    if (pad_bindings) {
        uint8_t controls[RR_CONTROL_SLOTS];
        pad_bindings->read(controls);
        for (int i = 0; i < RR_CONTROL_SLOTS; ++i) pending[i * 2] = controls[i];
    }
}
static bool save_capture(bool reset_cd_key)
{
    if (capture_column == PAD_COLUMN && pad_bindings) {
        uint8_t controls[RR_CONTROL_SLOTS];
        for (int i = 0; i < RR_CONTROL_SLOTS; ++i) controls[i] = pending[i * 2];
        return pad_bindings->save(controls);
    }
    uint8_t controls[RR_CONTROL_BYTES];
    memcpy(controls,g_aControlBindings,sizeof controls);
    for (int i = 0; i < RR_CONTROL_SLOTS; ++i) controls[i * 2 + capture_column] = pending[i * 2 + capture_column];
    return save(controls, reset_cd_key);
}
static void accept_binding(void)
{
    if (capture_column != PAD_COLUMN || !pad_bindings)
        for (int i = 0; i < RR_CONTROL_SLOTS; ++i) if (touched[i]) {
            uint8_t code = pending[i * 2 + capture_column];
            for (int j = 0; code && j < RR_CONTROL_SLOTS; ++j)
                if (!touched[j] && pending[j * 2 + capture_column] == code) pending[j * 2 + capture_column] = 0;
        }
    drain(save_capture(false) ? NULL : "saving failed, previous bindings kept");
}
static uint8_t opposite(uint8_t code, bool keyboard)
{
    if (keyboard) return code == 0x93 ? 0x95 : code == 0x95 ? 0x93 : 0;
    switch (code) {
    case 0x21: return 0x23; case 0x22: return 0x24; case 0x23: return 0x21; case 0x24: return 0x22;
    case 0x25: return 0x27; case 0x26: return 0x28; case 0x27: return 0x25; case 0x28: return 0x26;
    case 0x29: return 0x2a; case 0x2a: return 0x29; default: return 0;
    }
}
static void ignore_held_inputs(void)
{
    ignored_pad = current_pad;
    if (!GetKeyboardState(ignored_keys)) memset(ignored_keys,0,sizeof ignored_keys);
}
static void propose(uint8_t code, int half)
{
    if (half == PAD_COLUMN && !pad_bindings_allowed) return;
    if (capture_column != half) {
        stage = 0; capture_column = half; capture_id = current_pad.id;
        snapshot();
    }
    if (active_row == 2 && half == PAD_COLUMN && code >= 0x21 && code <= 0x28) {
        pending[2 * 2] = 0x28; pending[9 * 2] = 0x26;
        accept_binding();
        return;
    }
    int slot = active_row + (stage ? 7 : 0);
    if (stage && code == pending[active_row * 2 + capture_column]) return;
    pending[slot * 2 + capture_column] = code;
    if (paired() && !stage) {
        uint8_t other = opposite(code,capture_column == KEY_COLUMN);
        pending[(active_row + 7) * 2 + capture_column] = other;
        if (!other) { stage = 1; ignore_held_inputs(); redraw(); return; }
    }
    accept_binding();
}
int rr95_gamepad_glyphs_begin(MenuControl *control)
{
    int row = control_row(control);
    if (!active() || row < 0) return 0;
    if (phase != IDLE) return 1;
    active_row = row; capture_column = -1; capture_id = current_pad.id;
    started = now_ms(); stage = 0; neutral_seen = false;
    snapshot();
    memset(touched,0,sizeof touched);
    touched[row] = true;
    if (paired()) touched[row + 7] = true;
    phase = CAPTURE;
    ignore_held_inputs();
    if (rr95_display_input_controls()[row].hWnd) RefreshDialogFocus(rr95_display_input_controls()[row].hWnd);
    shim_log("input: capture row %d, listening to keyboard and gamepad",row);
    redraw();
    return 1;
}
static int __fastcall capture_cell(MenuControl *control) { rr95_gamepad_glyphs_begin(control); return 0; }
int rr95_gamepad_glyphs_defaults(MenuControl *control)
{
    if (!active() || !control || (control->dwCtrlId != 382 && control->dwCtrlId != 383)) return 0;
    if (phase != IDLE || (control->dwCtrlId == 383 && !pad_bindings_allowed)) return 1;
    capture_column = control->dwCtrlId == 382 ? KEY_COLUMN : PAD_COLUMN;
    active_row = 0;
    if (capture_column == PAD_COLUMN && pad_bindings) {
        drain(pad_bindings->defaults() ? NULL : "saving defaults failed, previous bindings kept");
        return 1;
    }
    snapshot();
    for (int i = 0; i < RR_CONTROL_SLOTS; ++i)
        pending[i * 2 + capture_column] = capture_column == KEY_COLUMN ? g_aKeyboardDefaultBindings[i * 2 + 1] : rr_pad_default_joystick[i];
    drain(save_capture(capture_column == KEY_COLUMN) ? NULL : "saving defaults failed, previous bindings kept");
    return 1;
}
void rr95_gamepad_glyphs_startup(RRSettings *settings)
{
    store = settings; phase = IDLE; active_row = -1; focused = true;
    memset(&current_pad,0,sizeof current_pad);
}
static void configure_bindings(bool use_capture)
{
    if (!use_capture) {
        if (configured) for (int i = 0; i < CONTROL_LABEL_COUNT; ++i) {
            MenuControl *binding = &rr95_display_input_controls()[BINDING_BASE + i], placed = *binding;
            *binding = original_bindings[i];
            binding->hWnd = placed.hWnd; binding->nY = placed.nY; binding->nH = placed.nH;
        }
        configured = false;
        return;
    }
    if (!configured) { memcpy(original_bindings,rr95_display_input_controls() + BINDING_BASE,sizeof original_bindings); configured = true; }
    for (int i = 0; i < CONTROL_LABEL_COUNT; ++i) {
        MenuControl *binding = &rr95_display_input_controls()[BINDING_BASE + i];
        binding->dwFlags = CONTROL_NO_FOCUS; binding->bEnabled = true; binding->pCallback = (void *)capture_cell;
    }
}
void rr95_gamepad_glyphs_prepare(int screen)
{
    phase = IDLE; active_row = -1;
    if (screen == MENU_SCREEN_INPUT) configure_bindings(true);
}
void rr95_gamepad_glyphs_bindings(const RRGamepadBindings *bindings)
{
    if (phase != IDLE) drain("capture cancelled on layout change");
    pad_bindings = bindings;
    if (g_dwCurrentScreen == MENU_SCREEN_INPUT) configure_bindings(true);
}
void rr95_gamepad_glyphs_shutdown(void)
{
    pad_bindings = NULL; pad_painter = NULL;
    rr95_gamepad_glyphs_prepare(0); configure_bindings(false); store = NULL;
    while (prompts) { PromptImage *next = prompts->next; free(prompts->pixels); free(prompts); prompts = next; }
    prompt_bytes = 0;
}
void rr95_gamepad_glyphs_allow_pad_bindings(bool allow)
{
    pad_bindings_allowed = allow;
    if (!allow && phase == CAPTURE && capture_column == PAD_COLUMN) {
        capture_column = -1; stage = 0; snapshot(); redraw();
    }
}
static bool turn_pair(void)
{
    uint8_t left = g_aControlBindings[2 * 2], right = g_aControlBindings[9 * 2];
    return ((left == 0x28 || left == 0x24) && (right == 0x26 || right == 0x22)) ||
           ((left == 0x26 || left == 0x22) && (right == 0x28 || right == 0x24));
}
void rr95_gamepad_glyphs_read(const RRPadState *pad, struct RRJoyReading *reading)
{
    if (pad_bindings || !pad_bindings_allowed || !pad->connected || !turn_pair()) return;
    bool left = (pad->buttons & (1u << RR_PAD_DPAD_LEFT)) != 0;
    bool right = (pad->buttons & (1u << RR_PAD_DPAD_RIGHT)) != 0;
    if (left) reading->x = 0;
    else if (right) reading->x = RR_JOY_AXIS_MAX;
    bool pov_turn = (g_aControlBindings[2 * 2] >= 0x21 && g_aControlBindings[2 * 2] <= 0x24) ||
                    (g_aControlBindings[9 * 2] >= 0x21 && g_aControlBindings[9 * 2] <= 0x24);
    if (pov_turn) {
        if (left || reading->x < 0x6fff) reading->pov = 27000;
        else if (right || reading->x > 0x8fff) reading->pov = 9000;
    }
}
static uint8_t pad_code(const RRPadState *pad)
{
    uint32_t buttons = rr_joy_buttons(pad);
    if (buttons && !(buttons & (buttons - 1)))
        for (int i = 0; i < RR_JOY_BUTTON_COUNT; ++i) if (buttons & (1u << i)) return (uint8_t)(i + 1);
    if (buttons) return 0;
    uint32_t pov = rr_joy_pov(pad);
    if (pov != RR_JOY_POV_CENTERED) return (uint8_t)(0x21 + pov / 9000);
    RRJoyReading reading;
    rr_joy_from_pad(pad,true,&reading);
    if (reading.x < 15000) return 0x28;
    if (reading.x > 45000) return 0x26;
    if (reading.y < 15000) return 0x25;
    if (reading.y > 45000) return 0x27;
    if (reading.r < 15000) return 0x2a;
    if (reading.r > 45000) return 0x29;
    return 0;
}
static bool neutral(const RRPadState *pad)
{
    BYTE keys[256];
    if (!GetKeyboardState(keys)) return false;
    for (int i = 0; i < 256; ++i) if (keys[i] & 0x80) return false;
    if (rr_joy_buttons(pad) || rr_joy_pov(pad) != RR_JOY_POV_CENTERED) return false;
    for (int i = 0; pad->connected && i < 4; ++i)
        if (pad->axes[i] < -RR_PAD_RIGHT_DEADZONE || pad->axes[i] > RR_PAD_RIGHT_DEADZONE) return false;
    return true;
}
static RRPadState available_pad(const RRPadState *pad)
{
    RRPadState available = *pad;
    ignored_pad.buttons &= pad->buttons;
    available.buttons &= ~ignored_pad.buttons;
    for (int i = 0; i < RR_PAD_AXIS_COUNT; ++i) {
        int limit = i >= RR_PAD_LEFT_TRIGGER ? RR_PAD_TRIGGER_PRESSED : RR_PAD_RIGHT_DEADZONE;
        int value = pad->axes[i];
        if ((value >= -limit && value <= limit) ||
            (ignored_pad.axes[i] > 0 && value < 0) || (ignored_pad.axes[i] < 0 && value > 0)) ignored_pad.axes[i] = 0;
        if (ignored_pad.axes[i]) available.axes[i] = 0;
    }
    if (available.capabilities_known) {
        available.buttons &= available.available_buttons;
        for (int i = 0; i < RR_PAD_AXIS_COUNT; ++i)
            if (!(available.available_axes & (1u << i))) available.axes[i] = 0;
    }
    return available;
}
void rr95_gamepad_glyphs_pad(const RRPadState *pad)
{
    bool changed = current_pad.id != pad->id || current_pad.connected != pad->connected || current_pad.type != pad->type ||
        current_pad.capabilities_known != pad->capabilities_known || current_pad.available_buttons != pad->available_buttons ||
        current_pad.available_axes != pad->available_axes;
    current_pad = *pad;
    if (!active()) return;
    if (changed) redraw();
    if (phase == IDLE || !focused) return;
    uint64_t now = now_ms();
    if (phase == CAPTURE && ((capture_column == PAD_COLUMN && (!pad->connected || capture_id != pad->id)) || now - started >= TIMEOUT_MS)) {
        drain("capture cancelled or timed out"); return;
    }
    if (phase == DRAIN) {
        if (!neutral(pad)) neutral_seen = false;
        else if (!neutral_seen) { neutral_seen = true; neutral_since = now; }
        else if (now - neutral_since >= RELEASE_MS) { phase = IDLE; redraw(); }
    } else if (phase == CAPTURE && pad_bindings_allowed) {
        RRPadState available = available_pad(pad);
        uint8_t code = pad_code(&available);
        if (code) propose(code,PAD_COLUMN);
    }
}
void rr95_gamepad_glyphs_focus(bool value)
{
    focused = value;
    if (!value && rr95_gamepad_glyphs_busy()) drain("capture cancelled on focus loss");
}
int rr95_gamepad_glyphs_message(MenuControl *control, unsigned message, uintptr_t key, intptr_t param)
{
    (void)control;
    if (!active()) return 0;
    bool down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN, up = message == WM_KEYUP || message == WM_SYSKEYUP;
    if (up && key < 256) ignored_keys[key] = 0;
    if (phase != IDLE) {
        if (down && key == VK_ESCAPE && phase != DRAIN) drain("capture cancelled");
        else if (down && phase == CAPTURE && key < 256 && !(param & (1 << 30)) && !(ignored_keys[key] & 0x80)) {
            uint8_t code = g_abControlByVk[key]; if (code && code != CONTROL_ESCAPE) propose(code,KEY_COLUMN);
        }
        return down || up || message == WM_LBUTTONDOWN || message == WM_LBUTTONUP || message == WM_MOUSEMOVE;
    }
    if (down && (key == VK_HOME || key == VK_END)) { RefreshDialogFocus(rr95_display_input_controls()[key == VK_HOME ? 0 : 11].hWnd); return 1; }
    return 0;
}

static void asset_name(uint8_t code, bool keyboard, RRPadType type, char *name, size_t size)
{
    if (!size) return;
    *name = 0;
    if (!code) return;
    const char *stem = NULL;
    char character[2] = {0,0};
    if (keyboard) {
        if ((code >= 'a' && code <= 'z') || (code >= 'A' && code <= 'Z') || (code >= '0' && code <= '9')) {
            character[0] = code >= 'a' && code <= 'z' ? (char)(code - 'a' + 'A') : (char)code; stem = character;
        } else {
            switch (code) {
            case 8: stem="Backspace_Alt"; break; case 9: stem="Tab"; break; case 13: stem="Enter"; break; case 27: stem="Esc"; break; case 32: stem="Space"; break;
            case 0x80: stem="5"; break; case 0x81: stem="Page_Up"; break; case 0x82: stem="Page_Down"; break; case 0x83: stem="End"; break;
            case 0x84: stem="Home"; break; case 0x85: stem="Insert"; break; case 0x86: stem="Del"; break;
            case 0x90: stem="Shift"; break; case 0x91: stem="Ctrl"; break; case 0x92: stem="Alt"; break;
            case 0x93: stem="Arrow_Left"; break; case 0x94: stem="Arrow_Up"; break; case 0x95: stem="Arrow_Right"; break; case 0x96: stem="Arrow_Down"; break;
            case '*': stem="Asterisk"; break; case '+': stem="Plus"; break; case '-': stem="Minus"; break; case '/': stem="Slash"; break;
            case ';': stem="Semicolon"; break; case '[': stem="Bracket_Left"; break; case ']': stem="Bracket_Right"; break; case '`': stem="Tilda"; break;
            case '\'': stem="Quote"; break; default: stem="Question"; break;
            }
        }
        snprintf(name,size,"keyboard/%s_Key_Dark.png",stem);
    } else {
        bool ps = type >= RR_PAD_TYPE_PS3 && type <= RR_PAD_TYPE_PS5;
        bool ps5 = type == RR_PAD_TYPE_PS5;
        static const char *const xbox[] = {NULL,"A","B","X","Y","LB","RB","LT","RT","View","Menu","Left_Stick_Click","Right_Stick_Click"};
        static const char *const playstation[] = {NULL,"Cross","Circle","Square","Triangle","L1","R1","L2","R2","Share","Options","Left_Stick_Click","Right_Stick_Click"};
        if (code <= RR_JOY_BUTTON_COUNT) stem = (ps ? playstation : xbox)[code];
        else if (code >= 0x21 && code <= 0x24) { static const char *const directions[] = {"Dpad_Up","Dpad_Right","Dpad_Down","Dpad_Left"}; stem = directions[code-0x21]; }
        else if (code >= 0x25 && code <= 0x28) stem = "Left_Stick";
        else if (code == 0x29 || code == 0x2a) stem = "Right_Stick";
        else if (code == DPAD_PROMPT) stem = "Dpad";
        if (stem) snprintf(name,size,"%s/%s_%s.png",ps5 ? "ps5" : ps ? "ps4" : "xbox",
                           ps5 ? "PS5" : ps ? "PS4" : "XboxSeriesX",stem);
    }
}
static PromptImage *prompt_image(uint8_t code, bool keyboard, RRPadType type)
{
    char name[96]; asset_name(code,keyboard,type,name,sizeof name);
    if (!*name) return NULL;
    for (PromptImage *image = prompts; image; image = image->next) if (!strcmp(image->name,name)) return image;
    PromptImage *image = calloc(1,sizeof *image);
    if (!image) return NULL;
    memcpy(image->name,name,strlen(name)+1);
    image->next = prompts; prompts = image;
    char relative[128], path[1024], legacy[1024];
    snprintf(relative,sizeof relative,"rr95data/UI/GLYPHS/%s",name);
    rr95_exe_path(path,sizeof path,relative);
    snprintf(relative,sizeof relative,"rr95data/glyphs/%s",name);
    rr95_exe_path(legacy,sizeof legacy,relative);
    SDL_Surface *loaded = SDL_LoadPNG(path);
    if (!loaded) loaded = SDL_LoadPNG(legacy);
    if (!loaded) { shim_log("input: prompt image missing: %s",path); return image; }
    SDL_Surface *argb = SDL_ConvertSurface(loaded,SDL_PIXELFORMAT_ARGB8888);
    SDL_DestroySurface(loaded);
    if (!argb) return image;
    if (argb->w > 2048 || argb->h > 2048) { SDL_DestroySurface(argb); return image; }
    int left=argb->w, top=argb->h, right=0, bottom=0;
    for (int y=0; y<argb->h; ++y) {
        const uint32_t *row = (const uint32_t *)((const uint8_t *)argb->pixels+y*argb->pitch);
        for (int x=0; x<argb->w; ++x) if (row[x] >> 24) {
            if (x<left) left=x;
            if (x+1>right) right=x+1;
            if (y<top) top=y;
            if (y+1>bottom) bottom=y+1;
        }
    }
    if (right>left && bottom>top) {
        size_t bytes = (size_t)(right-left)*(bottom-top)*4;
        if (prompt_bytes+bytes <= 32u*1024u*1024u) image->pixels = malloc(bytes);
        if (image->pixels) {
            image->width = (uint32_t)(right-left); image->height = (uint32_t)(bottom-top); prompt_bytes += bytes;
            for (uint32_t y=0; y<image->height; ++y)
                memcpy(image->pixels+y*image->width,(const uint8_t *)argb->pixels+(top+(int)y)*argb->pitch+left*4,image->width*4);
        }
    }
    SDL_DestroySurface(argb);
    return image;
}
void rr95_gamepad_glyphs_format(uint8_t code, bool keyboard, RRPadType type, char *out, size_t size)
{
    if (!size) return;
    if (!code) { snprintf(out,size,"Unbound"); return; }
    if (keyboard) { asset_name(code,true,type,out,size); return; }
    static const char *const xbox[] = {"A","B","X","Y","LB","RB","LT","RT","View","Menu","LS","RS"};
    static const char *const ps[] = {"Cross","Circle","Square","Triangle","L1","R1","L2","R2","Share","Options","L3","R3"};
    const char *name = NULL;
    if (code <= RR_JOY_BUTTON_COUNT) name = (type >= RR_PAD_TYPE_PS3 && type <= RR_PAD_TYPE_PS5 ? ps : xbox)[code-1];
    if (code == RR_JOY_BACK && type == RR_PAD_TYPE_PS5) name = "Create";
    else if (code >= 0x21 && code <= 0x2a) {
        static const char *const directions[] = {"D-pad Up","D-pad Right","D-pad Down","D-pad Left",
            "LS Up","LS Right","LS Down","LS Left","RS Down","RS Up"};
        name = directions[code - 0x21];
    } else if (code == DPAD_PROMPT) name = "D-pad";
    if (name) {
        size_t length = strlen(name); if (length >= size) length=size-1;
        memcpy(out,name,length); out[length]=0;
    } else snprintf(out,size,"0x%02X",code);
}
static void paint_waiting(void *context, const RRRect *rect, uint32_t edge)
{
    HDC dc = context;
    RECT box = {rect->x,rect->y,rect->x+(LONG)rect->width,rect->y+(LONG)rect->height};
    HBRUSH brush = CreateSolidBrush(GetTextColor(dc));
    if (brush) { if (edge) FrameRect(dc,&box,brush); else FillRect(dc,&box,brush); DeleteObject(brush); }
}
int rr95_gamepad_glyphs_width(uint8_t code, bool keyboard, RRPadType type, uint32_t height)
{
    PromptImage *image = prompt_image(code, keyboard, type);
    return image && image->pixels && image->height ? (int)((image->width * height + image->height / 2) / image->height) : 0;
}
bool rr95_gamepad_glyphs_pixels(uint8_t code, bool keyboard, RRPadType type, const uint32_t **pixels,
                                 uint32_t *width, uint32_t *height)
{
    PromptImage *image = prompt_image(code,keyboard,type);
    if (!image || !image->pixels || !image->width || !image->height) return false;
    if (pixels) *pixels = image->pixels;
    if (width) *width = image->width;
    if (height) *height = image->height;
    return true;
}
void rr95_gamepad_glyphs_badge(void *dc, uint8_t code, bool keyboard, RRPadType type, RRRect rect, bool selected)
{
    (void)selected;
    PromptImage *image = prompt_image(code,keyboard,type);
    if (!dc || !image || !image->pixels || !rect.width || !rect.height) return;
    uint32_t width=(image->width*rect.height+image->height/2)/image->height, height=rect.height;
    if (width>rect.width) { width=rect.width; height=(image->height*width+image->width/2)/image->width; }
    RRRect fitted={rect.x+((int)rect.width-(int)width)/2,rect.y+((int)rect.height-(int)height)/2,width,height};
    rr95_sharp_text_image(dc,&fitted,image->pixels,image->width,image->height);
}
static int draw_prompt(HDC dc, int x, int y, int max_width, uint8_t code, bool keyboard)
{
    PromptImage *image = prompt_image(code,keyboard,current_pad.type);
    if (!image || !image->pixels || !image->height) return 0;
    uint32_t height=IMAGE_HEIGHT, width=(image->width*height+image->height/2)/image->height;
    if (width>(uint32_t)max_width) { width=(uint32_t)max_width; height=(image->height*width+image->width/2)/image->width; }
    RRRect rect = {x,y+(30-(int)height)/2,width,height};
    rr95_sharp_text_image(dc,&rect,image->pixels,image->width,image->height);
    return (int)width;
}
void rr95_gamepad_glyphs_waiting(void *window, void *context)
{
    MenuControl *control = rr95_display_menu_control(window);
    RECT rect;
    if (!active() || phase != CAPTURE || control_row(control) != active_row || !context || !GetWindowRect(window,&rect)) return;
    RRRect bar={rect.left+4,rect.top+1,(uint32_t)control->nW-8,28};
    rr95_sharp_text_glyph(context,&bar,0,RGB(64,64,22),paint_waiting);
    rr95_sharp_text_glyph(context,&bar,1,RGB(225,225,128),paint_waiting);
}
int rr95_gamepad_glyphs_draw(void *window, void *context, uint32_t color)
{
    (void)color;
    MenuControl *control = rr95_display_menu_control(window);
    if (!active() || !control || control->dwCtrlId<160 || control->dwCtrlId>=169) return 0;
    HDC dc=context; RECT rect;
    if (!dc || !GetWindowRect(window,&rect)) return 1;
    int row=(int)control->dwCtrlId-160;
    rr95_gamepad_glyphs_waiting(window,context);
    for (int half=0; half<2; ++half) {
        bool keyboard=half==KEY_COLUMN;
        int x=rect.left+(keyboard ? 8 : control->nW/2+8), width=control->nW/2-16;
        if (!keyboard && pad_painter && pad_painter(dc,row,&current_pad,(RRRect){x,rect.top,(uint32_t)width,30})) continue;
        const uint8_t *bindings = phase==CAPTURE && stage && active_row==row && capture_column==half ? pending : g_aControlBindings;
        if (row==2 && !keyboard && turn_pair()) {
            int first=draw_prompt(dc,x,rect.top,width/2-4,0x28,false);
            draw_prompt(dc,x+first+8,rect.top,width-first-8,DPAD_PROMPT,false);
        } else if (row==2 || row==3) {
            int first=draw_prompt(dc,x,rect.top,width/2-4,bindings[row*2+half],keyboard);
            draw_prompt(dc,x+first+8,rect.top,width-first-8,bindings[(row+7)*2+half],keyboard);
        } else draw_prompt(dc,x,rect.top,width,bindings[row*2+half],keyboard);
    }
    return 1;
}
