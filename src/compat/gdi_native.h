/* Portable drawing for the GDI and USER32 calls rr95 makes: DCs over memory bitmaps, fonts, text,
 * fills, lines, regions and alpha blits. No Windows headers or APIs. Values of flags and constants
 * are the Win32 ones, so a Win32 front end can pass them straight through. */
#ifndef RR95_COMPAT_GDI_NATIVE_H
#define RR95_COMPAT_GDI_NATIVE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RRGdiRect { int32_t left, top, right, bottom; } RRGdiRect;
typedef struct RRGdiPoint { int32_t x, y; } RRGdiPoint;
typedef struct RRGdiSize { int32_t cx, cy; } RRGdiSize;

enum { RR_GDI_FACE_BYTES = 32 };

typedef struct RRGdiLogFont {
    int32_t height, width, escapement, orientation, weight;
    uint8_t italic, underline, strike_out, char_set, out_precision, clip_precision, quality, pitch_and_family;
    char face[RR_GDI_FACE_BYTES];
} RRGdiLogFont;

typedef struct RRGdiTextMetrics {
    int32_t height, ascent, descent, internal_leading, external_leading, ave_char_width, max_char_width, weight,
        overhang, digitized_aspect_x, digitized_aspect_y;
    uint8_t first_char, last_char, default_char, break_char, italic, underlined, struck_out, pitch_and_family,
        char_set;
} RRGdiTextMetrics;

typedef struct RRGdiDrawTextParams {
    int32_t tab_length, left_margin, right_margin;
    uint32_t length_drawn;
} RRGdiDrawTextParams;

typedef struct RRGdiBitmapInfo {
    int32_t width, height, stride;
    uint16_t bits_per_pixel;
    bool top_down;
    void *bits;
} RRGdiBitmapInfo;

typedef struct RRGdiObject RRGdiObject;

enum {
    RR_GDI_PEN = 1, RR_GDI_BRUSH = 2, RR_GDI_DC = 3, RR_GDI_FONT = 6, RR_GDI_BITMAP = 7, RR_GDI_REGION = 8,
    RR_GDI_MEMDC = 10
};

enum {
    RR_GDI_TRANSPARENT = 1, RR_GDI_OPAQUE = 2,
    RR_GDI_MM_TEXT = 1, RR_GDI_MM_ISOTROPIC = 7, RR_GDI_MM_ANISOTROPIC = 8,
    RR_GDI_NULLREGION = 1, RR_GDI_SIMPLEREGION = 2, RR_GDI_COMPLEXREGION = 3,
    RR_GDI_RGN_AND = 1, RR_GDI_RGN_OR = 2, RR_GDI_RGN_XOR = 3, RR_GDI_RGN_DIFF = 4, RR_GDI_RGN_COPY = 5,
    RR_GDI_PS_SOLID = 0, RR_GDI_PS_NULL = 5,
    RR_GDI_NONANTIALIASED_QUALITY = 3, RR_GDI_ANTIALIASED_QUALITY = 4,
    RR_GDI_SYMBOL_CHARSET = 2, RR_GDI_FW_BOLD = 700
};

enum {
    RR_GDI_TA_UPDATECP = 1, RR_GDI_TA_RIGHT = 2, RR_GDI_TA_CENTER = 6, RR_GDI_TA_BOTTOM = 8,
    RR_GDI_TA_BASELINE = 24
};

enum {
    RR_GDI_DT_CENTER = 0x1, RR_GDI_DT_RIGHT = 0x2, RR_GDI_DT_VCENTER = 0x4, RR_GDI_DT_BOTTOM = 0x8,
    RR_GDI_DT_WORDBREAK = 0x10, RR_GDI_DT_SINGLELINE = 0x20, RR_GDI_DT_EXPANDTABS = 0x40,
    RR_GDI_DT_TABSTOP = 0x80, RR_GDI_DT_NOCLIP = 0x100, RR_GDI_DT_EXTERNALLEADING = 0x200,
    RR_GDI_DT_CALCRECT = 0x400, RR_GDI_DT_NOPREFIX = 0x800, RR_GDI_DT_INTERNAL = 0x1000,
    RR_GDI_DT_EDITCONTROL = 0x2000, RR_GDI_DT_PATH_ELLIPSIS = 0x4000, RR_GDI_DT_END_ELLIPSIS = 0x8000,
    RR_GDI_DT_MODIFYSTRING = 0x10000, RR_GDI_DT_WORD_ELLIPSIS = 0x40000, RR_GDI_DT_HIDEPREFIX = 0x100000,
    RR_GDI_DT_PREFIXONLY = 0x200000
};

enum {
    RR_GDI_WHITE_BRUSH = 0, RR_GDI_LTGRAY_BRUSH = 1, RR_GDI_GRAY_BRUSH = 2, RR_GDI_DKGRAY_BRUSH = 3,
    RR_GDI_BLACK_BRUSH = 4, RR_GDI_NULL_BRUSH = 5, RR_GDI_WHITE_PEN = 6, RR_GDI_BLACK_PEN = 7, RR_GDI_NULL_PEN = 8,
    RR_GDI_OEM_FIXED_FONT = 10, RR_GDI_ANSI_FIXED_FONT = 11, RR_GDI_ANSI_VAR_FONT = 12, RR_GDI_SYSTEM_FONT = 13,
    RR_GDI_DEVICE_DEFAULT_FONT = 14, RR_GDI_SYSTEM_FIXED_FONT = 16, RR_GDI_DEFAULT_GUI_FONT = 17,
    RR_GDI_STOCK_LAST = 19
};

enum {
    RR_GDI_BLACKNESS = 0x00000042, RR_GDI_DSTINVERT = 0x00550009, RR_GDI_PATINVERT = 0x005A0049,
    RR_GDI_PATCOPY = 0x00F00021, RR_GDI_WHITENESS = 0x00FF0062
};

/* Fonts. Windows mode draws from a file of glyphs baked from real GDI on Windows; shareable mode
 * rasterizes TrueType outlines from registered files and the free fonts folder. */
typedef enum RRGdiFontMode { RR_GDI_FONTS_SHAREABLE, RR_GDI_FONTS_WINDOWS } RRGdiFontMode;
typedef bool (*RRGdiReadFile)(const char *path, uint8_t **data, size_t *size);
typedef void (*RRGdiLog)(const char *message);

void rr_gdi_set_file_reader(RRGdiReadFile reader);
void rr_gdi_set_log(RRGdiLog log);
/* Selects the font source. A windows request without a readable baked file falls back to shareable;
 * the return value is the mode in use. missing_path, when set, collects fonts the baked file lacks. */
RRGdiFontMode rr_gdi_font_mode(RRGdiFontMode wanted, const char *baked_path, const char *shareable_folder,
                               const char *missing_path);
RRGdiFontMode rr_gdi_font_mode_in_use(void);
int rr_gdi_add_font_file(const char *path);
bool rr_gdi_remove_font_file(const char *path);
/* Baked data supplied from memory, for tests and the bake tool. The buffer must outlive its use. */
bool rr_gdi_use_baked_fonts(const uint8_t *data, size_t size);
void rr_gdi_fonts_reset(void);

/* Objects. Every handle is an RRGdiObject; the kind is one of the RR_GDI_* object values. */
int rr_gdi_object_kind(const void *handle);
RRGdiObject *rr_gdi_create_dc(void);
bool rr_gdi_delete_dc(RRGdiObject *dc);
/* colors holds color_count entries of four bytes each, blue, green, red and unused, as in RGBQUAD. */
RRGdiObject *rr_gdi_create_dib(int32_t width, int32_t height, uint16_t bits_per_pixel, const uint32_t masks[3],
                               const uint8_t *colors, uint32_t color_count, void **bits);
bool rr_gdi_bitmap_info(const RRGdiObject *bitmap, RRGdiBitmapInfo *info);
RRGdiObject *rr_gdi_create_font(const RRGdiLogFont *font);
bool rr_gdi_font_info(const RRGdiObject *font, RRGdiLogFont *out);
RRGdiObject *rr_gdi_create_solid_brush(uint32_t color);
RRGdiObject *rr_gdi_create_pen(int style, int width, uint32_t color);
RRGdiObject *rr_gdi_create_rect_region(int32_t left, int32_t top, int32_t right, int32_t bottom);
RRGdiObject *rr_gdi_stock_object(int which);
bool rr_gdi_delete_object(RRGdiObject *object);
/* Returns the previous object of the same kind, or NULL on failure. Regions go through select_clip. */
RRGdiObject *rr_gdi_select(RRGdiObject *dc, RRGdiObject *object);
RRGdiObject *rr_gdi_current(const RRGdiObject *dc, int kind);
int rr_gdi_set_dib_colors(RRGdiObject *dc, uint32_t first, uint32_t count, const uint8_t *colors);

/* Regions. Results are region types (RR_GDI_NULLREGION and so on) or 0 on error. */
int rr_gdi_combine_region(RRGdiObject *dest, const RRGdiObject *a, const RRGdiObject *b, int mode);
bool rr_gdi_set_rect_region(RRGdiObject *region, int32_t left, int32_t top, int32_t right, int32_t bottom);
int rr_gdi_region_box(const RRGdiObject *region, RRGdiRect *box);
/* Win32 RGNDATA layout: 32-byte header, then the rectangles. Returns bytes needed or written, 0 on error. */
uint32_t rr_gdi_region_data(const RRGdiObject *region, uint32_t size, void *data);
int rr_gdi_select_clip_region(RRGdiObject *dc, const RRGdiObject *region);
int rr_gdi_intersect_clip(RRGdiObject *dc, int32_t left, int32_t top, int32_t right, int32_t bottom);

/* DC state. Setters return the previous value. */
uint32_t rr_gdi_set_text_color(RRGdiObject *dc, uint32_t color);
uint32_t rr_gdi_text_color(const RRGdiObject *dc);
uint32_t rr_gdi_set_bk_color(RRGdiObject *dc, uint32_t color);
int rr_gdi_set_bk_mode(RRGdiObject *dc, int mode);
int rr_gdi_bk_mode(const RRGdiObject *dc);
uint32_t rr_gdi_set_text_align(RRGdiObject *dc, uint32_t align);
uint32_t rr_gdi_text_align(const RRGdiObject *dc);
int rr_gdi_save(RRGdiObject *dc);
bool rr_gdi_restore(RRGdiObject *dc, int level);
int rr_gdi_set_map_mode(RRGdiObject *dc, int mode);
bool rr_gdi_set_window_ext(RRGdiObject *dc, int32_t x, int32_t y, RRGdiSize *old);
bool rr_gdi_set_viewport_ext(RRGdiObject *dc, int32_t x, int32_t y, RRGdiSize *old);
bool rr_gdi_lp_to_dp(const RRGdiObject *dc, RRGdiPoint *points, int count);
bool rr_gdi_move_to(RRGdiObject *dc, int32_t x, int32_t y, RRGdiPoint *old);

/* Drawing. Coordinates are logical, as in GDI. */
bool rr_gdi_fill_rect(RRGdiObject *dc, const RRGdiRect *rect, const RRGdiObject *brush);
bool rr_gdi_frame_rect(RRGdiObject *dc, const RRGdiRect *rect, const RRGdiObject *brush);
bool rr_gdi_pat_blt(RRGdiObject *dc, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t rop);
bool rr_gdi_line_to(RRGdiObject *dc, int32_t x, int32_t y);
bool rr_gdi_alpha_blend(RRGdiObject *dest, int32_t x, int32_t y, int32_t width, int32_t height, RRGdiObject *source,
                        int32_t sx, int32_t sy, int32_t source_width, int32_t source_height, uint8_t constant_alpha,
                        bool source_alpha);

/* Text. */
bool rr_gdi_text_out(RRGdiObject *dc, int32_t x, int32_t y, const char *text, int length);
bool rr_gdi_text_extent(RRGdiObject *dc, const char *text, int length, RRGdiSize *size);
bool rr_gdi_text_metrics(RRGdiObject *dc, RRGdiTextMetrics *metrics);
int rr_gdi_draw_text(RRGdiObject *dc, const char *text, int length, RRGdiRect *rect, uint32_t format,
                     RRGdiDrawTextParams *params);

/* Pure rectangle helpers with USER32's rules. */
bool rr_gdi_rect_empty(const RRGdiRect *rect);
bool rr_gdi_intersect_rect(RRGdiRect *out, const RRGdiRect *a, const RRGdiRect *b);

#ifdef __cplusplus
}
#endif
#endif
