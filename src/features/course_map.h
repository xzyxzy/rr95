#ifndef RR95_COURSE_MAP_H
#define RR95_COURSE_MAP_H

#include "rr95/renderer.h"
#include "rr95/settings.h"
#include "../renderer/course_map_smooth.h"
#include <stdbool.h>

typedef enum RRCourseMapMode { RR95_MAP_OFF, RR95_MAP_WHOLE, RR95_MAP_RACE, RR95_MAP_MODES } RRCourseMapMode;

bool rr95_course_map_startup(RRSettings *settings);
bool rr95_course_map_enabled(void);
RRCourseMapMode rr95_course_map_mode(void);
bool rr95_course_map_select(RRCourseMapMode value);
/* First clear output row below the map, or zero if it is outside the left overlay. */
int rr95_course_map_bottom(int view_height, int overlay_width);

typedef struct RRMapDotAt {
    float x, y;
    RRMapDot kind;
} RRMapDotAt;

/* Where the map sits on the race picture this frame and its dots in map-box pixels, the player's last. */
typedef struct RRMapFrame {
    const RRCourseMap *map;
    unsigned layout_serial;
    int x, y, picture_w, picture_h;
    const RRMapDotAt *dots;
    int dot_count;
} RRMapFrame;

/* With High-Res Font on, the map is drawn at the window's resolution instead of into the race picture. */
bool rr95_course_map_smooth(void);
bool rr95_course_map_frame(RRMapFrame *out);
void rr95_course_map_layer(RRPresentation *presentation);

#endif
