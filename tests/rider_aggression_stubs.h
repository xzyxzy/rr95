#ifndef RR95_TEST_RIDER_AGGRESSION_STUBS_H
#define RR95_TEST_RIDER_AGGRESSION_STUBS_H

#include "../src/compat/rider_aggression_bridge.h"
int rr95_rider_aggression_refuse(struct Racer *attacker, struct Racer *target) { (void)attacker; (void)target; return 0; }
int rr95_rider_aggression_chance(struct Racer *attacker, int chance) { (void)attacker; return chance; }
int rr95_rider_aggression_threshold(struct Racer *rater, int threshold) { (void)rater; return threshold; }
int rr95_rider_aggression_guard(struct Racer *attacker, int frames) { (void)attacker; return frames; }
int rr95_rider_aggression_response(int threshold) { return threshold; }

#endif
