#ifndef RR95_SIREN_3DO_BRIDGE_H
#define RR95_SIREN_3DO_BRIDGE_H
#include <stdbool.h>
struct AudioEvent;
void rr95_siren_3do_begin(void);
void rr95_siren_3do_stop(void);
void rr95_siren_3do_gate(bool audible);
void rr95_siren_3do_pause(bool paused);
bool rr95_siren_3do_service(struct AudioEvent *event);
#endif
