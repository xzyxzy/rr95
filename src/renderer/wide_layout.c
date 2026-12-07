#include "wide_layout.h"

static uint32_t clamp_width(uint64_t width, uint32_t base_width, uint32_t max_width)
{
    if (width < base_width) return base_width;
    if (width > max_width) return max_width;
    return (uint32_t)width & ~7u;
}

uint32_t rr_wide_race_width(uint32_t output_width, uint32_t output_height, bool integer_scaling,
                            uint32_t base_width, uint32_t base_height, uint32_t max_width)
{
    if (!output_width || !output_height || !base_width || !base_height || max_width < base_width)
        return base_width;
    uint32_t scale = output_height / base_height;
    if (integer_scaling && scale) {
        if ((uint64_t)base_height * scale * 8 >= (uint64_t)output_height * 7)
            return clamp_width(output_width / scale, base_width, max_width);
        return clamp_width((uint64_t)base_height * output_width / output_height, base_width, max_width);
    }
    uint64_t width = ((uint64_t)base_height * output_width + output_height / 2) / output_height;
    return clamp_width((width + 4) & ~(uint64_t)7, base_width, max_width);
}

static RRLayoutRect centered(uint32_t output_width, uint32_t output_height, uint64_t width, uint64_t height)
{
    RRLayoutRect rect;
    rect.width = (int32_t)width;
    rect.height = (int32_t)height;
    rect.x = (int32_t)(((int64_t)output_width - (int64_t)width) / 2);
    rect.y = (int32_t)(((int64_t)output_height - (int64_t)height) / 2);
    return rect;
}

RRLayoutRect rr_wide_fit(uint32_t output_width, uint32_t output_height, uint32_t width, uint32_t height,
                         bool integer_scaling)
{
    if (!output_width || !output_height || !width || !height) return (RRLayoutRect){0, 0, 0, 0};
    if (integer_scaling) {
        uint32_t scale_x = output_width / width, scale_y = output_height / height;
        uint32_t scale = scale_x < scale_y ? scale_x : scale_y;
        if (scale) return centered(output_width, output_height, (uint64_t)width * scale, (uint64_t)height * scale);
    }
    if ((uint64_t)output_width * height <= (uint64_t)output_height * width) {
        uint64_t fitted = ((uint64_t)height * output_width + width / 2) / width;
        return centered(output_width, output_height, output_width, fitted ? fitted : 1);
    }
    uint64_t fitted = ((uint64_t)width * output_height + height / 2) / height;
    return centered(output_width, output_height, fitted ? fitted : 1, output_height);
}

RRLayoutRect rr_wide_cover(uint32_t output_width, uint32_t output_height, uint32_t width, uint32_t height)
{
    if (!width || !height) return (RRLayoutRect){0, 0, (int32_t)output_width, (int32_t)output_height};
    if ((uint64_t)output_width * height >= (uint64_t)output_height * width) {
        uint64_t covered = ((uint64_t)height * output_width + width - 1) / width;
        return centered(output_width, output_height, output_width, covered);
    }
    uint64_t covered = ((uint64_t)width * output_height + height - 1) / height;
    return centered(output_width, output_height, covered, output_height);
}

bool rr_wide_covers(const RRLayoutRect *rect, uint32_t output_width, uint32_t output_height)
{
    return rect->x <= 0 && rect->y <= 0 && (int64_t)rect->x + rect->width >= (int64_t)output_width &&
           (int64_t)rect->y + rect->height >= (int64_t)output_height;
}

bool rr_wide_art_is_wide(uint32_t art_width, uint32_t art_height)
{
    return art_width && art_height && (uint64_t)art_width * 300 > (uint64_t)art_height * 408;
}

enum { FRAME_DARK = 24 };

static bool dark(uint32_t pixel)
{
    return (pixel >> 16 & 0xff) <= FRAME_DARK && (pixel >> 8 & 0xff) <= FRAME_DARK && (pixel & 0xff) <= FRAME_DARK;
}

bool rr_wide_frame_window(const uint32_t *xrgb, uint32_t pitch, uint32_t width, uint32_t height,
                          RRLayoutRect *window)
{
    if (!xrgb || width < 3 || height < 3 || pitch < width) return false;
    uint32_t cx = width / 2, cy = height / 2;
    const uint32_t *row = xrgb + (size_t)cy * pitch;
    if (!dark(row[cx])) return false;
    uint32_t left = cx, right = cx, top = cy, bottom = cy;
    while (left > 0 && dark(row[left - 1])) --left;
    while (right + 1 < width && dark(row[right + 1])) ++right;
    while (top > 0 && dark(xrgb[(size_t)(top - 1) * pitch + cx])) --top;
    while (bottom + 1 < height && dark(xrgb[(size_t)(bottom + 1) * pitch + cx])) ++bottom;
    if (!left || !top || right + 1 == width || bottom + 1 == height) return false;
    uint64_t w = right - left + 1, h = bottom - top + 1;
    if (h * 10 < height || w * 300 < h * 392 || w * 300 > h * 816) return false;
    *window = (RRLayoutRect){(int32_t)left, (int32_t)top, (int32_t)w, (int32_t)h};
    return true;
}

bool rr_wide_frame_classic(const RRLayoutRect *window)
{
    if (!window || window->width <= 0 || window->height <= 0) return false;
    uint64_t w = (uint64_t)window->width, h = (uint64_t)window->height;
    return w * 300 >= h * 392 && w * 300 <= h * 408;
}

uint32_t rr_wide_inset_width(const RRLayoutRect *window)
{
    if (!window || window->width <= 0 || window->height <= 0 || rr_wide_frame_classic(window))
        return RR_WIDE_INSET_WIDTH;
    uint64_t h = (uint64_t)window->height;
    uint64_t width = ((uint64_t)RR_WIDE_INSET_HEIGHT * (uint64_t)window->width + h / 2) / h;
    return clamp_width((width + 4) & ~(uint64_t)7, RR_WIDE_INSET_WIDTH, RR_WIDE_INSET_MAX_WIDTH);
}

static int32_t round_half(double value)
{
    return (int32_t)(value < 0 ? value - 0.5 : value + 0.5);
}

RRLayoutRect rr_wide_frame_place(const RRLayoutRect *view, uint32_t width, uint32_t height,
                                 const RRLayoutRect *window)
{
    if (!view || !window || view->height <= 0 || window->height <= 0 || !width || !height)
        return (RRLayoutRect){0, 0, 0, 0};
    double scale = (double)view->height / window->height;
    double across = rr_wide_frame_classic(window) || view->width <= 0 || window->width <= 0 ?
                    scale : (double)view->width / window->width;
    double center_x = view->x + view->width / 2.0, center_y = view->y + view->height / 2.0;
    double left = center_x - (window->x + window->width / 2.0) * across;
    double top = center_y - (window->y + window->height / 2.0) * scale;
    int32_t x = round_half(left), y = round_half(top);
    return (RRLayoutRect){x, y, round_half(left + width * across) - x, round_half(top + height * scale) - y};
}

void rr_wide_menu_layout(uint32_t output_width, uint32_t output_height, bool integer_scaling,
                         uint32_t art_width, uint32_t art_height, RRLayoutRect *menu, RRLayoutRect *art)
{
    bool has_art = art_width && art_height;
    *menu = rr_wide_fit(output_width, output_height, 640, 480, integer_scaling && !has_art);
    *art = *menu;
    if (!rr_wide_art_is_wide(art_width, art_height) || !menu->height) return;
    uint64_t width = ((uint64_t)art_width * (uint32_t)menu->height + art_height / 2) / art_height;
    *art = centered(output_width, output_height, width, (uint32_t)menu->height);
    int32_t x = art->x, right = (int32_t)output_width - menu->width;
    if (x > right) x = right;
    if (x < 0) x = 0;
    menu->x = x;
}

RRLayoutRect rr_wide_menu_canvas(uint32_t output_width, RRLayoutRect menu)
{
    if (menu.height <= 0) return menu;
    uint64_t width = (uint64_t)menu.height * 16 / 9;
    menu.width = (int32_t)(width < output_width ? width : output_width);
    menu.x = ((int32_t)output_width - menu.width) / 2;
    return menu;
}

uint32_t rr_wide_menu_width(const RRRect *menu, uint32_t output_width)
{
    if (!menu || !menu->height) return 640;
    uint64_t width = ((uint64_t)output_width * 480 + menu->height / 2) / menu->height;
    return width > 640 ? (uint32_t)width : 640;
}

RRRect rr_wide_menu_region(const RRMenuRegion *region, uint32_t width)
{
    RRRect result = region->source;
    int extra = width > 640 ? (int)(width - 640) : 0;
    if (region->anchor == RR_MENU_RIGHT) result.x += extra;
    else if (region->anchor == RR_MENU_CENTER) result.x += extra / 2;
    else if (region->anchor == RR_MENU_SPAN) result.width += (uint32_t)extra;
    else if (region->anchor == RR_MENU_GRID) {
        int right = result.x + (int)result.width;
        result.x = (int32_t)(((int64_t)result.x * width + 320) / 640);
        right = (int)(((int64_t)right * width + 320) / 640);
        result.width = (uint32_t)(right - result.x);
    }
    return result;
}

static bool contains(const RRRect *rect, float x, float y)
{
    return x >= rect->x && y >= rect->y && x < (float)rect->x + rect->width &&
           y < (float)rect->y + rect->height;
}

void rr_wide_menu_inverse(const RRMenuRegion *regions, uint32_t count, uint32_t width,
                           float x, float y, float *logical_x, float *logical_y)
{
    *logical_x = x;
    *logical_y = y;
    if (width <= 640 || !regions || !count) return;
    /* Later regions include modal controls and take precedence over their parents. */
    for (uint32_t i = count; i > 0; --i) {
        const RRMenuRegion *region = &regions[i - 1];
        RRRect dst = rr_wide_menu_region(region, width);
        if (region->hit_test && dst.width && contains(&dst, x, y)) {
            *logical_x = region->source.x + (x - dst.x) * region->source.width / dst.width;
            return;
        }
    }
    /* A gap must not hit a control left at its original position in the game buffers. */
    *logical_x = -1;
}

void rr_wide_to_logical(const RRLayoutRect *dst, uint32_t logical_width, uint32_t logical_height,
                        float x, float y, float *logical_x, float *logical_y)
{
    *logical_x = dst->width ? (x - (float)dst->x) * (float)logical_width / (float)dst->width : 0.0f;
    *logical_y = dst->height ? (y - (float)dst->y) * (float)logical_height / (float)dst->height : 0.0f;
}
