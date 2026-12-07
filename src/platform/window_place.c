#include "window_place.h"

static int64_t overlap(int64_t a0, int64_t a1, int64_t b0, int64_t b1)
{
    int64_t lo = a0 > b0 ? a0 : b0, hi = a1 < b1 ? a1 : b1;
    return hi > lo ? hi - lo : 0;
}

bool rr_place_title_reachable(const RRPlaceRect *client, int32_t title_height, const RRPlaceRect *areas,
                              size_t count)
{
    if (!client || client->width <= 0 || client->height <= 0) return false;
    int64_t top = (int64_t)client->y - (title_height > 0 ? title_height : 0), bottom = client->y;
    if (bottom <= top) bottom = top + 1;
    int64_t need_width = client->width < RR_PLACE_GRAB_WIDTH ? client->width : RR_PLACE_GRAB_WIDTH;
    int64_t need_height = bottom - top < RR_PLACE_GRAB_HEIGHT ? bottom - top : RR_PLACE_GRAB_HEIGHT;
    for (size_t i = 0; areas && i < count; ++i) {
        const RRPlaceRect *a = &areas[i];
        if (a->width <= 0 || a->height <= 0) continue;
        int64_t across = overlap(client->x, (int64_t)client->x + client->width, a->x, (int64_t)a->x + a->width);
        int64_t down = overlap(top, bottom, a->y, (int64_t)a->y + a->height);
        if (across >= need_width && down >= need_height) return true;
    }
    return false;
}

RRPlaceRect rr_place_window(const RRPlaceRect *saved, int32_t title_height, int32_t border,
                            const RRPlaceRect *areas, size_t count, size_t primary)
{
    RRPlaceRect result = *saved;
    if (rr_place_title_reachable(saved, title_height, areas, count) || !areas || !count) return result;
    const RRPlaceRect *area = &areas[primary < count ? primary : 0];
    if (title_height < 0) title_height = 0;
    if (border < 0) border = 0;
    int32_t room_width = area->width - 2 * border, room_height = area->height - title_height - border;
    if (room_width < 1) room_width = 1;
    if (room_height < 1) room_height = 1;
    if (result.width > room_width) result.width = room_width;
    if (result.height > room_height) result.height = room_height;
    if (result.width < 1) result.width = 1;
    if (result.height < 1) result.height = 1;
    result.x = area->x + border + (room_width - result.width) / 2;
    result.y = area->y + title_height + (room_height - result.height) / 2;
    return result;
}

RRPlaceRect rr_place_default_window(const RRPlaceRect *preferred, int32_t title_height, int32_t border,
                                    const RRPlaceRect *area)
{
    if (!area) return *preferred;
    if (title_height < 0) title_height = 0;
    if (border < 0) border = 0;
    int32_t room_width = area->width - 2 * border, room_height = area->height - title_height - border;
    int32_t scale = preferred->width / 640;
    if (preferred->height / 480 < scale) scale = preferred->height / 480;
    if (room_width / 640 < scale) scale = room_width / 640;
    if (room_height / 480 < scale) scale = room_height / 480;
    RRPlaceRect size = {INT32_MIN, INT32_MIN, preferred->width, preferred->height};
    if (scale >= 1) size.width = 640 * scale, size.height = 480 * scale;
    return rr_place_window(&size, title_height, border, area, 1, 0);
}
