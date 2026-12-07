#ifndef RR95_RENDERER_SDL3_WIDE_H
#define RR95_RENDERER_SDL3_WIDE_H

#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stdint.h>

#include "rr95/renderer.h"

typedef struct RRSurfaceView {
    const uint8_t *pixels;
    int32_t pitch;
    uint32_t width, height;
    RRPixelFormat format;
    const RRColor *palette;
    const uint32_t *twin;
    int32_t twin_pitch;
    RRTwinCheck *check;
} RRSurfaceView;

typedef struct RRWidePresenter RRWidePresenter;

bool rr_sdl3_software_renderer(SDL_Renderer *renderer);
RRWidePresenter *rr_wide_presenter_create(SDL_Renderer *renderer);
void rr_wide_presenter_destroy(RRWidePresenter *presenter);
void rr_wide_presenter_set(RRWidePresenter *presenter, const RRPresentation *presentation,
                           const RRSurfaceView *original, const RRSurfaceView *dimmed);
bool rr_wide_presenter_active(const RRWidePresenter *presenter);
void rr_wide_presenter_prepare(RRWidePresenter *presenter, const RRSurfaceView *frame, uint32_t *frame_xrgb,
                               uint32_t mode_width, uint32_t mode_height);
bool rr_wide_presenter_rect(RRWidePresenter *presenter, uint32_t mode_width, uint32_t mode_height,
                            bool integer_scaling, RRRect *out);
bool rr_wide_presenter_draw(RRWidePresenter *presenter, SDL_Texture *frame_texture, const RRSurfaceView *frame,
                            const uint32_t *frame_xrgb, uint32_t mode_width, uint32_t mode_height, bool integer_scaling,
                            SDL_Texture *overlay, const SDL_FRect *overlay_dst, bool overlay_menu);
void rr_wide_presenter_video(RRWidePresenter *presenter, const uint32_t *xrgb, uint32_t width, uint32_t height);
bool rr_wide_presenter_video_fill(RRWidePresenter *presenter, const RRRect *video, int output_width, int output_height);
bool rr_wide_presenter_to_logical(RRWidePresenter *presenter, float x, float y, float *logical_x, float *logical_y);
bool rr_wide_presenter_to_control(RRWidePresenter *presenter, const RRRect *control, float x, float y,
                                  float *logical_x, float *logical_y);
uint64_t rr_wide_presenter_signature(const RRWidePresenter *presenter);

#endif
