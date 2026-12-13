#include "gdi_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static GdiBrush stock_brushes[6];
static GdiPen stock_pens[3];
static GdiFont stock_fonts[8];
static GdiBitmap stock_bitmap;
static uint8_t stock_bitmap_bits[4];
static bool stock_ready;

static void init_object(RRGdiObject *object, int kind, bool stock)
{
    object->magic = GDI_MAGIC;
    object->kind = (uint8_t)kind;
    object->stock = stock;
    object->doomed = false;
    object->uses = 0;
}

static void stock_font(GdiFont *font, int32_t height, int32_t weight, uint8_t pitch, const char *face)
{
    init_object(&font->base, RR_GDI_FONT, true);
    memset(&font->log, 0, sizeof font->log);
    font->log.height = height;
    font->log.weight = weight;
    font->log.pitch_and_family = pitch;
    strncpy(font->log.face, face, RR_GDI_FACE_BYTES - 1);
}

static void init_stock(void)
{
    if (stock_ready) return;
    static const uint32_t brush_colors[] = {0xffffff, 0xc0c0c0, 0x808080, 0x404040, 0x000000, 0};
    for (int i = 0; i < 6; ++i) {
        init_object(&stock_brushes[i].base, RR_GDI_BRUSH, true);
        stock_brushes[i].color = brush_colors[i];
        stock_brushes[i].hollow = i == 5;
    }
    static const uint32_t pen_colors[] = {0xffffff, 0x000000, 0};
    for (int i = 0; i < 3; ++i) {
        init_object(&stock_pens[i].base, RR_GDI_PEN, true);
        stock_pens[i].color = pen_colors[i];
        stock_pens[i].style = i == 2 ? RR_GDI_PS_NULL : RR_GDI_PS_SOLID;
        stock_pens[i].width = 0;
    }
    stock_font(&stock_fonts[0], 12, 400, 0x31, "Terminal");
    stock_font(&stock_fonts[1], 12, 400, 0x31, "Courier");
    stock_font(&stock_fonts[2], 12, 400, 0x22, "MS Sans Serif");
    stock_font(&stock_fonts[3], 16, 700, 0x22, "System");
    stock_font(&stock_fonts[4], 16, 700, 0x22, "System");
    stock_font(&stock_fonts[6], 16, 400, 0x31, "Fixedsys");
    stock_font(&stock_fonts[7], -11, 400, 0, "MS Shell Dlg");
    stock_font(&stock_fonts[5], 16, 700, 0x22, "System");
    init_object(&stock_bitmap.base, RR_GDI_BITMAP, true);
    stock_bitmap.width = stock_bitmap.height = 1;
    stock_bitmap.stride = 4;
    stock_bitmap.bpp = 1;
    stock_bitmap.bits = stock_bitmap_bits;
    stock_bitmap.color_count = 2;
    memset(stock_bitmap.colors[1], 255, 3);
    stock_ready = true;
}

int rr_gdi_object_kind(const void *handle)
{
    const RRGdiObject *object = handle;
    if (!object || object->magic != GDI_MAGIC || object->doomed) return 0;
    return object->kind;
}

GdiDC *gdi_dc(const void *handle)
{
    int kind = rr_gdi_object_kind(handle);
    return kind == RR_GDI_DC || kind == RR_GDI_MEMDC ? (GdiDC *)handle : NULL;
}

static void *typed(const void *handle, int kind)
{
    return rr_gdi_object_kind(handle) == kind ? (void *)handle : NULL;
}

void gdi_rects_free(GdiRects *rects)
{
    free(rects->rects);
    memset(rects, 0, sizeof *rects);
}

static bool reserve(GdiRects *rects, int count)
{
    if (count <= rects->capacity) return true;
    int capacity = rects->capacity ? rects->capacity : 8;
    while (capacity < count) capacity *= 2;
    RRGdiRect *grown = realloc(rects->rects, (size_t)capacity * sizeof *grown);
    if (!grown) return false;
    rects->rects = grown;
    rects->capacity = capacity;
    return true;
}

static void update_box(GdiRects *rects)
{
    if (!rects->count) {
        memset(&rects->box, 0, sizeof rects->box);
        return;
    }
    rects->box = rects->rects[0];
    for (int i = 1; i < rects->count; ++i) {
        const RRGdiRect *r = &rects->rects[i];
        if (r->left < rects->box.left) rects->box.left = r->left;
        if (r->top < rects->box.top) rects->box.top = r->top;
        if (r->right > rects->box.right) rects->box.right = r->right;
        if (r->bottom > rects->box.bottom) rects->box.bottom = r->bottom;
    }
}

bool gdi_rects_set(GdiRects *rects, const RRGdiRect *rect)
{
    RRGdiRect r = *rect;
    if (r.left > r.right) { int32_t t = r.left; r.left = r.right; r.right = t; }
    if (r.top > r.bottom) { int32_t t = r.top; r.top = r.bottom; r.bottom = t; }
    rects->count = 0;
    if (r.left < r.right && r.top < r.bottom) {
        if (!reserve(rects, 1)) return false;
        rects->rects[0] = r;
        rects->count = 1;
    }
    update_box(rects);
    return true;
}

bool gdi_rects_copy(GdiRects *out, const GdiRects *in)
{
    if (out == in) return true;
    if (!reserve(out, in->count)) return false;
    if (in->count) memcpy(out->rects, in->rects, (size_t)in->count * sizeof *in->rects);
    out->count = in->count;
    out->box = in->box;
    return true;
}

static int cmp_i32(const void *a, const void *b)
{
    int32_t x = *(const int32_t *)a, y = *(const int32_t *)b;
    return x < y ? -1 : x > y;
}

static int unique_edges(int32_t *edges, int count)
{
    qsort(edges, (size_t)count, sizeof *edges, cmp_i32);
    int kept = 0;
    for (int i = 0; i < count; ++i)
        if (!kept || edges[kept - 1] != edges[i]) edges[kept++] = edges[i];
    return kept;
}

static bool covers(const GdiRects *rects, int32_t x, int32_t y)
{
    for (int i = 0; i < rects->count; ++i) {
        const RRGdiRect *r = &rects->rects[i];
        if (x >= r->left && x < r->right && y >= r->top && y < r->bottom) return true;
    }
    return false;
}

static bool apply(int mode, bool a, bool b)
{
    switch (mode) {
    case RR_GDI_RGN_AND: return a && b;
    case RR_GDI_RGN_OR: return a || b;
    case RR_GDI_RGN_XOR: return a != b;
    case RR_GDI_RGN_DIFF: return a && !b;
    default: return a;
    }
}

/* Builds the canonical y-x banded form: bands sorted by top, spans by left, horizontal neighbours
 * merged and vertically adjacent bands with the same spans coalesced. */
bool gdi_rects_combine(GdiRects *out, const GdiRects *a, const GdiRects *b, int mode)
{
    if (mode == RR_GDI_RGN_COPY) return gdi_rects_copy(out, a);
    int total = (a->count + b->count) * 2;
    int32_t *xs = malloc(sizeof(int32_t) * (size_t)(total ? total : 1));
    int32_t *ys = malloc(sizeof(int32_t) * (size_t)(total ? total : 1));
    GdiRects result = {0};
    bool ok = xs && ys;
    int nx = 0, ny = 0;
    for (int pass = 0; ok && pass < 2; ++pass) {
        const GdiRects *source = pass ? b : a;
        for (int i = 0; i < source->count; ++i) {
            xs[nx++] = source->rects[i].left;
            xs[nx++] = source->rects[i].right;
            ys[ny++] = source->rects[i].top;
            ys[ny++] = source->rects[i].bottom;
        }
    }
    if (ok) {
        nx = unique_edges(xs, nx);
        ny = unique_edges(ys, ny);
    }
    int band_start = 0, previous_start = -1, previous_count = 0;
    for (int yi = 0; ok && yi + 1 < ny; ++yi) {
        int32_t top = ys[yi], bottom = ys[yi + 1];
        band_start = result.count;
        for (int xi = 0; xi + 1 < nx; ++xi) {
            bool inside = apply(mode, covers(a, xs[xi], top), covers(b, xs[xi], top));
            if (!inside) continue;
            if (result.count > band_start && result.rects[result.count - 1].right == xs[xi]) {
                result.rects[result.count - 1].right = xs[xi + 1];
                continue;
            }
            if (!reserve(&result, result.count + 1)) { ok = false; break; }
            result.rects[result.count++] = (RRGdiRect){xs[xi], top, xs[xi + 1], bottom};
        }
        int count = result.count - band_start;
        if (!count) {
            previous_start = -1;
            continue;
        }
        if (previous_start >= 0 && previous_count == count &&
            result.rects[previous_start].bottom == top) {
            bool same = true;
            for (int i = 0; i < count && same; ++i)
                same = result.rects[previous_start + i].left == result.rects[band_start + i].left &&
                       result.rects[previous_start + i].right == result.rects[band_start + i].right;
            if (same) {
                for (int i = 0; i < count; ++i) result.rects[previous_start + i].bottom = bottom;
                result.count = band_start;
                continue;
            }
        }
        previous_start = band_start;
        previous_count = count;
    }
    free(xs);
    free(ys);
    if (!ok) {
        gdi_rects_free(&result);
        return false;
    }
    update_box(&result);
    gdi_rects_free(out);
    *out = result;
    return true;
}

static int region_type(const GdiRects *rects)
{
    return rects->count == 0 ? RR_GDI_NULLREGION : rects->count == 1 ? RR_GDI_SIMPLEREGION : RR_GDI_COMPLEXREGION;
}

static void reset_state(GdiState *state)
{
    init_stock();
    memset(state, 0, sizeof *state);
    state->bitmap = &stock_bitmap;
    state->font = &stock_fonts[3];
    state->brush = &stock_brushes[0];
    state->pen = &stock_pens[1];
    state->text_color = 0;
    state->bk_color = 0xffffff;
    state->bk_mode = RR_GDI_OPAQUE;
    state->map_mode = RR_GDI_MM_TEXT;
    state->window_ext = (RRGdiPoint){1, 1};
    state->viewport_ext = (RRGdiPoint){1, 1};
}

static void use(RRGdiObject *object) { if (object) ++object->uses; }

static void destroy(RRGdiObject *object);

static void release(RRGdiObject *object)
{
    if (!object || object->stock) return;
    if (object->uses) --object->uses;
    if (!object->uses && object->doomed) destroy(object);
}

static void hold_state(GdiState *state)
{
    use(&state->bitmap->base);
    use(&state->font->base);
    use(&state->brush->base);
    use(&state->pen->base);
}

static void drop_state(GdiState *state)
{
    release(&state->bitmap->base);
    release(&state->font->base);
    release(&state->brush->base);
    release(&state->pen->base);
    gdi_rects_free(&state->clip);
}

RRGdiObject *rr_gdi_create_dc(void)
{
    GdiDC *dc = calloc(1, sizeof *dc);
    if (!dc) return NULL;
    init_object(&dc->base, RR_GDI_MEMDC, false);
    reset_state(&dc->state);
    return &dc->base;
}

bool rr_gdi_delete_dc(RRGdiObject *handle)
{
    GdiDC *dc = gdi_dc(handle);
    if (!dc) return false;
    while (dc->saved_count) drop_state(&dc->saved[--dc->saved_count]);
    GdiState state = dc->state;
    dc->base.magic = 0;
    free(dc);
    release(&state.bitmap->base);
    release(&state.font->base);
    release(&state.brush->base);
    release(&state.pen->base);
    gdi_rects_free(&state.clip);
    return true;
}

RRGdiObject *rr_gdi_create_dib(int32_t width, int32_t height, uint16_t bpp, const uint32_t masks[3],
                               const uint8_t *colors, uint32_t color_count, void **bits)
{
    if (bits) *bits = NULL;
    if (!width || !height || width < 0 || width > 32768 || height == INT32_MIN || (height < 0 ? -height : height) > 32768)
        return NULL;
    if (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 16 && bpp != 24 && bpp != 32) return NULL;
    GdiBitmap *bitmap = calloc(1, sizeof *bitmap);
    if (!bitmap) return NULL;
    init_object(&bitmap->base, RR_GDI_BITMAP, false);
    bitmap->width = width;
    bitmap->top_down = height < 0;
    bitmap->height = height < 0 ? -height : height;
    bitmap->bpp = bpp;
    bitmap->stride = ((width * bpp + 31) / 32) * 4;
    bitmap->bits = calloc((size_t)bitmap->stride, (size_t)bitmap->height);
    bitmap->owns = true;
    if (!bitmap->bits) {
        free(bitmap);
        return NULL;
    }
    if (bpp == 16) {
        bitmap->masks[0] = masks ? masks[0] : 0x7c00;
        bitmap->masks[1] = masks ? masks[1] : 0x03e0;
        bitmap->masks[2] = masks ? masks[2] : 0x001f;
    } else if (bpp == 32) {
        bitmap->masks[0] = masks ? masks[0] : 0xff0000;
        bitmap->masks[1] = masks ? masks[1] : 0x00ff00;
        bitmap->masks[2] = masks ? masks[2] : 0x0000ff;
    }
    if (bpp <= 8) {
        bitmap->color_count = 1u << bpp;
        if (colors) memcpy(bitmap->colors, colors, (color_count < bitmap->color_count ? color_count : bitmap->color_count) * 4u);
    }
    if (bits) *bits = bitmap->bits;
    return &bitmap->base;
}

bool rr_gdi_bitmap_info(const RRGdiObject *handle, RRGdiBitmapInfo *info)
{
    const GdiBitmap *bitmap = typed(handle, RR_GDI_BITMAP);
    if (!bitmap || !info) return false;
    info->width = bitmap->width;
    info->height = bitmap->height;
    info->stride = bitmap->stride;
    info->bits_per_pixel = bitmap->bpp;
    info->top_down = bitmap->top_down;
    info->bits = bitmap->bits;
    return true;
}

RRGdiObject *rr_gdi_create_font(const RRGdiLogFont *log)
{
    if (!log) return NULL;
    GdiFont *font = calloc(1, sizeof *font);
    if (!font) return NULL;
    init_object(&font->base, RR_GDI_FONT, false);
    font->log = *log;
    font->log.face[RR_GDI_FACE_BYTES - 1] = 0;
    return &font->base;
}

bool rr_gdi_font_info(const RRGdiObject *handle, RRGdiLogFont *out)
{
    const GdiFont *font = typed(handle, RR_GDI_FONT);
    if (!font || !out) return false;
    *out = font->log;
    return true;
}

RRGdiObject *rr_gdi_create_solid_brush(uint32_t color)
{
    GdiBrush *brush = calloc(1, sizeof *brush);
    if (!brush) return NULL;
    init_object(&brush->base, RR_GDI_BRUSH, false);
    brush->color = color & 0xffffff;
    return &brush->base;
}

RRGdiObject *rr_gdi_create_pen(int style, int width, uint32_t color)
{
    GdiPen *pen = calloc(1, sizeof *pen);
    if (!pen) return NULL;
    init_object(&pen->base, RR_GDI_PEN, false);
    pen->style = style & 0xf;
    pen->width = width < 0 ? 0 : width;
    pen->color = color & 0xffffff;
    return &pen->base;
}

RRGdiObject *rr_gdi_create_rect_region(int32_t left, int32_t top, int32_t right, int32_t bottom)
{
    GdiRegion *region = calloc(1, sizeof *region);
    if (!region) return NULL;
    init_object(&region->base, RR_GDI_REGION, false);
    RRGdiRect rect = {left, top, right, bottom};
    if (!gdi_rects_set(&region->area, &rect)) {
        free(region);
        return NULL;
    }
    return &region->base;
}

RRGdiObject *rr_gdi_stock_object(int which)
{
    init_stock();
    if (which >= RR_GDI_WHITE_BRUSH && which <= RR_GDI_NULL_BRUSH) return &stock_brushes[which].base;
    if (which >= RR_GDI_WHITE_PEN && which <= RR_GDI_NULL_PEN) return &stock_pens[which - RR_GDI_WHITE_PEN].base;
    if (which >= RR_GDI_OEM_FIXED_FONT && which <= RR_GDI_DEFAULT_GUI_FONT && which != 15)
        return &stock_fonts[which == 17 ? 7 : which == 16 ? 6 : which - RR_GDI_OEM_FIXED_FONT].base;
    return NULL;
}

static void destroy(RRGdiObject *object)
{
    object->magic = 0;
    switch (object->kind) {
    case RR_GDI_BITMAP: {
        GdiBitmap *bitmap = (GdiBitmap *)object;
        if (bitmap->owns) free(bitmap->bits);
        break;
    }
    case RR_GDI_REGION: gdi_rects_free(&((GdiRegion *)object)->area); break;
    default: break;
    }
    free(object);
}

bool rr_gdi_delete_object(RRGdiObject *object)
{
    int kind = rr_gdi_object_kind(object);
    if (!kind || kind == RR_GDI_DC || kind == RR_GDI_MEMDC) return false;
    if (object->stock) return true;
    if (object->uses) {
        object->doomed = true;
        return true;
    }
    destroy(object);
    return true;
}

static RRGdiObject *swap(RRGdiObject **slot, RRGdiObject *object)
{
    RRGdiObject *previous = *slot;
    use(object);
    *slot = object;
    if (previous) {
        --previous->uses;
        if (!previous->uses && previous->doomed) {
            destroy(previous);
            return NULL;
        }
    }
    return previous;
}

RRGdiObject *rr_gdi_select(RRGdiObject *handle, RRGdiObject *object)
{
    GdiDC *dc = gdi_dc(handle);
    int kind = rr_gdi_object_kind(object);
    if (!dc || !kind) return NULL;
    GdiState *state = &dc->state;
    switch (kind) {
    case RR_GDI_FONT: return swap((RRGdiObject **)&state->font, object);
    case RR_GDI_BRUSH: return swap((RRGdiObject **)&state->brush, object);
    case RR_GDI_PEN: return swap((RRGdiObject **)&state->pen, object);
    case RR_GDI_BITMAP: {
        GdiBitmap *bitmap = (GdiBitmap *)object;
        if (bitmap != state->bitmap && bitmap->base.uses && !bitmap->base.stock) return NULL;
        RRGdiObject *previous = swap((RRGdiObject **)&state->bitmap, object);
        gdi_rects_free(&state->clip);
        state->clipped = false;
        return previous;
    }
    default: return NULL;
    }
}

RRGdiObject *rr_gdi_current(const RRGdiObject *handle, int kind)
{
    GdiDC *dc = gdi_dc(handle);
    if (!dc) return NULL;
    switch (kind) {
    case RR_GDI_FONT: return &dc->state.font->base;
    case RR_GDI_BRUSH: return &dc->state.brush->base;
    case RR_GDI_PEN: return &dc->state.pen->base;
    case RR_GDI_BITMAP: return &dc->state.bitmap->base;
    default: return NULL;
    }
}

int rr_gdi_set_dib_colors(RRGdiObject *handle, uint32_t first, uint32_t count, const uint8_t *colors)
{
    GdiDC *dc = gdi_dc(handle);
    if (!dc || !colors || dc->state.bitmap->base.stock || dc->state.bitmap->bpp > 8) return 0;
    GdiBitmap *bitmap = dc->state.bitmap;
    if (first >= bitmap->color_count) return 0;
    if (count > bitmap->color_count - first) count = bitmap->color_count - first;
    memcpy(bitmap->colors[first], colors, (size_t)count * 4);
    return (int)count;
}

int rr_gdi_combine_region(RRGdiObject *dest, const RRGdiObject *a, const RRGdiObject *b, int mode)
{
    GdiRegion *out = typed(dest, RR_GDI_REGION);
    const GdiRegion *first = typed(a, RR_GDI_REGION), *second = typed(b, RR_GDI_REGION);
    if (!out || !first || mode < RR_GDI_RGN_AND || mode > RR_GDI_RGN_COPY) return 0;
    if (mode != RR_GDI_RGN_COPY && !second) return 0;
    static const GdiRects none;
    if (!gdi_rects_combine(&out->area, &first->area, second ? &second->area : &none, mode)) return 0;
    return region_type(&out->area);
}

bool rr_gdi_set_rect_region(RRGdiObject *handle, int32_t left, int32_t top, int32_t right, int32_t bottom)
{
    GdiRegion *region = typed(handle, RR_GDI_REGION);
    RRGdiRect rect = {left, top, right, bottom};
    return region && gdi_rects_set(&region->area, &rect);
}

int rr_gdi_region_box(const RRGdiObject *handle, RRGdiRect *box)
{
    const GdiRegion *region = typed(handle, RR_GDI_REGION);
    if (!region || !box) return 0;
    *box = region->area.box;
    return region_type(&region->area);
}

static void put32(uint8_t *out, uint32_t value)
{
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
    out[2] = (uint8_t)(value >> 16);
    out[3] = (uint8_t)(value >> 24);
}

uint32_t rr_gdi_region_data(const RRGdiObject *handle, uint32_t size, void *data)
{
    const GdiRegion *region = typed(handle, RR_GDI_REGION);
    if (!region) return 0;
    uint32_t needed = 32 + (uint32_t)region->area.count * 16;
    if (!data) return needed;
    if (size < needed) return 0;
    uint8_t *out = data;
    put32(out, 32);
    put32(out + 4, 1);
    put32(out + 8, (uint32_t)region->area.count);
    put32(out + 12, (uint32_t)region->area.count * 16);
    put32(out + 16, (uint32_t)region->area.box.left);
    put32(out + 20, (uint32_t)region->area.box.top);
    put32(out + 24, (uint32_t)region->area.box.right);
    put32(out + 28, (uint32_t)region->area.box.bottom);
    for (int i = 0; i < region->area.count; ++i) {
        const RRGdiRect *r = &region->area.rects[i];
        put32(out + 32 + i * 16, (uint32_t)r->left);
        put32(out + 36 + i * 16, (uint32_t)r->top);
        put32(out + 40 + i * 16, (uint32_t)r->right);
        put32(out + 44 + i * 16, (uint32_t)r->bottom);
    }
    return size;
}

static int clip_type(const GdiState *state)
{
    if (!state->clipped) return RR_GDI_SIMPLEREGION;
    return region_type(&state->clip);
}

int rr_gdi_select_clip_region(RRGdiObject *handle, const RRGdiObject *region_handle)
{
    GdiDC *dc = gdi_dc(handle);
    if (!dc) return 0;
    GdiState *state = &dc->state;
    if (!region_handle) {
        gdi_rects_free(&state->clip);
        state->clipped = false;
        return RR_GDI_SIMPLEREGION;
    }
    const GdiRegion *region = typed(region_handle, RR_GDI_REGION);
    if (!region || !gdi_rects_copy(&state->clip, &region->area)) return 0;
    state->clipped = true;
    return clip_type(state);
}

int rr_gdi_intersect_clip(RRGdiObject *handle, int32_t left, int32_t top, int32_t right, int32_t bottom)
{
    GdiDC *dc = gdi_dc(handle);
    if (!dc) return 0;
    GdiState *state = &dc->state;
    RRGdiRect logical = {left, top, right, bottom};
    RRGdiRect device = gdi_rect_to_device(state, &logical);
    GdiRects area = {0};
    if (!gdi_rects_set(&area, &device)) return 0;
    if (!state->clipped) {
        RRGdiRect whole = {0, 0, state->bitmap->width, state->bitmap->height};
        if (!gdi_rects_set(&state->clip, &whole)) {
            gdi_rects_free(&area);
            return 0;
        }
        state->clipped = true;
    }
    bool ok = gdi_rects_combine(&state->clip, &state->clip, &area, RR_GDI_RGN_AND);
    gdi_rects_free(&area);
    return ok ? clip_type(state) : 0;
}

uint32_t rr_gdi_set_text_color(RRGdiObject *handle, uint32_t color)
{
    GdiDC *dc = gdi_dc(handle);
    if (!dc) return 0xffffffffu;
    uint32_t old = dc->state.text_color;
    dc->state.text_color = color;
    return old;
}

uint32_t rr_gdi_text_color(const RRGdiObject *handle)
{
    GdiDC *dc = gdi_dc(handle);
    return dc ? dc->state.text_color : 0xffffffffu;
}

uint32_t rr_gdi_set_bk_color(RRGdiObject *handle, uint32_t color)
{
    GdiDC *dc = gdi_dc(handle);
    if (!dc) return 0xffffffffu;
    uint32_t old = dc->state.bk_color;
    dc->state.bk_color = color;
    return old;
}

int rr_gdi_set_bk_mode(RRGdiObject *handle, int mode)
{
    GdiDC *dc = gdi_dc(handle);
    if (!dc || (mode != RR_GDI_TRANSPARENT && mode != RR_GDI_OPAQUE)) return 0;
    int old = dc->state.bk_mode;
    dc->state.bk_mode = mode;
    return old;
}

int rr_gdi_bk_mode(const RRGdiObject *handle)
{
    GdiDC *dc = gdi_dc(handle);
    return dc ? dc->state.bk_mode : 0;
}

uint32_t rr_gdi_set_text_align(RRGdiObject *handle, uint32_t align)
{
    GdiDC *dc = gdi_dc(handle);
    if (!dc) return 0xffffffffu;
    uint32_t old = dc->state.text_align;
    dc->state.text_align = align;
    return old;
}

uint32_t rr_gdi_text_align(const RRGdiObject *handle)
{
    GdiDC *dc = gdi_dc(handle);
    return dc ? dc->state.text_align : 0xffffffffu;
}

int rr_gdi_save(RRGdiObject *handle)
{
    GdiDC *dc = gdi_dc(handle);
    if (!dc || dc->saved_count == GDI_MAX_SAVES) return 0;
    GdiState *copy = &dc->saved[dc->saved_count];
    *copy = dc->state;
    memset(&copy->clip, 0, sizeof copy->clip);
    if (!gdi_rects_copy(&copy->clip, &dc->state.clip)) return 0;
    hold_state(copy);
    return ++dc->saved_count;
}

bool rr_gdi_restore(RRGdiObject *handle, int level)
{
    GdiDC *dc = gdi_dc(handle);
    if (!dc) return false;
    if (level < 0) level = dc->saved_count + 1 + level;
    if (level <= 0 || level > dc->saved_count) return false;
    while (dc->saved_count > level) drop_state(&dc->saved[--dc->saved_count]);
    GdiState restored = dc->saved[--dc->saved_count];
    GdiState current = dc->state;
    dc->state = restored;
    drop_state(&current);
    return true;
}

int rr_gdi_set_map_mode(RRGdiObject *handle, int mode)
{
    GdiDC *dc = gdi_dc(handle);
    if (!dc || mode < 1 || mode > 8) return 0;
    int old = dc->state.map_mode;
    dc->state.map_mode = mode;
    if (mode == RR_GDI_MM_TEXT) {
        dc->state.window_ext = dc->state.viewport_ext = (RRGdiPoint){1, 1};
    }
    return old;
}

static bool set_ext(RRGdiObject *handle, int32_t x, int32_t y, RRGdiSize *old, bool viewport)
{
    GdiDC *dc = gdi_dc(handle);
    if (!dc) return false;
    RRGdiPoint *ext = viewport ? &dc->state.viewport_ext : &dc->state.window_ext;
    if (old) *old = (RRGdiSize){ext->x, ext->y};
    if (dc->state.map_mode != RR_GDI_MM_ANISOTROPIC && dc->state.map_mode != RR_GDI_MM_ISOTROPIC) return true;
    if (!x || !y) return false;
    *ext = (RRGdiPoint){x, y};
    return true;
}

bool rr_gdi_set_window_ext(RRGdiObject *dc, int32_t x, int32_t y, RRGdiSize *old)
{
    return set_ext(dc, x, y, old, false);
}

bool rr_gdi_set_viewport_ext(RRGdiObject *dc, int32_t x, int32_t y, RRGdiSize *old)
{
    return set_ext(dc, x, y, old, true);
}

bool gdi_mapped(const GdiState *state)
{
    return state->map_mode != RR_GDI_MM_TEXT &&
           (state->window_ext.x != state->viewport_ext.x || state->window_ext.y != state->viewport_ext.y ||
            state->window_org.x || state->window_org.y || state->viewport_org.x || state->viewport_org.y);
}

static int32_t mul_div(int64_t value, int64_t num, int64_t den)
{
    if (!den) return 0;
    int64_t product = value * num;
    bool negative = (product < 0) != (den < 0);
    int64_t a = product < 0 ? -product : product, d = den < 0 ? -den : den;
    int64_t q = (a * 2 + d) / (d * 2);
    return (int32_t)(negative ? -q : q);
}

int32_t gdi_scale_x(const GdiState *state, int32_t value)
{
    if (state->map_mode == RR_GDI_MM_TEXT) return value;
    return mul_div(value, state->viewport_ext.x, state->window_ext.x);
}

int32_t gdi_scale_y(const GdiState *state, int32_t value)
{
    if (state->map_mode == RR_GDI_MM_TEXT) return value;
    return mul_div(value, state->viewport_ext.y, state->window_ext.y);
}

int32_t gdi_unscale_x(const GdiState *state, int32_t value)
{
    if (state->map_mode == RR_GDI_MM_TEXT) return value;
    return mul_div(value, state->window_ext.x, state->viewport_ext.x);
}

RRGdiPoint gdi_to_device(const GdiState *state, int32_t x, int32_t y)
{
    if (state->map_mode == RR_GDI_MM_TEXT) return (RRGdiPoint){x, y};
    return (RRGdiPoint){gdi_scale_x(state, x - state->window_org.x) + state->viewport_org.x,
                        gdi_scale_y(state, y - state->window_org.y) + state->viewport_org.y};
}

RRGdiRect gdi_rect_to_device(const GdiState *state, const RRGdiRect *rect)
{
    RRGdiPoint a = gdi_to_device(state, rect->left, rect->top), b = gdi_to_device(state, rect->right, rect->bottom);
    return (RRGdiRect){a.x, a.y, b.x, b.y};
}

bool rr_gdi_lp_to_dp(const RRGdiObject *handle, RRGdiPoint *points, int count)
{
    GdiDC *dc = gdi_dc(handle);
    if (!dc || (!points && count)) return false;
    for (int i = 0; i < count; ++i) points[i] = gdi_to_device(&dc->state, points[i].x, points[i].y);
    return true;
}

bool rr_gdi_move_to(RRGdiObject *handle, int32_t x, int32_t y, RRGdiPoint *old)
{
    GdiDC *dc = gdi_dc(handle);
    if (!dc) return false;
    if (old) *old = dc->state.position;
    dc->state.position = (RRGdiPoint){x, y};
    return true;
}

uint32_t gdi_device_color(const GdiBitmap *bitmap, uint32_t color)
{
    unsigned r = color & 255, g = (color >> 8) & 255, b = (color >> 16) & 255;
    switch (bitmap->bpp) {
    case 1:
    case 4:
    case 8: {
        uint32_t best = 0, best_distance = UINT32_MAX;
        for (uint32_t i = 0; i < bitmap->color_count; ++i) {
            int dr = (int)bitmap->colors[i][2] - (int)r, dg = (int)bitmap->colors[i][1] - (int)g,
                db = (int)bitmap->colors[i][0] - (int)b;
            uint32_t distance = (uint32_t)(dr * dr + dg * dg + db * db);
            if (distance < best_distance) {
                best_distance = distance;
                best = i;
                if (!distance) break;
            }
        }
        return best;
    }
    case 16:
        if (bitmap->masks[1] == 0x07e0) return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3;
        return (r >> 3) << 10 | (g >> 3) << 5 | b >> 3;
    default: return r << 16 | g << 8 | b;
    }
}

static uint8_t *row_of(const GdiBitmap *bitmap, int32_t y)
{
    int32_t row = bitmap->top_down ? y : bitmap->height - 1 - y;
    return bitmap->bits + (size_t)row * (size_t)bitmap->stride;
}

static void put_pixel(const GdiBitmap *bitmap, int32_t x, int32_t y, uint32_t value)
{
    uint8_t *row = row_of(bitmap, y);
    switch (bitmap->bpp) {
    case 1: {
        uint8_t bit = (uint8_t)(0x80 >> (x & 7));
        if (value & 1) row[x >> 3] |= bit;
        else row[x >> 3] &= (uint8_t)~bit;
        break;
    }
    case 4: {
        uint8_t *byte = &row[x >> 1];
        *byte = x & 1 ? (uint8_t)((*byte & 0xf0) | (value & 15)) : (uint8_t)((*byte & 0x0f) | (value & 15) << 4);
        break;
    }
    case 8: row[x] = (uint8_t)value; break;
    case 16: row[x * 2] = (uint8_t)value; row[x * 2 + 1] = (uint8_t)(value >> 8); break;
    case 24: row[x * 3] = (uint8_t)value; row[x * 3 + 1] = (uint8_t)(value >> 8); row[x * 3 + 2] = (uint8_t)(value >> 16); break;
    default: put32(row + x * 4, value); break;
    }
}

static uint32_t get_pixel(const GdiBitmap *bitmap, int32_t x, int32_t y)
{
    const uint8_t *row = row_of(bitmap, y);
    switch (bitmap->bpp) {
    case 1: return (row[x >> 3] >> (7 - (x & 7))) & 1;
    case 4: return x & 1 ? row[x >> 1] & 15 : row[x >> 1] >> 4;
    case 8: return row[x];
    case 16: return (uint32_t)row[x * 2] | (uint32_t)row[x * 2 + 1] << 8;
    case 24: return (uint32_t)row[x * 3] | (uint32_t)row[x * 3 + 1] << 8 | (uint32_t)row[x * 3 + 2] << 16;
    default: return (uint32_t)row[x * 4] | (uint32_t)row[x * 4 + 1] << 8 | (uint32_t)row[x * 4 + 2] << 16 |
                    (uint32_t)row[x * 4 + 3] << 24;
    }
}

static bool clip_to(RRGdiRect *area, const RRGdiRect *bound)
{
    if (area->left < bound->left) area->left = bound->left;
    if (area->top < bound->top) area->top = bound->top;
    if (area->right > bound->right) area->right = bound->right;
    if (area->bottom > bound->bottom) area->bottom = bound->bottom;
    return area->left < area->right && area->top < area->bottom;
}

typedef void (*SpanFn)(GdiDC *dc, const RRGdiRect *span, void *context);

static void for_clipped(GdiDC *dc, RRGdiRect area, const RRGdiRect *limit, SpanFn fn, void *context)
{
    GdiState *state = &dc->state;
    RRGdiRect surface = {0, 0, state->bitmap->width, state->bitmap->height};
    if (!clip_to(&area, &surface)) return;
    if (limit && !clip_to(&area, limit)) return;
    if (!state->clipped) {
        fn(dc, &area, context);
        return;
    }
    for (int i = 0; i < state->clip.count; ++i) {
        RRGdiRect part = area;
        if (clip_to(&part, &state->clip.rects[i])) fn(dc, &part, context);
    }
}

static void fill_span(GdiDC *dc, const RRGdiRect *span, void *context)
{
    uint32_t value = *(const uint32_t *)context;
    const GdiBitmap *bitmap = dc->state.bitmap;
    for (int32_t y = span->top; y < span->bottom; ++y) {
        if (bitmap->bpp == 8) {
            memset(row_of(bitmap, y) + span->left, (int)value, (size_t)(span->right - span->left));
            continue;
        }
        for (int32_t x = span->left; x < span->right; ++x) put_pixel(bitmap, x, y, value);
    }
}

void gdi_fill_device(GdiDC *dc, RRGdiRect area, uint32_t value, const RRGdiRect *limit)
{
    if (area.left > area.right) { int32_t t = area.left; area.left = area.right; area.right = t; }
    if (area.top > area.bottom) { int32_t t = area.top; area.top = area.bottom; area.bottom = t; }
    for_clipped(dc, area, limit, fill_span, &value);
}

typedef struct CoverageJob {
    const RRGdiRect *area;
    const uint8_t *levels;
    int stride;
    bool gray, opaque;
    uint32_t color, value, back;
} CoverageJob;

static const uint16_t gray_toward_light[17] = {0, 0, 26844, 31950, 36148, 39784, 43019, 45962, 48671, 51195,
                                               53564, 55801, 57922, 59949, 61888, 63743, 65535};
static const uint16_t gray_toward_dark[17] = {0, 0, 3648, 5587, 7611, 9735, 11971, 14340, 16862, 19573,
                                              22516, 25751, 29383, 33585, 38688, 45596, 65535};

static uint8_t opaque_channel(int back, int text, unsigned level)
{
    double a = level / 16.0, lin = (1 - a) * pow(back / 255.0, 2.36) + a * pow(text / 255.0, 2.36);
    return (uint8_t)floor(255 * pow(lin, 1 / 2.36));
}

static uint8_t gray_channel(int dest, int text, unsigned level)
{
    if (dest == text) return (uint8_t)dest;
    if (level >= 16) return (uint8_t)text;
    int64_t weight = dest < text ? gray_toward_light[level] : gray_toward_dark[level];
    int64_t step = ((int64_t)(text - dest) * weight);
    return (uint8_t)(dest + (int)(step >> 16));
}

static void coverage_span(GdiDC *dc, const RRGdiRect *span, void *context)
{
    const CoverageJob *job = context;
    const GdiBitmap *bitmap = dc->state.bitmap;
    for (int32_t y = span->top; y < span->bottom; ++y) {
        const uint8_t *levels = job->levels + (size_t)(y - job->area->top) * (size_t)job->stride - job->area->left;
        for (int32_t x = span->left; x < span->right; ++x) {
            unsigned v = levels[x];
            if (!v) continue;
            if (!job->gray || bitmap->bpp < 24) {
                put_pixel(bitmap, x, y, job->value);
                continue;
            }
            uint32_t old = job->opaque ? job->back : get_pixel(bitmap, x, y);
            unsigned level = v + 1;
            uint32_t text = job->color;
            uint8_t (*blend)(int, int, unsigned) = job->opaque ? opaque_channel : gray_channel;
            uint8_t b = blend((int)(old & 255), (int)((text >> 16) & 255), level);
            uint8_t g = blend((int)((old >> 8) & 255), (int)((text >> 8) & 255), level);
            uint8_t r = blend((int)((old >> 16) & 255), (int)(text & 255), level);
            put_pixel(bitmap, x, y, (uint32_t)r << 16 | (uint32_t)g << 8 | b);
        }
    }
}

void gdi_put_coverage(GdiDC *dc, const RRGdiRect *area, const uint8_t *levels, int stride, bool gray, uint32_t color,
                      const RRGdiRect *limit)
{
    uint32_t back = dc->state.bk_color;
    CoverageJob job = {area, levels, stride, gray, dc->state.bk_mode == RR_GDI_OPAQUE, color,
                       gdi_device_color(dc->state.bitmap, color),
                       (back & 255) << 16 | (back & 0xff00) | ((back >> 16) & 255)};
    if (gray && dc->state.bitmap->bpp < 24) job.gray = false;
    for_clipped(dc, *area, limit, coverage_span, &job);
}

static bool brush_value(const GdiDC *dc, const GdiBrush *brush, uint32_t *value)
{
    if (!brush || brush->hollow) return false;
    *value = gdi_device_color(dc->state.bitmap, brush->color);
    return true;
}

static void normalize(RRGdiRect *area)
{
    if (area->left > area->right) { int32_t t = area->left; area->left = area->right; area->right = t; }
    if (area->top > area->bottom) { int32_t t = area->top; area->top = area->bottom; area->bottom = t; }
}

bool rr_gdi_fill_rect(RRGdiObject *handle, const RRGdiRect *rect, const RRGdiObject *brush_handle)
{
    GdiDC *dc = gdi_dc(handle);
    const GdiBrush *brush = typed(brush_handle, RR_GDI_BRUSH);
    if (!dc || !rect || !brush) return false;
    uint32_t value;
    if (!brush_value(dc, brush, &value)) return true;
    RRGdiRect area = gdi_rect_to_device(&dc->state, rect);
    normalize(&area);
    if (area.left >= area.right || area.top >= area.bottom) return true;
    for_clipped(dc, area, NULL, fill_span, &value);
    return true;
}

bool rr_gdi_frame_rect(RRGdiObject *handle, const RRGdiRect *rect, const RRGdiObject *brush_handle)
{
    GdiDC *dc = gdi_dc(handle);
    const GdiBrush *brush = typed(brush_handle, RR_GDI_BRUSH);
    if (!dc || !rect || !brush) return false;
    if (rect->right < rect->left || rect->bottom < rect->top) return true;
    uint32_t value;
    if (!brush_value(dc, brush, &value)) return true;
    int32_t l = rect->left, t = rect->top, r = rect->right, b = rect->bottom;
    const RRGdiRect edges[4] = {
        {l, t, r, t + 1},
        {l, b - 1, r, b},
        {l, t + 1, l + 1, b - 1},
        {r - 1, t + 1, r, b - 1},
    };
    for (int i = 0; i < 4; ++i) {
        RRGdiRect area = gdi_rect_to_device(&dc->state, &edges[i]);
        normalize(&area);
        if (area.left < area.right && area.top < area.bottom) for_clipped(dc, area, NULL, fill_span, &value);
    }
    return true;
}

static void invert_span(GdiDC *dc, const RRGdiRect *span, void *context)
{
    uint32_t mask = *(const uint32_t *)context;
    const GdiBitmap *bitmap = dc->state.bitmap;
    for (int32_t y = span->top; y < span->bottom; ++y)
        for (int32_t x = span->left; x < span->right; ++x) put_pixel(bitmap, x, y, get_pixel(bitmap, x, y) ^ mask);
}

bool rr_gdi_pat_blt(RRGdiObject *handle, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t rop)
{
    GdiDC *dc = gdi_dc(handle);
    if (!dc) return false;
    RRGdiRect logical = {x, y, x + width, y + height};
    RRGdiRect area = gdi_rect_to_device(&dc->state, &logical);
    if (area.left > area.right) { int32_t t = area.left; area.left = area.right; area.right = t; }
    if (area.top > area.bottom) { int32_t t = area.top; area.top = area.bottom; area.bottom = t; }
    const GdiBitmap *bitmap = dc->state.bitmap;
    uint32_t all = bitmap->bpp >= 32 ? 0xffffffffu : (1u << bitmap->bpp) - 1;
    uint32_t value = 0;
    switch (rop) {
    case RR_GDI_BLACKNESS: value = 0; break;
    case RR_GDI_WHITENESS: value = bitmap->bpp <= 8 ? all : gdi_device_color(bitmap, 0xffffff); break;
    case RR_GDI_PATCOPY:
        if (!brush_value(dc, dc->state.brush, &value)) return true;
        break;
    case RR_GDI_DSTINVERT:
        value = bitmap->bpp == 32 ? 0xffffff : all;
        for_clipped(dc, area, NULL, invert_span, &value);
        return true;
    case RR_GDI_PATINVERT:
        if (!brush_value(dc, dc->state.brush, &value)) return true;
        for_clipped(dc, area, NULL, invert_span, &value);
        return true;
    default: return false;
    }
    for_clipped(dc, area, NULL, fill_span, &value);
    return true;
}

typedef struct LineJob {
    uint32_t value;
    int32_t x, y;
} LineJob;

static void dot_span(GdiDC *dc, const RRGdiRect *span, void *context)
{
    (void)span;
    const LineJob *job = context;
    put_pixel(dc->state.bitmap, job->x, job->y, job->value);
}

static void plot(GdiDC *dc, int32_t x, int32_t y, uint32_t value)
{
    LineJob job = {value, x, y};
    for_clipped(dc, (RRGdiRect){x, y, x + 1, y + 1}, NULL, dot_span, &job);
}

static int64_t floor_div(int64_t a, int64_t b)
{
    return a >= 0 ? a / b : -((-a + b - 1) / b);
}

static void thin_line(GdiDC *dc, RRGdiPoint a, RRGdiPoint b, uint32_t value)
{
    int32_t dx = b.x - a.x, dy = b.y - a.y;
    int32_t adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    if (!adx && !ady) return;
    if (adx >= ady) {
        int32_t step = dx < 0 ? -1 : 1;
        for (int32_t i = 0; i < adx; ++i)
            plot(dc, a.x + i * step, a.y + (int32_t)floor_div((int64_t)dy * i * 2 + adx - 1, (int64_t)adx * 2), value);
    } else {
        int32_t step = dy < 0 ? -1 : 1;
        for (int32_t i = 0; i < ady; ++i)
            plot(dc, a.x + (int32_t)floor_div((int64_t)dx * i * 2 + ady - 1, (int64_t)ady * 2), a.y + i * step, value);
    }
}

/* Pens for widths 2 to 6, in 1/16 pixel, counterclockwise on screen from the corner just before the +x axis. */
static const int8_t pen2[] = {8, 16, 16, 0, 8, -16, -8, -16, -16, 0, -8, 16};
static const int8_t pen3[] = {24, 8, 24, -8, 8, -24, -8, -24, -24, -8, -24, 8, -8, 24, 8, 24};
static const int8_t pen4[] = {32, 8, 32, -8, 24, -24, 8, -32, -8, -32, -24, -24, -32, -8, -32, 8, -24, 24, -8, 32,
                              8, 32, 24, 24};
static const int8_t pen5[] = {40, 8, 40, -8, 32, -24, 24, -32, 8, -40, -8, -40, -24, -32, -32, -24, -40, -8, -40, 8,
                              -32, 24, -24, 32, -8, 40, 8, 40, 24, 32, 32, 24};
static const int8_t pen6[] = {48, 8, 48, -8, 40, -24, 24, -40, 8, -48, -8, -48, -24, -40, -40, -24, -48, -8, -48, 8,
                              -40, 24, -24, 40, -8, 48, 8, 48, 24, 40, 40, 24};

static int pen_shape(int32_t width, int32_t pen[16][2])
{
    static const int8_t *const shapes[] = {pen2, pen3, pen4, pen5, pen6};
    static const uint8_t sizes[] = {6, 8, 12, 16, 16};
    if (width <= 6) {
        const int8_t *shape = shapes[width - 2];
        for (int i = 0; i < sizes[width - 2]; ++i) pen[i][0] = shape[2 * i], pen[i][1] = shape[2 * i + 1];
        return sizes[width - 2];
    }
    static const int16_t unit[16][2] = {{4017, 799},   {4017, -799},  {3406, -2276}, {2276, -3406},
                                        {799, -4017},  {-799, -4017}, {-2276, -3406}, {-3406, -2276},
                                        {-4017, -799}, {-4017, 799},  {-3406, 2276}, {-2276, 3406},
                                        {-799, 4017},  {799, 4017},   {2276, 3406},  {3406, 2276}};
    int64_t radius = 8 * (int64_t)width;
    for (int i = 0; i < 16; ++i)
        for (int k = 0; k < 2; ++k) {
            int64_t v = radius * unit[i][k];
            pen[i][k] = (int32_t)(v >= 0 ? (v + 2048) >> 12 : -((-v + 2048) >> 12));
        }
    return 16;
}

static int32_t pull_in(int32_t v)
{
    return v > 0 ? v - 1 : v < 0 ? v + 1 : 0;
}

static void fill_outline(GdiDC *dc, const int32_t (*point)[2], int count, uint32_t value)
{
    int32_t top = point[0][1], bottom = point[0][1];
    for (int i = 1; i < count; ++i) {
        if (point[i][1] < top) top = point[i][1];
        if (point[i][1] > bottom) bottom = point[i][1];
    }
    int32_t first = (int32_t)-floor_div(-(int64_t)top, 16), last = (int32_t)-floor_div(-(int64_t)bottom, 16);
    for (int32_t row = first; row < last; ++row) {
        int64_t sy = 16 * (int64_t)row;
        int32_t cross[40];
        int crossings = 0;
        for (int i = 0; i < count && crossings < 40; ++i) {
            int64_t x0 = point[i][0], y0 = point[i][1];
            int64_t x1 = point[(i + 1) % count][0], y1 = point[(i + 1) % count][1];
            if (y0 == y1 || sy < (y0 < y1 ? y0 : y1) || sy >= (y0 < y1 ? y1 : y0)) continue;
            int64_t numerator = x0 * (y1 - y0) + (sy - y0) * (x1 - x0), denominator = 16 * (y1 - y0);
            if (denominator < 0) numerator = -numerator, denominator = -denominator;
            int32_t x = (int32_t)-floor_div(-numerator, denominator);
            int k = crossings++;
            while (k > 0 && cross[k - 1] > x) cross[k] = cross[k - 1], --k;
            cross[k] = x;
        }
        for (int k = 0; k + 1 < crossings; k += 2)
            if (cross[k] < cross[k + 1])
                for_clipped(dc, (RRGdiRect){cross[k], row, cross[k + 1], row + 1}, NULL, fill_span, &value);
    }
}

static void wide_line(GdiDC *dc, RRGdiPoint a, RRGdiPoint b, int32_t width, uint32_t value)
{
    int32_t pen[16][2];
    int n = pen_shape(width, pen);
    int64_t dx = (int64_t)b.x - a.x, dy = (int64_t)b.y - a.y;
    if (!dx && !dy) dx = 1;
    int best = 0;
    int64_t most = dy * pen[0][0] - dx * pen[0][1];
    for (int i = 1; i < n; ++i) {
        int64_t reach = dy * pen[i][0] - dx * pen[i][1];
        if (reach > most) most = reach, best = i;
    }
    int before = (best + n - 1) % n, after = (best + 1) % n, pair = -1;
    if (dy * pen[before][0] - dx * pen[before][1] == most) pair = before;
    else if (dy * pen[after][0] - dx * pen[after][1] == most) pair = best;
    int side = pair < 0 ? best : pair < n / 2 ? pair : (pair + 1) % n, other = (side + n / 2) % n;
    int32_t outline[20][2];
    int count = 0;
    const int32_t ends[2][2] = {{16 * a.x, 16 * a.y}, {16 * b.x, 16 * b.y}};
    for (int end = 0; end < 2; ++end) {
        int from = end ? other : side, to = end ? side : other;
        const int32_t *at = ends[end];
        outline[count][0] = at[0] + pen[from][0], outline[count][1] = at[1] + pen[from][1], ++count;
        for (int i = (from + 1) % n; i != to; i = (i + 1) % n)
            outline[count][0] = at[0] + pull_in(pen[i][0]), outline[count][1] = at[1] + pull_in(pen[i][1]), ++count;
        outline[count][0] = at[0] + pen[to][0], outline[count][1] = at[1] + pen[to][1], ++count;
    }
    fill_outline(dc, (const int32_t(*)[2])outline, count, value);
}

bool rr_gdi_line_to(RRGdiObject *handle, int32_t x, int32_t y)
{
    GdiDC *dc = gdi_dc(handle);
    if (!dc) return false;
    GdiState *state = &dc->state;
    RRGdiPoint a = gdi_to_device(state, state->position.x, state->position.y), b = gdi_to_device(state, x, y);
    state->position = (RRGdiPoint){x, y};
    const GdiPen *pen = state->pen;
    if (pen->style == RR_GDI_PS_NULL) return true;
    uint32_t value = gdi_device_color(state->bitmap, pen->color);
    int32_t width = pen->width ? gdi_scale_x(state, pen->width) : 0;
    if (width < 0) width = -width;
    if (width <= 1) thin_line(dc, a, b, value);
    else wide_line(dc, a, b, width, value);
    return true;
}

typedef struct BlendJob {
    const GdiBitmap *source;
    int32_t x, y, width, height, sx, sy, source_width, source_height;
    uint8_t constant;
    bool source_alpha;
} BlendJob;

static unsigned blend_div(unsigned value) { return (value + 127) / 255; }

/* A destination pixel as 0x00RRGGBB, whatever the bitmap's depth. */
static uint32_t device_rgb(const GdiBitmap *bitmap, uint32_t pixel)
{
    if (bitmap->bpp <= 8) {
        const uint8_t *entry = bitmap->colors[pixel < bitmap->color_count ? pixel : 0];
        return (uint32_t)entry[0] | (uint32_t)entry[1] << 8 | (uint32_t)entry[2] << 16;
    }
    if (bitmap->bpp == 16) {
        bool wide_green = bitmap->masks[1] == 0x07e0;
        unsigned r = (pixel >> (wide_green ? 11 : 10)) & 31, g = (pixel >> 5) & (wide_green ? 63 : 31), b = pixel & 31;
        r = r << 3 | r >> 2;
        b = b << 3 | b >> 2;
        g = wide_green ? (g << 2 | g >> 4) : (g << 3 | g >> 2);
        return r << 16 | g << 8 | b;
    }
    return pixel & 0xffffff;
}

static void blend_span(GdiDC *dc, const RRGdiRect *span, void *context)
{
    const BlendJob *job = context;
    const GdiBitmap *bitmap = dc->state.bitmap;
    bool converted = bitmap->bpp != 32;
    unsigned k = job->constant;
    for (int32_t y = span->top; y < span->bottom; ++y) {
        int32_t sy = job->sy + (int32_t)(((int64_t)(2 * (y - job->y) + 1) * job->source_height) / (2 * job->height));
        for (int32_t x = span->left; x < span->right; ++x) {
            int32_t sx = job->sx + (int32_t)(((int64_t)(2 * (x - job->x) + 1) * job->source_width) / (2 * job->width));
            uint32_t s = get_pixel(job->source, sx, sy), d = get_pixel(bitmap, x, y);
            if (converted) d = device_rgb(bitmap, d);
            unsigned sa = s >> 24;
            bool plain = !job->source_alpha || (sa == 255 && k != 255);
            unsigned alpha = k == 255 ? sa : blend_div(sa * k);
            uint32_t out = 0;
            for (unsigned shift = 0; shift < 32; shift += 8) {
                unsigned sc = (s >> shift) & 255, dc_ = (d >> shift) & 255, value;
                if (plain) value = blend_div(sc * k + dc_ * (255 - k));
                else value = (k == 255 ? sc : blend_div(sc * k)) + blend_div(dc_ * (255 - alpha));
                out |= (value > 255 ? 255 : value) << shift;
            }
            /* Other depths take the blended color the way text and fills store theirs. */
            if (converted) out = gdi_device_color(bitmap, (out >> 16 & 255) | (out & 0xff00) | (out & 255) << 16);
            put_pixel(bitmap, x, y, out);
        }
    }
}

bool rr_gdi_alpha_blend(RRGdiObject *dest, int32_t x, int32_t y, int32_t width, int32_t height, RRGdiObject *source,
                        int32_t sx, int32_t sy, int32_t source_width, int32_t source_height, uint8_t constant_alpha,
                        bool source_alpha)
{
    GdiDC *dc = gdi_dc(dest), *from = gdi_dc(source);
    if (!dc || !from || width <= 0 || height <= 0 || source_width <= 0 || source_height <= 0) return false;
    const GdiBitmap *bits = from->state.bitmap;
    if (bits->bpp != 32) return false;
    if (sx < 0 || sy < 0 || sx + source_width > bits->width || sy + source_height > bits->height) return false;
    RRGdiPoint origin = gdi_to_device(&dc->state, x, y), end = gdi_to_device(&dc->state, x + width, y + height);
    BlendJob job = {bits, origin.x, origin.y, end.x - origin.x, end.y - origin.y, sx, sy, source_width, source_height,
                    constant_alpha, source_alpha};
    if (job.width <= 0 || job.height <= 0) return true;
    for_clipped(dc, (RRGdiRect){origin.x, origin.y, end.x, end.y}, NULL, blend_span, &job);
    return true;
}

bool rr_gdi_rect_empty(const RRGdiRect *rect)
{
    return !rect || rect->left >= rect->right || rect->top >= rect->bottom;
}

bool rr_gdi_intersect_rect(RRGdiRect *out, const RRGdiRect *a, const RRGdiRect *b)
{
    if (!out || !a || !b) return false;
    RRGdiRect r = {a->left > b->left ? a->left : b->left, a->top > b->top ? a->top : b->top,
                   a->right < b->right ? a->right : b->right, a->bottom < b->bottom ? a->bottom : b->bottom};
    if (r.left >= r.right || r.top >= r.bottom) {
        memset(out, 0, sizeof *out);
        return false;
    }
    *out = r;
    return true;
}
