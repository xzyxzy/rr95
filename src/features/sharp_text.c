#include <windows.h>
#include <ddraw.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "sharp_text.h"
#include "widescreen.h"
#include "../renderer/wide_layout.h"
#include "../settings/settings_schema.h"
#include "../settings/feature_flags.h"
#include "../shim/shim.h"
#ifdef RR95_PORTABLE_GDI
#include "../shim/shim_gdi.h"
#endif
#include "MENUINPUT.H"

extern LPDIRECTDRAWSURFACE g_pPrimarySurface, g_pMenuFrontSurface, g_pOverlaySurface;

enum { MAX_ITEMS = 256, TEXT_BYTES = 256, GAME_WIDTH = 640, GAME_HEIGHT = 480 };

#define ELLIPSIS_FLAGS (DT_END_ELLIPSIS | DT_PATH_ELLIPSIS | DT_WORD_ELLIPSIS)

typedef enum ItemKind { ITEM_DRAW_TEXT, ITEM_TEXT_OUT, ITEM_GLYPH, ITEM_IMAGE } ItemKind;

typedef struct MenuImage {
    const uint32_t *source;
    uint32_t width, height;
    uint32_t *pixels;
    HDC dc;
    HBITMAP bitmap;
    HGDIOBJ original;
    struct MenuImage *next;
} MenuImage;

typedef struct TextItem {
    ItemKind kind;
    int len;
    char text[TEXT_BYTES];
    RECT rect;
    int x, y;
    UINT format, align;
    bool has_params;
    DRAWTEXTPARAMS params;
    COLORREF color;
    LOGFONTA font;
    RRMenuRegion region;
    bool has_region;
    uint32_t glyph;
    RRMenuGlyphPainter painter;
    MenuImage *image;
} TextItem;

typedef BOOL(WINAPI *TextOutFn)(HDC, int, int, LPCSTR, int);
typedef int(WINAPI *DrawTextFn)(HDC, LPCSTR, int, LPRECT, UINT);
typedef int(WINAPI *DrawTextExFn)(HDC, LPSTR, int, LPRECT, UINT, LPDRAWTEXTPARAMS);

static TextOutFn real_TextOutA;
static DrawTextFn real_DrawTextA;
static DrawTextExFn real_DrawTextExA;

static RRSettings *store;
static bool enabled = true;
static TextItem work[MAX_ITEMS], shown[MAX_ITEMS];
static int work_count, shown_count;
static uint64_t work_version = 1, shown_version, drawn_version;
static bool menu_on_screen;
static void *work_surface, *front_surface;
static uint32_t *layer, *mask;
static HDC mask_dc;
static HBITMAP mask_bitmap;
static HGDIOBJ mask_original;
static int layer_width, layer_height;
static uint32_t drawn_menu_width;
static uint64_t layer_generation;
static bool layer_fresh;
static MenuImage *images;
static size_t image_bytes;
static void clear_images(void)
{
    while (images) {
        MenuImage *next = images->next;
        if (images->dc) {
            if (images->original) SelectObject(images->dc,images->original);
            DeleteDC(images->dc);
        }
        if (images->bitmap) DeleteObject(images->bitmap);
        free(images);
        images = next;
    }
    image_bytes = 0;
}

static void resolve(void)
{
    if (real_DrawTextExA) return;
#ifdef RR95_PORTABLE_GDI
    real_TextOutA = rr95_gdi_TextOutA;
    real_DrawTextA = rr95_gdi_DrawTextA;
    real_DrawTextExA = rr95_gdi_DrawTextExA;
#else
    HMODULE user32 = GetModuleHandleA("user32.dll"), gdi32 = GetModuleHandleA("gdi32.dll");
    real_TextOutA = (TextOutFn)(void *)GetProcAddress(gdi32, "TextOutA");
    real_DrawTextA = (DrawTextFn)(void *)GetProcAddress(user32, "DrawTextA");
    real_DrawTextExA = (DrawTextExFn)(void *)GetProcAddress(user32, "DrawTextExA");
#endif
}

static bool credits(void)
{
    return g_dwCurrentScreen == MENU_SCREEN_CREDITS || g_dwCurrentScreen == MENU_SCREEN_END_CREDITS;
}

/* The credits scroll on the overlay surface instead of the primary one. */
static void *text_surface(void)
{
    return credits() ? (void *)g_pOverlaySurface : (void *)g_pPrimarySurface;
}

static void sync_items(void)
{
    void *surface = text_surface();
    if (work_surface != surface || front_surface != (void *)g_pMenuFrontSurface) {
        work_count = shown_count = 0;
        ++work_version;
        shown_version = 0;
        menu_on_screen = false;
        work_surface = surface;
        front_surface = g_pMenuFrontSurface;
    }
}

static bool capturing(HDC dc)
{
    sync_items();
    void *surface = text_surface();
    return (enabled || rr95_menu_art_active()) && dc && surface && dc == shim_ddraw_surface_dc(surface);
}

static POINT anchor(const TextItem *item)
{
    POINT point;
    if (item->kind == ITEM_TEXT_OUT) {
        point.x = item->x + 1;
        point.y = item->y + 1;
    } else {
        point.x = (item->rect.left + item->rect.right) / 2;
        point.y = (item->rect.top + item->rect.bottom) / 2;
    }
    return point;
}

static void erase(const RECT *rect, const uint8_t *written)
{
    int kept = 0;
    for (int i = 0; i < work_count; ++i) {
        POINT point = anchor(&work[i]);
        bool covered = !rect || PtInRect(rect, point);
        if (covered && rect && written)
            covered = written[(size_t)(point.y - rect->top) * (rect->right - rect->left) + point.x - rect->left] != 0;
        if (!covered) work[kept++] = work[i];
    }
    if (kept != work_count) {
        work_count = kept;
        ++work_version;
    }
}

static bool same(const TextItem *a, const TextItem *b)
{
    return a->kind == b->kind && a->len == b->len && a->color == b->color && a->x == b->x && a->y == b->y &&
           a->glyph == b->glyph && a->painter == b->painter && a->image == b->image &&
           EqualRect(&a->rect, &b->rect) && !memcmp(a->text, b->text, (size_t)a->len);
}

static void add(const TextItem *item)
{
    for (int i = 0; i < work_count; ++i) {
        if (same(&work[i], item)) {
            memmove(&work[i], &work[i + 1], (size_t)(work_count - i - 1) * sizeof *work);
            --work_count;
            break;
        }
    }
    if (work_count == MAX_ITEMS) {
        memmove(&work[0], &work[1], (MAX_ITEMS - 1) * sizeof *work);
        --work_count;
    }
    work[work_count++] = *item;
    ++work_version;
}

void rr95_sharp_text_glyph(void *context, const RRRect *rect, uint32_t glyph, uint32_t color, RRMenuGlyphPainter painter)
{
    HDC dc = context;
    if (!dc || !rect || !painter || !rect->width || !rect->height || rect->width > 4096 || rect->height > 4096) return;
    if (capturing(dc)) {
        TextItem item = {0};
        item.kind = ITEM_GLYPH;
        item.len = 1;
        item.rect = (RECT){rect->x, rect->y, rect->x + (LONG)rect->width, rect->y + (LONG)rect->height};
        item.glyph = glyph;
        item.painter = painter;
        item.color = color;
        item.has_region = rr95_wide_menu_text_region(&item.region);
        add(&item);
    } else {
        COLORREF old = SetTextColor(dc, color);
        painter(dc, rect, glyph);
        SetTextColor(dc, old);
    }
}

static MenuImage *cache_image(const uint32_t *pixels, uint32_t width, uint32_t height)
{
    if (!pixels || !width || !height || width > 2048 || height > 2048) return NULL;
    for (MenuImage *image = images; image; image = image->next)
        if (image->source == pixels && image->width == width && image->height == height) return image;
    size_t bytes = (size_t)width * height * 4;
    if (image_bytes + bytes > 64u * 1024u * 1024u) return NULL;
    MenuImage *image = calloc(1,sizeof *image);
    if (!image) return NULL;
    image->source = pixels; image->width = width; image->height = height;
    image->dc = CreateCompatibleDC(NULL);
    BITMAPINFO info = {0};
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = (LONG)width; info.bmiHeader.biHeight = -(LONG)height;
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32;
    image->bitmap = CreateDIBSection(image->dc,&info,DIB_RGB_COLORS,(void **)&image->pixels,NULL,0);
    if (!image->dc || !image->bitmap || !image->pixels) {
        if (image->bitmap) DeleteObject(image->bitmap);
        if (image->dc) DeleteDC(image->dc);
        free(image); return NULL;
    }
    image->original = SelectObject(image->dc,image->bitmap);
    for (size_t i = 0; i < (size_t)width * height; ++i) {
        uint32_t pixel = pixels[i], a = pixel >> 24;
        image->pixels[i] = a << 24 | (((pixel >> 16 & 255) * a / 255) << 16) |
                          (((pixel >> 8 & 255) * a / 255) << 8) | ((pixel & 255) * a / 255);
    }
    image->next = images; images = image; image_bytes += bytes;
    return image;
}
void rr95_sharp_text_image(void *context, const RRRect *rect, const uint32_t *pixels, uint32_t width, uint32_t height)
{
    HDC dc = context;
    if (!dc || !rect || !rect->width || !rect->height || rect->width > 4096 || rect->height > 4096) return;
    MenuImage *image = cache_image(pixels,width,height);
    if (!image) return;
    if (capturing(dc)) {
        TextItem item = {0};
        item.kind = ITEM_IMAGE; item.len = 1; item.image = image;
        item.rect = (RECT){rect->x,rect->y,rect->x+(LONG)rect->width,rect->y+(LONG)rect->height};
        item.has_region = rr95_wide_menu_text_region(&item.region);
        add(&item);
    } else {
        BLENDFUNCTION blend = {AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        GdiAlphaBlend(dc,rect->x,rect->y,(int)rect->width,(int)rect->height,image->dc,0,0,(int)width,(int)height,blend);
    }
}

static void fill(TextItem *item, HDC dc, const char *text, int length)
{
    HGDIOBJ font = GetCurrentObject(dc, OBJ_FONT);
    if (length < 0) length = text ? (int)strlen(text) : 0;
    if (length > TEXT_BYTES - 1) length = TEXT_BYTES - 1;
    item->len = length;
    if (length) memcpy(item->text, text, (size_t)length);
    item->text[length] = 0;
    item->color = GetTextColor(dc);
    item->align = GetTextAlign(dc);
    item->has_region = rr95_wide_menu_text_region(&item->region);
    if (!font || !GetObjectA(font, sizeof item->font, &item->font)) memset(&item->font, 0, sizeof item->font);
}

static BOOL WINAPI shim_TextOutA(HDC dc, int x, int y, LPCSTR text, int length)
{
    resolve();
    if (capturing(dc) && GetBkMode(dc) == TRANSPARENT) {
        TextItem item;
        memset(&item, 0, sizeof item);
        item.kind = ITEM_TEXT_OUT;
        item.x = x;
        item.y = y;
        fill(&item, dc, text, length);
        add(&item);
        return TRUE;
    }
    return real_TextOutA(dc, x, y, text, length);
}

static bool capture_box(HDC dc, LPCSTR text, int length, LPRECT rect, UINT format, LPDRAWTEXTPARAMS params)
{
    if (!rect || !text || (format & DT_CALCRECT) || !capturing(dc) || GetBkMode(dc) != TRANSPARENT) return false;
    TextItem item;
    memset(&item, 0, sizeof item);
    item.kind = ITEM_DRAW_TEXT;
    item.rect = *rect;
    item.format = format;
    if (params && params->cbSize >= sizeof(DRAWTEXTPARAMS)) {
        item.has_params = true;
        item.params = *params;
    }
    fill(&item, dc, text, length);
    add(&item);
    return true;
}

static int WINAPI shim_DrawTextA(HDC dc, LPCSTR text, int length, LPRECT rect, UINT format)
{
    resolve();
    if (capture_box(dc, text, length, rect, format, NULL)) {
        RECT measured = *rect;
        return real_DrawTextA(dc, text, length, &measured, format | DT_CALCRECT);
    }
    return real_DrawTextA(dc, text, length, rect, format);
}

static int WINAPI shim_DrawTextExA(HDC dc, LPSTR text, int length, LPRECT rect, UINT format, LPDRAWTEXTPARAMS params)
{
    resolve();
    if (capture_box(dc, text, length, rect, format, params)) {
        RECT measured = *rect;
        return real_DrawTextExA(dc, text, length, &measured, format | DT_CALCRECT, params);
    }
    return real_DrawTextExA(dc, text, length, rect, format, params);
}

SHIM_IMPORT(TextOutA, 20);
SHIM_IMPORT(DrawTextA, 20);
SHIM_IMPORT(DrawTextExA, 24);

static void surface_event(const ShimSurfaceChange *change)
{
    rr95_menu_art_surface_event(change);
    sync_items();
    void *surface = change->surface, *source = change->source;
    ShimSurfaceEvent event = change->event;
    const RECT *rect = &change->rect;
    if (event == SHIM_SURFACE_FLIP) {
        menu_on_screen = false;
        return;
    }
    if (event == SHIM_SURFACE_DESTROY) {
        if (surface == work_surface || surface == front_surface) {
            work_count = shown_count = 0;
            ++work_version;
            shown_version = 0;
            menu_on_screen = false;
            work_surface = front_surface = NULL;
        }
        return;
    }
    void *text = text_surface();
    if (surface && surface == text) erase(credits() ? NULL : rect, change->written);
    if (!surface || surface != (void *)g_pMenuFrontSurface) return;
    if (event == SHIM_SURFACE_BLIT && source && source == text) {
        if (shown_version != work_version) {
            memcpy(shown, work, (size_t)work_count * sizeof *work);
            shown_count = work_count;
            shown_version = work_version;
        }
        menu_on_screen = true;
    } else {
        menu_on_screen = false;
    }
}

bool rr95_sharp_text_startup(RRSettings *settings)
{
    store = settings;
    enabled = true;
    work_count = shown_count = 0;
    clear_images();
    ++work_version;
    shown_version = 0;
    menu_on_screen = false;
    work_surface = front_surface = NULL;
    layer_fresh = true;
    resolve();
    g_shim.surface_hook = surface_event;
    if (!settings) return false;
    bool loaded = rr_feature_flag_load_default(store, "RR95SharpText", true, &enabled);
    shim_log("sharp text: %s", enabled ? "on" : "off");
    return loaded;
}

bool rr95_sharp_text_enabled(void) { return enabled; }

bool rr95_sharp_text_select(bool value)
{
    if (!rr_feature_flag_save(store, "RR95SharpText", value)) return false;
    enabled = value;
    /* The title and help are not redrawn when a popup closes. Keep their captured
     * labels so switching to native pixels cannot make those areas disappear. */
    ++work_version;
    ++shown_version;
    layer_fresh = true;
    return true;
}

void rr95_sharp_text_shutdown(void)
{
    work_count = shown_count = 0;
    menu_on_screen = false;
    clear_images();
    if (mask_dc) {
        SelectObject(mask_dc,mask_original);
        if (mask_bitmap) DeleteObject(mask_bitmap);
        DeleteDC(mask_dc);
    }
    free(layer);
    layer = mask = NULL;
    mask_dc = NULL; mask_bitmap = NULL; mask_original = NULL;
    layer_width = layer_height = 0;
}

bool rr95_sharp_text_wanted(void)
{
    return menu_on_screen && shown_count > 0;
}

static bool ensure_buffers(int width, int height)
{
    if (layer && width == layer_width && height == layer_height) return true;
    if (mask_dc) {
        SelectObject(mask_dc, mask_original);
        DeleteObject(mask_bitmap);
        DeleteDC(mask_dc);
    }
    free(layer);
    layer = NULL;
    mask = NULL;
    mask_dc = NULL;
    layer_width = layer_height = 0;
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
    layer = malloc((size_t)width * (size_t)height * 4);
    if (!mask_dc || !mask_bitmap || !layer) {
        if (mask_bitmap) DeleteObject(mask_bitmap);
        if (mask_dc) DeleteDC(mask_dc);
        free(layer);
        layer = NULL;
        mask_dc = NULL;
        return false;
    }
    mask_original = SelectObject(mask_dc, mask_bitmap);
    mask = bits;
    layer_width = width;
    layer_height = height;
    layer_fresh = true;
    return true;
}

static void clip_box(RECT *box)
{
    if (box->left < 0) box->left = 0;
    if (box->top < 0) box->top = 0;
    if (box->right > layer_width) box->right = layer_width;
    if (box->bottom > layer_height) box->bottom = layer_height;
}

static void composite(const RECT *box, COLORREF color)
{
    unsigned red = GetRValue(color), green = GetGValue(color), blue = GetBValue(color);
    for (int y = box->top; y < box->bottom; ++y) {
        const uint32_t *coverage = mask + (size_t)y * (size_t)layer_width;
        uint32_t *row = layer + (size_t)y * (size_t)layer_width;
        for (int x = box->left; x < box->right; ++x) {
            unsigned a = (coverage[x] >> 8) & 0xff;
            if (!a) continue;
            unsigned keep = 255 - a, old = row[x];
            unsigned alpha = a + (old >> 24) * keep / 255;
            unsigned r = (red * a + ((old >> 16) & 0xff) * keep) / 255;
            unsigned g = (green * a + ((old >> 8) & 0xff) * keep) / 255;
            unsigned b = (blue * a + (old & 0xff) * keep) / 255;
            row[x] = alpha << 24 | r << 16 | g << 8 | b;
        }
    }
}

static uint32_t image_sample(const MenuImage *image, double x, double y)
{
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > image->width - 1) x = image->width - 1;
    if (y > image->height - 1) y = image->height - 1;
    uint32_t ix = (uint32_t)x, iy = (uint32_t)y;
    uint32_t nx = ix + 1 < image->width ? ix + 1 : ix;
    uint32_t ny = iy + 1 < image->height ? iy + 1 : iy;
    double fx = x - ix, fy = y - iy;
    uint32_t sample[] = {image->pixels[iy * image->width + ix],image->pixels[iy * image->width + nx],
                         image->pixels[ny * image->width + ix],image->pixels[ny * image->width + nx]};
    double weight[] = {(1-fx)*(1-fy),fx*(1-fy),(1-fx)*fy,fx*fy};
    uint32_t result = 0;
    for (unsigned shift = 0; shift < 32; shift += 8) {
        double channel = 0;
        for (int i = 0; i < 4; ++i) channel += ((sample[i] >> shift) & 255) * weight[i];
        result |= (uint32_t)lround(channel) << shift;
    }
    return result;
}
static void draw_image(const MenuImage *image, RECT rect)
{
    if (!image || rect.right <= rect.left || rect.bottom <= rect.top) return;
    RECT clipped = rect;
    clip_box(&clipped);
    for (int y = clipped.top; y < clipped.bottom; ++y) {
        double source_y = ((y - rect.top + 0.5) * image->height / (rect.bottom - rect.top)) - 0.5;
        for (int x = clipped.left; x < clipped.right; ++x) {
            double source_x = ((x - rect.left + 0.5) * image->width / (rect.right - rect.left)) - 0.5;
            uint32_t source = image_sample(image,source_x,source_y), keep = 255 - (source >> 24);
            uint32_t *target = &layer[y * layer_width + x], old = *target;
            uint32_t a = (source >> 24) + (old >> 24) * keep / 255;
            uint32_t r = (source >> 16 & 255) + (old >> 16 & 255) * keep / 255;
            uint32_t g = (source >> 8 & 255) + (old >> 8 & 255) * keep / 255;
            uint32_t b = (source & 255) + (old & 255) * keep / 255;
            *target = a << 24 | r << 16 | g << 8 | b;
        }
    }
}

static int text_width_at_game_size(const TextItem *item)
{
    HFONT font = CreateFontIndirectA(&item->font);
    HGDIOBJ old = SelectObject(mask_dc, font);
    SIZE size = {0, 0};
    GetTextExtentPoint32A(mask_dc, item->text, item->len, &size);
    SelectObject(mask_dc, old);
    DeleteObject(font);
    return size.cx;
}

/* Breaks lines where the 640x480 game breaks them, measured in its own font at its own size, so a
 * larger font cannot rewrap a paragraph. */
static int game_line_breaks(const TextItem *item, char *out)
{
    HFONT font = CreateFontIndirectA(&item->font);
    HGDIOBJ old = SelectObject(mask_dc, font);
    int width = item->rect.right - item->rect.left, len = item->len, start = 0, pos = 0, gap = -1;
    if (item->has_params) width -= item->params.iLeftMargin + item->params.iRightMargin;
    memcpy(out, item->text, (size_t)len + 1);
    while (pos <= len) {
        if (pos == len || out[pos] == ' ' || out[pos] == '\n' || out[pos] == '\r') {
            SIZE size;
            if (pos > start && GetTextExtentPoint32A(mask_dc, out + start, pos - start, &size) && size.cx > width &&
                gap > start) {
                int skip = gap + 1;
                while (out[skip] == ' ') ++skip;
                memmove(out + gap + 1, out + skip, (size_t)(len - skip + 1));
                len -= skip - gap - 1;
                pos -= skip - gap - 1;
                out[gap] = '\n';
                start = gap + 1;
                gap = -1;
                continue;
            }
            if (pos < len && out[pos] != ' ') {
                start = pos + 1;
                gap = -1;
            } else if (pos < len) {
                gap = pos;
            }
        }
        ++pos;
    }
    SelectObject(mask_dc, old);
    DeleteObject(font);
    return len;
}

static bool flush_left_title(const TextItem *item)
{
    return item->kind == ITEM_DRAW_TEXT &&
           (item->format & (DT_SINGLELINE | DT_BOTTOM | DT_RIGHT)) == (DT_SINGLELINE | DT_BOTTOM | DT_RIGHT) &&
           item->rect.left <= 0;
}

static bool flush_right_title(const TextItem *item)
{
    return item->kind == ITEM_DRAW_TEXT &&
           (item->format & (DT_SINGLELINE | DT_BOTTOM | DT_RIGHT | DT_CENTER)) == (DT_SINGLELINE | DT_BOTTOM) &&
           item->rect.right >= GAME_WIDTH - 2;
}

static void draw_item(const TextItem *item, double sx, double sy, uint32_t menu_width)
{
    int left_shift = 0, right_shift = 0;
    if (item->has_region && menu_width > GAME_WIDTH) {
        RRRect dst = rr_wide_menu_region(&item->region, menu_width);
        left_shift = dst.x - item->region.source.x;
        right_shift = left_shift + (int)dst.width - (int)item->region.source.width;
    }
    if (item->kind == ITEM_IMAGE) {
        RECT rect = {(LONG)lround((item->rect.left + left_shift) * sx),(LONG)lround(item->rect.top * sy),
                     (LONG)lround((item->rect.right + right_shift) * sx),(LONG)lround(item->rect.bottom * sy)};
        draw_image(item->image,rect);
        return;
    }
    if (item->kind == ITEM_GLYPH) {
        int x = (int)lround((item->rect.left + left_shift) * sx);
        int y = (int)lround(item->rect.top * sy);
        int right = (int)lround((item->rect.right + right_shift) * sx);
        int bottom = (int)lround(item->rect.bottom * sy);
        if (right <= x || bottom <= y) return;
        RRRect rect = {x, y, (uint32_t)(right - x), (uint32_t)(bottom - y)};
        RECT box = {x - 2, y - 2, right + 2, bottom + 2};
        clip_box(&box);
        int saved = SaveDC(mask_dc);
        PatBlt(mask_dc, box.left, box.top, box.right - box.left, box.bottom - box.top, BLACKNESS);
        IntersectClipRect(mask_dc, box.left, box.top, box.right, box.bottom);
        SetTextColor(mask_dc, RGB(255, 255, 255));
        item->painter(mask_dc, &rect, item->glyph);
        if (saved) RestoreDC(mask_dc, saved);
        GdiFlush();
        if (box.right > box.left && box.bottom > box.top) composite(&box, item->color);
        return;
    }
    LOGFONTA lf = item->font;
    lf.lfHeight = (LONG)lround(lf.lfHeight * sy);
    if (!lf.lfHeight) lf.lfHeight = -1;
    lf.lfWidth = (LONG)lround(lf.lfWidth * sx);
    lf.lfQuality = ANTIALIASED_QUALITY;
    HFONT font = CreateFontIndirectA(&lf);
    HGDIOBJ old = SelectObject(mask_dc, font);
    int pad = abs((int)lf.lfHeight) / 2 + 4;
    RECT box;
    SaveDC(mask_dc);
    if (item->kind == ITEM_TEXT_OUT) {
        SIZE size = {0, 0};
        int x = (int)lround((item->x + left_shift) * sx), y = (int)lround(item->y * sy);
        GetTextExtentPoint32A(mask_dc, item->text, item->len, &size);
        SetTextAlign(mask_dc, item->align);
        SetRect(&box, x - size.cx - pad, y - size.cy - pad, x + size.cx + pad, y + 2 * size.cy + pad);
        clip_box(&box);
        PatBlt(mask_dc, box.left, box.top, box.right - box.left, box.bottom - box.top, BLACKNESS);
        IntersectClipRect(mask_dc, box.left, box.top, box.right, box.bottom);
        real_TextOutA(mask_dc, x, y, item->text, item->len);
    } else {
        RECT r, measured;
        DRAWTEXTPARAMS params = item->params;
        UINT format = enabled ? (item->format & ~ELLIPSIS_FLAGS) | DT_NOCLIP : item->format;
        int len = item->len;
        char lines[TEXT_BYTES];
        memcpy(lines, item->text, (size_t)len + 1);
        SetRect(&r, (int)lround((item->rect.left + left_shift) * sx), (int)lround(item->rect.top * sy),
                (int)lround((item->rect.right + right_shift) * sx), (int)lround(item->rect.bottom * sy));
        params.cbSize = sizeof params;
        params.iLeftMargin = (int)lround(params.iLeftMargin * sx);
        params.iRightMargin = (int)lround(params.iRightMargin * sx);
        if (flush_left_title(item) || flush_right_title(item)) {
            SIZE size = {0, 0};
            GetTextExtentPoint32A(mask_dc, item->text, item->len, &size);
            int drift = size.cx - (int)lround(text_width_at_game_size(item) * sx);
            OffsetRect(&r, flush_left_title(item) ? drift : -drift, 0);
        }
        if (enabled && (format & DT_WORDBREAK) && !(format & DT_SINGLELINE) && !memchr(item->text, '\t', (size_t)len)) {
            len = game_line_breaks(item, lines);
            format &= ~DT_WORDBREAK;
        }
        measured = r;
        real_DrawTextExA(mask_dc, lines, len, &measured, format | DT_CALCRECT, item->has_params ? &params : NULL);
        int ox = (measured.right - measured.left) - (r.right - r.left);
        int oy = (measured.bottom - measured.top) - (r.bottom - r.top);
        if (ox < 0) ox = 0;
        if (oy < 0) oy = 0;
        SetRect(&box, (r.left < measured.left ? r.left : measured.left) - ox - pad,
                (r.top < measured.top ? r.top : measured.top) - oy - pad,
                (r.right > measured.right ? r.right : measured.right) + ox + pad,
                (r.bottom > measured.bottom ? r.bottom : measured.bottom) + oy + pad);
        clip_box(&box);
        PatBlt(mask_dc, box.left, box.top, box.right - box.left, box.bottom - box.top, BLACKNESS);
        IntersectClipRect(mask_dc, box.left, box.top, box.right, box.bottom);
        real_DrawTextExA(mask_dc, lines, len, &r, format, item->has_params ? &params : NULL);
    }
    RestoreDC(mask_dc, -1);
    GdiFlush();
    if (box.right > box.left && box.bottom > box.top) composite(&box, item->color);
    SelectObject(mask_dc, old);
    DeleteObject(font);
}

bool rr95_sharp_text_layer(uint32_t width, uint32_t height, RRPresentation *presentation)
{
    uint32_t menu_width = presentation->menu_width > GAME_WIDTH ? presentation->menu_width : GAME_WIDTH;
    if (!enabled) {
        width = menu_width;
        height = GAME_HEIGHT;
    }
    if (!rr95_sharp_text_wanted() || width < GAME_WIDTH / 2 || height < GAME_HEIGHT / 2 || width > 8192 ||
        height > 8192)
        return false;
    if (!ensure_buffers((int)width, (int)height)) return false;
    if (drawn_version != shown_version || drawn_menu_width != menu_width || layer_fresh) {
        memset(layer, 0, (size_t)width * height * 4);
        SetBkMode(mask_dc, TRANSPARENT);
        SetTextColor(mask_dc, RGB(255, 255, 255));
        double sy = (double)height / GAME_HEIGHT;
        double sx = menu_width > GAME_WIDTH ? sy : (double)width / GAME_WIDTH;
        for (int i = 0; i < shown_count; ++i)
            if (shown[i].len) draw_item(&shown[i], sx, sy, menu_width);
        if (layer_fresh) shim_log("menu text: drew %d labels at %ux%u (%s)", shown_count, width, height,
                                 enabled ? "sharp" : "native");
        drawn_version = shown_version;
        drawn_menu_width = menu_width;
        layer_fresh = false;
        ++layer_generation;
    }
    presentation->text_pixels = layer;
    presentation->text_width = width;
    presentation->text_height = height;
    presentation->text_generation = layer_generation;
    presentation->text_native = !enabled;
    return true;
}
