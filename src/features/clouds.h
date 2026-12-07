#ifndef RR95_CLOUDS_H
#define RR95_CLOUDS_H

#include <stdbool.h>
#include <stdint.h>
#include "rr95/renderer.h"
#include "rr95/settings.h"

typedef enum RRClouds { RR_CLOUDS_ORIGINAL, RR_CLOUDS_MOVING, RR_CLOUDS_3DO, RR_CLOUDS_COUNT } RRClouds;

enum { RR_CLOUDS_SKY_WIDTH = 720, RR_CLOUDS_SKY_HEIGHT = 320, RR_CLOUDS_HORIZON_Y = 180, RR_CLOUDS_MAX = 100 };

typedef bool (*RRCloudsLoadImage)(void *context, const char *path, uint32_t *width, uint32_t *height, uint8_t **rgba);
typedef void (*RRCloudsFreeImage)(void *context, uint8_t *rgba);

typedef struct RRCloudsFiles {
    const char *game_folder;
    const char *art_folder;
    RRCloudsLoadImage load_image;
    RRCloudsFreeImage free_image;
    void *context;
} RRCloudsFiles;

typedef struct RRCloudsCleaned {
    int floating, ridge, sky, top, bottom;
} RRCloudsCleaned;

typedef struct RRCloudsView {
    uint8_t *bits;
    long pitch;
    int surface_width, surface_height;
    int x, y, width;
    int pan, wrap;
    double ticks;
    int speed;
} RRCloudsView;

bool rr95_clouds_startup(RRSettings *settings, const RRCloudsFiles *files);
RRClouds rr95_clouds_setting(void);
RRClouds rr95_clouds_mode(void);
bool rr95_clouds_available(RRClouds choice);
bool rr95_clouds_select(RRClouds choice);
int rr95_clouds_designs(void);

bool rr95_clouds_clean(uint8_t *pixels, const bool cloud_colors[256], short *skyline, RRCloudsCleaned *out);

void rr95_clouds_seed(uint32_t seed);
bool rr95_clouds_new_sky(const char *path, uint8_t *pixels, int width, int height);
bool rr95_clouds_ready(void);
int rr95_clouds_count(void);
int rr95_clouds_wanted(int view_width);
/* If supplied, dirty receives the clipped bounds of each cloud that wrote any pixels. */
int rr95_clouds_draw(const RRCloudsView *view, RRRect dirty[RR_CLOUDS_MAX]);
const RRRaceSkyCloud *rr95_clouds_placed(int *count);
const RRRaceSkyArt *rr95_clouds_sky_art(int *count, uint64_t *generation);
const short *rr95_clouds_skyline(void);
const short *rr95_clouds_skyline_half(const short *skyline, short *out);
RRColor rr95_clouds_tint(const RRColor live[256]);

#endif
