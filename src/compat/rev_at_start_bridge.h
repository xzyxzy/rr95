#ifndef RR95_REV_AT_START_BRIDGE_H
#define RR95_REV_AT_START_BRIDGE_H
#include <stdbool.h>
struct Racer;
bool rr95_rev_at_start_engine(struct Racer *racer);
int rr95_rev_at_start_carry(struct Racer *racer, int target);
#endif
