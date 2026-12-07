#include "opponents_grid.h"

const int rr_grid_lane_x[RR_GRID_LANES] = {0, 0x4000, -0x4000, 0x8000, -0x8000};

int rr_opponents_clamp(int opponents)
{
    return opponents < 0 ? 0 : opponents > RR_OPPONENTS_MAX ? RR_OPPONENTS_MAX : opponents;
}

int rr_opponents_stock_riders(int opponents, int available)
{
    opponents = rr_opponents_clamp(opponents);
    return opponents < available ? opponents : available;
}

int rr_opponents_extras(int opponents, int available)
{
    opponents = rr_opponents_clamp(opponents);
    return opponents > RR_OPPONENTS_STOCK ? opponents - available : 0;
}

int rr_opponents_slots(int opponents, int available)
{
    return RR_FIELD_STOCK_SLOTS + rr_opponents_extras(opponents, available);
}

int rr_opponents_start(int start, int opponents)
{
    if (start <= RR_START_ORIGINAL) return RR_START_ORIGINAL;
    int last = rr_opponents_clamp(opponents) + 1;
    return start > last ? last : start;
}

int rr_grid_original_extras(const int *taken_tiles, int taken, int count, RRGridSpot *out)
{
    int placed = 0;
    for (int tile = RR_GRID_AHEAD_FIRST; tile <= RR_GRID_LAST_TILE && placed < count; ++tile) {
        bool busy = false;
        for (int i = 0; i < taken && !busy; ++i) busy = taken_tiles[i] == tile;
        for (int lane = 0; lane < RR_GRID_LANES && !busy && placed < count; ++lane) {
            out[placed].tile = tile;
            out[placed].x = rr_grid_lane_x[lane];
            ++placed;
        }
    }
    return placed;
}

static int rows(int riders)
{
    return (riders + RR_GRID_LANES - 1) / RR_GRID_LANES;
}

int rr_grid_exact(int player_tile, int count, int place, RRGridSpot *out, int *player_tile_out)
{
    if (count < 0) count = 0;
    if (place < 1) place = 1;
    if (place > count + 1) place = count + 1;
    int ahead = place - 1, behind = count - ahead;
    int low = RR_GRID_FIRST_TILE + rows(behind), high = RR_GRID_LAST_TILE - rows(ahead);
    if (low > high) return -1;
    int tile = player_tile < low ? low : player_tile > high ? high : player_tile;
    for (int i = 0; i < ahead; ++i) {
        int index = ahead - 1 - i;
        out[i].tile = tile + 1 + index / RR_GRID_LANES;
        out[i].x = rr_grid_lane_x[index % RR_GRID_LANES];
    }
    for (int i = 0; i < behind; ++i) {
        out[ahead + i].tile = tile - 1 - i / RR_GRID_LANES;
        out[ahead + i].x = rr_grid_lane_x[i % RR_GRID_LANES];
    }
    if (player_tile_out) *player_tile_out = tile;
    return count;
}

int rr_grid_row_style(signed char styles[RR_GRID_LAST_TILE + 1], int tile, int style)
{
    if (tile < 0 || tile > RR_GRID_LAST_TILE) return style;
    if (styles[tile] < 0) styles[tile] = (signed char)style;
    return styles[tile];
}

RRWaveShape rr_grid_wave_shape(int view_tiles)
{
    RRWaveShape shape = {1, RR_GRID_LANES, 1, 0, 3, RR_GRID_LANES, 1};
    if (view_tiles > 0) shape.in_view = view_tiles / shape.row_gap * shape.per_row;
    return shape;
}

static int view_rows(const RRWaveShape *shape)
{
    return (shape->in_view + shape->per_row - 1) / shape->per_row;
}

int rr_grid_wave_ahead(const RRWaveShape *shape, int k)
{
    if (k < shape->in_view) return 1 + k / shape->per_row * shape->row_gap;
    int base = shape->in_view > 0 ? 1 + (view_rows(shape) - 1) * shape->row_gap + shape->road_row_gap : 1;
    return base + (k - shape->in_view) / shape->road_per_row * shape->road_row_gap;
}

static int lane_x(int files, int j)
{
    static const int one[1] = {0x8000}, two[2] = {0xa000, 0x4000}, three[3] = {0x2000, 0x8000, 0xe000},
                     four[4] = {0x2000, 0x6000, 0xa000, 0xe000};
    switch (files) {
    case 1: return one[0];
    case 2: return two[j % 2];
    case 3: return three[j % 3];
    case 4: return four[j % 4];
    default: return rr_grid_lane_x[j % RR_GRID_LANES];
    }
}

int rr_grid_wave_x(const RRWaveShape *shape, int k)
{
    return k < shape->in_view ? lane_x(shape->files, k) : lane_x(shape->road_files, k - shape->in_view);
}

int rr_grid_wave_row(const RRWaveShape *shape, int k)
{
    if (k < shape->in_view) return k / shape->per_row;
    return view_rows(shape) + (k - shape->in_view) / shape->road_per_row;
}

void rr_grid_split_types(const int *type, int count, int window, int *order)
{
    for (int i = 1; i < count; ++i) {
        if (type[order[i]] != type[order[i - 1]]) continue;
        for (int j = i + 1; j < count && j <= i + window; ++j) {
            if (type[order[j]] == type[order[i - 1]]) continue;
            int moved = order[j];
            for (int m = j; m > i; --m) order[m] = order[m - 1];
            order[i] = moved;
            break;
        }
    }
}

void rr_grid_pace_order(const int *pace, int count, int bucket, int *order)
{
    if (bucket < 1) bucket = 1;
    for (int i = 0; i < count; ++i) {
        int at = i;
        while (at > 0 && pace[order[at - 1]] / bucket < pace[i] / bucket) {
            order[at] = order[at - 1];
            --at;
        }
        order[at] = i;
    }
}
