#ifndef RR95_OPPONENTS_GRID_H
#define RR95_OPPONENTS_GRID_H

#include <stdbool.h>

enum {
    RR_OPPONENTS_STOCK = 14,
    RR_OPPONENTS_MAX = 250,
    RR_FIELD_STOCK_SLOTS = 16,
    RR_FIELD_MAX_SLOTS = RR_FIELD_STOCK_SLOTS + RR_OPPONENTS_MAX - (RR_OPPONENTS_STOCK - 1),
    RR_START_ORIGINAL = 0,
    RR_GRID_LANES = 5,
    RR_GRID_FIRST_TILE = 2,
    RR_GRID_LAST_TILE = 127,
    RR_GRID_AHEAD_FIRST = 58
};

typedef struct RRGridSpot {
    int tile;
    int x;
} RRGridSpot;

typedef struct RRWaveShape {
    int per_row;
    int files;
    int row_gap;
    int in_view;
    int road_per_row;
    int road_files;
    int road_row_gap;
} RRWaveShape;

extern const int rr_grid_lane_x[RR_GRID_LANES];

int rr_opponents_clamp(int opponents);
int rr_opponents_stock_riders(int opponents, int available);
int rr_opponents_extras(int opponents, int available);
int rr_opponents_slots(int opponents, int available);
int rr_opponents_start(int start, int opponents);
int rr_grid_original_extras(const int *taken_tiles, int taken, int count, RRGridSpot *out);
int rr_grid_exact(int player_tile, int count, int place, RRGridSpot *out, int *player_tile_out);
int rr_grid_row_style(signed char styles[RR_GRID_LAST_TILE + 1], int tile, int style);
RRWaveShape rr_grid_wave_shape(int view_tiles);
int rr_grid_wave_ahead(const RRWaveShape *shape, int k);
int rr_grid_wave_x(const RRWaveShape *shape, int k);
int rr_grid_wave_row(const RRWaveShape *shape, int k);
void rr_grid_pace_order(const int *pace, int count, int bucket, int *order);
void rr_grid_split_types(const int *type, int count, int window, int *order);

#endif
