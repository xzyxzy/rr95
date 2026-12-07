#ifndef RR95_GRUDGE_SHEET_H
#define RR95_GRUDGE_SHEET_H

#include "rr95/settings.h"
#include <rr95/renderer.h>
#include <stdbool.h>

bool rr95_grudge_sheet_startup(RRSettings *settings);
void rr95_grudge_sheet_layer(const RRRect *rect, RRPresentation *presentation);

#endif
