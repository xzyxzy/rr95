#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "panel_kit.h"
#include "feature_files.h"
#include "paint.h"
#include "../app/display_strings.h"
#include "../renderer/detail_art.h"

uint32_t *panel_canvas;
int panel_width, panel_height;
double panel_unit = 1;
static HDC mask_dc;
static HBITMAP mask_bitmap;
static HGDIOBJ mask_original;
static uint32_t *mask;
static HFONT fonts[PANEL_FACES][FONT_CACHE];
static int font_sizes[PANEL_FACES][FONT_CACHE];
static const char *const faces[PANEL_FACES] = {"Futura Condensed Bold", "Futura Condensed Regular", "Badloc",
                                               "Wingdings"};

int panel_u(double value)
{
    return (int)lround(value * panel_unit);
}

void panel_fill_rect(int x0, int y0, int x1, int y1, uint32_t color)
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > panel_width) x1 = panel_width;
    if (y1 > panel_height) y1 = panel_height;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) rr95_blend(&panel_canvas[(size_t)y * panel_width + x], color, 255);
}

static double inside_rounded(double px, double py, double x0, double y0, double x1, double y1, double r)
{
    if (x1 <= x0 || y1 <= y0) return 0;
    double dx = 0, dy = 0, edge;
    if (px < x0 + r) dx = x0 + r - px;
    else if (px > x1 - r) dx = px - (x1 - r);
    if (py < y0 + r) dy = y0 + r - py;
    else if (py > y1 - r) dy = py - (y1 - r);
    if (dx > 0 && dy > 0) edge = r - sqrt(dx * dx + dy * dy);
    else edge = fmin(fmin(px - x0, x1 - px), fmin(py - y0, y1 - py));
    edge += 0.5;
    return edge < 0 ? 0 : edge > 1 ? 1 : edge;
}

double panel_rounded_coverage(int px, int py, int x0, int y0, int x1, int y1, int r)
{
    if (px < x0 || py < y0 || px >= x1 || py >= y1) return 0;
    if (r <= 0) return 1;
    bool left = px < x0 + r, right = px >= x1 - r, top = py < y0 + r, bottom = py >= y1 - r;
    if (!((left || right) && (top || bottom))) return 1;
    return inside_rounded(px + 0.5, py + 0.5, x0, y0, x1, y1, r);
}

void panel_fill_rounded(int x, int y, int w, int h, int r, uint32_t color)
{
    int x1 = x + w, y1 = y + h;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    for (int py = y < 0 ? 0 : y; py < y1 && py < panel_height; ++py) {
        uint32_t *row = panel_canvas + (size_t)py * panel_width;
        bool corner = py < y + r || py >= y1 - r;
        for (int px = x < 0 ? 0 : x; px < x1 && px < panel_width; ++px) {
            if (!corner || (px >= x + r && px < x1 - r)) {
                rr95_blend(&row[px], color, 255);
                continue;
            }
            double c = panel_rounded_coverage(px, py, x, y, x1, y1, r);
            if (c > 0) rr95_blend(&row[px], color, (unsigned)lround(c * 255));
        }
    }
}

void panel_stroke_rounded(int x, int y, int w, int h, int r, int t, uint32_t color, int dash)
{
    int x1 = x + w, y1 = y + h;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    int band = r > t ? r : t, inner = r > t ? r - t : 0;
    for (int py = y < 0 ? 0 : y; py < y1 && py < panel_height; ++py) {
        uint32_t *row = panel_canvas + (size_t)py * panel_width;
        bool edge_row = py < y + band || py >= y1 - band;
        for (int px = x < 0 ? 0 : x; px < x1 && px < panel_width; ++px) {
            if (!edge_row && px >= x + band && px < x1 - band) {
                px = x1 - band - 1;
                continue;
            }
            double c = panel_rounded_coverage(px, py, x, y, x1, y1, r) -
                       panel_rounded_coverage(px, py, x + t, y + t, x1 - t, y1 - t, inner);
            if (c <= 0) continue;
            if (dash) {
                double cx = px + 0.5, cy = py + 0.5;
                double horizontal = fmin(cy - y, y1 - cy), vertical = fmin(cx - x, x1 - cx);
                int along = horizontal < vertical ? px - x : py - y;
                if ((along / dash) & 1) continue;
            }
            rr95_blend(&row[px], color, (unsigned)lround(c * 255));
        }
    }
}

void panel_fill_triangle(double ax, double ay, double bx, double by, double cx, double cy, uint32_t color)
{
    int x0 = (int)floor(fmin(ax, fmin(bx, cx))), x1 = (int)ceil(fmax(ax, fmax(bx, cx)));
    int y0 = (int)floor(fmin(ay, fmin(by, cy))), y1 = (int)ceil(fmax(ay, fmax(by, cy)));
    double area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
    if (!area) return;
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < panel_height; ++y)
        for (int x = x0 < 0 ? 0 : x0; x < x1 && x < panel_width; ++x) {
            int inside = 0;
            for (int sy = 0; sy < 4; ++sy)
                for (int sx = 0; sx < 4; ++sx) {
                    double px = x + (sx + 0.5) / 4, py = y + (sy + 0.5) / 4;
                    double w0 = ((bx - px) * (cy - py) - (by - py) * (cx - px)) / area;
                    double w1 = ((cx - px) * (ay - py) - (cy - py) * (ax - px)) / area;
                    double w2 = 1 - w0 - w1;
                    inside += w0 >= 0 && w1 >= 0 && w2 >= 0;
                }
            if (inside) rr95_blend(&panel_canvas[(size_t)y * panel_width + x], color, (unsigned)(inside * 255 / 16));
        }
}

void panel_swap(PanelCanvas *other)
{
    PanelCanvas mine = {panel_canvas, panel_width, panel_height, panel_unit, mask_dc, mask_bitmap, mask_original, mask};
    panel_canvas = other->pixels;
    panel_width = other->width;
    panel_height = other->height;
    panel_unit = other->unit > 0 ? other->unit : 1;
    mask_dc = other->dc;
    mask_bitmap = other->bitmap;
    mask_original = other->original;
    mask = other->mask;
    *other = mine;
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

bool panel_ensure_canvas(int width, int height)
{
    if (panel_canvas && mask_dc && width == panel_width && height == panel_height) return true;
    release_mask();
    free(panel_canvas);
    panel_canvas = malloc((size_t)width * height * 4);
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
    if (!panel_canvas || !mask_bitmap) {
        free(panel_canvas);
        panel_canvas = NULL;
        if (mask_bitmap) DeleteObject(mask_bitmap);
        if (mask_dc) DeleteDC(mask_dc);
        mask_dc = NULL;
        mask_bitmap = NULL;
        panel_width = panel_height = 0;
        return false;
    }
    mask_original = SelectObject(mask_dc, mask_bitmap);
    mask = bits;
    panel_width = width;
    panel_height = height;
    SetBkMode(mask_dc, TRANSPARENT);
    SetTextColor(mask_dc, RGB(255, 255, 255));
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
    fonts[face][slot] = CreateFontA(-px, 0, 0, 0, FW_NORMAL, 0, 0, 0,
                                    face == PANEL_SYMBOL ? SYMBOL_CHARSET : ANSI_CHARSET, OUT_TT_PRECIS,
                                    CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, faces[face]);
    font_sizes[face][slot] = px;
    return fonts[face][slot];
}

int panel_text_width(const char *text, int face, int px)
{
    if (!mask_dc || !text) return 0;
    HGDIOBJ old = SelectObject(mask_dc, font(face, px));
    SIZE size = {0, 0};
    GetTextExtentPoint32A(mask_dc, text, (int)strlen(text), &size);
    SelectObject(mask_dc, old);
    return size.cx;
}

void panel_text(const char *value, int x0, int y0, int x1, int y1, int face, int px, uint32_t color, UINT format)
{
    if (!value || !*value || !mask_dc) return;
    RECT r = {x0, y0, x1, y1}, box = r;
    if (box.left < 0) box.left = 0;
    if (box.top < 0) box.top = 0;
    if (box.right > panel_width) box.right = panel_width;
    if (box.bottom > panel_height) box.bottom = panel_height;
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
            unsigned coverage = (mask[(size_t)y * panel_width + x] >> 8) & 255;
            if (coverage) rr95_blend(&panel_canvas[(size_t)y * panel_width + x], color, coverage);
        }
}

int panel_text_height(const char *value, int width, int face, int px)
{
    if (!mask_dc || !value) return 0;
    HGDIOBJ old = SelectObject(mask_dc, font(face, px));
    RECT r = {0, 0, width, 0};
    DrawTextA(mask_dc, value, -1, &r, DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX | DT_CENTER);
    SelectObject(mask_dc, old);
    return r.bottom;
}

void panel_image_free(PanelImage *image)
{
    free(image->pixels);
    free(image->scaled);
    memset(image, 0, sizeof *image);
}

bool panel_load_file(const char *path, PanelImage *full)
{
    uint32_t width = 0, height = 0;
    if (!rr95_load_premultiplied_png(path, &full->pixels, &width, &height)) return false;
    full->width = (int)width;
    full->height = (int)height;
    return true;
}

static void downscale(const uint32_t *src, int sw, int sh, uint32_t *dst, int dw, int dh)
{
    for (int y = 0; y < dh; ++y) {
        int y0 = y * sh / dh, y1 = (y + 1) * sh / dh;
        if (y1 <= y0) y1 = y0 + 1;
        for (int x = 0; x < dw; ++x) {
            int x0 = x * sw / dw, x1 = (x + 1) * sw / dw;
            if (x1 <= x0) x1 = x0 + 1;
            unsigned a = 0, r = 0, g = 0, b = 0, n = 0;
            for (int sy = y0; sy < y1 && sy < sh; ++sy)
                for (int sx = x0; sx < x1 && sx < sw; ++sx) {
                    uint32_t p = src[(size_t)sy * sw + sx];
                    a += p >> 24;
                    r += (p >> 16) & 255;
                    g += (p >> 8) & 255;
                    b += p & 255;
                    ++n;
                }
            dst[(size_t)y * dw + x] = n ? (a / n) << 24 | (r / n) << 16 | (g / n) << 8 | b / n : 0;
        }
    }
}

static void upscale(const uint32_t *src, int sw, int sh, uint32_t *dst, int dw, int dh)
{
    for (int y = 0; y < dh; ++y) {
        double fy = (y + 0.5) * sh / dh - 0.5;
        if (fy < 0) fy = 0;
        int iy = (int)fy, ny = iy + 1 < sh ? iy + 1 : iy;
        double wy = fy - iy;
        for (int x = 0; x < dw; ++x) {
            double fx = (x + 0.5) * sw / dw - 0.5;
            if (fx < 0) fx = 0;
            int ix = (int)fx, nx = ix + 1 < sw ? ix + 1 : ix;
            double wx = fx - ix;
            uint32_t a = src[(size_t)iy * sw + ix], b = src[(size_t)iy * sw + nx];
            uint32_t c = src[(size_t)ny * sw + ix], d = src[(size_t)ny * sw + nx];
            uint32_t out = 0;
            for (int shift = 0; shift < 32; shift += 8) {
                double v = ((a >> shift) & 255) * (1 - wx) * (1 - wy) + ((b >> shift) & 255) * wx * (1 - wy) +
                           ((c >> shift) & 255) * (1 - wx) * wy + ((d >> shift) & 255) * wx * wy;
                out |= (uint32_t)lround(v) << shift;
            }
            dst[(size_t)y * dw + x] = out;
        }
    }
}

void panel_resample(const uint32_t *src, int sw, int sh, uint32_t *dst, int dw, int dh)
{
    if (sw >= dw && sh >= dh) downscale(src, sw, sh, dst, dw, dh);
    else upscale(src, sw, sh, dst, dw, dh);
}

void panel_draw_image(PanelImage *image, int x, int y, int w, int h, int clip_radius, double shade, bool gray)
{
    if (!image || !image->pixels || w <= 0 || h <= 0) return;
    if (!image->scaled || image->scaled_width != w || image->scaled_height != h) {
        free(image->scaled);
        image->scaled = malloc((size_t)w * h * 4);
        if (!image->scaled) return;
        panel_resample(image->pixels, image->width, image->height, image->scaled, w, h);
        image->scaled_width = w;
        image->scaled_height = h;
    }
    unsigned shade_scale = (unsigned)lround(shade * 256);
    bool plain = !gray && shade_scale == 256;
    for (int py = 0; py < h; ++py) {
        int ty = y + py;
        if (ty < 0 || ty >= panel_height) continue;
        bool corner_row = clip_radius > 0 && (py < clip_radius || py >= h - clip_radius);
        const uint32_t *source = image->scaled + (size_t)py * w;
        uint32_t *row = panel_canvas + (size_t)ty * panel_width;
        for (int px = 0; px < w; ++px) {
            int tx = x + px;
            if (tx < 0 || tx >= panel_width) continue;
            uint32_t p = source[px];
            unsigned alpha = p >> 24;
            if (!alpha) continue;
            unsigned coverage = alpha;
            if (corner_row && (px < clip_radius || px >= w - clip_radius)) {
                double c = panel_rounded_coverage(tx, ty, x, y, x + w, y + h, clip_radius);
                if (c <= 0) continue;
                coverage = (unsigned)lround(c * alpha);
            }
            unsigned r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255;
            if (alpha != 255) {
                r = r * 255 / alpha;
                g = g * 255 / alpha;
                b = b * 255 / alpha;
            }
            if (!plain) {
                if (gray) {
                    int l = (int)(77 * r + 150 * g + 29 * b) >> 8;
                    r = (unsigned)(l + (((int)r - l) >> 2));
                    g = (unsigned)(l + (((int)g - l) >> 2));
                    b = (unsigned)(l + (((int)b - l) >> 2));
                }
                r = r * shade_scale >> 8;
                g = g * shade_scale >> 8;
                b = b * shade_scale >> 8;
                if (r > 255) r = 255;
                if (g > 255) g = 255;
                if (b > 255) b = 255;
            }
            rr95_blend(&row[tx], 0xff000000u | r << 16 | g << 8 | b, coverage);
        }
    }
}

static PanelImage *glyph(const char *name)
{
    typedef struct Glyph {
        char name[48];
        PanelImage image;
    } Glyph;
    static Glyph glyphs[24];
    static int count;
    for (int i = 0; i < count; ++i)
        if (!strcmp(glyphs[i].name, name)) return glyphs[i].image.pixels ? &glyphs[i].image : NULL;
    if (count >= (int)(sizeof glyphs / sizeof glyphs[0])) return NULL;
    Glyph *entry = &glyphs[count++];
    snprintf(entry->name, sizeof entry->name, "%s", name);
    char relative[MAX_PATH], path[MAX_PATH * 2], legacy[MAX_PATH * 2];
    snprintf(relative, sizeof relative, "rr95data/UI/GLYPHS/%s.png", name);
    rr95_exe_path(path, sizeof path, relative);
    snprintf(relative, sizeof relative, "rr95data/glyphs/%s.png", name);
    rr95_exe_path(legacy, sizeof legacy, relative);
    PanelImage full;
    memset(&full, 0, sizeof full);
    if (!panel_load_file(path, &full) && !panel_load_file(legacy, &full)) return NULL;
    int left = full.width, top = full.height, right = -1, bottom = -1;
    for (int y = 0; y < full.height; ++y)
        for (int x = 0; x < full.width; ++x)
            if (full.pixels[(size_t)y * full.width + x] >> 24 > 8) {
                if (x < left) left = x;
                if (x > right) right = x;
                if (y < top) top = y;
                if (y > bottom) bottom = y;
            }
    if (right < left || bottom < top) {
        free(full.pixels);
        return NULL;
    }
    int w = right - left + 1, h = bottom - top + 1;
    entry->image.pixels = malloc((size_t)w * h * 4);
    if (entry->image.pixels) {
        for (int y = 0; y < h; ++y)
            memcpy(entry->image.pixels + (size_t)y * w, full.pixels + (size_t)(top + y) * full.width + left,
                   (size_t)w * 4);
        entry->image.width = w;
        entry->image.height = h;
    }
    free(full.pixels);
    return entry->image.pixels ? &entry->image : NULL;
}

int panel_glyph(const char *name, int x, int y, int height, bool draw)
{
    PanelImage *image = glyph(name);
    if (!image) return 0;
    int w = rr95_at_least_one(image->width * height / image->height);
    if (draw) panel_draw_image(image, x, y, w, height, -1, 1.0, false);
    return w;
}

int panel_keycap(int x, int y, const char *label, bool draw)
{
    int h = panel_u(22), w = panel_text_width(label, PANEL_BOLD, panel_u(13)) + panel_u(14);
    if (w < h) w = h;
    if (draw) {
        panel_fill_rounded(x, y, w, h, panel_u(4), 0xff34343cu);
        panel_stroke_rounded(x, y, w, h, panel_u(4), rr95_at_least_one(panel_u(1)), 0xff5a5a66u, 0);
        panel_text(label, x, y, x + w, y + h, PANEL_BOLD, panel_u(13), PANEL_WHITE,
                   DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    return w;
}

int panel_arrows(int x, int y, bool draw)
{
    int h = panel_u(22), w = panel_u(44);
    if (!draw) return w;
    panel_fill_rounded(x, y, w, h, panel_u(4), 0xff34343cu);
    panel_stroke_rounded(x, y, w, h, panel_u(4), rr95_at_least_one(panel_u(1)), 0xff5a5a66u, 0);
    double cy = y + h / 2.0, s = panel_u(4.5), cx = x + w / 2.0;
    panel_fill_triangle(cx - panel_u(13) - s, cy, cx - panel_u(13) + s, cy - s, cx - panel_u(13) + s, cy + s,
                        PANEL_WHITE);
    panel_fill_triangle(cx + panel_u(13) + s, cy, cx + panel_u(13) - s, cy - s, cx + panel_u(13) - s, cy + s,
                        PANEL_WHITE);
    panel_fill_triangle(cx, cy - s - panel_u(1) - s, cx - s, cy - panel_u(1), cx + s, cy - panel_u(1), PANEL_WHITE);
    panel_fill_triangle(cx, cy + s + panel_u(1) + s, cx - s, cy + panel_u(1), cx + s, cy + panel_u(1), PANEL_WHITE);
    return w;
}

int panel_pad_button(int x, int y, const char *label, uint32_t color, bool draw)
{
    int size = panel_u(22);
    if (draw) {
        panel_fill_rounded(x, y, size, size, size / 2, color);
        panel_text(label, x, y, x + size, y + size, PANEL_BOLD, panel_u(14), PANEL_WHITE,
                   DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    return size;
}

static void pad_names(RRPadType type, const char **folder, const char **prefix, bool *ps)
{
    *ps = type >= RR_PAD_TYPE_PS3 && type <= RR_PAD_TYPE_PS5;
    bool ps5 = type == RR_PAD_TYPE_PS5;
    *folder = ps5 ? "ps5" : *ps ? "ps4" : "xbox";
    *prefix = ps5 ? "PS5" : *ps ? "PS4" : "XboxSeriesX";
}

static int glyph_pair(const char *first, const char *second, int x, int y, int h, bool draw)
{
    int w = panel_glyph(first, x, y, h, draw);
    if (!w) return 0;
    int step = panel_glyph(second, x + w + panel_u(2), y, h, draw);
    return step ? w + panel_u(2) + step : 0;
}

static int key_glyphs(int x, int y, PanelKey key, bool pad, RRPadType type, bool draw)
{
    int h = panel_u(22), w = 0;
    char name[64], other[64];
    if (pad) {
        const char *folder, *prefix;
        bool ps;
        pad_names(type, &folder, &prefix, &ps);
        if (key == PANEL_KEY_TURN || key == PANEL_KEY_ADJUST) {
            bool turn = key == PANEL_KEY_TURN;
            snprintf(name, sizeof name, "%s/%s_%s", folder, prefix, turn ? (ps ? "L1" : "LB") : (ps ? "L2" : "LT"));
            snprintf(other, sizeof other, "%s/%s_%s", folder, prefix, turn ? (ps ? "R1" : "RB") : (ps ? "R2" : "RT"));
            return glyph_pair(name, other, x, y, h, draw);
        }
        const char *stem = key == PANEL_KEY_MOVE ? "Dpad" : key == PANEL_KEY_ACCEPT ? (ps ? "Cross" : "A") :
                           key == PANEL_KEY_DELETE ? (ps ? "Square" : "X") :
                           key == PANEL_KEY_SPIN ? "Right_Stick_Click" : (ps ? "Circle" : "B");
        snprintf(name, sizeof name, "%s/%s_%s", folder, prefix, stem);
        return panel_glyph(name, x, y, h, draw);
    }
    if (key == PANEL_KEY_MOVE) {
        static const char *const keys[] = {"Arrow_Left", "Arrow_Up", "Arrow_Down", "Arrow_Right"};
        for (int i = 0; i < 4; ++i) {
            snprintf(name, sizeof name, "keyboard/%s_Key_Dark", keys[i]);
            int step = panel_glyph(name, x + w, y, h, draw);
            if (!step) return 0;
            w += step + (i < 3 ? panel_u(1) : 0);
        }
        return w;
    }
    if (key == PANEL_KEY_TURN) return glyph_pair("keyboard/Bracket_Left_Key_Dark", "keyboard/Bracket_Right_Key_Dark",
                                                 x, y, h, draw);
    if (key == PANEL_KEY_ADJUST) return glyph_pair("keyboard/Minus_Key_Dark", "keyboard/Plus_Key_Dark", x, y, h, draw);
    snprintf(name, sizeof name, "keyboard/%s_Key_Dark",
             key == PANEL_KEY_ACCEPT ? "Enter" : key == PANEL_KEY_DELETE ? "Del" :
                                                        key == PANEL_KEY_SPIN ? "S" : "Esc");
    return panel_glyph(name, x, y, h, draw);
}

int panel_key(int x, int y, PanelKey key, bool pad, RRPadType type, bool draw)
{
    int drawn = key_glyphs(x, y, key, pad, type, draw);
    if (drawn) return drawn;
    if (pad) {
        bool ps;
        const char *folder, *prefix;
        pad_names(type, &folder, &prefix, &ps);
        if (key == PANEL_KEY_MOVE) return panel_keycap(x, y, rr_display_text(RR_TEXT_SAVE_DPAD), draw);
        if (key == PANEL_KEY_TURN) return panel_keycap(x, y, ps ? "L1 R1" : "LB RB", draw);
        if (key == PANEL_KEY_ADJUST) return panel_keycap(x, y, ps ? "L2 R2" : "LT RT", draw);
        if (key == PANEL_KEY_ACCEPT) return panel_pad_button(x, y, "A", 0xff3c9c48u, draw);
        if (key == PANEL_KEY_DELETE) return panel_pad_button(x, y, "X", 0xff2f78c8u, draw);
        if (key == PANEL_KEY_SPIN) return panel_keycap(x, y, ps ? "R3" : "RS", draw);
        return panel_pad_button(x, y, "B", 0xffc8433au, draw);
    }
    if (key == PANEL_KEY_MOVE) return panel_arrows(x, y, draw);
    if (key == PANEL_KEY_TURN) return panel_keycap(x, y, "[ ]", draw);
    if (key == PANEL_KEY_ADJUST) return panel_keycap(x, y, "- +", draw);
    if (key == PANEL_KEY_SPIN) return panel_keycap(x, y, "S", draw);
    return panel_keycap(x, y,
                        rr_display_text(key == PANEL_KEY_ACCEPT ? RR_TEXT_SAVE_KEY_ENTER : key == PANEL_KEY_DELETE ?
                                              RR_TEXT_SAVE_KEY_DEL : RR_TEXT_SAVE_KEY_ESC), draw);
}
