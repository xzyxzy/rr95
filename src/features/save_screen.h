#ifndef RR95_SAVE_SCREEN_H
#define RR95_SAVE_SCREEN_H

#include <stdbool.h>
#include <rr95/renderer.h>

void rr95_save_screen_startup(const char *settings_path);
void rr95_save_screen_layer(const RRRect *rect, RRPresentation *presentation);

#endif
