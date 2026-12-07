#ifndef RR95_RENDERER_SDL3_SKY_H
#define RR95_RENDERER_SDL3_SKY_H

#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stdint.h>

#include "renderer_sdl3_wide.h"

typedef struct RRSkyLayer RRSkyLayer;

RRSkyLayer *rr_sky_layer_create(SDL_Renderer *renderer);
void rr_sky_layer_destroy(RRSkyLayer *layer);
bool rr_sky_layer_compose(RRSkyLayer *layer, const RRRaceSky *sky, const RRSurfaceView *frame, uint32_t *frame_xrgb,
                          uint32_t mode_width, uint32_t mode_height);
bool rr_sky_layer_draw(RRSkyLayer *layer, const RRRaceSky *sky, const RRSurfaceView *frame, const uint32_t *frame_xrgb,
                       uint32_t mode_width, uint32_t mode_height, const SDL_FRect *dst, bool smooth);
uint64_t rr_sky_layer_signature(const RRRaceSky *sky);

#endif
