#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "grudge_sheet.h"
#include "feature_files.h"
#include "grudges.h"
#include "paint.h"
#include "../shim/shim.h"
#include "../app/display_strings.h"
#include "MENUINPUT.H"
#include "SCREENFLOW.H"

char *__fastcall GetBikerName(BYTE bCharacter);
extern DWORD g_dwGameMode;
extern char g_szChatArtName[MAX_PATH];
extern char g_pBackupBuffer[MAX_PATH];

#define UI_FOLDER "rr95data\\UI\\"
#define PAPER_FILE "paper.png"
#define HEADING_FILE "grudge-heading.png"
#define HAND_FILE "handwriting.png"
#define HAND_TABLE "handwriting.txt"
#define HEADING word(WORD_HEADING)
#define PAL_WORD word(WORD_PAL)
#define DEAD_WORD word(WORD_DEAD)
#define NAME_FACE "Futura Condensed Bold"
#define INK 0xe62a2119u
#define RED_INK 0xe0a3241au
#define DEAD_INK 0xf07a1410u
#define SHADOW 0x8c000000u

enum { GAME_HEIGHT = 480, MIN_HEIGHT = 240, MAX_SIZE = 8192, SUPER = 4, MAX_PIECES = 32, TALLY_KINDS = 8 };

static const double sheet_size[2] = {122, 152};
static const double text_area[4] = {0.18, 0.07, 0.91, 0.95};
static const double heading_share = 0.17;
static const double corner_margin = 8;
static const double tilt_degrees = 1.0;
static const double shadow_offset[2] = {2.2, 3.0};
static const double shadow_blur = 2.4;
static const double hand_line = 82;
static const double baseline_share = 0.78;

typedef struct Picture {
    uint32_t *pixels;
    int width, height;
} Picture;

typedef struct Piece {
    char name[16];
    int x, y, w, h, base;
} Piece;

typedef struct Look {
    RRGrudge rows[RR95_GRUDGE_RIDERS];
    int count, shown, height;
    unsigned language;
} Look;

enum { WORD_HEADING, WORD_PAL, WORD_DEAD, WORD_COUNT, LANGUAGES = 6 };
static const char *const words[LANGUAGES][WORD_COUNT] = {
    {"Bad Blood", "pal", "wants you dead"},
    {"Böses Blut", "Kumpel", "will dich tot sehen"},
    {"Rancunes", "pote", "veut ta peau"},
    {"Rancori", "amico", "ti vuole morto"},
    {"Mala sangre", "colega", "te quiere muerto"},
    {"Pahaa verta", "kaveri", "haluaa sinut hengiltä"},
};

static unsigned language(void)
{
    unsigned value = rr_display_language();
    return value < LANGUAGES ? value : 0;
}

static const char *word(int which)
{
    static char converted[WORD_COUNT][64];
    rr_display_ansi(words[language()][which], converted[which], sizeof converted[which]);
    return converted[which];
}

static struct {
    char ui_folder[MAX_PATH * 2];
    bool art_tried, have_look;
    Picture paper, heading, hand, piece;
    Piece pieces[MAX_PIECES];
    int piece_count, tally_count;
    Look look;
    int piece_width, piece_height, pad, rotated_width, rotated_height;
    uint32_t *canvas;
    int canvas_width, canvas_height;
    const uint32_t *base_pixels;
    uint32_t base_width, base_height;
    uint64_t base_generation, generation;
    bool base_native, composed;
    void (*previous)(const RRRect *rect, RRPresentation *presentation);
} sheet;

static uint32_t *page;
static uint8_t *coverage;
static int page_width, page_height;
static HDC mask_dc;
static HBITMAP mask_bitmap;
static HGDIOBJ mask_original;
static uint32_t *mask;

static void over(uint32_t *dst, uint32_t src)
{
    unsigned a = src >> 24;
    if (!a) return;
    if (a == 255) {
        *dst = src;
        return;
    }
    unsigned keep = 255 - a, old = *dst;
    unsigned r = ((src >> 16) & 255) + rr95_scale255((old >> 16) & 255, keep);
    unsigned g = ((src >> 8) & 255) + rr95_scale255((old >> 8) & 255, keep);
    unsigned b = (src & 255) + rr95_scale255(old & 255, keep);
    unsigned alpha = a + rr95_scale255(old >> 24, keep);
    *dst = (alpha > 255 ? 255 : alpha) << 24 | (r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 |
           (b > 255 ? 255 : b);
}

static double wobble(int a, int b)
{
    uint32_t h = (uint32_t)a * 2654435761u ^ (uint32_t)(b + 0x9e37) * 2246822519u;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return (h & 0xffff) / 32767.5 - 1;
}

static double clamp01(double value)
{
    return value < 0 ? 0 : value > 1 ? 1 : value;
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

static uint32_t sample(const uint32_t *src, int sw, int sh, double fx, double fy)
{
    int ix = (int)floor(fx), iy = (int)floor(fy);
    double wx = fx - ix, wy = fy - iy;
    double acc[4] = {0, 0, 0, 0};
    for (int k = 0; k < 4; ++k) {
        int x = ix + (k & 1), y = iy + (k >> 1);
        if (x < 0 || y < 0 || x >= sw || y >= sh) continue;
        double w = (k & 1 ? wx : 1 - wx) * (k >> 1 ? wy : 1 - wy);
        uint32_t p = src[(size_t)y * sw + x];
        for (int c = 0; c < 4; ++c) acc[c] += ((p >> (c * 8)) & 255) * w;
    }
    uint32_t out = 0;
    for (int c = 0; c < 4; ++c) out |= (uint32_t)lround(acc[c] > 255 ? 255 : acc[c]) << (c * 8);
    return out;
}

static void resample(const uint32_t *src, int sw, int sh, uint32_t *dst, int dw, int dh)
{
    if (sw >= dw && sh >= dh) {
        downscale(src, sw, sh, dst, dw, dh);
        return;
    }
    for (int y = 0; y < dh; ++y)
        for (int x = 0; x < dw; ++x)
            dst[(size_t)y * dw + x] = sample(src, sw, sh, (x + 0.5) * sw / dw - 0.5, (y + 0.5) * sh / dh - 0.5);
}

static bool load_picture(const char *path, Picture *out)
{
    uint32_t width = 0, height = 0;
    if (!rr95_load_premultiplied_png(path, &out->pixels, &width, &height)) return false;
    out->width = (int)width;
    out->height = (int)height;
    return true;
}

static bool ui_path(const char *file, char *out, size_t size)
{
    return sheet.ui_folder[0] && snprintf(out, size, "%s%s", sheet.ui_folder, file) < (int)size;
}

static const Piece *find_piece(const char *name)
{
    for (int i = 0; name && i < sheet.piece_count; ++i)
        if (!_stricmp(sheet.pieces[i].name, name)) return &sheet.pieces[i];
    return NULL;
}

static void load_hand(void)
{
    char path[MAX_PATH * 2];
    if (!ui_path(HAND_TABLE, path, sizeof path)) return;
    FILE *file = fopen(path, "r");
    if (!file) return;
    char line[128];
    while (sheet.piece_count < MAX_PIECES && fgets(line, sizeof line, file)) {
        Piece piece;
        if (sscanf(line, "%15s %d %d %d %d %d", piece.name, &piece.x, &piece.y, &piece.w, &piece.h, &piece.base) == 6 &&
            piece.x >= 0 && piece.y >= 0 && piece.w > 0 && piece.h > 0)
            sheet.pieces[sheet.piece_count++] = piece;
    }
    fclose(file);
    if (!ui_path(HAND_FILE, path, sizeof path) || !load_picture(path, &sheet.hand)) {
        sheet.piece_count = 0;
        return;
    }
    int kept = 0;
    for (int i = 0; i < sheet.piece_count; ++i) {
        const Piece *piece = &sheet.pieces[i];
        if (piece->x + piece->w <= sheet.hand.width && piece->y + piece->h <= sheet.hand.height)
            sheet.pieces[kept++] = *piece;
    }
    sheet.piece_count = kept;
    while (sheet.tally_count < TALLY_KINDS) {
        char name[24];
        snprintf(name, sizeof name, "tally%d", sheet.tally_count);
        if (!find_piece(name)) break;
        ++sheet.tally_count;
    }
    if (!find_piece("pal") || !sheet.tally_count) {
        sheet.piece_count = 0;
        sheet.tally_count = 0;
    }
    shim_log("grudge sheet: %d handwritten pieces from %s", sheet.piece_count, path);
}

static void load_art(void)
{
    if (sheet.art_tried) return;
    sheet.art_tried = true;
    char path[MAX_PATH * 2];
    if (!ui_path(PAPER_FILE, path, sizeof path) || !load_picture(path, &sheet.paper))
        shim_log("grudge sheet: no readable paper in %s, drawing plain paper", sheet.ui_folder);
    if (ui_path(HEADING_FILE, path, sizeof path) && load_picture(path, &sheet.heading))
        shim_log("grudge sheet: heading from %s", path);
    load_hand();
}

static double ragged(double t, double u, int seed)
{
    return u * (3.2 + 1.3 * sin(t / (7.0 * u) + seed) + 0.7 * sin(t / (2.3 * u) + seed * 1.7) +
                0.6 * wobble((int)(t / (1.6 * u)), seed));
}

static void plain_paper(double u)
{
    for (int y = 0; y < page_height; ++y)
        for (int x = 0; x < page_width; ++x) {
            double left = x + 0.5 - ragged(y, u, 1), right = page_width - x - 0.5 - ragged(y, u, 2);
            double top = y + 0.5 - ragged(x, u, 3), bottom = page_height - y - 0.5 - ragged(x, u, 4);
            double edge = fmin(fmin(left, right), fmin(top, bottom));
            double alpha = clamp01(edge + 0.5);
            if (alpha <= 0) {
                page[(size_t)y * page_width + x] = 0;
                continue;
            }
            double aged = 1 - 0.16 * exp(-edge / (9 * u));
            double crease = 0.025 * sin((x * 0.8 + y * 0.35) / (17 * u)) + 0.02 * sin((x * -0.4 + y) / (29 * u));
            double light = clamp01(aged + crease + 0.012 * wobble(x, y));
            unsigned a = (unsigned)lround(alpha * 255);
            unsigned r = (unsigned)lround(232 * light * alpha), g = (unsigned)lround(223 * light * alpha),
                     b = (unsigned)lround(200 * light * alpha);
            page[(size_t)y * page_width + x] = a << 24 | r << 16 | g << 8 | b;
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

static bool page_buffers(int width, int height)
{
    release_mask();
    free(page);
    free(coverage);
    page = calloc((size_t)width * height, 4);
    coverage = calloc((size_t)width * height, 1);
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
    if (!page || !coverage || !mask_bitmap) {
        free(page);
        free(coverage);
        page = NULL;
        coverage = NULL;
        if (mask_bitmap) DeleteObject(mask_bitmap);
        if (mask_dc) DeleteDC(mask_dc);
        mask_dc = NULL;
        mask_bitmap = NULL;
        return false;
    }
    mask_original = SelectObject(mask_dc, mask_bitmap);
    mask = bits;
    page_width = width;
    page_height = height;
    SetBkMode(mask_dc, TRANSPARENT);
    SetTextColor(mask_dc, RGB(255, 255, 255));
    return true;
}

static HFONT make_font(const char *face, int px, bool heavy)
{
    return CreateFontA(-(px < 6 ? 6 : px), 0, 0, 0, heavy ? FW_BOLD : FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_TT_PRECIS,
                       CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
}

static int text_width(const char *value, const char *face, int px, bool heavy)
{
    HFONT font = make_font(face, px * SUPER, heavy);
    HGDIOBJ old = SelectObject(mask_dc, font);
    SIZE size = {0, 0};
    GetTextExtentPoint32A(mask_dc, value, (int)strlen(value), &size);
    SelectObject(mask_dc, old);
    DeleteObject(font);
    return (size.cx + SUPER - 1) / SUPER;
}

static int fitting_size(const char *value, const char *face, int px, int width, bool heavy)
{
    while (px > 6 && text_width(value, face, px, heavy) > width) --px;
    return px;
}

static void ink_text(const char *value, int x0, int y0, int x1, int y1, const char *face, int px, bool heavy,
                     uint32_t color)
{
    RECT box = {x0, y0, x1, y1};
    if (box.left < 0) box.left = 0;
    if (box.top < 0) box.top = 0;
    if (box.right > page_width) box.right = page_width;
    if (box.bottom > page_height) box.bottom = page_height;
    if (box.right <= box.left || box.bottom <= box.top) return;
    int bw = box.right - box.left, bh = box.bottom - box.top;
    BITMAPINFO info;
    memset(&info, 0, sizeof info);
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = bw * SUPER;
    info.bmiHeader.biHeight = -bh * SUPER;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP bitmap = dc ? CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, NULL, 0) : NULL;
    if (!bitmap) {
        if (dc) DeleteDC(dc);
        return;
    }
    HGDIOBJ old_bitmap = SelectObject(dc, bitmap);
    memset(bits, 0, (size_t)bw * bh * SUPER * SUPER * 4);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    HFONT font = make_font(face, px * SUPER, heavy);
    HGDIOBJ old_font = SelectObject(dc, font);
    RECT big = {(x0 - box.left) * SUPER, (y0 - box.top) * SUPER, (x1 - box.left) * SUPER, (y1 - box.top) * SUPER};
    DrawTextA(dc, value, -1, &big, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    GdiFlush();
    const uint32_t *pixels = bits;
    for (int y = 0; y < bh; ++y)
        for (int x = 0; x < bw; ++x) {
            unsigned sum = 0;
            for (int sy = 0; sy < SUPER; ++sy)
                for (int sx = 0; sx < SUPER; ++sx)
                    sum += (pixels[(size_t)(y * SUPER + sy) * bw * SUPER + x * SUPER + sx] >> 8) & 255;
            unsigned amount = sum / (SUPER * SUPER);
            if (amount) rr95_blend(&page[(size_t)(box.top + y) * page_width + box.left + x], color, amount);
        }
    SelectObject(dc, old_font);
    DeleteObject(font);
    SelectObject(dc, old_bitmap);
    DeleteObject(bitmap);
    DeleteDC(dc);
}

static void stroke(double x0, double y0, double x1, double y1, double radius)
{
    int bx0 = (int)floor(fmin(x0, x1) - radius - 1), bx1 = (int)ceil(fmax(x0, x1) + radius + 1);
    int by0 = (int)floor(fmin(y0, y1) - radius - 1), by1 = (int)ceil(fmax(y0, y1) + radius + 1);
    double dx = x1 - x0, dy = y1 - y0, length = dx * dx + dy * dy;
    for (int y = by0 < 0 ? 0 : by0; y < by1 && y < page_height; ++y)
        for (int x = bx0 < 0 ? 0 : bx0; x < bx1 && x < page_width; ++x) {
            double px = x + 0.5 - x0, py = y + 0.5 - y0;
            double t = length > 0 ? (px * dx + py * dy) / length : 0;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            double ex = px - t * dx, ey = py - t * dy;
            double amount = clamp01(radius + 0.5 - sqrt(ex * ex + ey * ey));
            uint8_t *cell = &coverage[(size_t)y * page_width + x];
            unsigned value = (unsigned)lround(amount * 255);
            if (value > *cell) *cell = (uint8_t)value;
        }
}

static void flush_strokes(uint32_t color)
{
    for (size_t p = 0; p < (size_t)page_width * page_height; ++p)
        if (coverage[p]) {
            rr95_blend(&page[p], color, coverage[p]);
            coverage[p] = 0;
        }
}

static void tally(int character, int marks, double x, double middle, double height, double gap, double radius)
{
    for (int k = 0; k < marks; ++k) {
        double sx = x + k * gap + wobble(character, k) * gap * 0.12;
        double lean = (0.07 + 0.04 * wobble(character, k + 10)) * height;
        stroke(sx + lean, middle - height / 2 + wobble(character, k + 20) * height * 0.06, sx - lean,
               middle + height / 2 + wobble(character, k + 30) * height * 0.06, radius);
    }
}

static void loop(double cx, double cy, double rx, double ry, double radius, int seed)
{
    const int steps = 72;
    double start = 2.6 + wobble(seed, 1) * 0.3, sweep = 2 * M_PI + 0.45;
    double px = 0, py = 0;
    for (int i = 0; i <= steps; ++i) {
        double t = (double)i / steps, angle = start + sweep * t;
        double grow = 1 + 0.06 * t + 0.025 * sin(angle * 3 + seed);
        double x = cx + cos(angle) * rx * grow, y = cy + sin(angle) * ry * grow + (t - 0.5) * ry * 0.18;
        if (i) stroke(px, py, x, y, radius);
        px = x;
        py = y;
    }
}

static void ink_piece(const Piece *piece, double x, double y, double scale, uint32_t color)
{
    int w = (int)lround(piece->w * scale), h = (int)lround(piece->h * scale);
    if (w < 1 || h < 1) return;
    uint32_t *source = malloc((size_t)piece->w * piece->h * 4), *art = malloc((size_t)w * h * 4);
    if (source && art) {
        for (int row = 0; row < piece->h; ++row)
            memcpy(source + (size_t)row * piece->w,
                   sheet.hand.pixels + (size_t)(piece->y + row) * sheet.hand.width + piece->x, (size_t)piece->w * 4);
        resample(source, piece->w, piece->h, art, w, h);
        int x0 = (int)lround(x), y0 = (int)lround(y);
        for (int py = 0; py < h; ++py)
            for (int px = 0; px < w; ++px) {
                int tx = x0 + px, ty = y0 + py;
                unsigned amount = art[(size_t)py * w + px] >> 24;
                amount = 255 - (255 - amount) * (255 - amount) / 255;
                if (amount && tx >= 0 && ty >= 0 && tx < page_width && ty < page_height)
                    rr95_blend(&page[(size_t)ty * page_width + tx], color, amount);
            }
    }
    free(source);
    free(art);
}

static void picture_over(const Picture *picture, double x, double y, double width, double height)
{
    double scale = fmin(width / picture->width, height / picture->height);
    int w = (int)lround(picture->width * scale), h = (int)lround(picture->height * scale);
    uint32_t *art = w > 0 && h > 0 ? malloc((size_t)w * h * 4) : NULL;
    if (!art) return;
    resample(picture->pixels, picture->width, picture->height, art, w, h);
    int x0 = (int)lround(x), y0 = (int)lround(y + (height - h) / 2);
    for (int py = 0; py < h; ++py)
        for (int px = 0; px < w; ++px)
            if (x0 + px >= 0 && y0 + py >= 0 && x0 + px < page_width && y0 + py < page_height)
                over(&page[(size_t)(y0 + py) * page_width + x0 + px], art[(size_t)py * w + px]);
    free(art);
}

static void font_line(const char *value, double x, double x1, double baseline, int px, bool heavy, uint32_t color)
{
    ink_text(value, (int)lround(x), (int)lround(baseline - px * 0.97), (int)lround(x1), (int)lround(baseline + px * 0.27),
             NAME_FACE, px, heavy, color);
}

static void write_sheet(const Look *look, double u)
{
    double ax0 = page_width * text_area[0], ay0 = page_height * text_area[1];
    double ax1 = page_width * text_area[2], ay1 = page_height * text_area[3];
    double heading = (ay1 - ay0) * heading_share, row = (ay1 - ay0 - heading) / (look->count ? look->count : 1);
    double pen = u * 0.55 > 0.6 ? u * 0.55 : 0.6, scale = row / hand_line;
    bool hand = sheet.piece_count > 0, english = !look->language;
    const Piece *heading_piece = hand && english ? find_piece("heading") : NULL;
    if (english && sheet.heading.pixels) {
        picture_over(&sheet.heading, ax0, ay0, ax1 - ax0, heading * 0.96);
    } else if (heading_piece) {
        double s = fmin((ax1 - ax0 + u * 2) / heading_piece->w, heading * 1.1 / heading_piece->h);
        ink_piece(heading_piece, ax0 - u, ay0 + (heading - heading_piece->h * s) / 2 - heading * 0.04, s, INK);
    } else {
        int heading_px = fitting_size(HEADING, NAME_FACE, (int)lround(heading * 0.98), (int)(ax1 - ax0 - u * 2), true);
        ink_text(HEADING, (int)ax0, (int)(ay0 - heading * 0.08), (int)ax1, (int)(ay0 + heading * 0.86), NAME_FACE,
                 heading_px, true, INK);
        int heading_width = text_width(HEADING, NAME_FACE, heading_px, true);
        double line_y = ay0 + heading * 0.9;
        stroke(ax0 + u * 0.5, line_y + u * 0.25, ax0 + heading_width + u * 1.5, line_y - u * 0.25, pen * 1.35);
        flush_strokes(INK);
    }

    int name_px = (int)lround(row * 0.74);
    double name_width = 0;
    for (int i = 0; i < look->count; ++i) {
        const char *name = GetBikerName((BYTE)look->rows[i].character);
        const Piece *piece = hand ? find_piece(name) : NULL;
        double width = piece ? piece->w * scale : name ? text_width(name, NAME_FACE, name_px, false) : 0;
        if (width > name_width) name_width = width;
    }
    double limit = (ax1 - ax0) * 0.52;
    if (!hand && name_width > limit) {
        name_px = (int)(name_px * limit / name_width);
        name_width = limit;
    }
    double marks_x = ax0 + name_width + row * (hand ? 0.35 : 0.45);
    double word_right = hand ? page_width * 0.955 : ax1;
    int word_px = (int)lround(row * 0.6);
    int dead_px = fitting_size(DEAD_WORD, NAME_FACE, hand ? (int)lround(row * 0.86) : word_px,
                               (int)(word_right - marks_x), hand);

    for (int i = 0; i < look->count; ++i) {
        const RRGrudge *entry = &look->rows[i];
        double top = ay0 + heading + row * i, middle = top + row / 2, baseline = top + row * baseline_share;
        const char *name = GetBikerName((BYTE)entry->character);
        const Piece *piece = hand ? find_piece(name) : NULL;
        if (piece) ink_piece(piece, ax0, baseline - piece->base * scale, scale, INK);
        else if (name) ink_text(name, (int)ax0, (int)top, (int)marks_x, (int)(top + row), NAME_FACE, name_px, false, INK);
        if (entry->marks <= 0) {
            const Piece *pal = hand && english ? find_piece("pal") : NULL;
            if (pal) ink_piece(pal, marks_x, baseline - pal->base * scale, scale, INK);
            else ink_text(PAL_WORD, (int)marks_x, (int)top, (int)ax1, (int)(top + row), NAME_FACE, word_px, false, INK);
        } else if (entry->marks >= RR95_GRUDGE_MARKS) {
            if (hand) font_line(DEAD_WORD, marks_x, word_right + 2, baseline, dead_px, true, DEAD_INK);
            else ink_text(DEAD_WORD, (int)marks_x, (int)top, (int)ax1 + 2, (int)(top + row), NAME_FACE, dead_px, false,
                          RED_INK);
        } else if (hand) {
            double x = marks_x + row * 0.08;
            for (int k = 0; k < entry->marks; ++k) {
                char kind[24];
                snprintf(kind, sizeof kind, "tally%d", (entry->character + k) % sheet.tally_count);
                const Piece *mark = find_piece(kind);
                if (!mark) continue;
                double s = row * 0.74 / mark->h;
                ink_piece(mark, x + wobble(entry->character, k) * row * 0.04,
                          baseline + row * 0.08 - mark->h * s + wobble(entry->character, k + 40) * row * 0.03, s, INK);
                x += row * 0.36 * (1 + 0.14 * wobble(entry->character, k + 20));
            }
        } else {
            tally(entry->character, entry->marks, marks_x + row * 0.12, middle, row * 0.6, row * 0.34, pen * 1.25);
        }
        if (entry->character == look->shown) {
            flush_strokes(INK);
            loop((ax0 + ax1) / 2 - u, middle, (ax1 - ax0) / 2 + u * 2.5, row * 0.56, pen * 1.1, entry->character);
            flush_strokes(RED_INK);
        }
    }
    flush_strokes(INK);
}

static void box_blur(uint8_t *values, int width, int height, int radius)
{
    if (radius < 1) return;
    uint8_t *line = malloc((size_t)(width > height ? width : height));
    if (!line) return;
    for (int y = 0; y < height; ++y) {
        uint8_t *rowp = values + (size_t)y * width;
        memcpy(line, rowp, (size_t)width);
        for (int x = 0; x < width; ++x) {
            unsigned sum = 0, n = 0;
            for (int k = x - radius; k <= x + radius; ++k)
                if (k >= 0 && k < width) sum += line[k], ++n;
            rowp[x] = (uint8_t)(sum / n);
        }
    }
    for (int x = 0; x < width; ++x) {
        for (int y = 0; y < height; ++y) line[y] = values[(size_t)y * width + x];
        for (int y = 0; y < height; ++y) {
            unsigned sum = 0, n = 0;
            for (int k = y - radius; k <= y + radius; ++k)
                if (k >= 0 && k < height) sum += line[k], ++n;
            values[(size_t)y * width + x] = (uint8_t)(sum / n);
        }
    }
    free(line);
}

static bool build_piece(const Look *look)
{
    double u = look->height / (double)GAME_HEIGHT;
    int width = (int)lround(sheet_size[0] * u), height = (int)lround(sheet_size[1] * u);
    if (!page_buffers(width, height)) return false;
    load_art();
    if (sheet.paper.pixels) resample(sheet.paper.pixels, sheet.paper.width, sheet.paper.height, page, width, height);
    else plain_paper(u);
    write_sheet(look, u);

    double angle = tilt_degrees * M_PI / 180, c = cos(angle), s = sin(angle);
    int rotated_width = (int)ceil(width * fabs(c) + height * fabs(s));
    int rotated_height = (int)ceil(width * fabs(s) + height * fabs(c));
    int ox = (int)lround(shadow_offset[0] * u), oy = (int)lround(shadow_offset[1] * u);
    int blur = (int)lround(shadow_blur * u);
    int pad = (ox > oy ? ox : oy) + blur * 2 + 2;
    int pw = rotated_width + pad * 2, ph = rotated_height + pad * 2;
    uint32_t *piece = calloc((size_t)pw * ph, 4);
    uint8_t *shade = calloc((size_t)pw * ph, 1);
    if (!piece || !shade) {
        free(piece);
        free(shade);
        return false;
    }
    double cx = pw / 2.0, cy = ph / 2.0;
    for (int y = 0; y < ph; ++y)
        for (int x = 0; x < pw; ++x) {
            double dx = x + 0.5 - cx, dy = y + 0.5 - cy;
            double sx = c * dx + s * dy + width / 2.0 - 0.5, sy = -s * dx + c * dy + height / 2.0 - 0.5;
            if (sx < -1 || sy < -1 || sx > width || sy > height) continue;
            piece[(size_t)y * pw + x] = sample(page, width, height, sx, sy);
        }
    for (int y = 0; y < ph; ++y)
        for (int x = 0; x < pw; ++x) {
            int sx = x - ox, sy = y - oy;
            if (sx >= 0 && sy >= 0 && sx < pw && sy < ph) shade[(size_t)y * pw + x] = (uint8_t)(piece[(size_t)sy * pw + sx] >> 24);
        }
    box_blur(shade, pw, ph, blur);
    box_blur(shade, pw, ph, blur);
    for (size_t p = 0; p < (size_t)pw * ph; ++p) {
        uint32_t under = 0;
        if (shade[p]) {
            unsigned a = rr95_scale255(SHADOW >> 24, shade[p]);
            under = a << 24;
        }
        over(&under, piece[p]);
        piece[p] = under;
    }
    free(shade);
    free(sheet.piece.pixels);
    sheet.piece.pixels = piece;
    sheet.piece.width = pw;
    sheet.piece.height = ph;
    sheet.pad = pad;
    sheet.rotated_width = rotated_width;
    sheet.rotated_height = rotated_height;
    release_mask();
    free(page);
    free(coverage);
    page = NULL;
    coverage = NULL;
    return true;
}

static int shown_character(void)
{
    if (_strnicmp(g_szChatArtName, "Chars/", 6)) return 0;
    const char *art = g_szChatArtName + 6;
    for (int character = 1; character <= RR95_GRUDGE_RIDERS; ++character) {
        const char *name = GetBikerName((BYTE)character);
        size_t length = name ? strlen(name) : 0;
        if (length && !_strnicmp(art, name, length) && art[length] == '-') return character;
    }
    return 0;
}

static bool showing(Look *look, int height)
{
    if (!rr95_grudges_enabled() || g_dwGameMode != GAME_MODE_BIG_GAME || g_dwCurrentScreen != MENU_SCREEN_SCHMOOZE)
        return false;
    if (_stricmp(g_pBackupBuffer, g_szChatArtName)) return false;
    memset(look, 0, sizeof *look);
    look->shown = shown_character();
    if (!look->shown) return false;
    look->count = rr95_grudges_read(look->rows, RR95_GRUDGE_RIDERS);
    look->height = height;
    look->language = language();
    return look->count > 0;
}

static void copy_base(const RRPresentation *presentation)
{
    size_t bytes = (size_t)sheet.canvas_width * sheet.canvas_height * 4;
    const uint32_t *source = presentation->text_pixels;
    if (!source || !presentation->text_width || !presentation->text_height) {
        memset(sheet.canvas, 0, bytes);
        return;
    }
    if (!presentation->text_native && (int)presentation->text_width == sheet.canvas_width &&
        (int)presentation->text_height == sheet.canvas_height) {
        memcpy(sheet.canvas, source, bytes);
        return;
    }
    for (int y = 0; y < sheet.canvas_height; ++y) {
        uint32_t sy = (uint32_t)((uint64_t)y * presentation->text_height / sheet.canvas_height);
        for (int x = 0; x < sheet.canvas_width; ++x) {
            uint32_t sx = (uint32_t)((uint64_t)x * presentation->text_width / sheet.canvas_width);
            sheet.canvas[(size_t)y * sheet.canvas_width + x] = source[(size_t)sy * presentation->text_width + sx];
        }
    }
}

static void log_look(const Look *look)
{
    char line[512];
    int used = snprintf(line, sizeof line, "grudge sheet: level %d, place %d, showing %d:",
                        g_abLocalPlayer[PLAYER_LEVEL], rr95_grudge_place(), look->shown);
    for (int i = 0; i < look->count && used > 0 && used < (int)sizeof line; ++i) {
        const char *name = GetBikerName((BYTE)look->rows[i].character);
        used += snprintf(line + used, sizeof line - used, " %s %d (%d)", name ? name : "?", look->rows[i].score,
                         look->rows[i].marks);
    }
    shim_log("%s", line);
}

void rr95_grudge_sheet_layer(const RRRect *rect, RRPresentation *presentation)
{
    Look look;
    if (rect && presentation && rect->width >= MIN_HEIGHT && rect->height >= MIN_HEIGHT && rect->width <= MAX_SIZE &&
        rect->height <= MAX_SIZE && showing(&look, (int)rect->height)) {
        bool rebuild = !sheet.have_look || memcmp(&look, &sheet.look, sizeof look) || !sheet.piece.pixels;
        if (rebuild) {
            if (build_piece(&look)) {
                sheet.look = look;
                sheet.have_look = true;
                log_look(&look);
            } else {
                sheet.have_look = false;
            }
        }
        if (sheet.have_look) {
            int width = (int)rect->width, height = (int)rect->height;
            if (!sheet.canvas || sheet.canvas_width != width || sheet.canvas_height != height) {
                free(sheet.canvas);
                sheet.canvas = malloc((size_t)width * height * 4);
                sheet.canvas_width = sheet.canvas ? width : 0;
                sheet.canvas_height = sheet.canvas ? height : 0;
                sheet.composed = false;
            }
            if (sheet.canvas) {
                if (rebuild || !sheet.composed || sheet.base_pixels != presentation->text_pixels ||
                    sheet.base_width != presentation->text_width || sheet.base_height != presentation->text_height ||
                    sheet.base_generation != presentation->text_generation ||
                    sheet.base_native != presentation->text_native) {
                    copy_base(presentation);
                    double u = height / (double)GAME_HEIGHT;
                    int margin = (int)lround(corner_margin * u);
                    int x0 = width - margin - sheet.rotated_width - sheet.pad;
                    int y0 = height - margin - sheet.rotated_height - sheet.pad;
                    for (int y = 0; y < sheet.piece.height; ++y) {
                        int ty = y0 + y;
                        if (ty < 0 || ty >= height) continue;
                        for (int x = 0; x < sheet.piece.width; ++x) {
                            int tx = x0 + x;
                            if (tx < 0 || tx >= width) continue;
                            over(&sheet.canvas[(size_t)ty * width + tx], sheet.piece.pixels[(size_t)y * sheet.piece.width + x]);
                        }
                    }
                    sheet.base_pixels = presentation->text_pixels;
                    sheet.base_width = presentation->text_width;
                    sheet.base_height = presentation->text_height;
                    sheet.base_generation = presentation->text_generation;
                    sheet.base_native = presentation->text_native;
                    sheet.composed = true;
                    ++sheet.generation;
                }
                presentation->text_pixels = sheet.canvas;
                presentation->text_width = rect->width;
                presentation->text_height = rect->height;
                presentation->text_native = false;
                presentation->text_generation = ((uint64_t)2 << 48) + sheet.generation;
            }
        }
    } else {
        sheet.composed = false;
    }
    if (sheet.previous) sheet.previous(rect, presentation);
}

bool rr95_grudge_sheet_startup(RRSettings *settings)
{
    if (!rr95_grudges_startup(settings)) return false;
    if (!rr95_exe_path(sheet.ui_folder, sizeof sheet.ui_folder, UI_FOLDER)) sheet.ui_folder[0] = 0;
    if (g_shim.layer_hook != rr95_grudge_sheet_layer) {
        sheet.previous = g_shim.layer_hook;
        g_shim.layer_hook = rr95_grudge_sheet_layer;
    }
    return true;
}
