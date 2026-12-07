#ifndef RR95_COP_AGGRESSION_H
#define RR95_COP_AGGRESSION_H

#include <stdbool.h>
#include <stdint.h>
#include "rr95/settings.h"

typedef enum RRCopAggression {
    RR_COP_AGGRESSION_CALM, RR_COP_AGGRESSION_NORMAL, RR_COP_AGGRESSION_MEAN, RR_COP_AGGRESSION_COUNT
} RRCopAggression;

typedef enum RRCopAggressionText {
    RR_COP_AGGRESSION_ROW, RR_COP_AGGRESSION_HELP, RR_COP_AGGRESSION_ERROR, RR_COP_AGGRESSION_NAME
} RRCopAggressionText;

enum {
    RR_COP_AGGRESSION_CALM_SPEED = 85, RR_COP_AGGRESSION_CALM_RANGE = 300, RR_COP_AGGRESSION_MEAN_RANGE = 800,
    RR_COP_AGGRESSION_FADE = 512, RR_COP_AGGRESSION_MEAN_GRUDGE = 2048
};

RRCopAggression rr_cop_aggression_effective(RRCopAggression choice, bool network);
int rr_cop_aggression_range(RRCopAggression choice, int stock);
int rr_cop_aggression_top_speed(RRCopAggression choice, int full);
int rr_cop_aggression_start_grudge(RRCopAggression choice, int resting);
int rr_cop_aggression_fade(RRCopAggression choice, int grudge, int resting);
bool rr_cop_aggression_sag(RRCopAggression choice, int *speed, int full);
const char *rr95_cop_aggression_name(RRCopAggression choice);
bool rr95_cop_aggression_startup(RRSettings *settings);
RRCopAggression rr95_cop_aggression_choice(void);
bool rr95_cop_aggression_select(RRCopAggression choice);
char *rr95_cop_aggression_text(RRCopAggressionText text, RRCopAggression choice);

#endif
