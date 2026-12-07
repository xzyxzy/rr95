#ifndef RR95_HQ_EFFECTS_H
#define RR95_HQ_EFFECTS_H

#include <rr95/settings.h>
#include <stdbool.h>

bool rr95_hq_effects_startup(RRSettings *settings, const char *exe_folder);
void rr95_hq_effects_shutdown(void);
void rr95_hq_effects_scan(void);
bool rr95_hq_effects_available(void);
bool rr95_hq_effects_enabled(void);
bool rr95_hq_effects_select(bool enabled);

#endif
