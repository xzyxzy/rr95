/* Draws the same text and shapes with this PC's GDI and with the portable layer, using fonts baked here,
 * and requires identical pixels. */
#include <windows.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../tools/fontbake/fontbake_core.h"

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

enum { W = 640, H = 360 };

static uint32_t seed = 20261212;
static uint32_t next(uint32_t n)
{
    seed = seed * 1103515245u + 12345u;
    return (seed >> 8) % n;
}

typedef struct Pair {
    HDC dc;
    HBITMAP bitmap;
    uint8_t *real;
    RRGdiObject *portable_dc, *portable_bitmap;
    uint8_t *portable;
    int bpp;
} Pair;

static RGBQUAD palette[256];

static Pair pair(int bpp)
{
    Pair p;
    memset(&p, 0, sizeof p);
    struct {
        BITMAPINFOHEADER header;
        RGBQUAD colors[256];
    } info;
    memset(&info, 0, sizeof info);
    info.header.biSize = sizeof info.header;
    info.header.biWidth = W;
    info.header.biHeight = -H;
    info.header.biPlanes = 1;
    info.header.biBitCount = (WORD)bpp;
    info.header.biClrUsed = bpp == 8 ? 256 : 0;
    memcpy(info.colors, palette, sizeof palette);
    p.dc = CreateCompatibleDC(NULL);
    void *bits = NULL;
    p.bitmap = CreateDIBSection(p.dc, (BITMAPINFO *)&info, DIB_RGB_COLORS, &bits, NULL, 0);
    SelectObject(p.dc, p.bitmap);
    p.real = bits;
    p.portable_dc = rr_gdi_create_dc();
    p.portable_bitmap = rr_gdi_create_dib(W, -H, (uint16_t)bpp, NULL, (const uint8_t *)(const void *)palette, 256, &bits);
    rr_gdi_select(p.portable_dc, p.portable_bitmap);
    p.portable = bits;
    p.bpp = bpp;
    return p;
}

static void close_pair(Pair *p)
{
    DeleteDC(p->dc);
    DeleteObject(p->bitmap);
    rr_gdi_delete_dc(p->portable_dc);
    rr_gdi_delete_object(p->portable_bitmap);
}

static size_t bytes(const Pair *p) { return (size_t)W * H * (size_t)(p->bpp / 8); }

static void fill_both(Pair *p, uint8_t value)
{
    GdiFlush();
    memset(p->real, value, bytes(p));
    memset(p->portable, value, bytes(p));
}

static long differ(const Pair *p)
{
    GdiFlush();
    long n = 0;
    for (size_t i = 0; i < bytes(p); ++i) n += p->real[i] != p->portable[i];
    return n;
}

typedef struct Font {
    HFONT real;
    RRGdiObject *portable;
} Font;

static Font font(const char *face, int height, int weight, int charset, int pitch, int quality)
{
    LOGFONTA lf;
    memset(&lf, 0, sizeof lf);
    lf.lfHeight = height;
    lf.lfWeight = weight;
    lf.lfCharSet = (BYTE)charset;
    lf.lfOutPrecision = OUT_TT_PRECIS;
    lf.lfQuality = (BYTE)quality;
    lf.lfPitchAndFamily = (BYTE)pitch;
    strcpy(lf.lfFaceName, face);
    RRGdiLogFont log;
    memset(&log, 0, sizeof log);
    log.height = height;
    log.weight = weight;
    log.char_set = (uint8_t)charset;
    log.out_precision = OUT_TT_PRECIS;
    log.quality = (uint8_t)quality;
    log.pitch_and_family = (uint8_t)pitch;
    strcpy(log.face, face);
    return (Font){CreateFontIndirectA(&lf), rr_gdi_create_font(&log)};
}

static void use_font(Pair *p, Font f)
{
    SelectObject(p->dc, f.real);
    rr_gdi_select(p->portable_dc, f.portable);
}

static void colors(Pair *p, int mode, COLORREF text, COLORREF back)
{
    SetBkMode(p->dc, mode);
    SetTextColor(p->dc, text);
    SetBkColor(p->dc, back);
    rr_gdi_set_bk_mode(p->portable_dc, mode);
    rr_gdi_set_text_color(p->portable_dc, text);
    rr_gdi_set_bk_color(p->portable_dc, back);
}

static const char *const words[] = {"Road", "Rash", "Big", "Game", "Thrash!", "Options", "Sound", "Mix", "Choose",
                                    "your", "bike", "Weiter", "Rennen", "\xfc" "ber", "Pr\xfc" "geln", "caf\xe9",
                                    "\x93quoted\x94", "dash\x97here", "100%", "$1,000", "(x)", "A", "V", "AV", "Wa",
                                    "Te", "LT", "Yo", "P.", "f", "j", "Tj", "i", "WW", "Length:", "C:\\RR", "a\\b"};

static int random_text(char *out, int capacity, bool lines, bool tabs)
{
    int n = 0, count = 1 + (int)next(14);
    for (int w = 0; w < count; ++w) {
        const char *word = words[next(sizeof words / sizeof words[0])];
        if (tabs && strpbrk(word, ":\\")) word = "Road";
        int length = (int)strlen(word);
        if (n + length + 2 >= capacity) break;
        if (w) out[n++] = lines && !next(8) ? '\n' : tabs && !next(6) ? '\t' : ' ';
        memcpy(out + n, word, (size_t)length);
        n += length;
    }
    out[n] = 0;
    return n;
}

static GdiFontKey key_of(const char *face, int height, int weight, int charset, int pitch, int quality_class)
{
    GdiFontKey key;
    memset(&key, 0, sizeof key);
    strcpy(key.log.face, face);
    key.log.height = height;
    key.log.weight = weight;
    key.log.char_set = (uint8_t)charset;
    key.log.out_precision = OUT_TT_PRECIS;
    key.log.pitch_and_family = (uint8_t)pitch;
    key.quality_class = (uint8_t)quality_class;
    key.scale_num = key.scale_den = 1;
    return key;
}

typedef struct Spec {
    const char *face;
    int height, weight, charset, pitch;
} Spec;

static const Spec specs[] = {
    {"Arial", 15, 0, 0, 4}, {"Arial", -27, 700, 0, 4}, {"Courier New", 18, 700, 0, 5}, {"Wingdings", 18, 400, 2, 4},
    {"MS Sans Serif", 16, 400, 0, 0x24}, {"Arial", 36, 700, 0, 4},
};
enum { SPECS = sizeof specs / sizeof specs[0] };

static uint8_t *baked;
static size_t baked_size;

static void test_compression(void)
{
    size_t size = baked_size;
    uint8_t *copy = malloc(size);
    CHECK(copy != NULL);
    if (!copy) return;
    memcpy(copy, baked, size);
    CHECK(fontbake_pack(&copy, &size));
    CHECK(size < baked_size);
    size_t truncated = size - 1;
    CHECK(!gdi_unpack_fonts(&copy, &truncated));
    CHECK(gdi_unpack_fonts(&copy, &size));
    CHECK(size == baked_size && !memcmp(copy, baked, size));
    free(copy);
}

static void bake_all(void)
{
    BakeRecord *records = calloc(SPECS * 2, sizeof *records);
    size_t count = 0;
    CHECK(records != NULL);
    if (!records) return;
    for (int i = 0; i < SPECS; ++i)
        for (int k = 0; k < 2; ++k) {
            GdiFontKey key = key_of(specs[i].face, specs[i].height, specs[i].weight, specs[i].charset, specs[i].pitch,
                                    k ? GDI_GRAY : GDI_MONO);
            char error[256];
            bool ok = fontbake_record(&key, &records[count], error, sizeof error);
            if (!ok) fprintf(stderr, "bake %s %d: %s\n", specs[i].face, specs[i].height, error);
            CHECK(ok);
            if (ok) ++count;
        }
    CHECK(fontbake_write(records, count, &baked, &baked_size));
    fontbake_free(records, count);
    CHECK(rr_gdi_use_baked_fonts(baked, baked_size));
}

static void test_text_out(void)
{
    for (int bpp = 8; bpp <= 32; bpp += 24) {
        Pair p = pair(bpp);
        for (int i = 0; i < SPECS; ++i) {
            Font f = font(specs[i].face, specs[i].height, specs[i].weight, specs[i].charset, specs[i].pitch,
                          bpp == 32 ? ANTIALIASED_QUALITY : 0);
            use_font(&p, f);
            for (int t = 0; t < 60; ++t) {
                char text[256];
                int n = random_text(text, sizeof text, false, false);
                int mode = next(4) || bpp == 32 ? TRANSPARENT : OPAQUE;
                colors(&p, mode, bpp == 32 ? RGB(255, 255, 255) : RGB(next(256), next(256), next(256)), RGB(9, 27, 246));
                UINT align = next(3) ? 0 : (UINT)(next(2) ? TA_CENTER : TA_RIGHT) | (next(2) ? TA_BASELINE : 0);
                SetTextAlign(p.dc, align);
                rr_gdi_set_text_align(p.portable_dc, align);
                int x = (int)next(W) - 40, y = (int)next(H) - 20;
                fill_both(&p, bpp == 32 && next(3) == 0 ? 0x5a : 0);
                TextOutA(p.dc, x, y, text, n);
                rr_gdi_text_out(p.portable_dc, x, y, text, n);
                SIZE real;
                RRGdiSize portable;
                GetTextExtentPoint32A(p.dc, text, n, &real);
                rr_gdi_text_extent(p.portable_dc, text, n, &portable);
                long d = differ(&p);
                if (d || real.cx != portable.cx || real.cy != portable.cy)
                    fprintf(stderr, "TextOut %s %d bpp %d [%s]: %ld bytes, extent %ld/%d\n", specs[i].face, specs[i].height,
                            bpp, text, d, real.cx, portable.cx);
                CHECK(!d && real.cx == portable.cx && real.cy == portable.cy);
            }
            SetTextAlign(p.dc, 0);
            rr_gdi_set_text_align(p.portable_dc, 0);
            SelectObject(p.dc, GetStockObject(SYSTEM_FONT));
            DeleteObject(f.real);
            rr_gdi_select(p.portable_dc, rr_gdi_stock_object(RR_GDI_SYSTEM_FONT));
            rr_gdi_delete_object(f.portable);
        }
        close_pair(&p);
    }
}

static void test_draw_text(void)
{
    static const UINT formats[] = {0x4c51, 0x4c50, 0x4c70, 0x4850, 0x4851, 0x4852, 0x29, 0x15, 0x25, 0x28, 0x802a,
                                   0x48d0, 0x48d1, 0x4871, 0x48f0, 0x0825, 0x0820, 0x0822, 0x0c10, 0x0811, 0x0810};
    Pair p = pair(8);
    int cases = 0, bad = 0;
    for (int i = 0; i < SPECS; ++i) {
        if (specs[i].charset == SYMBOL_CHARSET) continue;
        Font f = font(specs[i].face, specs[i].height, specs[i].weight, specs[i].charset, specs[i].pitch, 0);
        use_font(&p, f);
        for (int t = 0; t < 150; ++t) {
            UINT format = formats[next(sizeof formats / sizeof formats[0])];
            char text[256], copy[256];
            random_text(text, sizeof text, !(format & DT_SINGLELINE), (format & DT_EXPANDTABS) && (format & DT_SINGLELINE));
            strcpy(copy, text);
            RECT rect;
            rect.left = (LONG)next(120);
            rect.top = (LONG)next(80);
            rect.right = rect.left + 140 + (LONG)next(360);
            rect.bottom = rect.top + 40 + (LONG)next(240);
            DRAWTEXTPARAMS params = {sizeof params, 4, 0, 0, 0};
            if (next(2)) params = (DRAWTEXTPARAMS){sizeof params, 20, 35, 40, 0};
            bool with_params = next(2);
            int mode = next(5) ? TRANSPARENT : OPAQUE;
            colors(&p, mode, RGB(next(256), next(256), next(256)), RGB(200, 30, 90));
            fill_both(&p, 0);
            RECT r1 = rect;
            DRAWTEXTPARAMS p1 = params;
            int h1 = DrawTextExA(p.dc, text, -1, &r1, format, with_params ? &p1 : NULL);
            RRGdiRect r2 = {rect.left, rect.top, rect.right, rect.bottom};
            RRGdiDrawTextParams p2 = {params.iTabLength, params.iLeftMargin, params.iRightMargin, 0};
            int h2 = rr_gdi_draw_text(p.portable_dc, copy, -1, &r2, format, with_params ? &p2 : NULL);
            long d = differ(&p);
            bool same = h1 == h2 && r1.left == r2.left && r1.top == r2.top && r1.right == r2.right &&
                        r1.bottom == r2.bottom && !d;
            ++cases;
            if (!same) {
                ++bad;
                fprintf(stderr, "DrawText %s %d format %04x rect %ld,%ld,%ld,%ld mode %d params %d:%d,%d,%d [%s]: height %d/%d, "
                        "%ld bytes\n", specs[i].face, specs[i].height, format, rect.left, rect.top, rect.right, rect.bottom,
                        mode, with_params, params.iTabLength, params.iLeftMargin, params.iRightMargin, text, h1, h2, d);
            }
        }
        SelectObject(p.dc, GetStockObject(SYSTEM_FONT));
        DeleteObject(f.real);
        rr_gdi_select(p.portable_dc, rr_gdi_stock_object(RR_GDI_SYSTEM_FONT));
        rr_gdi_delete_object(f.portable);
    }
    printf("DrawText: %d of %d cases identical\n", cases - bad, cases);
    CHECK(!bad);
    close_pair(&p);
}

static void test_shapes(void)
{
    Pair p = pair(8);
    for (int t = 0; t < 200; ++t) {
        for (int i = 0; i < 256; ++i) palette[i] = (RGBQUAD){(BYTE)next(256), (BYTE)next(256), (BYTE)next(256), 0};
        SetDIBColorTable(p.dc, 0, 256, palette);
        rr_gdi_set_dib_colors(p.portable_dc, 0, 256, (const uint8_t *)(const void *)palette);
        fill_both(&p, 0);
        COLORREF color = RGB(next(256), next(256), next(256));
        HBRUSH brush = CreateSolidBrush(color);
        RRGdiObject *portable_brush = rr_gdi_create_solid_brush(color);
        RECT r = {(LONG)next(W) - 20, (LONG)next(H) - 20, (LONG)next(W), (LONG)next(H)};
        RRGdiRect pr = {r.left, r.top, r.right, r.bottom};
        if (next(2)) {
            FillRect(p.dc, &r, brush);
            rr_gdi_fill_rect(p.portable_dc, &pr, portable_brush);
        } else {
            FrameRect(p.dc, &r, brush);
            rr_gdi_frame_rect(p.portable_dc, &pr, portable_brush);
        }
        int stock = next(2) ? BLACK_BRUSH : DKGRAY_BRUSH;
        RECT s = {(LONG)next(W), (LONG)next(H), (LONG)next(W), (LONG)next(H)};
        RRGdiRect ps = {s.left, s.top, s.right, s.bottom};
        FillRect(p.dc, &s, GetStockObject(stock));
        rr_gdi_fill_rect(p.portable_dc, &ps, rr_gdi_stock_object(stock));
        PatBlt(p.dc, 30, 20, 50, 40, BLACKNESS);
        rr_gdi_pat_blt(p.portable_dc, 30, 20, 50, 40, RR_GDI_BLACKNESS);
        long d = differ(&p);
        if (d) fprintf(stderr, "shape %d: %ld bytes differ\n", t, d);
        CHECK(!d);
        DeleteObject(brush);
        rr_gdi_delete_object(portable_brush);
    }
    close_pair(&p);
    for (int i = 0; i < 256; ++i) palette[i] = (RGBQUAD){(BYTE)i, (BYTE)(i * 3), (BYTE)(255 - i), 0};
}

static void test_lines(void)
{
    Pair p = pair(8);
    long bad = 0;
    for (int t = 0; t < 1400; ++t) {
        int width = t % 7;
        COLORREF color = RGB(next(256), next(256), next(256));
        int x0 = (int)next(W + 40) - 20, y0 = (int)next(H + 40) - 20, x1 = (int)next(W + 40) - 20,
            y1 = (int)next(H + 40) - 20;
        if (t % 5 == 0) y1 = y0;
        if (t % 5 == 1) x1 = x0;
        if (t % 5 == 2) x1 = x0 + (y1 - y0) * (next(2) ? 1 : -1) * (next(2) ? 2 : 1);
        if (t % 23 == 0) x1 = x0, y1 = y0;
        fill_both(&p, 0);
        HPEN pen = CreatePen(PS_SOLID, width, color);
        HGDIOBJ old = SelectObject(p.dc, pen);
        MoveToEx(p.dc, x0, y0, NULL);
        LineTo(p.dc, x1, y1);
        SelectObject(p.dc, old);
        DeleteObject(pen);
        RRGdiObject *portable_pen = rr_gdi_create_pen(0, width, color);
        RRGdiObject *portable_old = rr_gdi_select(p.portable_dc, portable_pen);
        rr_gdi_move_to(p.portable_dc, x0, y0, NULL);
        rr_gdi_line_to(p.portable_dc, x1, y1);
        rr_gdi_select(p.portable_dc, portable_old);
        rr_gdi_delete_object(portable_pen);
        long d = differ(&p);
        if (d) fprintf(stderr, "line width %d from %d,%d to %d,%d: %ld bytes differ\n", width, x0, y0, x1, y1, d);
        bad += d != 0;
    }
    CHECK(!bad);
    close_pair(&p);
}

static void test_regions(void)
{
    for (int t = 0; t < 300; ++t) {
        HRGN real = CreateRectRgn(0, 0, 0, 0);
        RRGdiObject *portable = rr_gdi_create_rect_region(0, 0, 0, 0);
        int real_type = 0, portable_type = 0;
        for (int k = 0; k < 1 + (int)next(6); ++k) {
            int l = (int)next(200), tp = (int)next(200), r = l + (int)next(80), b = tp + (int)next(80);
            int mode = k ? 1 + (int)next(4) : RGN_OR;
            HRGN add = CreateRectRgn(l, tp, r, b);
            RRGdiObject *portable_add = rr_gdi_create_rect_region(l, tp, r, b);
            real_type = CombineRgn(real, real, add, mode);
            portable_type = rr_gdi_combine_region(portable, portable, portable_add, mode);
            DeleteObject(add);
            rr_gdi_delete_object(portable_add);
        }
        DWORD size = GetRegionData(real, 0, NULL);
        uint8_t a[4096], b[4096];
        CHECK(size == rr_gdi_region_data(portable, 0, NULL));
        if (size <= sizeof a) {
            GetRegionData(real, size, (RGNDATA *)a);
            rr_gdi_region_data(portable, size, b);
            CHECK(!memcmp(a + 4, b + 4, 4) && !memcmp(a + 8, b + 8, 4) && !memcmp(a + 16, b + 16, size - 16));
        }
        CHECK(real_type == portable_type);
        DeleteObject(real);
        rr_gdi_delete_object(portable);
    }
}

static void test_gray_backgrounds(void)
{
    Pair p = pair(32);
    Font f = font("Arial", -27, 700, 0, 4, ANTIALIASED_QUALITY);
    use_font(&p, f);
    colors(&p, TRANSPARENT, RGB(255, 255, 255), 0);
    for (int g = 0; g < 256; g += 5) {
        fill_both(&p, (uint8_t)g);
        TextOutA(p.dc, 10, 10, "Wave@&gO%", 9);
        rr_gdi_text_out(p.portable_dc, 10, 10, "Wave@&gO%", 9);
        long d = differ(&p);
        if (d) fprintf(stderr, "gray background %d: %ld bytes differ\n", g, d);
        CHECK(!d);
    }
    SelectObject(p.dc, GetStockObject(SYSTEM_FONT));
    DeleteObject(f.real);
    rr_gdi_select(p.portable_dc, rr_gdi_stock_object(RR_GDI_SYSTEM_FONT));
    rr_gdi_delete_object(f.portable);
    close_pair(&p);
}

static void test_alpha_blend(void)
{
    Pair p = pair(32);
    Pair q = pair(32);
    long bad = 0;
    for (int t = 0; t < 120; ++t) {
        fill_both(&p, 0);
        for (size_t i = 0; i < bytes(&p); ++i) p.real[i] = p.portable[i] = (uint8_t)next(256);
        for (int i = 0; i < W * H; ++i) {
            uint32_t a = next(4) == 0 ? 0 : next(3) == 0 ? 255 : next(256);
            uint32_t pixel = a << 24 | next(a + 1) << 16 | next(a + 1) << 8 | next(a + 1);
            memcpy(q.real + i * 4, &pixel, 4);
            memcpy(q.portable + i * 4, &pixel, 4);
        }
        int sw = 8 + (int)next(40), sh = 8 + (int)next(40), dw = 1 + (int)next(90), dh = 1 + (int)next(90);
        int x = (int)next(W) - 20, y = (int)next(H) - 20;
        BLENDFUNCTION blend = {AC_SRC_OVER, 0, (BYTE)(t % 3 ? next(256) : 255), AC_SRC_ALPHA};
        GdiAlphaBlend(p.dc, x, y, dw, dh, q.dc, 3, 2, sw, sh, blend);
        rr_gdi_alpha_blend(p.portable_dc, x, y, dw, dh, q.portable_dc, 3, 2, sw, sh, blend.SourceConstantAlpha, true);
        long d = differ(&p);
        if (d) fprintf(stderr, "alpha blend %d: %ld bytes differ\n", t, d);
        bad += d != 0;
    }
    CHECK(!bad);
    close_pair(&p);
    close_pair(&q);
}

static void test_shareable(const char *folder)
{
    CHECK(rr_gdi_font_mode(RR_GDI_FONTS_SHAREABLE, NULL, folder, NULL) == RR_GDI_FONTS_SHAREABLE);
    Pair p = pair(8);
    Font f = font("Arial", 20, 0, 0, 4, 0);
    use_font(&p, f);
    colors(&p, TRANSPARENT, RGB(255, 255, 255), 0);
    fill_both(&p, 0);
    TextOutA(p.dc, 10, 10, "Liberation Sans stands in for Arial", 35);
    rr_gdi_text_out(p.portable_dc, 10, 10, "Liberation Sans stands in for Arial", 35);
    SIZE real;
    RRGdiSize portable;
    GetTextExtentPoint32A(p.dc, "Liberation Sans stands in for Arial", 35, &real);
    rr_gdi_text_extent(p.portable_dc, "Liberation Sans stands in for Arial", 35, &portable);
    long lit = 0;
    for (size_t i = 0; i < bytes(&p); ++i) lit += p.portable[i] != 0;
    printf("shareable Arial: %ld of %ld text bytes differ, width %d against %ld\n", differ(&p), lit, portable.cx, real.cx);
    CHECK(lit > 500 && abs(portable.cx - (int)real.cx) * 10 <= (int)real.cx);
    SelectObject(p.dc, GetStockObject(SYSTEM_FONT));
    DeleteObject(f.real);
    rr_gdi_select(p.portable_dc, rr_gdi_stock_object(RR_GDI_SYSTEM_FONT));
    rr_gdi_delete_object(f.portable);
    close_pair(&p);
}

int main(int argc, char **argv)
{
    for (int i = 0; i < 256; ++i) palette[i] = (RGBQUAD){(BYTE)i, (BYTE)(i * 3), (BYTE)(255 - i), 0};
    bake_all();
    test_compression();
    test_text_out();
    test_draw_text();
    test_shapes();
    test_regions();
    test_gray_backgrounds();
    test_alpha_blend();
    test_lines();
    if (argc > 1) test_shareable(argv[1]);
    rr_gdi_fonts_reset();
    free(baked);
    if (failures) fprintf(stderr, "%d checks against Windows GDI failed\n", failures);
    return failures ? 1 : 0;
}
