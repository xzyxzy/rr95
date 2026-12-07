#ifndef RR95_OPPONENTS_BRIDGE_H
#define RR95_OPPONENTS_BRIDGE_H

struct Entity;
struct Racer;
struct Rider;
struct RacerStart;

typedef struct RR95Field {
    struct Racer **apBikes;
    struct Rider **apRiders;
    int nSlots;
} RR95Field;

extern RR95Field rr95_field;
extern struct Entity *rr95_visible_entities[];
int rr95_visible_cap(void);

#define RR95_FIELD_COP (rr95_field.nSlots - 1)
#define RR95_FIELD_BYTES ((unsigned)rr95_field.nSlots * sizeof(void *))
#define RR95_START(grid, slot) (*rr95_opponents_start((grid), (slot)))
#define RR95_FINISH_ORDER(stock) ((RaceFinishEntry *)rr95_opponents_finish_order(stock))

void rr95_opponents_prepare(void);
int rr95_opponents_count(int stock);
int rr95_opponents_skip(int slot);
int rr95_opponents_lane_style(void *tile, int style);
struct RacerStart *rr95_opponents_start(struct RacerStart *grid, int slot);
struct RacerStart *rr95_opponents_player_start(struct RacerStart *start);
void rr95_opponents_spawn(void);
void rr95_opponents_end(void);
int rr95_opponents_big(void);
int rr95_opponents_place(int place);
int rr95_opponents_race_riders(void);
void *rr95_opponents_finish_order(void *stock);
int rr95_opponents_finish_slots(int stock);
struct Rider **rr95_opponents_by_place(void);
unsigned long rr95_opponents_rider_remap(struct Rider *rider);
unsigned long rr95_opponents_bike_remap(struct Racer *bike);
void rr95_opponents_result(const char *name, int result, unsigned long time);
char *rr95_opponents_own_row(void);
int rr95_opponents_hidden_pace(int pace);
char *rr95_opponents_dash_name(struct Rider *rider, char *stock);
char *rr95_opponents_result_name(struct Rider *rider, char *stock);
unsigned char *rr95_opponents_paint_row(int index);

#endif
