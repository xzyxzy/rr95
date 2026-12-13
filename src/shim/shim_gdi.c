/* The Win32 GDI and USER32 drawing entry points rr95 uses, implemented on the portable drawing layer.
 * Only Win32 types and constants are used here, no Windows functions, so a non-Windows build can
 * compile this file with its own windows.h and RR95_GDI_PUBLIC_NAMES to get the plain API names. */
#include <windows.h>

#include <stdint.h>
#include <string.h>

#include "../compat/gdi_native.h"

#ifdef RR95_GDI_PUBLIC_NAMES
#define GDI_API(name) name
#define GDI_IMPORT(name, bytes)
#else
#include "shim.h"
#define GDI_API(name) shim_##name
#define GDI_IMPORT(name, bytes) SHIM_IMPORT(name, bytes)
#endif

#define OBJ(handle) ((RRGdiObject *)(void *)(handle))

static RRGdiRect to_rect(const RECT *rect) { return (RRGdiRect){rect->left, rect->top, rect->right, rect->bottom}; }

static RRGdiLogFont to_log_font(const LOGFONTA *font)
{
    RRGdiLogFont out;
    memset(&out, 0, sizeof out);
    out.height = font->lfHeight;
    out.width = font->lfWidth;
    out.escapement = font->lfEscapement;
    out.orientation = font->lfOrientation;
    out.weight = font->lfWeight;
    out.italic = font->lfItalic;
    out.underline = font->lfUnderline;
    out.strike_out = font->lfStrikeOut;
    out.char_set = font->lfCharSet;
    out.out_precision = font->lfOutPrecision;
    out.clip_precision = font->lfClipPrecision;
    out.quality = font->lfQuality;
    out.pitch_and_family = font->lfPitchAndFamily;
    memcpy(out.face, font->lfFaceName, sizeof out.face - 1);
    return out;
}

int WINAPI GDI_API(AddFontResourceExA)(LPCSTR path, DWORD flags, PVOID reserved)
{
    (void)flags;
    (void)reserved;
    return rr_gdi_add_font_file(path);
}
GDI_IMPORT(AddFontResourceExA, 12);

BOOL WINAPI GDI_API(RemoveFontResourceExA)(LPCSTR path, DWORD flags, PVOID reserved)
{
    (void)flags;
    (void)reserved;
    return rr_gdi_remove_font_file(path);
}
GDI_IMPORT(RemoveFontResourceExA, 12);

HDC WINAPI GDI_API(CreateCompatibleDC)(HDC dc)
{
    (void)dc;
    return (HDC)rr_gdi_create_dc();
}
GDI_IMPORT(CreateCompatibleDC, 4);

BOOL WINAPI GDI_API(DeleteDC)(HDC dc) { return rr_gdi_delete_dc(OBJ(dc)); }
GDI_IMPORT(DeleteDC, 4);

HBITMAP WINAPI GDI_API(CreateDIBSection)(HDC dc, const BITMAPINFO *info, UINT usage, void **bits, HANDLE section,
                                         DWORD offset)
{
    (void)dc;
    if (bits) *bits = NULL;
    if (!info || usage != DIB_RGB_COLORS || section || offset) return NULL;
    const BITMAPINFOHEADER *header = &info->bmiHeader;
    if (header->biPlanes != 1 || (header->biCompression != BI_RGB && header->biCompression != BI_BITFIELDS)) return NULL;
    uint32_t masks[3], *mask_pointer = NULL;
    if (header->biCompression == BI_BITFIELDS) {
        memcpy(masks, info->bmiColors, sizeof masks);
        mask_pointer = masks;
    }
    uint32_t colors = 0;
    if (header->biBitCount <= 8) colors = header->biClrUsed ? header->biClrUsed : 1u << header->biBitCount;
    if (colors > 256) colors = 256;
    return (HBITMAP)rr_gdi_create_dib(header->biWidth, header->biHeight, header->biBitCount, mask_pointer,
                                      (const uint8_t *)(const void *)info->bmiColors, colors, bits);
}
GDI_IMPORT(CreateDIBSection, 24);

UINT WINAPI GDI_API(SetDIBColorTable)(HDC dc, UINT first, UINT count, const RGBQUAD *colors)
{
    return (UINT)rr_gdi_set_dib_colors(OBJ(dc), first, count, (const uint8_t *)(const void *)colors);
}
GDI_IMPORT(SetDIBColorTable, 16);

HFONT WINAPI GDI_API(CreateFontIndirectA)(const LOGFONTA *font)
{
    if (!font) return NULL;
    RRGdiLogFont log = to_log_font(font);
    return (HFONT)rr_gdi_create_font(&log);
}
GDI_IMPORT(CreateFontIndirectA, 4);

HFONT WINAPI GDI_API(CreateFontA)(int height, int width, int escapement, int orientation, int weight, DWORD italic,
                                  DWORD underline, DWORD strike_out, DWORD char_set, DWORD out_precision,
                                  DWORD clip_precision, DWORD quality, DWORD pitch_and_family, LPCSTR face)
{
    LOGFONTA font;
    memset(&font, 0, sizeof font);
    font.lfHeight = height;
    font.lfWidth = width;
    font.lfEscapement = escapement;
    font.lfOrientation = orientation;
    font.lfWeight = weight;
    font.lfItalic = (BYTE)italic;
    font.lfUnderline = (BYTE)underline;
    font.lfStrikeOut = (BYTE)strike_out;
    font.lfCharSet = (BYTE)char_set;
    font.lfOutPrecision = (BYTE)out_precision;
    font.lfClipPrecision = (BYTE)clip_precision;
    font.lfQuality = (BYTE)quality;
    font.lfPitchAndFamily = (BYTE)pitch_and_family;
    if (face) strncpy(font.lfFaceName, face, sizeof font.lfFaceName - 1);
    return GDI_API(CreateFontIndirectA)(&font);
}
GDI_IMPORT(CreateFontA, 56);

HBRUSH WINAPI GDI_API(CreateSolidBrush)(COLORREF color) { return (HBRUSH)rr_gdi_create_solid_brush(color); }
GDI_IMPORT(CreateSolidBrush, 4);

HPEN WINAPI GDI_API(CreatePen)(int style, int width, COLORREF color)
{
    return (HPEN)rr_gdi_create_pen(style, width, color);
}
GDI_IMPORT(CreatePen, 12);

HRGN WINAPI GDI_API(CreateRectRgn)(int left, int top, int right, int bottom)
{
    return (HRGN)rr_gdi_create_rect_region(left, top, right, bottom);
}
GDI_IMPORT(CreateRectRgn, 16);

HRGN WINAPI GDI_API(CreateRectRgnIndirect)(const RECT *rect)
{
    return rect ? GDI_API(CreateRectRgn)(rect->left, rect->top, rect->right, rect->bottom) : NULL;
}
GDI_IMPORT(CreateRectRgnIndirect, 4);

int WINAPI GDI_API(CombineRgn)(HRGN dest, HRGN a, HRGN b, int mode)
{
    return rr_gdi_combine_region(OBJ(dest), OBJ(a), OBJ(b), mode);
}
GDI_IMPORT(CombineRgn, 16);

BOOL WINAPI GDI_API(SetRectRgn)(HRGN region, int left, int top, int right, int bottom)
{
    return rr_gdi_set_rect_region(OBJ(region), left, top, right, bottom);
}
GDI_IMPORT(SetRectRgn, 20);

int WINAPI GDI_API(GetRgnBox)(HRGN region, LPRECT out)
{
    RRGdiRect box;
    int type = rr_gdi_region_box(OBJ(region), &box);
    if (type && out) *out = (RECT){box.left, box.top, box.right, box.bottom};
    return type;
}
GDI_IMPORT(GetRgnBox, 8);

DWORD WINAPI GDI_API(GetRegionData)(HRGN region, DWORD size, LPRGNDATA data)
{
    return rr_gdi_region_data(OBJ(region), size, data);
}
GDI_IMPORT(GetRegionData, 12);

int WINAPI GDI_API(SelectClipRgn)(HDC dc, HRGN region) { return rr_gdi_select_clip_region(OBJ(dc), OBJ(region)); }
GDI_IMPORT(SelectClipRgn, 8);

HGDIOBJ WINAPI GDI_API(GetStockObject)(int which) { return (HGDIOBJ)rr_gdi_stock_object(which); }
GDI_IMPORT(GetStockObject, 4);

BOOL WINAPI GDI_API(DeleteObject)(HGDIOBJ object) { return rr_gdi_delete_object(OBJ(object)); }
GDI_IMPORT(DeleteObject, 4);

HGDIOBJ WINAPI GDI_API(SelectObject)(HDC dc, HGDIOBJ object)
{
    if (rr_gdi_object_kind(object) == RR_GDI_REGION)
        return (HGDIOBJ)(intptr_t)rr_gdi_select_clip_region(OBJ(dc), OBJ(object));
    return (HGDIOBJ)rr_gdi_select(OBJ(dc), OBJ(object));
}
GDI_IMPORT(SelectObject, 8);

HGDIOBJ WINAPI GDI_API(GetCurrentObject)(HDC dc, UINT kind) { return (HGDIOBJ)rr_gdi_current(OBJ(dc), (int)kind); }
GDI_IMPORT(GetCurrentObject, 8);

int WINAPI GDI_API(GetObjectA)(HANDLE handle, int size, LPVOID out)
{
    switch (rr_gdi_object_kind(handle)) {
    case RR_GDI_FONT: {
        RRGdiLogFont log;
        if (!rr_gdi_font_info(OBJ(handle), &log)) return 0;
        if (!out) return sizeof(LOGFONTA);
        LOGFONTA font;
        memset(&font, 0, sizeof font);
        font.lfHeight = log.height;
        font.lfWidth = log.width;
        font.lfEscapement = log.escapement;
        font.lfOrientation = log.orientation;
        font.lfWeight = log.weight;
        font.lfItalic = log.italic;
        font.lfUnderline = log.underline;
        font.lfStrikeOut = log.strike_out;
        font.lfCharSet = log.char_set;
        font.lfOutPrecision = log.out_precision;
        font.lfClipPrecision = log.clip_precision;
        font.lfQuality = log.quality;
        font.lfPitchAndFamily = log.pitch_and_family;
        memcpy(font.lfFaceName, log.face, sizeof font.lfFaceName);
        if (size > (int)sizeof font) size = sizeof font;
        memcpy(out, &font, (size_t)(size > 0 ? size : 0));
        return size;
    }
    case RR_GDI_BITMAP: {
        RRGdiBitmapInfo info;
        if (!rr_gdi_bitmap_info(OBJ(handle), &info)) return 0;
        if (!out) return sizeof(BITMAP);
        BITMAP bitmap = {0, info.width, info.height, info.stride, 1, info.bits_per_pixel, info.bits};
        if (size > (int)sizeof bitmap) size = sizeof bitmap;
        memcpy(out, &bitmap, (size_t)(size > 0 ? size : 0));
        return size;
    }
    default: return 0;
    }
}
GDI_IMPORT(GetObjectA, 12);

int WINAPI GDI_API(SaveDC)(HDC dc) { return rr_gdi_save(OBJ(dc)); }
GDI_IMPORT(SaveDC, 4);

BOOL WINAPI GDI_API(RestoreDC)(HDC dc, int level) { return rr_gdi_restore(OBJ(dc), level); }
GDI_IMPORT(RestoreDC, 8);

int WINAPI GDI_API(IntersectClipRect)(HDC dc, int left, int top, int right, int bottom)
{
    return rr_gdi_intersect_clip(OBJ(dc), left, top, right, bottom);
}
GDI_IMPORT(IntersectClipRect, 20);

COLORREF WINAPI GDI_API(SetTextColor)(HDC dc, COLORREF color)
{
    uint32_t old = rr_gdi_set_text_color(OBJ(dc), color);
    return old == 0xffffffffu ? CLR_INVALID : old;
}
GDI_IMPORT(SetTextColor, 8);

COLORREF WINAPI GDI_API(GetTextColor)(HDC dc)
{
    uint32_t color = rr_gdi_text_color(OBJ(dc));
    return color == 0xffffffffu ? CLR_INVALID : color;
}
GDI_IMPORT(GetTextColor, 4);

COLORREF WINAPI GDI_API(SetBkColor)(HDC dc, COLORREF color)
{
    uint32_t old = rr_gdi_set_bk_color(OBJ(dc), color);
    return old == 0xffffffffu ? CLR_INVALID : old;
}
GDI_IMPORT(SetBkColor, 8);

int WINAPI GDI_API(SetBkMode)(HDC dc, int mode) { return rr_gdi_set_bk_mode(OBJ(dc), mode); }
GDI_IMPORT(SetBkMode, 8);

int WINAPI GDI_API(GetBkMode)(HDC dc) { return rr_gdi_bk_mode(OBJ(dc)); }
GDI_IMPORT(GetBkMode, 4);

UINT WINAPI GDI_API(SetTextAlign)(HDC dc, UINT align)
{
    uint32_t old = rr_gdi_set_text_align(OBJ(dc), align);
    return old == 0xffffffffu ? GDI_ERROR : old;
}
GDI_IMPORT(SetTextAlign, 8);

UINT WINAPI GDI_API(GetTextAlign)(HDC dc)
{
    uint32_t align = rr_gdi_text_align(OBJ(dc));
    return align == 0xffffffffu ? GDI_ERROR : align;
}
GDI_IMPORT(GetTextAlign, 4);

int WINAPI GDI_API(SetMapMode)(HDC dc, int mode) { return rr_gdi_set_map_mode(OBJ(dc), mode); }
GDI_IMPORT(SetMapMode, 8);

BOOL WINAPI GDI_API(SetWindowExtEx)(HDC dc, int x, int y, LPSIZE old)
{
    RRGdiSize previous;
    if (!rr_gdi_set_window_ext(OBJ(dc), x, y, &previous)) return FALSE;
    if (old) *old = (SIZE){previous.cx, previous.cy};
    return TRUE;
}
GDI_IMPORT(SetWindowExtEx, 16);

BOOL WINAPI GDI_API(SetViewportExtEx)(HDC dc, int x, int y, LPSIZE old)
{
    RRGdiSize previous;
    if (!rr_gdi_set_viewport_ext(OBJ(dc), x, y, &previous)) return FALSE;
    if (old) *old = (SIZE){previous.cx, previous.cy};
    return TRUE;
}
GDI_IMPORT(SetViewportExtEx, 16);

BOOL WINAPI GDI_API(LPtoDP)(HDC dc, LPPOINT points, int count)
{
    return rr_gdi_lp_to_dp(OBJ(dc), (RRGdiPoint *)(void *)points, count);
}
GDI_IMPORT(LPtoDP, 12);

BOOL WINAPI GDI_API(MoveToEx)(HDC dc, int x, int y, LPPOINT old)
{
    RRGdiPoint previous;
    if (!rr_gdi_move_to(OBJ(dc), x, y, &previous)) return FALSE;
    if (old) *old = (POINT){previous.x, previous.y};
    return TRUE;
}
GDI_IMPORT(MoveToEx, 16);

BOOL WINAPI GDI_API(LineTo)(HDC dc, int x, int y) { return rr_gdi_line_to(OBJ(dc), x, y); }
GDI_IMPORT(LineTo, 12);

BOOL WINAPI GDI_API(PatBlt)(HDC dc, int x, int y, int width, int height, DWORD rop)
{
    return rr_gdi_pat_blt(OBJ(dc), x, y, width, height, rop);
}
GDI_IMPORT(PatBlt, 24);

BOOL WINAPI GDI_API(GdiAlphaBlend)(HDC dest, int x, int y, int width, int height, HDC source, int sx, int sy,
                                   int source_width, int source_height, BLENDFUNCTION blend)
{
    if (blend.BlendOp != AC_SRC_OVER) return FALSE;
    return rr_gdi_alpha_blend(OBJ(dest), x, y, width, height, OBJ(source), sx, sy, source_width, source_height,
                              blend.SourceConstantAlpha, blend.AlphaFormat == AC_SRC_ALPHA);
}
GDI_IMPORT(GdiAlphaBlend, 44);

BOOL WINAPI GDI_API(GdiFlush)(void) { return TRUE; }
GDI_IMPORT(GdiFlush, 0);

BOOL WINAPI GDI_API(GetTextExtentPoint32A)(HDC dc, LPCSTR text, int length, LPSIZE size)
{
    RRGdiSize out;
    if (!size || !rr_gdi_text_extent(OBJ(dc), text, length, &out)) return FALSE;
    *size = (SIZE){out.cx, out.cy};
    return TRUE;
}
GDI_IMPORT(GetTextExtentPoint32A, 16);

BOOL WINAPI GDI_API(GetTextMetricsA)(HDC dc, LPTEXTMETRICA out)
{
    RRGdiTextMetrics tm;
    if (!out || !rr_gdi_text_metrics(OBJ(dc), &tm)) return FALSE;
    memset(out, 0, sizeof *out);
    out->tmHeight = tm.height;
    out->tmAscent = tm.ascent;
    out->tmDescent = tm.descent;
    out->tmInternalLeading = tm.internal_leading;
    out->tmExternalLeading = tm.external_leading;
    out->tmAveCharWidth = tm.ave_char_width;
    out->tmMaxCharWidth = tm.max_char_width;
    out->tmWeight = tm.weight;
    out->tmOverhang = tm.overhang;
    out->tmDigitizedAspectX = tm.digitized_aspect_x;
    out->tmDigitizedAspectY = tm.digitized_aspect_y;
    out->tmFirstChar = (BYTE)tm.first_char;
    out->tmLastChar = (BYTE)tm.last_char;
    out->tmDefaultChar = (BYTE)tm.default_char;
    out->tmBreakChar = (BYTE)tm.break_char;
    out->tmItalic = tm.italic;
    out->tmUnderlined = tm.underlined;
    out->tmStruckOut = tm.struck_out;
    out->tmPitchAndFamily = tm.pitch_and_family;
    out->tmCharSet = tm.char_set;
    return TRUE;
}
GDI_IMPORT(GetTextMetricsA, 8);

/* TextOutA, DrawTextA and DrawTextExA keep their import slots in features/sharp_text.c, which hands the
 * text it does not capture to these. */
BOOL WINAPI rr95_gdi_TextOutA(HDC dc, int x, int y, LPCSTR text, int length)
{
    return rr_gdi_text_out(OBJ(dc), x, y, text, length);
}

int WINAPI rr95_gdi_DrawTextExA(HDC dc, LPSTR text, int length, LPRECT rect, UINT format, LPDRAWTEXTPARAMS params)
{
    if (!rect) return 0;
    RRGdiRect area = to_rect(rect);
    RRGdiDrawTextParams portable = {0, 0, 0, 0};
    if (params) {
        portable.tab_length = params->iTabLength;
        portable.left_margin = params->iLeftMargin;
        portable.right_margin = params->iRightMargin;
    }
    int height = rr_gdi_draw_text(OBJ(dc), text, length, &area, format, params ? &portable : NULL);
    *rect = (RECT){area.left, area.top, area.right, area.bottom};
    if (params) params->uiLengthDrawn = portable.length_drawn;
    return height;
}

int WINAPI rr95_gdi_DrawTextA(HDC dc, LPCSTR text, int length, LPRECT rect, UINT format)
{
    if (!(format & DT_TABSTOP)) return rr95_gdi_DrawTextExA(dc, (LPSTR)text, length, rect, format, NULL);
    DRAWTEXTPARAMS params = {sizeof params, (int)((format >> 8) & 0xff), 0, 0, 0};
    return rr95_gdi_DrawTextExA(dc, (LPSTR)text, length, rect, format & 0xffff00ff, &params);
}

int WINAPI GDI_API(FillRect)(HDC dc, const RECT *rect, HBRUSH brush)
{
    if (!rect) return 0;
    RRGdiRect area = to_rect(rect);
    return rr_gdi_fill_rect(OBJ(dc), &area, OBJ(brush));
}
GDI_IMPORT(FillRect, 12);

int WINAPI GDI_API(FrameRect)(HDC dc, const RECT *rect, HBRUSH brush)
{
    if (!rect) return 0;
    RRGdiRect area = to_rect(rect);
    return rr_gdi_frame_rect(OBJ(dc), &area, OBJ(brush));
}
GDI_IMPORT(FrameRect, 12);

BOOL WINAPI GDI_API(SetRect)(LPRECT rect, int left, int top, int right, int bottom)
{
    if (!rect) return FALSE;
    *rect = (RECT){left, top, right, bottom};
    return TRUE;
}
GDI_IMPORT(SetRect, 20);

BOOL WINAPI GDI_API(OffsetRect)(LPRECT rect, int dx, int dy)
{
    if (!rect) return FALSE;
    rect->left += dx;
    rect->right += dx;
    rect->top += dy;
    rect->bottom += dy;
    return TRUE;
}
GDI_IMPORT(OffsetRect, 12);

BOOL WINAPI GDI_API(IsRectEmpty)(const RECT *rect)
{
    RRGdiRect area = rect ? to_rect(rect) : (RRGdiRect){0, 0, 0, 0};
    return rr_gdi_rect_empty(rect ? &area : NULL);
}
GDI_IMPORT(IsRectEmpty, 4);

BOOL WINAPI GDI_API(EqualRect)(const RECT *a, const RECT *b)
{
    return a && b && a->left == b->left && a->top == b->top && a->right == b->right && a->bottom == b->bottom;
}
GDI_IMPORT(EqualRect, 8);

BOOL WINAPI GDI_API(IntersectRect)(LPRECT out, const RECT *a, const RECT *b)
{
    if (!out || !a || !b) return FALSE;
    RRGdiRect x = to_rect(a), y = to_rect(b), r;
    BOOL hit = rr_gdi_intersect_rect(&r, &x, &y);
    *out = (RECT){r.left, r.top, r.right, r.bottom};
    return hit;
}
GDI_IMPORT(IntersectRect, 12);

BOOL WINAPI GDI_API(PtInRect)(const RECT *rect, POINT point)
{
    return rect && point.x >= rect->left && point.x < rect->right && point.y >= rect->top && point.y < rect->bottom;
}
GDI_IMPORT(PtInRect, 12);
