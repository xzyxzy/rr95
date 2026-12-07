#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "feature_files.h"
#include "gamepad_glyphs.h"
#include "lan_lobby.h"
#include "paint.h"
#include "lan_lobby_screen.h"
#include "panel_input.h"
#include "../compat/lan_lobby_bridge.h"
#include "../app/display_strings.h"
#include "../shim/input_source.h"
#include "../shim/shim.h"
#include "../shim/pad_map.h"
#include "MENUINPUT.H"
#include "ROSTERUI.H"

enum { PANEL_NONE, PANEL_LIST, PANEL_MESSAGE };
enum { FONT_BOLD, FONT_REGULAR, FONT_COUNT, FONT_CACHE = 8 };
enum { HIT_NONE, HIT_ROW, HIT_OK, HIT_CANCEL };
enum { MAX_HITS = 48, VISIBLE_ROWS = 7, GAME_WIDTH = 640, GAME_HEIGHT = 480 };
enum { KEY_GLYPH_UP = 0x94, KEY_GLYPH_DOWN = 0x96 };

#define YELLOW 0xffffd21eu
#define WHITE 0xffffffffu
#define DIM 0xffa4a4b0u
#define FAINT 0xff6c6c78u

typedef struct Hit {
    RECT rect;
    int kind, value;
} Hit;

static const char *const faces[FONT_COUNT] = {"Futura Condensed Bold", "Futura Condensed Regular"};
static const int column_text[RR95_LAN_COLUMNS] = {413, 414, 415, 500, 319, 416};
static const int column_width[RR95_LAN_COLUMNS] = {134, 58, 82, 104, 60, 98};
static const UINT column_align[RR95_LAN_COLUMNS] = {DT_LEFT, DT_CENTER, DT_CENTER, DT_LEFT, DT_LEFT, DT_LEFT};

static struct {
    int panel, transport;
    bool running, done, pad_mode, dirty, chosen;
    RR95LanList list;
    RR95LanMessage message;
    char message_text[256];
    int message_result;
    RosterNode **roster;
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
} state;

static uint32_t *canvas;
static int canvas_width, canvas_height;
static HDC mask_dc;
static HBITMAP mask_bitmap;
static HGDIOBJ mask_original;
static uint32_t *mask;
static HFONT fonts[FONT_COUNT][FONT_CACHE];
static int font_sizes[FONT_COUNT][FONT_CACHE];
static double unit = 1;

static int U(double value) { return (int)lround(value * unit); }

static const char *locale(int id)
{
    return g_pLocaleStrings && g_pLocaleStrings[id] ? g_pLocaleStrings[id] : "";
}

static void fill_rect(int x0, int y0, int x1, int y1, uint32_t color)
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > canvas_width) x1 = canvas_width;
    if (y1 > canvas_height) y1 = canvas_height;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) rr95_blend(&canvas[(size_t)y * canvas_width + x], color, 255);
}

static double coverage(int px, int py, int x0, int y0, int x1, int y1, int r)
{
    if (px < x0 || py < y0 || px >= x1 || py >= y1) return 0;
    if (r <= 0) return 1;
    double cx = px + 0.5, cy = py + 0.5, dx = 0, dy = 0;
    if (cx < x0 + r) dx = x0 + r - cx;
    else if (cx > x1 - r) dx = cx - (x1 - r);
    if (cy < y0 + r) dy = y0 + r - cy;
    else if (cy > y1 - r) dy = cy - (y1 - r);
    if (dx <= 0 || dy <= 0) return 1;
    double edge = r - sqrt(dx * dx + dy * dy) + 0.5;
    return edge < 0 ? 0 : edge > 1 ? 1 : edge;
}

static void fill_rounded(int x, int y, int w, int h, int r, uint32_t color)
{
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    for (int py = y < 0 ? 0 : y; py < y + h && py < canvas_height; ++py)
        for (int px = x < 0 ? 0 : x; px < x + w && px < canvas_width; ++px) {
            double c = coverage(px, py, x, y, x + w, y + h, r);
            if (c > 0) rr95_blend(&canvas[(size_t)py * canvas_width + px], color, (unsigned)lround(c * 255));
        }
}

static void stroke_rounded(int x, int y, int w, int h, int r, int t, uint32_t color)
{
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    int inner = r > t ? r - t : 0;
    for (int py = y < 0 ? 0 : y; py < y + h && py < canvas_height; ++py)
        for (int px = x < 0 ? 0 : x; px < x + w && px < canvas_width; ++px) {
            if (px >= x + t + r && px < x + w - t - r && py >= y + t && py < y + h - t) {
                px = x + w - t - r - 1;
                continue;
            }
            double c = coverage(px, py, x, y, x + w, y + h, r) -
                       coverage(px, py, x + t, y + t, x + w - t, y + h - t, inner);
            if (c > 0) rr95_blend(&canvas[(size_t)py * canvas_width + px], color, (unsigned)lround(c * 255));
        }
}

static void fill_triangle(double ax, double ay, double bx, double by, double cx, double cy, uint32_t color)
{
    int x0 = (int)floor(fmin(ax, fmin(bx, cx))), x1 = (int)ceil(fmax(ax, fmax(bx, cx)));
    int y0 = (int)floor(fmin(ay, fmin(by, cy))), y1 = (int)ceil(fmax(ay, fmax(by, cy)));
    double area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
    if (fabs(area) < 0.01) return;
    for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < canvas_height; ++y)
        for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < canvas_width; ++x) {
            int inside = 0;
            for (int s = 0; s < 4; ++s) {
                double px = x + (s & 1 ? 0.75 : 0.25), py = y + (s & 2 ? 0.75 : 0.25);
                double w0 = ((bx - px) * (cy - py) - (by - py) * (cx - px)) / area;
                double w1 = ((cx - px) * (ay - py) - (cy - py) * (ax - px)) / area;
                if (w0 >= 0 && w1 >= 0 && w0 + w1 <= 1) ++inside;
            }
            if (inside) rr95_blend(&canvas[(size_t)y * canvas_width + x], color, inside * 255 / 4);
        }
}

static void release_mask(void)
{
    if (mask_dc) {
        SelectObject(mask_dc, mask_original);
        DeleteObject(mask_bitmap);
        DeleteDC(mask_dc);
    }
    mask_dc = NULL;
    mask_bitmap = NULL;
    mask = NULL;
}

static bool ensure_canvas(int width, int height)
{
    if (canvas && mask_dc && width == canvas_width && height == canvas_height) return true;
    release_mask();
    free(canvas);
    canvas = malloc((size_t)width * height * 4);
    BITMAPINFO info;
    memset(&info, 0, sizeof info);
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    mask_dc = CreateCompatibleDC(NULL);
    mask_bitmap = mask_dc ? CreateDIBSection(mask_dc, &info, DIB_RGB_COLORS, &bits, NULL, 0) : NULL;
    if (!canvas || !mask_bitmap) {
        free(canvas);
        canvas = NULL;
        if (mask_dc) DeleteDC(mask_dc);
        mask_dc = NULL;
        mask_bitmap = NULL;
        canvas_width = canvas_height = 0;
        return false;
    }
    mask_original = SelectObject(mask_dc, mask_bitmap);
    mask = bits;
    canvas_width = width;
    canvas_height = height;
    return true;
}

static HFONT font(int face, int px)
{
    if (px < 6) px = 6;
    int slot = 0;
    for (int i = 0; i < FONT_CACHE; ++i) {
        if (fonts[face][i] && font_sizes[face][i] == px) return fonts[face][i];
        if (!fonts[face][i]) slot = i;
    }
    if (fonts[face][slot]) DeleteObject(fonts[face][slot]);
    fonts[face][slot] = CreateFontA(-px, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                                    ANTIALIASED_QUALITY, DEFAULT_PITCH, faces[face]);
    font_sizes[face][slot] = px;
    return fonts[face][slot];
}

static int text_width(const char *value, int face, int px)
{
    if (!mask_dc || !value) return 0;
    HGDIOBJ old = SelectObject(mask_dc, font(face, px));
    SIZE size = {0, 0};
    GetTextExtentPoint32A(mask_dc, value, (int)strlen(value), &size);
    SelectObject(mask_dc, old);
    return size.cx;
}

static int text_height(const char *value, int width, int face, int px)
{
    if (!mask_dc || !value) return 0;
    HGDIOBJ old = SelectObject(mask_dc, font(face, px));
    RECT r = {0, 0, width, 0};
    DrawTextA(mask_dc, value, -1, &r, DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX | DT_CENTER);
    SelectObject(mask_dc, old);
    return r.bottom;
}

static void text(const char *value, int x0, int y0, int x1, int y1, int face, int px, uint32_t color, UINT format)
{
    if (!value || !*value || !mask_dc) return;
    RECT r = {x0, y0, x1, y1}, box = r;
    if (box.left < 0) box.left = 0;
    if (box.top < 0) box.top = 0;
    if (box.right > canvas_width) box.right = canvas_width;
    if (box.bottom > canvas_height) box.bottom = canvas_height;
    if (box.right <= box.left || box.bottom <= box.top) return;
    HGDIOBJ old = SelectObject(mask_dc, font(face, px));
    PatBlt(mask_dc, box.left, box.top, box.right - box.left, box.bottom - box.top, BLACKNESS);
    int saved = SaveDC(mask_dc);
    IntersectClipRect(mask_dc, box.left, box.top, box.right, box.bottom);
    SetBkMode(mask_dc, TRANSPARENT);
    SetTextColor(mask_dc, RGB(255, 255, 255));
    DrawTextA(mask_dc, value, -1, &r, format | DT_NOPREFIX);
    if (saved) RestoreDC(mask_dc, saved);
    GdiFlush();
    SelectObject(mask_dc, old);
    for (int y = box.top; y < box.bottom; ++y)
        for (int x = box.left; x < box.right; ++x) {
            unsigned c = (mask[(size_t)y * canvas_width + x] >> 8) & 255;
            if (c) rr95_blend(&canvas[(size_t)y * canvas_width + x], color, c);
        }
}

static void add_hit(int x0, int y0, int x1, int y1, int kind, int value)
{
    if (state.hit_count >= MAX_HITS) return;
    state.hits[state.hit_count++] = (Hit){{x0, y0, x1, y1}, kind, value};
}

static int keycap(int x, int y, const char *label, bool draw)
{
    int h = U(22), w = text_width(label, FONT_BOLD, U(13)) + U(14);
    if (w < h) w = h;
    if (draw) {
        fill_rounded(x, y, w, h, U(4), 0xff34343cu);
        stroke_rounded(x, y, w, h, U(4), rr95_at_least_one(U(1)), 0xff5a5a66u);
        text(label, x, y, x + w, y + h, FONT_BOLD, U(13), WHITE, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    return w;
}

static int arrows(int x, int y, bool draw)
{
    int h = U(22), w = U(26);
    if (!draw) return w;
    fill_rounded(x, y, w, h, U(4), 0xff34343cu);
    stroke_rounded(x, y, w, h, U(4), rr95_at_least_one(U(1)), 0xff5a5a66u);
    double cy = y + h / 2.0, s = U(4.5), cx = x + w / 2.0;
    fill_triangle(cx, cy - s - U(1) - s, cx - s, cy - U(1), cx + s, cy - U(1), WHITE);
    fill_triangle(cx, cy + s + U(1) + s, cx - s, cy + U(1), cx + s, cy + U(1), WHITE);
    return w;
}

static int pad_button(int x, int y, const char *label, uint32_t color, bool draw)
{
    int size = U(22);
    if (draw) {
        fill_rounded(x, y, size, size, size / 2, color);
        text(label, x, y, x + size, y + size, FONT_BOLD, U(14), WHITE, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    return size;
}

static bool playstation(void)
{
    return state.pad_type >= RR_PAD_TYPE_PS3 && state.pad_type <= RR_PAD_TYPE_PS5;
}

static void paint_glyph(const uint32_t *pixels, int sw, int sh, int x, int y, int w, int h)
{
    for (int py = 0; py < h; ++py) {
        int ty = y + py;
        if (ty < 0 || ty >= canvas_height) continue;
        int y0 = py * sh / h, y1 = (py + 1) * sh / h;
        if (y1 <= y0) y1 = y0 + 1;
        for (int px = 0; px < w; ++px) {
            int tx = x + px;
            if (tx < 0 || tx >= canvas_width) continue;
            int x0 = px * sw / w, x1 = (px + 1) * sw / w;
            if (x1 <= x0) x1 = x0 + 1;
            uint64_t r = 0, g = 0, b = 0, a = 0, n = 0;
            for (int sy = y0; sy < y1; ++sy)
                for (int sx = x0; sx < x1; ++sx) {
                    uint32_t p = pixels[(size_t)sy * sw + sx];
                    unsigned alpha = p >> 24;
                    r += ((p >> 16) & 255) * alpha;
                    g += ((p >> 8) & 255) * alpha;
                    b += (p & 255) * alpha;
                    a += alpha;
                    ++n;
                }
            if (!a) continue;
            uint32_t color = 0xff000000u | (uint32_t)(r / a) << 16 | (uint32_t)(g / a) << 8 | (uint32_t)(b / a);
            rr95_blend(&canvas[(size_t)ty * canvas_width + tx], color, (unsigned)((a + n / 2) / n));
        }
    }
}

static int glyph(int x, int y, uint8_t code, bool keyboard, bool draw)
{
    const uint32_t *pixels;
    uint32_t sw, sh;
    if (!rr95_gamepad_glyphs_pixels(code, keyboard, state.pad_type, &pixels, &sw, &sh)) return 0;
    int h = U(22), w = rr95_at_least_one((int)((sw * (uint32_t)h + sh / 2) / sh));
    if (draw) paint_glyph(pixels, (int)sw, (int)sh, x, y, w, h);
    return w;
}

static int key_glyphs(int x, int y, int key, bool draw)
{
    if (key == HIT_OK) return glyph(x, y, VK_RETURN, true, draw);
    if (key != HIT_NONE) return glyph(x, y, VK_ESCAPE, true, draw);
    int up = glyph(x, y, KEY_GLYPH_UP, true, false), down = glyph(x, y, KEY_GLYPH_DOWN, true, false);
    if (!up || !down) return 0;
    glyph(x, y, KEY_GLYPH_UP, true, draw);
    glyph(x + up + U(1), y, KEY_GLYPH_DOWN, true, draw);
    return up + U(1) + down;
}

static int hint(int x, int y, int key, const char *label, bool enabled, bool draw)
{
    int start = x, glyph_width = state.pad_mode ?
        glyph(x, y, key == HIT_NONE ? RR95_GAMEPAD_GLYPH_DPAD : key == HIT_OK ? RR_JOY_A : RR_JOY_B, false, draw) :
        key_glyphs(x, y, key, draw);
    if (glyph_width) {
        x += glyph_width;
    } else if (state.pad_mode) {
        if (key == HIT_NONE) x += keycap(x, y, rr_display_text(RR_TEXT_SAVE_DPAD), draw);
        else if (key == HIT_OK) x += pad_button(x, y, playstation() ? "X" : "A", 0xff3c9c48u, draw);
        else x += pad_button(x, y, playstation() ? "O" : "B", 0xffc8433au, draw);
    } else {
        if (key == HIT_NONE) x += arrows(x, y, draw);
        else x += keycap(x, y, rr_display_text(key == HIT_OK ? RR_TEXT_SAVE_KEY_ENTER : RR_TEXT_SAVE_KEY_ESC), draw);
    }
    x += U(7);
    int w = text_width(label, FONT_REGULAR, U(16));
    if (draw) text(label, x, y, x + w + U(2), y + U(22), FONT_REGULAR, U(16), enabled ? 0xffd8d8e0u : 0xff60606au,
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    x += w;
    if (draw && enabled && key != HIT_NONE) add_hit(start - U(4), y - U(4), x + U(4), y + U(26), key, 0);
    return x - start;
}

static int hints(int x, int y, bool draw)
{
    int start = x, gap = U(22);
    x += hint(x, y, HIT_NONE, rr_display_text(RR_TEXT_SAVE_CHOOSE), state.list.count > 1, draw) + gap;
    x += hint(x, y, HIT_OK, locale(205), rr95_lan_list_choice(&state.list) != NULL, draw) + gap;
    x += hint(x, y, HIT_CANCEL, locale(204), true, draw);
    return x - start;
}

static void draw_list(void)
{
    int margin = U(14);
    int pw = canvas_width - 2 * margin, ph = U(392);
    if (pw > U(612)) pw = U(612);
    if (ph > canvas_height - 2 * margin) ph = canvas_height - 2 * margin;
    int px = (canvas_width - pw) / 2, py = (canvas_height - ph) / 2, inner = U(18);
    fill_rounded(px, py, pw, ph, U(10), 0xfa0d0d11u);
    stroke_rounded(px, py, pw, ph, U(10), rr95_at_least_one(U(1)), 0xff34343cu);
    char title[256];
    snprintf(title, sizeof title, locale(412), locale(state.transport));
    text(title, px + inner, py + U(6), px + pw - inner, py + U(46), FONT_BOLD, U(24), YELLOW,
         DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    fill_rect(px + inner, py + U(50), px + pw - inner, py + U(50) + rr95_at_least_one(U(1)), 0xff2c2c34u);
    int x0 = px + inner, x1 = px + pw - inner, total = 0, cell = U(8);
    for (int c = 0; c < RR95_LAN_COLUMNS; ++c) total += column_width[c];
    int edges[RR95_LAN_COLUMNS + 1];
    edges[0] = x0;
    for (int c = 0, sum = 0; c < RR95_LAN_COLUMNS; ++c) {
        sum += column_width[c];
        edges[c + 1] = x0 + (int)((long long)(x1 - x0) * sum / total);
    }
    int head = py + U(56);
    for (int c = 0; c < RR95_LAN_COLUMNS; ++c)
        text(locale(column_text[c]), edges[c] + cell, head, edges[c + 1] - cell, head + U(24), FONT_BOLD, U(16), DIM,
             column_align[c] | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    int footer = py + ph - U(40), row_h = U(32), top = head + U(28);
    fill_rect(px + inner, footer, px + pw - inner, footer + rr95_at_least_one(U(1)), 0xff2c2c34u);
    int hy = footer + U(9), hw = hints(0, hy, false);
    hints(px + (pw - hw) / 2, hy, true);
    if (!state.list.count) {
        text(rr_display_text(RR_TEXT_LAN_SEARCHING), x0, top, x1, footer - U(8), FONT_REGULAR, U(19), DIM,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        return;
    }
    int visible = (footer - U(8) - top) / row_h;
    if (visible > VISIBLE_ROWS) visible = VISIBLE_ROWS;
    int scroll = rr95_lan_list_scroll(&state.list, visible);
    for (int i = 0; i < visible && scroll + i < state.list.count; ++i) {
        int index = scroll + i, y = top + i * row_h;
        const RR95LanRace *race = &state.list.races[index];
        bool selected = index == state.list.selected, joinable = rr95_lan_race_joinable(race);
        if (selected) {
            fill_rounded(x0 - U(4), y, x1 - x0 + U(8), row_h - U(3), U(6), 0xff26262eu);
            stroke_rounded(x0 - U(4), y, x1 - x0 + U(8), row_h - U(3), U(6), rr95_at_least_one(U(2)), YELLOW);
        }
        add_hit(x0 - U(4), y, x1 + U(4), y + row_h - U(3), HIT_ROW, index);
        for (int c = 0; c < RR95_LAN_COLUMNS; ++c) {
            char buffer[96];
            uint32_t ink = !joinable ? FAINT : c ? 0xffd8d8e0u : WHITE;
            text(rr95_lan_cell(race, c, g_pLocaleStrings, buffer, sizeof buffer), edges[c] + cell, y,
                 edges[c + 1] - cell, y + row_h - U(3), c ? FONT_REGULAR : FONT_BOLD, U(18), ink,
                 column_align[c] | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
    }
    int rows = state.list.count;
    if (rows > visible) {
        int tx = x1 + U(6), tw = rr95_at_least_one(U(4)), track = visible * row_h;
        fill_rounded(tx, top, tw, track, tw / 2, 0xff2a2a32u);
        fill_rounded(tx, top + track * scroll / rows, tw, track * visible / rows, tw / 2, 0xffa0a0acu);
    }
}

static void draw_message(void)
{
    int w = U(340), pad = U(22), body_px = U(19);
    if (w > canvas_width - U(20)) w = canvas_width - U(20);
    int body_h = text_height(state.message_text, w - 2 * pad, FONT_REGULAR, body_px);
    int button_h = state.message.cancelable ? U(34) : 0;
    int h = pad + body_h + (button_h ? U(20) + button_h : 0) + pad;
    int x = (canvas_width - w) / 2, y = (canvas_height - h) / 2;
    fill_rounded(x, y, w, h, U(9), 0xfa121216u);
    stroke_rounded(x, y, w, h, U(9), rr95_at_least_one(U(1.5)), 0xff55555fu);
    text(state.message_text, x + pad, y + pad, x + w - pad, y + pad + body_h, FONT_REGULAR, body_px, 0xffe0e0e8u,
         DT_CENTER | DT_WORDBREAK);
    if (!button_h) return;
    int bw = U(120), bx = x + (w - bw) / 2, by = y + pad + body_h + U(20);
    fill_rounded(bx, by, bw, button_h, U(6), 0xff32323au);
    stroke_rounded(bx, by, bw, button_h, U(6), rr95_at_least_one(U(2)), YELLOW);
    text(locale(204), bx, by, bx + bw, by + button_h, FONT_BOLD, U(18), WHITE, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    add_hit(bx, by, bx + bw, by + button_h, HIT_CANCEL, 0);
}

static void base_layer(const RRPresentation *presentation)
{
    size_t bytes = (size_t)canvas_width * canvas_height * 4;
    const uint32_t *source = presentation->text_pixels;
    if (!source || !presentation->text_width || !presentation->text_height) {
        memset(canvas, 0, bytes);
        return;
    }
    if (!presentation->text_native && (int)presentation->text_width == canvas_width &&
        (int)presentation->text_height == canvas_height) {
        memcpy(canvas, source, bytes);
        return;
    }
    for (int y = 0; y < canvas_height; ++y) {
        uint32_t sy = (uint32_t)((uint64_t)y * presentation->text_height / canvas_height);
        for (int x = 0; x < canvas_width; ++x) {
            uint32_t sx = (uint32_t)((uint64_t)x * presentation->text_width / canvas_width);
            canvas[(size_t)y * canvas_width + x] = source[(size_t)sy * presentation->text_width + sx];
        }
    }
}

static void layer(const RRRect *rect, RRPresentation *presentation)
{
    if (!state.running || !rect || !presentation) {
        if (state.previous_layer) state.previous_layer(rect, presentation);
        return;
    }
    if (rect->width < GAME_WIDTH / 2 || rect->height < GAME_HEIGHT / 2 || rect->width > 8192 || rect->height > 8192)
        return;
    if (!ensure_canvas((int)rect->width, (int)rect->height)) return;
    state.rect = *rect;
    state.have_rect = true;
    base_layer(presentation);
    unit = canvas_height / (double)GAME_HEIGHT;
    state.hit_count = 0;
    fill_rect(0, 0, canvas_width, canvas_height, state.panel == PANEL_LIST ? 0x9c000000u : 0x80000000u);
    if (state.panel == PANEL_LIST) draw_list();
    else draw_message();
    presentation->text_pixels = canvas;
    presentation->text_width = rect->width;
    presentation->text_height = rect->height;
    presentation->text_native = false;
    presentation->text_generation = ((uint64_t)3 << 48) + ++state.generation;
}

static void changed(void) { state.dirty = true; }

static void confirm(void)
{
    if (state.panel == PANEL_MESSAGE) {
        rr95_lan_message_cancel(&state.message);
        return;
    }
    if (!rr95_lan_list_choice(&state.list)) return;
    state.chosen = true;
    state.done = true;
}

static void cancel(void)
{
    if (state.panel == PANEL_MESSAGE) {
        rr95_lan_message_cancel(&state.message);
        return;
    }
    state.chosen = false;
    state.done = true;
}

static void move(int delta)
{
    if (state.panel == PANEL_LIST && rr95_lan_list_move(&state.list, delta)) changed();
}

static void key(WPARAM vk)
{
    switch (vk) {
    case VK_UP: case VK_NUMPAD8: case VK_LEFT: move(-1); break;
    case VK_DOWN: case VK_NUMPAD2: case VK_RIGHT: case VK_TAB: move(1); break;
    case VK_PRIOR: move(-VISIBLE_ROWS); break;
    case VK_NEXT: move(VISIBLE_ROWS); break;
    case VK_HOME: move(-RR95_LAN_MAX_RACES); break;
    case VK_END: move(RR95_LAN_MAX_RACES); break;
    case VK_RETURN: case VK_SPACE: confirm(); break;
    case VK_ESCAPE: case VK_BACK: cancel(); break;
    default: break;
    }
}

static void read_pad(RRPadState *pad)
{
    memset(pad, 0, sizeof *pad);
    shim_joystick_state(pad);
    state.pad_type = pad->type;
}

static void sync_mode(void)
{
    bool pad = rr_input_source_controller();
    if (pad != state.pad_mode) {
        state.pad_mode = pad;
        changed();
    }
}

static void apply_pad(PanelPadStep step)
{
    sync_mode();
    if (step.dx || step.dy) move(step.dy ? step.dy : step.dx);
    uint32_t pressed = step.pressed;
    if (!pressed) return;
    if (pressed & (1u << RR_PAD_SOUTH)) confirm();
    else if (pressed & ((1u << RR_PAD_EAST) | (1u << RR_PAD_BACK))) cancel();
    else if (pressed & (1u << RR_PAD_RIGHT_SHOULDER)) move(VISIBLE_ROWS);
    else if (pressed & (1u << RR_PAD_LEFT_SHOULDER)) move(-VISIBLE_ROWS);
}

static void poll_pad(void)
{
    RRPadState pad;
    read_pad(&pad);
    apply_pad(panel_input_poll(&state.input, &pad, rr95_now_ms()));
}

static const Hit *hit_at(float x, float y)
{
    float ox = 0, oy = 0;
    if (!state.have_rect || !g_shim.renderer || !g_shim.renderer_api->window_to_output ||
        g_shim.renderer_api->window_to_output(g_shim.renderer, x, y, &ox, &oy) != RR_OK)
        return NULL;
    POINT p = {(LONG)floorf(ox) - state.rect.x, (LONG)floorf(oy) - state.rect.y};
    for (int i = state.hit_count - 1; i >= 0; --i)
        if (PtInRect(&state.hits[i].rect, p)) return &state.hits[i];
    return NULL;
}

static void perform(int kind, int value)
{
    if (kind == HIT_ROW) {
        if (!rr95_lan_list_select(&state.list, value)) confirm();
        else changed();
    } else if (kind == HIT_OK) {
        confirm();
    } else if (kind == HIT_CANCEL) {
        cancel();
    }
}

static bool on_event(const RREvent *event)
{
    if (!state.running) return state.previous_event ? state.previous_event(event) : false;
    const Hit *hit;
    switch (event->type) {
    case RR_EVENT_FOCUS_LOST:
    case RR_EVENT_FOCUS_GAINED:
        panel_key_focus(&state.keys, event->type == RR_EVENT_FOCUS_GAINED);
        return false;
    case RR_EVENT_PAD_INPUT:
        if (!state.done) {
            RRPadState pad;
            read_pad(&pad);
            apply_pad(panel_input_event(&state.input, event, &pad, rr95_now_ms()));
        }
        return false; /* Keep capture's input state current; modal policy blocks its messages. */
    case RR_EVENT_MOUSE_MOVE:
        hit = hit_at(event->data.motion.x, event->data.motion.y);
        if (hit && hit->kind == HIT_ROW && rr95_lan_list_select(&state.list, hit->value)) changed();
        return true;
    case RR_EVENT_MOUSE_DOWN:
        if (event->data.button.button < 8) state.mouse_down |= 1u << event->data.button.button;
        if (event->data.button.button == RR_MOUSE_LEFT) {
            hit = hit_at(event->data.button.x, event->data.button.y);
            state.pressed_kind = hit ? hit->kind : HIT_NONE;
            state.pressed_value = hit ? hit->value : 0;
        }
        return true;
    case RR_EVENT_MOUSE_UP:
        if (event->data.button.button >= 8 || !(state.mouse_down & (1u << event->data.button.button))) return false;
        state.mouse_down &= ~(1u << event->data.button.button);
        if (event->data.button.button == RR_MOUSE_RIGHT) {
            cancel();
        } else if (event->data.button.button == RR_MOUSE_LEFT) {
            hit = hit_at(event->data.button.x, event->data.button.y);
            int kind = state.pressed_kind, value = state.pressed_value;
            state.pressed_kind = HIT_NONE;
            if (hit && hit->kind == kind && hit->value == value) perform(kind, value);
        }
        return true;
    case RR_EVENT_MOUSE_WHEEL:
        if (event->data.wheel.y) move(event->data.wheel.y > 0 ? -1 : 1);
        return true;
    default:
        return false;
    }
}

static void read_roster(void)
{
    RR95LanRace races[RR95_LAN_MAX_RACES];
    int count = 0;
    for (const RosterNode *node = state.roster ? *state.roster : NULL; node && count < RR95_LAN_MAX_RACES;
         node = node->pNext) {
        RR95LanRace *race = &races[count++];
        memset(race, 0, sizeof *race);
        memcpy(race->address, node->packet.abAddress, sizeof race->address);
        race->level = node->packet.bLevel;
        race->free_slots = node->packet.bFreeSlots;
        race->status = node->packet.bStatus;
        race->mode = node->packet.bMode;
        race->cars = node->packet.bCars;
        memcpy(race->name, node->packet.szName, sizeof node->packet.szName);
    }
    int before = state.list.count;
    if (rr95_lan_list_update(&state.list, races, count)) {
        if (count != before) shim_log("lan lobby: %d race%s listed", count, count == 1 ? "" : "s");
        changed();
    }
}

static void tick(void)
{
    if (state.panel == PANEL_LIST) {
        RosterTimerCallback(NULL, 0, 0, 0);
        read_roster();
    } else if (rr95_lan_message_done(&state.message, rr95_now_ms(), &state.message_result)) {
        state.done = true;
    }
}

static void run(void)
{
    state.running = true;
    g_shim.modal_panel = true;
    state.done = false;
    state.chosen = false;
    state.have_rect = false;
    state.pressed_kind = HIT_NONE;
    state.mouse_down = 0;
    panel_key_focus(&state.keys, true);
    RRPadState pad;
    read_pad(&pad);
    panel_input_start(&state.input, &pad, rr95_now_ms(), g_shim.platform_api->pad_input_events, true);
    state.pad_mode = rr_input_source_controller();
    changed();
    bool close = false;
    MSG close_message = {0};
    while (!state.done) {
        shim_pump_platform_events();
        MSG msg;
        while (!state.done && PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                PostQuitMessage((int)msg.wParam);
                if (state.panel == PANEL_MESSAGE) rr95_lan_message_finish(&state.message, RR95_LAN_MESSAGE_CANCELED);
                state.chosen = false;
                state.done = true;
                break;
            }
            if (msg.message == WM_CLOSE) {
                close = true;
                close_message = msg;
                if (state.panel == PANEL_MESSAGE) rr95_lan_message_finish(&state.message, RR95_LAN_MESSAGE_CANCELED);
                state.chosen = false;
                state.done = true;
                break;
            }
            if (msg.message >= WM_KEYFIRST && msg.message <= WM_KEYLAST) {
                uintptr_t vk = msg.wParam;
                if (panel_key_event(&state.keys, msg.message, &vk, msg.lParam, rr95_now_ms())) {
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
        if (!state.done) {
            uintptr_t vk = panel_key_poll(&state.keys, rr95_now_ms());
            if (vk) key(vk);
            poll_pad();
        }
        if (!state.done) tick();
        if (state.dirty) {
            state.dirty = false;
            shim_mark_display_dirty();
        }
        shim_present_if_dirty();
        if (!state.done && g_shim.platform) g_shim.platform_api->sleep_ms(g_shim.platform, 8);
    }
    if (state.panel == PANEL_MESSAGE) rr95_lan_message_done(&state.message, rr95_now_ms(), &state.message_result);
    uint64_t release_by = rr95_now_ms() + 1500;
    while (!close && g_shim.platform && rr95_now_ms() < release_by) {
        shim_pump_platform_events();
        read_pad(&pad);
        if (!pad.buttons) break;
        g_shim.platform_api->sleep_ms(g_shim.platform, 8);
    }
    state.running = false;
    g_shim.modal_panel = false;
    shim_mark_display_dirty();
    shim_present_if_dirty();
    if (close) PostMessageA(close_message.hwnd, WM_CLOSE, close_message.wParam, close_message.lParam);
}

static bool available(void)
{
    return !state.running && g_shim.renderer && GetCurrentThreadId() == g_shim.main_thread;
}

unsigned long rr95_lan_game_list(int transport, void *roster_head, void *chosen)
{
    if (!available() || !roster_head || !chosen) {
        shim_not_implemented("DialogBoxParamA", "the game list outside the menus");
        CloseBroadcastSocket();
        return 0;
    }
    state.panel = PANEL_LIST;
    state.transport = transport;
    state.roster = roster_head;
    rr95_lan_list_reset(&state.list);
    shim_log("lan lobby: looking for %s races", locale(transport));
    run();
    const RR95LanRace *race = state.chosen ? rr95_lan_list_choice(&state.list) : NULL;
    RosterNode *node = race ? *state.roster : NULL;
    while (node && memcmp(node->packet.abAddress, race->address, sizeof race->address)) node = node->pNext;
    if (node) {
        memcpy(chosen, &node->packet, sizeof node->packet);
        shim_log("lan lobby: joining %s", race->name);
    } else {
        shim_log("lan lobby: %s", state.chosen ? "the chosen race has gone" : "canceled");
    }
    state.panel = PANEL_NONE;
    state.roster = NULL;
    CloseBroadcastSocket();
    FreeRosterList();
    FreeIpxHostList();
    return node != NULL;
}

int rr95_lan_message_box(const unsigned char *buffer)
{
    bool cancelable = buffer && buffer[0];
    if (!available() || !buffer) {
        shim_not_implemented("DialogBoxParamA", "network messages outside the menus");
        return cancelable ? RR95_LAN_MESSAGE_CANCELED : RR95_LAN_MESSAGE_TIMED_OUT;
    }
    snprintf(state.message_text, sizeof state.message_text, "%s", (const char *)buffer + 1);
    state.panel = PANEL_MESSAGE;
    state.message_result = 0;
    rr95_lan_message_open(&state.message, cancelable, rr95_now_ms());
    shim_log("lan lobby: showing \"%s\"%s", state.message_text, cancelable ? " until canceled" : "");
    run();
    rr95_lan_message_close(&state.message);
    state.panel = PANEL_NONE;
    shim_log("lan lobby: message closed with %d", state.message_result);
    return state.message_result;
}

int rr95_lan_message_end(int result)
{
    return rr95_lan_message_finish(&state.message, result);
}

void rr95_lan_lobby_startup(void)
{
    if (g_shim.event_hook != on_event) {
        state.previous_event = g_shim.event_hook;
        g_shim.event_hook = on_event;
    }
    if (g_shim.layer_hook != layer) {
        state.previous_layer = g_shim.layer_hook;
        g_shim.layer_hook = layer;
    }
}
