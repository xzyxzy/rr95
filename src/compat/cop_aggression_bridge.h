#ifndef RR95_COP_AGGRESSION_BRIDGE_H
#define RR95_COP_AGGRESSION_BRIDGE_H

struct RacerSpec;
void rr95_cop_aggression_spawn(void);
int rr95_cop_aggression_sag(struct RacerSpec *spec);
int rr95_cop_aggression_follow(int stock);

#endif
