#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "achievements.h"
#include "achievements_runtime.h"
#include "achievements_screen.h"
#include "feature_files.h"
#include "paint.h"
#include "panel_kit.h"
#include "panel_input.h"
#include "../shim/input_source.h"
#include "../shim/shim.h"
#include "MENUINPUT.H"

enum { ITEM_SWITCH = RR_ACH_COUNT, ITEM_COUNT, MAX_HITS = 48 };
enum { HIT_NONE, HIT_TILE, HIT_SWITCH, HIT_LEFT, HIT_RIGHT, HIT_BACK };
enum { GAME_WIDTH = 640, GAME_HEIGHT = 480 };

typedef struct Hit {
    RECT rect;
    int kind, value;
} Hit;

static struct {
    bool running, done, dirty, pad_mode;
    int item, top, visible;
    char status[160];
    Hit hits[MAX_HITS];
    int hit_count, pressed_kind, pressed_value;
    RRRect rect;
    bool have_rect;
    uint32_t mouse_down;
    RRPadType pad_type;
    PanelInput input;
    PanelKeys keys;
    uint64_t generation;
    bool (*previous_event)(const RREvent *event);
    void (*previous_layer)(const RRRect *rect, RRPresentation *presentation);
} screen;

static int U(double value) { return panel_u(value); }

static const char *locale(int id)
{
    return g_pLocaleStrings && g_pLocaleStrings[id] ? g_pLocaleStrings[id] : "";
}

static void changed(void) { screen.dirty = true; }

static void add_hit(int x0, int y0, int x1, int y1, int kind, int value)
{
    if (screen.hit_count >= MAX_HITS) return;
    screen.hits[screen.hit_count++] = (Hit){{x0, y0, x1, y1}, kind, value};
}

static const char *switch_word(RRAchievementSwitch value)
{
    return rr95_achievements_text(value == RR_ACH_QUIET ? RR_ACH_TEXT_QUIET :
                                  value == RR_ACH_OFF ? RR_ACH_TEXT_OFF : RR_ACH_TEXT_ON);
}

static void bar(int x, int y, int w, int h, int value, int target, uint32_t color)
{
    panel_fill_rounded(x, y, w, h, h / 2, 0xff2a2a32u);
    if (target <= 0 || value <= 0) return;
    if (value > target) value = target;
    int filled = (int)((long long)w * value / target);
    if (filled < h) filled = h;
    panel_fill_rounded(x, y, filled, h, h / 2, color);
}

static void draw_tile(int id, int x0, int y, int x1, int h)
{
    const RRAchievementDef *def = &rr_achievement_defs[id];
    bool focused = screen.item == id, unlocked = rr_ach_unlocked(id);
    panel_fill_rounded(x0, y, x1 - x0, h, U(6), focused ? 0xff22222au : 0xff17171cu);
    if (focused)
        panel_stroke_rounded(x0, y, x1 - x0, h, U(6), rr95_at_least_one(U(2)), PANEL_YELLOW, 0);
    add_hit(x0, y, x1, y + h, HIT_TILE, id);
    int icon = U(30), ix = x0 + U(10), iy = y + (h - icon) / 2;
    if (unlocked) rr95_achievements_trophy(ix, iy, icon, true);
    else rr95_achievements_padlock(ix, iy, icon);
    int status_w = (x1 - x0) * 30 / 100, text_x = ix + icon + U(12), text_right = x1 - status_w - U(14);
    panel_text(def->name, text_x, y + U(4), text_right, y + h / 2 + U(1), PANEL_BOLD, U(18),
               unlocked ? PANEL_WHITE : 0xffc8c8d0u, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    panel_text(def->detail, text_x, y + h / 2, text_right, y + h - U(3), PANEL_REGULAR, U(13), PANEL_DIM,
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    int sx = x1 - status_w - U(8), sr = x1 - U(12);
    int target = 0, value = rr_ach_progress(id, &target);
    char line[96], date[32];
    rr95_achievements_date(rr_ach_date(id), date, sizeof date);
    if (unlocked && date[0]) snprintf(line, sizeof line, rr95_achievements_text(RR_ACH_TEXT_UNLOCKED_ON), date);
    else if (unlocked) snprintf(line, sizeof line, "%s", rr95_achievements_text(RR_ACH_TEXT_UNLOCKED));
    else if (def->course && value > 0)
        snprintf(line, sizeof line, rr95_achievements_text(RR_ACH_TEXT_SITTING), value, target);
    else if (def->target) snprintf(line, sizeof line, "%d / %d", value, target);
    else snprintf(line, sizeof line, "%s", rr95_achievements_text(RR_ACH_TEXT_LOCKED));
    bool with_bar = def->target || (def->course && !unlocked && value > 0);
    uint32_t color = unlocked ? PANEL_GREEN : with_bar ? 0xffd8d8e0u : PANEL_FAINT;
    if (!with_bar) {
        panel_text(line, sx, y, sr, y + h, PANEL_BOLD, U(14), color, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        return;
    }
    panel_text(line, sx, y + U(5), sr, y + h / 2, PANEL_BOLD, U(14), color,
               DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    bar(sx, y + h / 2 + U(4), sr - sx, rr95_at_least_one(U(7)), unlocked ? target : value, target,
        unlocked ? PANEL_GREEN : PANEL_YELLOW);
}

static int hint(int x, int y, PanelKey key, const char *text, int kind, bool draw)
{
    int start = x;
    x += panel_key(x, y, key, screen.pad_mode, screen.pad_type, draw) + U(7);
    int w = panel_text_width(text, PANEL_REGULAR, U(16));
    if (draw) panel_text(text, x, y, x + w + U(2), y + U(22), PANEL_REGULAR, U(16), 0xffd8d8e0u,
                         DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    x += w;
    if (draw && kind) add_hit(start - U(4), y - U(4), x + U(4), y + U(26), kind, 0);
    return x - start;
}

static void draw_switch(int x0, int x1, int y, int h)
{
    bool focused = screen.item == ITEM_SWITCH;
    panel_fill_rounded(x0, y, x1 - x0, h, U(6), focused ? 0xff22222au : 0xff17171cu);
    if (focused) panel_stroke_rounded(x0, y, x1 - x0, h, U(6), rr95_at_least_one(U(2)), PANEL_YELLOW, 0);
    add_hit(x0, y, x1, y + h, HIT_SWITCH, 0);
    int split = x0 + (x1 - x0) * 34 / 100;
    panel_text(rr95_achievements_text(RR_ACH_TEXT_SWITCH), x0 + U(14), y, split, y + h, PANEL_BOLD, U(18), PANEL_WHITE,
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    int vw = U(150), vx = split, cy = y + h / 2;
    double s = U(5);
    uint32_t arrow = focused ? PANEL_YELLOW : PANEL_DIM;
    panel_fill_triangle(vx + U(6), cy, vx + U(6) + s * 1.4, cy - s, vx + U(6) + s * 1.4, cy + s, arrow);
    panel_fill_triangle(vx + vw - U(6), cy, vx + vw - U(6) - s * 1.4, cy - s, vx + vw - U(6) - s * 1.4, cy + s, arrow);
    add_hit(vx, y, vx + U(28), y + h, HIT_LEFT, 0);
    add_hit(vx + vw - U(28), y, vx + vw, y + h, HIT_RIGHT, 0);
    panel_text(switch_word(rr_ach_switch()), vx + U(20), y, vx + vw - U(20), y + h, PANEL_BOLD, U(18),
               focused ? PANEL_WHITE : 0xffd8d8e0u, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    RRAchievementText help = rr_ach_switch() == RR_ACH_QUIET ? RR_ACH_TEXT_SWITCH_HELP_QUIET :
                             rr_ach_switch() == RR_ACH_OFF ? RR_ACH_TEXT_SWITCH_HELP_OFF : RR_ACH_TEXT_SWITCH_HELP_ON;
    panel_text(screen.status[0] ? screen.status : rr95_achievements_text(help), vx + vw + U(12), y, x1 - U(12), y + h,
               PANEL_REGULAR, U(14), screen.status[0] ? 0xffff7a66u : PANEL_DIM,
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static void draw(void)
{
    panel_unit = panel_height / (double)GAME_HEIGHT;
    screen.hit_count = 0;
    panel_fill_rect(0, 0, panel_width, panel_height, 0x9c000000u);
    int margin = U(14), pw = panel_width - 2 * margin, ph = panel_height - 2 * margin;
    if (pw > U(820)) pw = U(820);
    int px = (panel_width - pw) / 2, py = margin, inner = U(18);
    panel_fill_rounded(px, py, pw, ph, U(10), 0xfa0d0d11u);
    panel_stroke_rounded(px, py, pw, ph, U(10), rr95_at_least_one(U(1)), 0xff34343cu, 0);
    const char *title = rr95_achievements_text(RR_ACH_TEXT_TITLE);
    int title_px = U(36);
    while (title_px > U(24) && panel_text_width(title, PANEL_TITLE, title_px) > pw * 55 / 100 - inner) --title_px;
    panel_text(title, px + inner, py + U(4), px + pw * 55 / 100, py + U(48), PANEL_TITLE, title_px, PANEL_YELLOW,
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    char count[64];
    snprintf(count, sizeof count, rr95_achievements_text(RR_ACH_TEXT_COUNT), rr_ach_unlocked_count(), RR_ACH_COUNT);
    panel_text(count, px + pw * 45 / 100, py + U(4), px + pw - inner, py + U(48), PANEL_BOLD, U(18), PANEL_WHITE,
               DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    panel_fill_rect(px + inner, py + U(50), px + pw - inner, py + U(50) + rr95_at_least_one(U(1)), 0xff2c2c34u);
    int footer = py + ph - U(40);
    panel_fill_rect(px + inner, footer, px + pw - inner, footer + rr95_at_least_one(U(1)), 0xff2c2c34u);
    int x0 = px + inner, x1 = px + pw - inner;
    int switch_h = U(34), switch_y = footer - U(8) - switch_h;
    int list_top = py + U(58), list_bottom = switch_y - U(8), tile_h = U(44), gap = U(4);
    int visible = (list_bottom - list_top + gap) / (tile_h + gap);
    if (visible < 1) visible = 1;
    if (visible > RR_ACH_COUNT) visible = RR_ACH_COUNT;
    screen.visible = visible;
    int focus = screen.item < RR_ACH_COUNT ? screen.item : -1;
    if (focus >= 0 && focus < screen.top) screen.top = focus;
    if (focus >= 0 && focus >= screen.top + visible) screen.top = focus - visible + 1;
    if (screen.top > RR_ACH_COUNT - visible) screen.top = RR_ACH_COUNT - visible;
    if (screen.top < 0) screen.top = 0;
    bool scroll = visible < RR_ACH_COUNT;
    int tiles_right = scroll ? x1 - U(14) : x1;
    for (int i = 0; i < visible && screen.top + i < RR_ACH_COUNT; ++i)
        draw_tile(screen.top + i, x0, list_top + i * (tile_h + gap), tiles_right, tile_h);
    if (scroll) {
        int track_x = x1 - U(6), track_h = visible * (tile_h + gap) - gap;
        panel_fill_rounded(track_x, list_top, U(5), track_h, U(2), 0xff22222au);
        int thumb_h = track_h * visible / RR_ACH_COUNT;
        int thumb_y = list_top + (track_h - thumb_h) * screen.top / (RR_ACH_COUNT - visible);
        panel_fill_rounded(track_x, thumb_y, U(5), thumb_h, U(2), 0xff6a6a76u);
    }
    draw_switch(x0, x1, switch_y, switch_h);
    int y = footer + U(9), gap_h = U(22);
    int width = hint(0, y, PANEL_KEY_MOVE, rr95_achievements_text(RR_ACH_TEXT_SCROLL), 0, false) + gap_h +
                hint(0, y, PANEL_KEY_BACK, locale(204), HIT_BACK, false);
    int x = x0 + (x1 - x0 - width) / 2;
    x += hint(x, y, PANEL_KEY_MOVE, rr95_achievements_text(RR_ACH_TEXT_SCROLL), 0, true) + gap_h;
    hint(x, y, PANEL_KEY_BACK, locale(204), HIT_BACK, true);
}

static void layer(const RRRect *rect, RRPresentation *presentation)
{
    if (!screen.running) {
        if (screen.previous_layer) screen.previous_layer(rect, presentation);
        return;
    }
    if (!rect || !presentation || rect->width < GAME_WIDTH / 2 || rect->height < GAME_HEIGHT / 2 ||
        rect->width > 8192 || rect->height > 8192)
        return;
    if (!panel_ensure_canvas((int)rect->width, (int)rect->height)) return;
    screen.rect = *rect;
    screen.have_rect = true;
    memset(panel_canvas, 0, (size_t)panel_width * panel_height * 4);
    draw();
    presentation->text_pixels = panel_canvas;
    presentation->text_width = rect->width;
    presentation->text_height = rect->height;
    presentation->text_native = false;
    presentation->text_generation = ((uint64_t)3 << 48) + ++screen.generation;
}

static void change_switch(int step)
{
    int value = ((int)rr_ach_switch() + step + RR_ACH_SWITCH_COUNT) % RR_ACH_SWITCH_COUNT;
    if (rr95_achievements_select((RRAchievementSwitch)value)) screen.status[0] = 0;
    else snprintf(screen.status, sizeof screen.status, "%s", rr95_achievements_text(RR_ACH_TEXT_SAVE_ERROR));
    changed();
}

static void move(int dy)
{
    int item = screen.item + dy;
    if (item < 0) item = 0;
    if (item >= ITEM_COUNT) item = ITEM_COUNT - 1;
    if (item != screen.item) {
        screen.item = item;
        changed();
    }
}

static void key(WPARAM vk)
{
    switch (vk) {
    case VK_UP: case VK_NUMPAD8: move(-1); break;
    case VK_DOWN: case VK_NUMPAD2: move(1); break;
    case VK_PRIOR: move(-(screen.visible > 1 ? screen.visible - 1 : 1)); break;
    case VK_NEXT: move(screen.visible > 1 ? screen.visible - 1 : 1); break;
    case VK_HOME: screen.item = 0; changed(); break;
    case VK_END: screen.item = ITEM_SWITCH; changed(); break;
    case VK_LEFT: case VK_NUMPAD4: change_switch(-1); break;
    case VK_RIGHT: case VK_NUMPAD6: change_switch(1); break;
    case VK_RETURN: case VK_SPACE: if (screen.item == ITEM_SWITCH) change_switch(1); break;
    case VK_ESCAPE: case VK_BACK: screen.done = true; break;
    default: break;
    }
}

static void read_pad(RRPadState *pad)
{
    memset(pad, 0, sizeof *pad);
    shim_joystick_state(pad);
    screen.pad_type = pad->type;
}

static void apply_pad(PanelPadStep step)
{
    bool mode = rr_input_source_controller();
    if (mode != screen.pad_mode) {
        screen.pad_mode = mode;
        changed();
    }
    if (step.dx && !step.repeated) change_switch(step.dx);
    else if (step.dy) move(step.dy);
    uint32_t pressed = step.pressed;
    if (!pressed) return;
    if ((pressed & (1u << RR_PAD_SOUTH)) && screen.item == ITEM_SWITCH) change_switch(1);
    else if (pressed & ((1u << RR_PAD_EAST) | (1u << RR_PAD_BACK))) screen.done = true;
    else if (pressed & (1u << RR_PAD_START)) screen.done = true;
}

static void poll_pad(void)
{
    RRPadState pad;
    read_pad(&pad);
    apply_pad(panel_input_poll(&screen.input, &pad, rr95_now_ms()));
}

static const Hit *hit_at(float x, float y)
{
    float ox = 0, oy = 0;
    if (!screen.have_rect || !g_shim.renderer || !g_shim.renderer_api->window_to_output ||
        g_shim.renderer_api->window_to_output(g_shim.renderer, x, y, &ox, &oy) != RR_OK)
        return NULL;
    POINT p = {(LONG)floorf(ox) - screen.rect.x, (LONG)floorf(oy) - screen.rect.y};
    for (int i = screen.hit_count - 1; i >= 0; --i)
        if (PtInRect(&screen.hits[i].rect, p)) return &screen.hits[i];
    return NULL;
}

static void perform(int kind, int value)
{
    switch (kind) {
    case HIT_TILE: screen.item = value; changed(); break;
    case HIT_SWITCH: screen.item = ITEM_SWITCH; change_switch(1); break;
    case HIT_LEFT: screen.item = ITEM_SWITCH; change_switch(-1); break;
    case HIT_RIGHT: screen.item = ITEM_SWITCH; change_switch(1); break;
    case HIT_BACK: screen.done = true; break;
    default: break;
    }
}

static bool on_event(const RREvent *event)
{
    if (!screen.running) return screen.previous_event ? screen.previous_event(event) : false;
    const Hit *hit;
    switch (event->type) {
    case RR_EVENT_FOCUS_LOST:
    case RR_EVENT_FOCUS_GAINED:
        panel_key_focus(&screen.keys, event->type == RR_EVENT_FOCUS_GAINED);
        return false;
    case RR_EVENT_PAD_INPUT:
        if (!screen.done) {
            RRPadState pad;
            read_pad(&pad);
            apply_pad(panel_input_event(&screen.input, event, &pad, rr95_now_ms()));
        }
        return false; /* Keep capture's input state current; modal policy blocks its messages. */
    case RR_EVENT_MOUSE_MOVE:
        return true;
    case RR_EVENT_MOUSE_DOWN:
        if (event->data.button.button < 8) screen.mouse_down |= 1u << event->data.button.button;
        if (event->data.button.button == RR_MOUSE_LEFT) {
            hit = hit_at(event->data.button.x, event->data.button.y);
            screen.pressed_kind = hit ? hit->kind : HIT_NONE;
            screen.pressed_value = hit ? hit->value : 0;
        }
        return true;
    case RR_EVENT_MOUSE_UP:
        if (event->data.button.button >= 8 || !(screen.mouse_down & (1u << event->data.button.button))) return false;
        screen.mouse_down &= ~(1u << event->data.button.button);
        if (event->data.button.button == RR_MOUSE_RIGHT) {
            screen.done = true;
        } else if (event->data.button.button == RR_MOUSE_LEFT) {
            hit = hit_at(event->data.button.x, event->data.button.y);
            int kind = screen.pressed_kind, value = screen.pressed_value;
            screen.pressed_kind = HIT_NONE;
            if (hit && hit->kind == kind && hit->value == value) perform(kind, value);
        }
        return true;
    case RR_EVENT_MOUSE_WHEEL:
        if (!event->data.wheel.y) return true;
        screen.top += event->data.wheel.y > 0 ? -1 : 1;
        if (screen.top < 0) screen.top = 0;
        if (screen.top > RR_ACH_COUNT - screen.visible) screen.top = RR_ACH_COUNT - screen.visible;
        if (screen.item < RR_ACH_COUNT && screen.item < screen.top) screen.item = screen.top;
        if (screen.item < RR_ACH_COUNT && screen.item >= screen.top + screen.visible)
            screen.item = screen.top + screen.visible - 1;
        changed();
        return true;
    default:
        return false;
    }
}

bool rr95_achievements_screen_run(void)
{
    if (screen.running || !g_shim.renderer) return false;
    screen.running = true;
    g_shim.modal_panel = true;
    screen.done = false;
    screen.have_rect = false;
    screen.item = 0;
    screen.top = 0;
    screen.visible = RR_ACH_COUNT;
    screen.status[0] = 0;
    screen.pressed_kind = HIT_NONE;
    screen.mouse_down = 0;
    panel_key_focus(&screen.keys, true);
    RRPadState pad;
    read_pad(&pad);
    panel_input_start(&screen.input, &pad, rr95_now_ms(), g_shim.platform_api->pad_input_events, false);
    screen.pad_mode = rr_input_source_controller();
    shim_log("achievements: screen opened, %d of %d unlocked", rr_ach_unlocked_count(), RR_ACH_COUNT);
    changed();
    bool close = false;
    MSG close_message = {0};
    while (!screen.done) {
        shim_pump_platform_events();
        MSG msg;
        while (!screen.done && PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                PostQuitMessage((int)msg.wParam);
                screen.done = true;
                break;
            }
            if (msg.message == WM_CLOSE) {
                close = true;
                close_message = msg;
                screen.done = true;
                break;
            }
            if (msg.message >= WM_KEYFIRST && msg.message <= WM_KEYLAST) {
                uintptr_t vk = msg.wParam;
                if (panel_key_event(&screen.keys, msg.message, &vk, msg.lParam, rr95_now_ms())) {
                    if (vk) key(vk);
                } else if (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) key(msg.wParam);
                if (msg.message == WM_KEYUP || msg.message == WM_SYSKEYUP) DispatchMessageA(&msg);
                continue;
            }
            if (msg.message >= WM_MOUSEFIRST && msg.message <= WM_MOUSELAST) {
                if (msg.message == WM_LBUTTONUP || msg.message == WM_RBUTTONUP || msg.message == WM_MBUTTONUP)
                    DispatchMessageA(&msg);
                continue;
            }
            DispatchMessageA(&msg);
        }
        if (!screen.done) {
            uintptr_t vk = panel_key_poll(&screen.keys, rr95_now_ms());
            if (vk) key(vk);
            poll_pad();
        }
        if (screen.dirty) {
            screen.dirty = false;
            shim_mark_display_dirty();
        }
        shim_present_if_dirty();
        if (!screen.done && g_shim.platform) g_shim.platform_api->sleep_ms(g_shim.platform, 8);
    }
    uint64_t release_by = rr95_now_ms() + 1500;
    while (!close && g_shim.platform && rr95_now_ms() < release_by) {
        shim_pump_platform_events();
        read_pad(&pad);
        if (!pad.buttons) break;
        g_shim.platform_api->sleep_ms(g_shim.platform, 8);
    }
    screen.running = false;
    g_shim.modal_panel = false;
    shim_mark_display_dirty();
    shim_present_if_dirty();
    shim_log("achievements: screen closed");
    if (close) PostMessageA(close_message.hwnd, WM_CLOSE, close_message.wParam, close_message.lParam);
    return true;
}

void rr95_achievements_screen_startup(void)
{
    if (g_shim.event_hook != on_event) {
        screen.previous_event = g_shim.event_hook;
        g_shim.event_hook = on_event;
    }
    if (g_shim.layer_hook != layer) {
        screen.previous_layer = g_shim.layer_hook;
        g_shim.layer_hook = layer;
    }
}
