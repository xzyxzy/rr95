#ifndef RR95_VSYNC_H
#define RR95_VSYNC_H

#include "rr95/settings.h"
#include <stdbool.h>

typedef enum RRVsyncText { RR_VSYNC_LABEL, RR_VSYNC_HELP } RRVsyncText;

bool rr95_vsync_startup(RRSettings *settings);
bool rr95_vsync_enabled(void);
bool rr95_vsync_select(bool enabled);
char *rr95_vsync_text(RRVsyncText text);
void rr95_vsync_apply(void);

#endif
