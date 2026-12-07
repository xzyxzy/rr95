#ifndef RR95_WIDESCREEN_H
#define RR95_WIDESCREEN_H

#include <stdbool.h>
#include <rr95/settings.h>
#include <rr95/renderer.h>

bool rr95_widescreen_startup(RRSettings *settings);
bool rr95_widescreen_enabled(void);
bool rr95_widescreen_select(bool enabled);
bool rr95_menu_art_available(void);
bool rr95_menu_art_enabled(void);
bool rr95_menu_art_select(bool enabled);
bool rr95_menu_art_active(void);
bool rr95_inset_wide(void);
bool rr95_inset_wide_select(bool wide);
struct ShimSurfaceChange;
void rr95_menu_art_surface_event(const struct ShimSurfaceChange *change);
bool rr95_wide_menu_text_region(RRMenuRegion *region);

#endif
