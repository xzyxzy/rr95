#ifndef RR95_REV_AT_START_H
#define RR95_REV_AT_START_H

#include "rr95/settings.h"
#include <stdbool.h>

struct Racer;

typedef enum RRRevAtStart {
    RR_REV_AT_START_OFF,
    RR_REV_AT_START_ON,
    RR_REV_AT_START_ALL,
    RR_REV_AT_START_COUNT
} RRRevAtStart;

typedef enum RRRevAtStartText { RR_REV_AT_START_ROW, RR_REV_AT_START_HELP, RR_REV_AT_START_ALL_NAME } RRRevAtStartText;

bool rr95_rev_at_start_startup(RRSettings *settings);
RRRevAtStart rr95_rev_at_start_choice(void);
bool rr95_rev_at_start_select(RRRevAtStart choice);
char *rr95_rev_at_start_text(RRRevAtStartText text);
int rr95_rev_at_start_step(int rpm, bool rising);
bool rr95_rev_at_start_engine(struct Racer *racer);
int rr95_rev_at_start_carry(struct Racer *racer, int target);
int rr95_rev_at_start_ps1_note(struct Racer *racer, int note);

#endif
