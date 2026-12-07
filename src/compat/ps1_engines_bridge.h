#ifndef RR95_PS1_ENGINES_BRIDGE_H
#define RR95_PS1_ENGINES_BRIDGE_H
#include <stdbool.h>
void rr95_ps1_engines_begin(void);
void rr95_ps1_engines_stop(void);
void rr95_ps1_engines_gate(bool audible);
void rr95_ps1_engines_pause(bool paused);
bool rr95_ps1_engines_service(void);
int rr95_ps1_engines_range(void);
#endif
