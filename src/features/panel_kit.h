#ifndef RR95_PANEL_KIT_H
#define RR95_PANEL_KIT_H

#include <windows.h>
#include <stdbool.h>
#include <stdint.h>

#include "rr95/pad.h"

#define PANEL_YELLOW 0xffffd21eu
#define PANEL_WHITE 0xffffffffu
#define PANEL_GREEN 0xff5fd068u
#define PANEL_DIM 0xffa4a4b0u
#define PANEL_FAINT 0xff80808cu

enum { PANEL_BOLD, PANEL_REGULAR, PANEL_TITLE, PANEL_SYMBOL, PANEL_FACES, FONT_CACHE = 10 };

typedef enum PanelKey {
    PANEL_KEY_MOVE, PANEL_KEY_ACCEPT, PANEL_KEY_DELETE, PANEL_KEY_BACK, PANEL_KEY_TURN, PANEL_KEY_ADJUST,
    PANEL_KEY_SPIN
} PanelKey;

typedef struct PanelImage {
    uint32_t *pixels;
    int width, height;
    uint32_t *scaled;
    int scaled_width, scaled_height;
    double origin_x, origin_y, per_unit;
    bool tried, hq;
    char source[64];
} PanelImage;

typedef struct PanelCanvas {
    uint32_t *pixels;
    int width, height;
    double unit;
    HDC dc;
    HBITMAP bitmap;
    HGDIOBJ original;
    uint32_t *mask;
} PanelCanvas;

extern uint32_t *panel_canvas;
extern int panel_width, panel_height;
extern double panel_unit;

/* Exchanges the kit's drawing target with other, so a second canvas can be drawn without disturbing the first. */
void panel_swap(PanelCanvas *other);
int panel_u(double value);
bool panel_ensure_canvas(int width, int height);
void panel_fill_rect(int x0, int y0, int x1, int y1, uint32_t color);
double panel_rounded_coverage(int px, int py, int x0, int y0, int x1, int y1, int r);
void panel_fill_rounded(int x, int y, int w, int h, int r, uint32_t color);
void panel_stroke_rounded(int x, int y, int w, int h, int r, int t, uint32_t color, int dash);
void panel_fill_triangle(double ax, double ay, double bx, double by, double cx, double cy, uint32_t color);
int panel_text_width(const char *text, int face, int px);
void panel_text(const char *value, int x0, int y0, int x1, int y1, int face, int px, uint32_t color, UINT format);
int panel_text_height(const char *value, int width, int face, int px);
void panel_image_free(PanelImage *image);
bool panel_load_file(const char *path, PanelImage *full);
void panel_resample(const uint32_t *src, int sw, int sh, uint32_t *dst, int dw, int dh);
void panel_draw_image(PanelImage *image, int x, int y, int w, int h, int clip_radius, double shade, bool gray);
int panel_glyph(const char *name, int x, int y, int height, bool draw);
int panel_keycap(int x, int y, const char *label, bool draw);
int panel_arrows(int x, int y, bool draw);
int panel_pad_button(int x, int y, const char *label, uint32_t color, bool draw);
int panel_key(int x, int y, PanelKey key, bool pad, RRPadType type, bool draw);

#endif
