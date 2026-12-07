#ifndef RR95_RIDER_AGGRESSION_BRIDGE_H
#define RR95_RIDER_AGGRESSION_BRIDGE_H

struct Racer;

int rr95_rider_aggression_refuse(struct Racer *attacker, struct Racer *target);
int rr95_rider_aggression_chance(struct Racer *attacker, int chance);
int rr95_rider_aggression_threshold(struct Racer *rater, int threshold);
int rr95_rider_aggression_guard(struct Racer *attacker, int frames);
int rr95_rider_aggression_response(int threshold);

#endif
