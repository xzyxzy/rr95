#ifndef RR95_WIDESCREEN_BRIDGE_H
#define RR95_WIDESCREEN_BRIDGE_H

struct IDirectDrawSurface;
struct tagRECT;

int rr95_wide_screen_width(int original);
int rr95_wide_dash_inset(void);
int rr95_wide_scene_inset(int inset);
int rr95_wide_active(void);
int rr95_wide_raster_width(int width);
int rr95_wide_sky_extend(int x, int y, struct IDirectDrawSurface **next, struct IDirectDrawSurface *other,
                         struct tagRECT *rect, int remaining);
void rr95_wide_race_frame(void);
void rr95_wide_race_end(void);

void rr95_wide_menu_control(void *control);
void rr95_wide_menu_message(void *window, const struct tagRECT *rect, unsigned flags);
void rr95_wide_menu_text(void *window, const struct tagRECT *rect, unsigned format, unsigned flags);
void rr95_wide_menu_effects(void *window, const struct tagRECT *rect);
void rr95_wide_menu_stamp(void);
void rr95_wide_menu_clear(void);

#endif
