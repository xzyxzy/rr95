#ifndef RR95_RIDER_AGGRESSION_H
#define RR95_RIDER_AGGRESSION_H

#include <stdbool.h>
#include <stdint.h>
#include "rr95/settings.h"

typedef enum RRRiderAggression {
    RR_RIDER_AGGRESSION_CALM, RR_RIDER_AGGRESSION_NORMAL, RR_RIDER_AGGRESSION_MEAN, RR_RIDER_AGGRESSION_NONE,
    RR_RIDER_AGGRESSION_COUNT
} RRRiderAggression;

typedef enum RRRiderAggressionText {
    RR_RIDER_AGGRESSION_ROW, RR_RIDER_AGGRESSION_HELP, RR_RIDER_AGGRESSION_ERROR, RR_RIDER_AGGRESSION_NAME
} RRRiderAggressionText;

enum { RR_RIDER_AGGRESSION_CHANCE_MAX = 256 };

static inline RRRiderAggression rr_rider_aggression_shown(int row)
{
    return row == 0 ? RR_RIDER_AGGRESSION_NONE : (RRRiderAggression)(row - 1);
}

static inline int rr_rider_aggression_row(RRRiderAggression choice)
{
    return choice == RR_RIDER_AGGRESSION_NONE ? 0 : (int)choice + 1;
}

int rr_rider_aggression_chance(RRRiderAggression choice, int chance);
int rr_rider_aggression_threshold(RRRiderAggression choice, int threshold);
int rr_rider_aggression_guard(RRRiderAggression choice, int frames);
bool rr_rider_aggression_refuses(RRRiderAggression choice, bool target_is_player);
RRRiderAggression rr_rider_aggression_effective(RRRiderAggression choice, bool computer_rider, bool network);
const char *rr95_rider_aggression_name(RRRiderAggression choice);
bool rr95_rider_aggression_startup(RRSettings *settings);
RRRiderAggression rr95_rider_aggression_choice(void);
bool rr95_rider_aggression_select(RRRiderAggression choice);
char *rr95_rider_aggression_text(RRRiderAggressionText text, RRRiderAggression choice);

#endif
