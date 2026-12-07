#include <windows.h>
#include <commdlg.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "save_screen.h"
#include "feature_files.h"
#include "paint.h"
#include "panel_kit.h"
#include "panel_input.h"
#include "save_slots.h"
#include "widescreen.h"
#include "../app/display_strings.h"
#include "../renderer/detail_art.h"
#include "../shim/input_source.h"
#include "../shim/shim.h"
#include "MENUINPUT.H"

int __fastcall BikeTypeToModelNameId(BYTE bType);
char *__fastcall GetBikerName(BYTE bCharacter);
void __fastcall LoadImageFile(const char *pszPath, const char *pszName, void *pPixels);
extern char g_szSaveFilePath[MAX_PATH];
extern HFONT g_pFontPrimary;

enum { MODE_NONE, MODE_LOAD, MODE_SAVE, MODE_PROMPT };
enum { ASK_NONE, ASK_OVERWRITE, ASK_DELETE, ASK_MESSAGE };
enum { HIT_NONE, HIT_TILE, HIT_DELETE, HIT_ENTER, HIT_DEL, HIT_CANCEL, HIT_BUTTON };
enum { MAX_HITS = 64, MAX_TILES = RR95_SAVE_LIMIT + 1, VISIBLE_ROWS = 2, GAME_WIDTH = 640, GAME_HEIGHT = 480 };
enum { STORED_WIDTH = 640, FOOTER_WIDTH = 280 };
enum { FULL_LOAD_COST = 4, LOAD_BUDGET = 2 * FULL_LOAD_COST };

typedef struct Hit {
    RECT rect;
    int kind, value;
} Hit;

static const short portrait_faces[9][4] = {{0, 0, 640, 480}, {93, 28, 338, 381}, {58, 51, 313, 419},
                                           {72, 36, 308, 378}, {84, 54, 316, 387}, {320, 48, 569, 408},
                                           {356, 55, 618, 431}, {286, 42, 535, 401}, {332, 33, 597, 414}};
static const char *const postcard_names[RR95_SAVE_COURSES] = {"City", "Sierra", "Penin", "Napa", "PCH"};

static struct {
    char folder[MAX_PATH];
    char art_folders[2][MAX_PATH];
    char current[MAX_PATH];
    char result[MAX_PATH];
    int mode, ask, ask_choice, ask_count, ask_escape;
    int ask_ids[3];
    const char *ask_labels[3];
    char ask_title[256], ask_body[1024];
    int message_result;
    size_t capacity;
    bool running, done, chosen, pad_mode, dirty;
    RRSaveSlot slots[RR95_SAVE_LIMIT];
    int slot_count;
    int tiles[MAX_TILES];
    int tile_count, selected, scroll, columns;
    char status[256];
    Hit hits[MAX_HITS];
    int hit_count;
    int pressed_kind, pressed_value;
    RRRect rect;
    bool have_rect;
    uint32_t mouse_down;
    RRPadType pad_type;
    PanelInput input;
    PanelKeys keys;
    uint64_t generation;
    uint64_t opened;
} state;

static PanelImage portraits[9], postcards[RR95_SAVE_COURSES];
static int load_budget;
static bool images_pending;

static int U(double value)
{
    return panel_u(value);
}

static void add_hit(int x0, int y0, int x1, int y1, int kind, int value)
{
    if (state.hit_count >= MAX_HITS) return;
    state.hits[state.hit_count++] = (Hit){{x0, y0, x1, y1}, kind, value};
}

static void art_path(char *path, size_t size, const char *relative, int i)
{
    static const char *const suffixes[] = {"-wide.png", ".png"};
    snprintf(path, size, "%s%s%s", state.art_folders[i % 2], relative, suffixes[i / 2]);
}

static bool load_png(const char *relative, PanelImage *full)
{
    if (!rr95_menu_art_enabled()) return false;
    for (int i = 0; i < 4; ++i) {
        char path[MAX_PATH * 2];
        art_path(path, sizeof path, relative, i);
        if (panel_load_file(path, full)) return true;
    }
    return false;
}

static bool load_original(const char *relative, PanelImage *full)
{
    char path[MAX_PATH * 2];
    snprintf(path, sizeof path, "%s\\IMAGES\\%s.RRI", g_shim.data_directory, relative);
    if (!rr95_file_exists(path)) return false;
    uint16_t *frame = calloc((size_t)GAME_WIDTH * GAME_HEIGHT, sizeof *frame);
    full->pixels = malloc((size_t)GAME_WIDTH * GAME_HEIGHT * 4);
    if (!frame || !full->pixels) {
        free(frame);
        free(full->pixels);
        full->pixels = NULL;
        return false;
    }
    LoadImageFile(path, relative, frame);
    for (size_t p = 0; p < (size_t)GAME_WIDTH * GAME_HEIGHT; ++p) {
        unsigned r = (frame[p] >> 10) & 31, g = (frame[p] >> 5) & 31, b = frame[p] & 31;
        full->pixels[p] = 0xff000000u | (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
    }
    free(frame);
    full->width = GAME_WIDTH;
    full->height = GAME_HEIGHT;
    return true;
}

typedef struct Cut {
    int x0, y0, w, h, sw, sh;
    double ox, s;
} Cut;

static Cut cut_for(int width, int height, double bx0, double by0, double bx1, double by1)
{
    Cut c;
    c.s = height / (double)GAME_HEIGHT;
    c.ox = (width - GAME_WIDTH * c.s) / 2;
    c.w = (int)lround((bx1 - bx0) * c.s);
    c.h = (int)lround((by1 - by0) * c.s);
    c.x0 = (int)lround(c.ox + bx0 * c.s);
    c.y0 = (int)lround(by0 * c.s);
    if (c.w > width) c.w = width;
    if (c.h > height) c.h = height;
    if (c.x0 < 0) c.x0 = 0;
    if (c.y0 < 0) c.y0 = 0;
    if (c.x0 + c.w > width) c.x0 = width - c.w;
    if (c.y0 + c.h > height) c.y0 = height - c.h;
    c.sw = c.w > STORED_WIDTH ? STORED_WIDTH : c.w;
    c.sh = c.w > STORED_WIDTH ? c.h * STORED_WIDTH / c.w : c.h;
    return c;
}

static void place(PanelImage *out, const Cut *c)
{
    out->width = c->sw;
    out->height = c->sh;
    out->origin_x = (c->x0 - c->ox) / c->s;
    out->origin_y = c->y0 / c->s;
    out->per_unit = c->sw * c->s / c->w;
}

static void crop(const PanelImage *full, double bx0, double by0, double bx1, double by1, PanelImage *out)
{
    Cut c = cut_for(full->width, full->height, bx0, by0, bx1, by1);
    uint32_t *region = malloc((size_t)c.w * c.h * 4);
    out->pixels = malloc((size_t)c.sw * c.sh * 4);
    if (!region || !out->pixels) {
        free(region);
        free(out->pixels);
        out->pixels = NULL;
        return;
    }
    for (int y = 0; y < c.h; ++y)
        memcpy(region + (size_t)y * c.w, full->pixels + (size_t)(c.y0 + y) * full->width + c.x0, (size_t)c.w * 4);
    panel_resample(region, c.w, c.h, out->pixels, c.sw, c.sh);
    free(region);
    place(out, &c);
}

static bool png_size(const char *path, int *width, int *height)
{
    uint32_t w, h;
    if (!rr_detail_art_size(path, &w, &h)) return false;
    *width = (int)w;
    *height = (int)h;
    return true;
}

static bool load_cut(const char *relative, double bx0, double by0, double bx1, double by1, PanelImage *out)
{
    int width = 0, height = 0;
    for (int i = 0; i < 4 && !width; ++i) {
        char path[MAX_PATH * 2];
        art_path(path, sizeof path, relative, i);
        if (rr95_file_exists(path) && !png_size(path, &width, &height)) return false;
    }
    if (!width) return false;
    Cut c = cut_for(width, height, bx0, by0, bx1, by1);
    char path[MAX_PATH * 2];
    snprintf(path, sizeof path, "%sSAVESCREEN\\%s.png", state.art_folders[0], relative);
    PanelImage small;
    memset(&small, 0, sizeof small);
    if (!panel_load_file(path, &small)) return false;
    if (small.width != c.sw || small.height != c.sh) {
        free(small.pixels);
        return false;
    }
    out->pixels = small.pixels;
    place(out, &c);
    return true;
}

static PanelImage *prepared(PanelImage *image, const char *relative, double bx0, double by0, double bx1, double by1)
{
    bool hq = rr95_menu_art_enabled();
    if (image->tried && image->hq == hq && !strcmp(image->source, relative)) return image->pixels ? image : NULL;
    if (load_budget <= 0) {
        images_pending = true;
        return NULL;
    }
    panel_image_free(image);
    image->tried = true;
    image->hq = hq;
    snprintf(image->source, sizeof image->source, "%s", relative);
    if (hq && load_cut(relative, bx0, by0, bx1, by1, image)) {
        --load_budget;
        return image;
    }
    load_budget -= FULL_LOAD_COST;
    PanelImage full;
    memset(&full, 0, sizeof full);
    if (!load_png(relative, &full) && !load_original(relative, &full)) return NULL;
    crop(&full, bx0, by0, bx1, by1, image);
    free(full.pixels);
    return image->pixels ? image : NULL;
}

static PanelImage *portrait(int character)
{
    if (character < 1 || character > 8) return NULL;
    char *name = GetBikerName((BYTE)character);
    if (!name || (uintptr_t)name < 0x10000) return NULL;
    char relative[64];
    snprintf(relative, sizeof relative, "CHARS\\%s-N", name);
    return prepared(&portraits[character], relative, -GAME_WIDTH, 0, 2 * GAME_WIDTH, GAME_HEIGHT);
}

static PanelImage *postcard(int course)
{
    char relative[64];
    const char *name = postcard_names[course];
    snprintf(relative, sizeof relative, "POSTCARD\\%s%s", name, course == 1 && g_bAlternateArtwork ? "R" : "");
    return prepared(&postcards[course], relative, 300, 75, 570, 255);
}

static double clamp_range(double value, double low, double high)
{
    return value < low ? low : value > high ? high : value;
}

static void draw_face(PanelImage *image, int character, int x, int y, int w, int h, int clip_radius, double shade)
{
    if (!image || !image->pixels || w <= 0 || h <= 0) return;
    if (!image->scaled || image->scaled_width != w || image->scaled_height != h) {
        const short *face = portrait_faces[character];
        double k = image->per_unit, aw = image->width / k, ah = image->height / k;
        double face_w = (face[2] - face[0]) * 1.16, face_h = (face[3] - face[1]) * 1.16;
        double gh = face_h, gw = gh * w / h;
        if (gw < face_w) {
            gw = face_w;
            gh = gw * h / w;
        }
        if (gw > aw) {
            gw = aw;
            gh = gw * h / w;
        }
        if (gh > ah) {
            gh = ah;
            gw = gh * w / h;
        }
        double gx = clamp_range((face[0] + face[2] - gw) / 2, image->origin_x, image->origin_x + aw - gw);
        double gy = clamp_range((face[1] + face[3] - gh) / 2, image->origin_y, image->origin_y + ah - gh);
        int sx = (int)lround((gx - image->origin_x) * k), sy = (int)lround((gy - image->origin_y) * k);
        int sw = (int)lround(gw * k), sh = (int)lround(gh * k);
        if (sw < 1) sw = 1;
        if (sh < 1) sh = 1;
        if (sx + sw > image->width) sx = image->width - sw;
        if (sy + sh > image->height) sy = image->height - sh;
        if (sx < 0) sx = 0;
        if (sy < 0) sy = 0;
        uint32_t *region = malloc((size_t)sw * sh * 4);
        free(image->scaled);
        image->scaled = malloc((size_t)w * h * 4);
        if (!region || !image->scaled) {
            free(region);
            free(image->scaled);
            image->scaled = NULL;
            return;
        }
        for (int row = 0; row < sh; ++row)
            memcpy(region + (size_t)row * sw, image->pixels + (size_t)(sy + row) * image->width + sx, (size_t)sw * 4);
        panel_resample(region, sw, sh, image->scaled, w, h);
        free(region);
        image->scaled_width = w;
        image->scaled_height = h;
    }
    panel_draw_image(image, x, y, w, h, clip_radius, shade, false);
}

static const char *locale(int id)
{
    return g_pLocaleStrings && g_pLocaleStrings[id] ? g_pLocaleStrings[id] : "";
}

static const char *rider_name(int character)
{
    return character >= 1 && character <= 8 ? locale(31 + character) : rr_display_text(RR_TEXT_SAVE_NO_RIDER);
}

static const char *level_name(int level)
{
    return level >= 0 && level < 5 ? locale(91 + level) : "";
}

static const char *bike_model(int bike)
{
    return bike >= 0 && bike <= 14 ? locale(BikeTypeToModelNameId((BYTE)bike)) : "";
}

static const char *bike_class(int bike)
{
    if (bike < 0 || bike > 14) return "";
    return locale(bike <= 4 ? 58 : bike <= 9 ? 62 : 60);
}

static void format_cash(uint32_t cash, char *out, size_t capacity)
{
    char digits[16], separator[8] = ",", grouped[32];
    snprintf(digits, sizeof digits, "%u", (unsigned)cash);
    if (!GetLocaleInfoA(LOCALE_USER_DEFAULT, LOCALE_STHOUSAND, separator, sizeof separator)) strcpy(separator, ",");
    size_t length = strlen(digits), used = 0;
    for (size_t i = 0; i < length && used + strlen(separator) + 2 < sizeof grouped; ++i) {
        grouped[used++] = digits[i];
        size_t left = length - i - 1;
        if (left && left % 3 == 0)
            for (const char *s = separator; *s; ++s) grouped[used++] = *s;
    }
    grouped[used] = 0;
    snprintf(out, capacity, "$%.24s", grouped);
}

static void format_date(uint64_t modified, char *out, size_t capacity)
{
    FILETIME utc = {(DWORD)modified, (DWORD)(modified >> 32)}, local;
    SYSTEMTIME time;
    char date[64] = "", clock[64] = "";
    if (!modified || !FileTimeToLocalFileTime(&utc, &local) || !FileTimeToSystemTime(&local, &time)) {
        *out = 0;
        return;
    }
    GetDateFormatA(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &time, NULL, date, sizeof date);
    GetTimeFormatA(LOCALE_USER_DEFAULT, TIME_NOSECONDS, &time, NULL, clock, sizeof clock);
    snprintf(out, capacity, "%s  %s", date, clock);
}

static int footer_width(const char *text, void *context)
{
    SIZE size = {0};
    return GetTextExtentPoint32A(context, text, (int)strlen(text), &size) ? size.cx : 0;
}

const char *rr95_save_footer_name(const char *path)
{
    static char text[RR95_SAVE_PATH + 96];
    char date[96] = "";
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (path && *path && GetFileAttributesExA(path, GetFileExInfoStandard, &data))
        format_date((uint64_t)data.ftLastWriteTime.dwHighDateTime << 32 | data.ftLastWriteTime.dwLowDateTime, date,
                    sizeof date);
    HDC dc = g_pFontPrimary ? CreateCompatibleDC(NULL) : NULL;
    HGDIOBJ old = dc ? SelectObject(dc, g_pFontPrimary) : NULL;
    if (!rr95_save_footer_text(path, date, FOOTER_WIDTH, dc ? footer_width : NULL, dc, text, sizeof text)) text[0] = 0;
    if (old) SelectObject(dc, old);
    if (dc) DeleteDC(dc);
    return text;
}

static RRSaveSlot *tile_slot(int tile)
{
    if (tile < 0 || tile >= state.tile_count || state.tiles[tile] < 0) return NULL;
    return &state.slots[state.tiles[tile]];
}

static bool tile_deletable(int tile)
{
    RRSaveSlot *slot = tile_slot(tile);
    return slot && slot->writable;
}

static bool tile_usable(int tile)
{
    if (tile < 0 || tile >= state.tile_count) return false;
    RRSaveSlot *slot = tile_slot(tile);
    return state.mode == MODE_SAVE ? !slot || slot->writable : slot && slot->status == RR95_SAVE_OK;
}

static void draw_new_tile(int x, int y, int w, int h, bool selected)
{
    int r = U(7);
    panel_fill_rounded(x, y, w, h, r, selected ? 0xff24242cu : 0xff141418u);
    if (selected) panel_stroke_rounded(x, y, w, h, r, rr95_at_least_one(U(2)), PANEL_YELLOW, 0);
    else panel_stroke_rounded(x, y, w, h, r, rr95_at_least_one(U(1.5)), 0xff5c5c68u, rr95_at_least_one(U(6)));
    int top = y + h * 14 / 100;
    panel_text("+", x, top, x + w, top + U(52), PANEL_BOLD, U(54), selected ? PANEL_YELLOW : 0xffc8c8d0u,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    panel_text(rr_display_text(RR_TEXT_SAVE_NEW), x + U(8), top + U(54), x + w - U(8), top + U(76), PANEL_BOLD, U(20),
               PANEL_WHITE,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    int character = g_abLocalPlayer[1], level = g_abLocalPlayer[2];
    if (character < 1 || character > 8) return;
    char line[160], cash[32];
    format_cash(*(uint32_t *)(g_abLocalPlayer + 8), cash, sizeof cash);
    snprintf(line, sizeof line, "%s, %s", rider_name(character), level_name(level));
    panel_text(line, x + U(8), top + U(80), x + w - U(8), top + U(97), PANEL_REGULAR, U(15), PANEL_DIM,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    panel_text(cash, x + U(8), top + U(97), x + w - U(8), top + U(114), PANEL_BOLD, U(15), PANEL_GREEN,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static int track_width(int x0, int x1)
{
    return (x1 - x0 - 4 * U(5)) / 5;
}

static int track_height(int x0, int x1)
{
    return track_width(x0, x1) * 2 / 3;
}

static void track_row(const RRSaveInfo *info, int x0, int x1, int y)
{
    int gap = U(5), tw = track_width(x0, x1), th = track_height(x0, x1);
    for (int course = 0; course < RR95_SAVE_COURSES; ++course) {
        bool won = (info->courses_won >> course) & 1;
        int tx = x0 + course * (tw + gap);
        PanelImage *card = postcard(course);
        if (card) panel_draw_image(card, tx, y, tw, th, U(3), won ? 1.0 : 0.55, !won);
        else panel_fill_rounded(tx, y, tw, th, U(3), 0xff303038u);
        if (won) {
            int size = rr95_at_least_one(th * 11 / 20), cx = tx + tw - size + U(3), cy = y + th - size + U(3);
            panel_fill_rounded(cx, cy, size, size, size / 2, 0xff2fa046u);
            panel_text("\xfc", cx, cy, cx + size, cy + size, PANEL_SYMBOL, size * 8 / 10, PANEL_WHITE,
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else {
            panel_stroke_rounded(tx, y, tw, th, U(3), rr95_at_least_one(U(1)), 0x40ffffffu, 0);
        }
    }
}

static int fit_size(const char *value, int face, int largest, int smallest, int width)
{
    int px = largest;
    while (px > smallest && panel_text_width(value, face, px) > width) --px;
    return px;
}

static int pill_width(const char *label, int face, int max_width, int *px)
{
    *px = fit_size(label, face, U(12), U(9), max_width - U(12));
    int w = panel_text_width(label, face, *px) + U(12);
    return w > max_width ? max_width : w;
}

static void fitted_pill(int x, int y, const char *label, uint32_t background, uint32_t ink, int face, int max_width,
                        int *width)
{
    int px, w = pill_width(label, face, max_width, &px), h = U(17);
    panel_fill_rounded(x, y, w, h, h / 2, background);
    panel_text(label, x + U(6), y, x + w - U(6), y + h, face, px, ink,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (width) *width = w;
}

static void delete_button(int tile, int bx, int by)
{
    int size = U(22);
    panel_fill_rounded(bx, by, size, size, size / 2, 0xd0000000u);
    panel_stroke_rounded(bx, by, size, size, size / 2, rr95_at_least_one(U(1)), 0x80ffffffu, 0);
    panel_text("\xfb", bx, by + U(1), bx + size, by + size + U(1), PANEL_SYMBOL, U(15), PANEL_WHITE,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    add_hit(bx, by, bx + size, by + size, HIT_DELETE, tile);
}

static void badges(const RRSaveSlot *slot, int x, int y, int max_width)
{
    int used = 0;
    if (rr95_save_same_file(slot->path, state.current)) {
        fitted_pill(x, y, rr_display_text(RR_TEXT_SAVE_CURRENT), PANEL_YELLOW, 0xff101010u, PANEL_BOLD, max_width,
                    &used);
        x += used + U(5);
        max_width -= used + U(5);
    }
    if (!slot->writable && max_width > U(20))
        fitted_pill(x, y, rr_display_text(RR_TEXT_SAVE_GAME_FOLDER), 0xd0000000u, 0xffd8d8e0u, PANEL_BOLD, max_width,
                    NULL);
}

static int badges_right(const RRSaveSlot *slot, int right, int y, int max_width)
{
    int left = right, px;
    if (!slot->writable) {
        const char *label = rr_display_text(RR_TEXT_SAVE_GAME_FOLDER);
        left -= pill_width(label, PANEL_BOLD, max_width, &px);
        fitted_pill(left, y, label, 0xd0000000u, 0xffd8d8e0u, PANEL_BOLD, max_width, NULL);
        max_width -= right - left + U(5);
    }
    if (rr95_save_same_file(slot->path, state.current) && max_width > U(20)) {
        const char *label = rr_display_text(RR_TEXT_SAVE_CURRENT);
        if (left != right) left -= U(5);
        left -= pill_width(label, PANEL_BOLD, max_width, &px);
        fitted_pill(left, y, label, PANEL_YELLOW, 0xff101010u, PANEL_BOLD, max_width, NULL);
    }
    return left;
}

static void draw_damaged_tile(const RRSaveSlot *slot, int x, int y, int w, int h, const char *date)
{
    int pad = U(9), band = (int)lround(w / 2.6);
    if (band > h * 38 / 100) band = h * 38 / 100;
    UINT left = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS;
    panel_text("?", x, y, x + w, y + band, PANEL_BOLD, U(44), 0xff4a4a54u, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    panel_text(rr_display_text(RR_TEXT_SAVE_DAMAGED), x + pad, y + band, x + w - pad, y + band + U(22), PANEL_BOLD,
               U(18),
         0xffe8705cu, left);
    panel_text(slot->file, x + pad, y + band + U(24), x + w - pad, y + band + U(42), PANEL_REGULAR, U(14), PANEL_FAINT,
               left);
    panel_text(date, x + pad, y + band + U(42), x + w - pad, y + band + U(58), PANEL_REGULAR, U(13), PANEL_FAINT, left);
}

static void alias(const RRSaveInfo *info, char *out, size_t capacity)
{
    if (info->name[0]) snprintf(out, capacity, "%s %s", locale(219), info->name);
    else *out = 0;
}

static void draw_card(int tile, const RRSaveSlot *slot, int x, int y, int w, int h, bool selected,
                      const char *date)
{
    const RRSaveInfo *info = &slot->info;
    int pad = U(9), x0 = x + pad, x1 = x + w - pad, th = track_height(x0, x1);
    int tracks = y + h - (th + U(4) + U(29) + U(3));
    int fx = x + U(8), fy = y + U(7), fw = w * 36 / 100, fh = tracks - U(7) - fy;
    PanelImage *face = portrait(info->character);
    if (face) draw_face(face, info->character, fx, fy, fw, fh, U(5), selected ? 1.0 : 0.8);
    else panel_fill_rounded(fx, fy, fw, fh, U(5), 0xff2a2a32u);
    int cx = fx + fw + U(8), cw = x1 - cx, line = fy - U(3);
    const char *name = rider_name(info->character);
    UINT left = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS;
    panel_text(name, cx, line, x1, line + U(21), PANEL_BOLD, fit_size(name, PANEL_BOLD, U(19), U(13), cw), PANEL_WHITE,
               left);
    line += U(21);
    char aka[64], cash[32];
    alias(info, aka, sizeof aka);
    if (aka[0]) {
        panel_text(aka, cx, line, x1, line + U(14), PANEL_REGULAR, U(13), 0xffc8c8d4u, left);
        line += U(14);
    }
    line += U(2);
    format_cash(info->cash, cash, sizeof cash);
    panel_text(level_name(info->level), cx, line, x1, line + U(17), PANEL_BOLD, U(16), PANEL_WHITE, left);
    line += U(17);
    panel_text(cash, cx, line, x1, line + U(17), PANEL_BOLD, fit_size(cash, PANEL_BOLD, U(16), U(12), cw), PANEL_GREEN,
               left);
    line += U(18);
    panel_text(bike_model(info->bike), cx, line, x1, line + U(16), PANEL_REGULAR, U(15), 0xffe0e0e8u, left);
    line += U(16);
    panel_text(bike_class(info->bike), cx, line, x1, line + U(15), PANEL_REGULAR, U(14), PANEL_FAINT, left);
    track_row(info, x0, x1, tracks);
    char qualified[64];
    snprintf(qualified, sizeof qualified, rr_display_text(RR_TEXT_SAVE_QUALIFIED),
             rr95_save_qualified(info->courses_won), RR95_SAVE_COURSES);
    int foot = tracks + th + U(4), reserve = slot->writable ? U(26) : 0;
    int room = x1 - reserve - x0 - panel_text_width(qualified, PANEL_REGULAR, U(15)) - U(8);
    int pills = badges_right(slot, x1 - reserve, foot, room < U(40) ? U(40) : room);
    panel_text(qualified, x0, foot, pills - U(6), foot + U(15), PANEL_REGULAR, U(15), PANEL_DIM, left);
    panel_text(date, x0, foot + U(15), x1 - reserve, foot + U(29), PANEL_REGULAR, U(13), PANEL_FAINT, left);
    if (selected && slot->writable) delete_button(tile, x1 - U(22), foot + (U(29) - U(22)) / 2);
}

static void draw_slot_tile(int tile, int x, int y, int w, int h, bool selected)
{
    RRSaveSlot *slot = tile_slot(tile);
    int r = U(7);
    uint32_t background = selected ? 0xff25252du : 0xff17171cu;
    panel_fill_rounded(x, y, w, h, r, background);
    char date[96];
    format_date(slot->modified, date, sizeof date);
    if (slot->status != RR95_SAVE_OK) {
        draw_damaged_tile(slot, x, y, w, h, date);
        badges(slot, x + U(7), y + U(7), w - U(14));
        if (selected && slot->writable) delete_button(tile, x + w - U(22) - U(6), y + U(6));
    } else {
        draw_card(tile, slot, x, y, w, h, selected, date);
    }
    if (selected) panel_stroke_rounded(x, y, w, h, r, rr95_at_least_one(U(2)), PANEL_YELLOW, 0);
    else panel_stroke_rounded(x, y, w, h, r, rr95_at_least_one(U(1)), 0xff3c3c46u, 0);
}

static int hint(int x, int y, int key, const char *label, bool enabled, int kind, bool draw)
{
    PanelKey which = key == 0 ? PANEL_KEY_MOVE : key == HIT_ENTER ? PANEL_KEY_ACCEPT :
                     key == HIT_DEL ? PANEL_KEY_DELETE : PANEL_KEY_BACK;
    int start = x;
    x += panel_key(x, y, which, state.pad_mode, state.pad_type, draw);
    x += U(7);
    int w = panel_text_width(label, PANEL_REGULAR, U(16));
    if (draw) panel_text(label, x, y, x + w + U(2), y + U(22), PANEL_REGULAR, U(16),
                         enabled ? 0xffd8d8e0u : 0xff60606au,
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    x += w;
    if (draw && enabled && kind) add_hit(start - U(4), y - U(4), x + U(4), y + U(26), kind, 0);
    return x - start;
}

static int hints(int x, int y, bool draw)
{
    int start = x, gap = U(22);
    x += hint(x, y, 0, rr_display_text(RR_TEXT_SAVE_CHOOSE), state.tile_count > 0, 0, draw) + gap;
    x += hint(x, y, HIT_ENTER, locale(state.mode == MODE_SAVE ? 66 : 64), tile_usable(state.selected), HIT_ENTER,
              draw) + gap;
    if (state.tile_count) x += hint(x, y, HIT_DEL, locale(224), tile_deletable(state.selected), HIT_DEL, draw) + gap;
    x += hint(x, y, HIT_CANCEL, locale(204), true, HIT_CANCEL, draw);
    return x - start;
}

static void draw_ask(void)
{
    int w = U(380), pad = U(22), body_px = U(17);
    if (w > panel_width - U(20)) w = panel_width - U(20);
    int title_h = state.ask_title[0] ? U(32) : 0;
    int body_h = panel_text_height(state.ask_body, w - 2 * pad, PANEL_REGULAR, body_px);
    int button_h = U(34), h = pad + title_h + body_h + U(20) + button_h + pad;
    int x = (panel_width - w) / 2, y = (panel_height - h) / 2;
    panel_fill_rounded(x, y, w, h, U(9), 0xfa121216u);
    panel_stroke_rounded(x, y, w, h, U(9), rr95_at_least_one(U(1.5)), 0xff55555fu, 0);
    int line = y + pad;
    if (title_h) {
        panel_text(state.ask_title, x + pad, line, x + w - pad, line + title_h, PANEL_BOLD, U(24), PANEL_WHITE,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        line += title_h;
    }
    panel_text(state.ask_body, x + pad, line, x + w - pad, line + body_h, PANEL_REGULAR, body_px, 0xffc8c8d2u,
         DT_CENTER | DT_WORDBREAK);
    line += body_h + U(20);
    int bw = U(104), gap = U(14), total = state.ask_count * bw + (state.ask_count - 1) * gap;
    int bx = x + (w - total) / 2;
    for (int i = 0; i < state.ask_count; ++i) {
        bool chosen = i == state.ask_choice;
        panel_fill_rounded(bx, line, bw, button_h, U(6), chosen ? 0xff32323au : 0xff202027u);
        panel_stroke_rounded(bx, line, bw, button_h, U(6), rr95_at_least_one(U(chosen ? 2 : 1)),
                             chosen ? PANEL_YELLOW : 0xff4a4a54u,
                       0);
        panel_text(state.ask_labels[i], bx, line, bx + bw, line + button_h, PANEL_BOLD, U(18),
                   chosen ? PANEL_WHITE : 0xffc0c0c8u,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        add_hit(bx, line, bx + bw, line + button_h, HIT_BUTTON, i);
        bx += bw + gap;
    }
}

static void draw_screen(void)
{
    int margin = U(14);
    int pw = panel_width - 2 * margin, ph = panel_height - 2 * margin;
    if (pw > U(820)) pw = U(820);
    int px = (panel_width - pw) / 2, py = margin;
    state.columns = pw >= U(720) ? 4 : 3;
    panel_fill_rounded(px, py, pw, ph, U(10), 0xfa0d0d11u);
    panel_stroke_rounded(px, py, pw, ph, U(10), rr95_at_least_one(U(1)), 0xff34343cu, 0);
    int inner = U(18);
    const char *title = locale(state.mode == MODE_SAVE ? 66 : 64);
    panel_text(title, px + inner, py + U(4), px + pw / 2, py + U(48), PANEL_TITLE, U(36), PANEL_YELLOW,
         DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    char count[96];
    int saves = state.tile_count - (state.mode == MODE_SAVE ? 1 : 0);
    snprintf(count, sizeof count, rr_display_text(RR_TEXT_SAVE_COUNT), saves);
    if (state.status[0])
        panel_text(state.status, px + pw * 35 / 100, py + U(4), px + pw - inner, py + U(48), PANEL_REGULAR, U(16),
                   0xffff7a66u,
             DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    else
        panel_text(count, px + pw / 2, py + U(4), px + pw - inner, py + U(48), PANEL_REGULAR, U(18), PANEL_DIM,
             DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    panel_fill_rect(px + inner, py + U(50), px + pw - inner, py + U(50) + rr95_at_least_one(U(1)), 0xff2c2c34u);
    int footer = py + ph - U(40);
    panel_fill_rect(px + inner, footer, px + pw - inner, footer + rr95_at_least_one(U(1)), 0xff2c2c34u);
    int hy = footer + U(9);
    int hw = hints(0, hy, false);
    hints(px + (pw - hw) / 2, hy, true);
    int gx0 = px + inner, gy0 = py + U(60), gx1 = px + pw - inner - U(12), gy1 = footer - U(10);
    if (!state.tile_count) {
        int middle = (gy0 + gy1) / 2;
        panel_text(rr_display_text(RR_TEXT_SAVE_EMPTY), gx0, middle - U(40), gx1, middle - U(6), PANEL_BOLD, U(28),
                   PANEL_WHITE,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        char help[256];
        snprintf(help, sizeof help, rr_display_text(RR_TEXT_SAVE_EMPTY_HELP), locale(68));
        panel_text(help, gx0 + U(40), middle + U(2), gx1 - U(40), middle + U(50), PANEL_REGULAR, U(17), PANEL_DIM,
             DT_CENTER | DT_WORDBREAK);
        return;
    }
    int gap = U(12), cols = state.columns;
    int card_w = (gx1 - gx0 - (cols - 1) * gap) / cols, card_h = (gy1 - gy0 - gap) / VISIBLE_ROWS;
    state.scroll = rr95_save_grid_scroll(state.selected, cols, VISIBLE_ROWS, state.scroll, state.tile_count);
    for (int row = 0; row < VISIBLE_ROWS; ++row)
        for (int col = 0; col < cols; ++col) {
            int tile = (state.scroll + row) * cols + col;
            if (tile >= state.tile_count) break;
            int x = gx0 + col * (card_w + gap), y = gy0 + row * (card_h + gap);
            add_hit(x, y, x + card_w, y + card_h, HIT_TILE, tile);
            if (state.tiles[tile] < 0) draw_new_tile(x, y, card_w, card_h, tile == state.selected);
            else draw_slot_tile(tile, x, y, card_w, card_h, tile == state.selected);
        }
    int rows = (state.tile_count + cols - 1) / cols;
    if (rows > VISIBLE_ROWS) {
        int tx = gx1 + U(5), tw = rr95_at_least_one(U(4)), track = gy1 - gy0;
        panel_fill_rounded(tx, gy0, tw, track, tw / 2, 0xff2a2a32u);
        int thumb = track * VISIBLE_ROWS / rows, top = gy0 + track * state.scroll / rows;
        panel_fill_rounded(tx, top, tw, thumb, tw / 2, 0xffa0a0acu);
    }
}

static void draw(void)
{
    panel_unit = panel_height / (double)GAME_HEIGHT;
    state.hit_count = 0;
    if (state.mode == MODE_PROMPT) {
        panel_fill_rect(0, 0, panel_width, panel_height, 0x90000000u);
        draw_ask();
        return;
    }
    panel_fill_rect(0, 0, panel_width, panel_height, 0x9c000000u);
    draw_screen();
    if (state.ask != ASK_NONE) {
        state.hit_count = 0;
        panel_fill_rect(0, 0, panel_width, panel_height, 0x8c000000u);
        draw_ask();
    }
}

static void base_layer(const RRPresentation *presentation)
{
    size_t bytes = (size_t)panel_width * panel_height * 4;
    const uint32_t *source = presentation->text_pixels;
    if (!source || !presentation->text_width || !presentation->text_height) {
        memset(panel_canvas, 0, bytes);
        return;
    }
    if (!presentation->text_native && (int)presentation->text_width == panel_width &&
        (int)presentation->text_height == panel_height) {
        memcpy(panel_canvas, source, bytes);
        return;
    }
    for (int y = 0; y < panel_height; ++y) {
        uint32_t sy = (uint32_t)((uint64_t)y * presentation->text_height / panel_height);
        for (int x = 0; x < panel_width; ++x) {
            uint32_t sx = (uint32_t)((uint64_t)x * presentation->text_width / panel_width);
            panel_canvas[(size_t)y * panel_width + x] = source[(size_t)sy * presentation->text_width + sx];
        }
    }
}

static void changed(void);

void rr95_save_screen_layer(const RRRect *rect, RRPresentation *presentation)
{
    if (!state.running || !rect || !presentation) return;
    if (rect->width < GAME_WIDTH / 2 || rect->height < GAME_HEIGHT / 2 || rect->width > 8192 || rect->height > 8192)
        return;
    if (!panel_ensure_canvas((int)rect->width, (int)rect->height)) return;
    state.rect = *rect;
    state.have_rect = true;
    if (state.mode == MODE_PROMPT) base_layer(presentation);
    else memset(panel_canvas, 0, (size_t)panel_width * panel_height * 4);
    load_budget = LOAD_BUDGET;
    images_pending = false;
    draw();
    if (images_pending) changed();
    else if (state.opened && state.mode != MODE_PROMPT) {
        shim_log("save screen: pictures ready after %llu ms", (unsigned long long)(rr95_now_ms() - state.opened));
        state.opened = 0;
    }
    presentation->text_pixels = panel_canvas;
    presentation->text_width = rect->width;
    presentation->text_height = rect->height;
    presentation->text_native = false;
    presentation->text_generation = ((uint64_t)1 << 48) + ++state.generation;
}

static void changed(void)
{
    state.dirty = true;
}

static void reload(void)
{
    RRSaveFolder folders[2] = {{state.folder, true}, {g_shim.data_directory, false}};
    state.slot_count = rr95_save_list(folders, state.mode == MODE_SAVE ? 1 : 2, state.slots, RR95_SAVE_LIMIT);
    state.tile_count = 0;
    if (state.mode == MODE_SAVE) state.tiles[state.tile_count++] = -1;
    for (int i = 0; i < state.slot_count; ++i) {
        const RRSaveSlot *slot = &state.slots[i];
        bool copied = false;
        for (int j = 0; j < state.slot_count && !slot->writable && !copied; ++j)
            copied = rr95_save_is_copy(slot, &state.slots[j]);
        if (!copied && (state.mode == MODE_LOAD || slot->writable)) state.tiles[state.tile_count++] = i;
    }
    if (state.selected >= state.tile_count) state.selected = state.tile_count ? state.tile_count - 1 : 0;
    if (state.selected < 0) state.selected = 0;
    changed();
}

static void set_status(RRDisplayText id)
{
    snprintf(state.status, sizeof state.status, "%s", rr_display_text(id));
    changed();
}

static void finish(const char *path)
{
    if (strlen(path) >= state.capacity || strlen(path) >= sizeof state.result) {
        shim_log("save screen: %s does not fit the game's %u-byte file name buffer", path, (unsigned)state.capacity);
        set_status(RR_TEXT_SAVE_FOLDER_ERROR);
        return;
    }
    snprintf(state.result, sizeof state.result, "%s", path);
    state.chosen = true;
    state.done = true;
}

static void ask(int kind, const char *title, const char *body, int count, const int *ids, const char *const *labels,
                int choice, int escape)
{
    state.ask = kind;
    snprintf(state.ask_title, sizeof state.ask_title, "%s", title ? title : "");
    snprintf(state.ask_body, sizeof state.ask_body, "%s", body ? body : "");
    state.ask_count = count;
    for (int i = 0; i < count; ++i) {
        state.ask_ids[i] = ids[i];
        state.ask_labels[i] = labels[i];
    }
    state.ask_choice = choice;
    state.ask_escape = escape;
    changed();
}

static void ask_about(int kind, int tile)
{
    RRSaveSlot *slot = tile_slot(tile);
    if (!slot) return;
    char date[96], saved[128], body[640];
    format_date(slot->modified, date, sizeof date);
    snprintf(saved, sizeof saved, rr_display_text(RR_TEXT_SAVE_SAVED), date);
    if (slot->status == RR95_SAVE_OK)
        snprintf(body, sizeof body, "%s, %s. %s.\n%s", rider_name(slot->info.character), level_name(slot->info.level),
                 saved, rr_display_text(kind == ASK_DELETE ? RR_TEXT_SAVE_DELETE_HELP : RR_TEXT_SAVE_OVERWRITE_HELP));
    else
        snprintf(body, sizeof body, "%s. %s.\n%s", slot->file, saved,
                 rr_display_text(kind == ASK_DELETE ? RR_TEXT_SAVE_DELETE_HELP : RR_TEXT_SAVE_OVERWRITE_HELP));
    static const int ids[2] = {IDYES, IDNO};
    const char *labels[2] = {locale(386), locale(387)};
    ask(kind, rr_display_text(kind == ASK_DELETE ? RR_TEXT_SAVE_DELETE : RR_TEXT_SAVE_OVERWRITE), body, 2, ids, labels,
        kind == ASK_DELETE ? 1 : 0, 1);
}

static void answer(int choice)
{
    int id = state.ask_ids[choice];
    int kind = state.ask;
    RRSaveSlot *slot = tile_slot(state.selected);
    if (kind == ASK_MESSAGE) {
        state.message_result = id;
        state.done = true;
        return;
    }
    state.ask = ASK_NONE;
    changed();
    if (id != IDYES || !slot) return;
    if (kind == ASK_OVERWRITE) {
        if (rr95_save_backup(slot->path)) finish(slot->path);
        else set_status(RR_TEXT_SAVE_BACKUP_ERROR);
    } else if (kind == ASK_DELETE) {
        char path[MAX_PATH];
        snprintf(path, sizeof path, "%s", slot->path);
        if (rr95_save_delete(path)) {
            shim_log("save screen: moved %s to the backup folder", path);
            state.status[0] = 0;
            reload();
        } else {
            set_status(RR_TEXT_SAVE_DELETE_ERROR);
        }
    }
}

static void activate(void)
{
    if (state.ask != ASK_NONE) {
        answer(state.ask_choice);
        return;
    }
    if (!tile_usable(state.selected)) return;
    RRSaveSlot *slot = tile_slot(state.selected);
    if (state.mode == MODE_LOAD) {
        char copy[MAX_PATH];
        if (!slot->writable && rr95_save_import(slot->path, state.folder, copy, sizeof copy)) {
            shim_log("save screen: copied %s to %s so Save Game can write to it", slot->path, copy);
            finish(copy);
        } else {
            finish(slot->path);
        }
        return;
    }
    if (slot) {
        ask_about(ASK_OVERWRITE, state.selected);
        return;
    }
    if (!CreateDirectoryA(state.folder, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        set_status(RR_TEXT_SAVE_FOLDER_ERROR);
        return;
    }
    SYSTEMTIME time;
    GetLocalTime(&time);
    char path[MAX_PATH];
    if (!rr95_save_new_path(state.folder, time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond,
                            path, sizeof path)) {
        set_status(RR_TEXT_SAVE_FOLDER_ERROR);
        return;
    }
    finish(path);
}

static void cancel(void)
{
    if (state.ask != ASK_NONE) {
        answer(state.ask_escape);
        return;
    }
    state.chosen = false;
    state.done = true;
}

static void delete_selected(void)
{
    if (state.ask == ASK_NONE && tile_deletable(state.selected)) ask_about(ASK_DELETE, state.selected);
}

static void move(int dx, int dy)
{
    if (state.ask != ASK_NONE) {
        int step = dx ? dx : dy;
        state.ask_choice = ((state.ask_choice + step) % state.ask_count + state.ask_count) % state.ask_count;
        changed();
        return;
    }
    if (!state.tile_count) return;
    int next = state.selected;
    if (dy > 1 || dy < -1) {
        for (int i = 0; i < VISIBLE_ROWS; ++i) next = rr95_save_grid_move(next, state.tile_count, state.columns, 0, dy);
    } else {
        next = rr95_save_grid_move(next, state.tile_count, state.columns, dx, dy);
    }
    if (next != state.selected) {
        state.selected = next;
        state.status[0] = 0;
        changed();
    }
}

static void key(WPARAM vk)
{
    switch (vk) {
    case VK_LEFT: case VK_NUMPAD4: move(-1, 0); break;
    case VK_RIGHT: case VK_NUMPAD6: move(1, 0); break;
    case VK_UP: case VK_NUMPAD8: move(0, -1); break;
    case VK_DOWN: case VK_NUMPAD2: move(0, 1); break;
    case VK_TAB: move(1, 0); break;
    case VK_PRIOR: move(0, -VISIBLE_ROWS); break;
    case VK_NEXT: move(0, VISIBLE_ROWS); break;
    case VK_HOME:
        if (state.ask == ASK_NONE && state.tile_count) state.selected = 0, changed();
        break;
    case VK_END:
        if (state.ask == ASK_NONE && state.tile_count) state.selected = state.tile_count - 1, changed();
        break;
    case VK_RETURN: case VK_SPACE: activate(); break;
    case VK_ESCAPE: case VK_BACK: cancel(); break;
    case VK_DELETE: delete_selected(); break;
    case 'Y':
        if (state.ask != ASK_NONE && state.ask_ids[0] == IDYES) answer(0);
        break;
    case 'N':
        if (state.ask != ASK_NONE && state.ask_count > 1 && state.ask_ids[1] == IDNO) answer(1);
        break;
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
    if (step.dx || step.dy) move(step.dx, step.dy);
    uint32_t pressed = step.pressed;
    if (!pressed) return;
    if (pressed & (1u << RR_PAD_SOUTH)) activate();
    else if (pressed & ((1u << RR_PAD_EAST) | (1u << RR_PAD_BACK))) cancel();
    else if (pressed & (1u << RR_PAD_WEST)) delete_selected();
    else if (pressed & (1u << RR_PAD_RIGHT_SHOULDER)) move(0, VISIBLE_ROWS);
    else if (pressed & (1u << RR_PAD_LEFT_SHOULDER)) move(0, -VISIBLE_ROWS);
}

static void poll_pad(void)
{
    RRPadState pad;
    read_pad(&pad);
    apply_pad(panel_input_poll(&state.input, &pad, rr95_now_ms()));
}

static const Hit *hit_at(float x, float y, POINT *point)
{
    float ox = 0, oy = 0;
    if (!state.have_rect || !g_shim.renderer || !g_shim.renderer_api->window_to_output ||
        g_shim.renderer_api->window_to_output(g_shim.renderer, x, y, &ox, &oy) != RR_OK)
        return NULL;
    POINT p = {(LONG)floorf(ox) - state.rect.x, (LONG)floorf(oy) - state.rect.y};
    if (point) *point = p;
    for (int i = state.hit_count - 1; i >= 0; --i)
        if (PtInRect(&state.hits[i].rect, p)) return &state.hits[i];
    return NULL;
}

static void perform(int kind, int value)
{
    switch (kind) {
    case HIT_TILE:
        state.selected = value;
        activate();
        break;
    case HIT_DELETE:
        state.selected = value;
        delete_selected();
        break;
    case HIT_ENTER: activate(); break;
    case HIT_DEL: delete_selected(); break;
    case HIT_CANCEL: cancel(); break;
    case HIT_BUTTON: answer(value); break;
    default: break;
    }
}

static bool on_event(const RREvent *event)
{
    if (!state.running) return false;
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
        hit = hit_at(event->data.motion.x, event->data.motion.y, NULL);
        if (hit && hit->kind == HIT_TILE && state.ask == ASK_NONE && hit->value != state.selected) {
            state.selected = hit->value;
            changed();
        } else if (hit && hit->kind == HIT_BUTTON && hit->value != state.ask_choice) {
            state.ask_choice = hit->value;
            changed();
        }
        return true;
    case RR_EVENT_MOUSE_DOWN:
        if (event->data.button.button < 8) state.mouse_down |= 1u << event->data.button.button;
        if (event->data.button.button == RR_MOUSE_LEFT) {
            hit = hit_at(event->data.button.x, event->data.button.y, NULL);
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
            hit = hit_at(event->data.button.x, event->data.button.y, NULL);
            int kind = state.pressed_kind, value = state.pressed_value;
            state.pressed_kind = HIT_NONE;
            if (hit && hit->kind == kind && hit->value == value) perform(kind, value);
        }
        return true;
    case RR_EVENT_MOUSE_WHEEL:
        if (state.ask == ASK_NONE && event->data.wheel.y) move(0, event->data.wheel.y > 0 ? -1 : 1);
        return true;
    default:
        return false;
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
    panel_input_start(&state.input, &pad, rr95_now_ms(), g_shim.platform_api->pad_input_events, false);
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
                cancel();
                state.ask = ASK_NONE;
                state.done = true;
                break;
            }
            if (msg.message == WM_CLOSE) {
                close = true;
                close_message = msg;
                state.message_result = state.ask_count ? state.ask_ids[state.ask_escape] : 0;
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
        if (state.dirty) {
            state.dirty = false;
            shim_mark_display_dirty();
        }
        shim_present_if_dirty();
        if (!state.done && g_shim.platform) g_shim.platform_api->sleep_ms(g_shim.platform, 8);
    }
    uint64_t release_by = rr95_now_ms() + 1500;
    while (!close && g_shim.platform && rr95_now_ms() < release_by) {
        shim_pump_platform_events();
        read_pad(&pad);
        if (!pad.buttons) break;
        g_shim.platform_api->sleep_ms(g_shim.platform, 8);
    }
    state.running = false;
    g_shim.modal_panel = false;
    state.ask = ASK_NONE;
    shim_mark_display_dirty();
    shim_present_if_dirty();
    if (close) PostMessageA(close_message.hwnd, WM_CLOSE, close_message.wParam, close_message.lParam);
}

static BOOL file_dialog(void *pointer, bool save)
{
    OPENFILENAMEA *dialog = pointer;
    if (state.running || !dialog || !dialog->lpstrFile || dialog->nMaxFile < 2 || !g_shim.renderer || !state.folder[0]) {
        shim_not_implemented(save ? "GetSaveFileNameA" : "GetOpenFileNameA", "file dialogs");
        return FALSE;
    }
    snprintf(state.current, sizeof state.current, "%s", dialog->lpstrFile);
    state.capacity = dialog->lpstrFile == g_szSaveFilePath && dialog->nMaxFile < sizeof g_szSaveFilePath
                         ? sizeof g_szSaveFilePath : dialog->nMaxFile;
    state.mode = save ? MODE_SAVE : MODE_LOAD;
    state.ask = ASK_NONE;
    state.status[0] = 0;
    state.selected = 0;
    state.scroll = 0;
    if (state.columns < 3) state.columns = 3;
    CreateDirectoryA(state.folder, NULL);
    reload();
    if (!save)
        for (int i = 0; i < state.tile_count; ++i)
            if (rr95_save_same_file(state.slots[state.tiles[i]].path, state.current)) state.selected = i;
    shim_log("save screen: %s, %d saves listed from %s", save ? "save" : "load", state.slot_count, state.folder);
    state.opened = rr95_now_ms();
    run();
    state.mode = MODE_NONE;
    if (!state.chosen) {
        shim_log("save screen: canceled");
        return FALSE;
    }
    size_t length = strlen(state.result);
    if (length >= state.capacity) return FALSE;
    memcpy(dialog->lpstrFile, state.result, length + 1);
    const char *name = strrchr(state.result, '\\');
    const char *dot = strrchr(state.result, '.');
    dialog->nFileOffset = (WORD)(name ? name - state.result + 1 : 0);
    dialog->nFileExtension = (WORD)(dot ? (size_t)(dot - state.result + 1) : length);
    shim_log("save screen: %s %s", save ? "saving to" : "loading", state.result);
    return TRUE;
}

static int message(const char *caption, const char *body, UINT type)
{
    (void)caption;
    if (state.running || !body || !g_shim.renderer) return 0;
    int ids[3], count, escape;
    const char *labels[3];
    switch (type & MB_TYPEMASK) {
    case MB_YESNOCANCEL:
        ids[0] = IDYES, ids[1] = IDNO, ids[2] = IDCANCEL, count = 3, escape = 2;
        labels[0] = locale(386), labels[1] = locale(387), labels[2] = locale(204);
        break;
    case MB_YESNO:
        ids[0] = IDYES, ids[1] = IDNO, count = 2, escape = 1;
        labels[0] = locale(386), labels[1] = locale(387);
        break;
    case MB_OKCANCEL:
        ids[0] = IDOK, ids[1] = IDCANCEL, count = 2, escape = 1;
        labels[0] = rr_display_text(RR_TEXT_SAVE_OK), labels[1] = locale(204);
        break;
    default:
        return 0;
    }
    state.mode = MODE_PROMPT;
    state.message_result = 0;
    ask(ASK_MESSAGE, NULL, body, count, ids, labels, 0, escape);
    run();
    state.mode = MODE_NONE;
    shim_log("save screen: prompt answered %d", state.message_result);
    return state.message_result;
}

void rr95_save_screen_startup(const char *settings_path)
{
    memset(&state, 0, sizeof state);
    if (!rr95_save_folder_for(settings_path, state.folder, sizeof state.folder)) state.folder[0] = 0;
    rr95_exe_path(state.art_folders[0], sizeof state.art_folders[0], "rr95data\\IMAGES\\");
    rr95_exe_path(state.art_folders[1], sizeof state.art_folders[1], "rr95data\\hq\\");
    g_shim.event_hook = on_event;
    g_shim.file_dialog_hook = file_dialog;
    g_shim.message_hook = message;
    g_shim.layer_hook = rr95_save_screen_layer;
    shim_log("save screen: saves go to %s", state.folder[0] ? state.folder : "(no folder)");
}
