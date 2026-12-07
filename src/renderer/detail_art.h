#ifndef RR95_DETAIL_ART_H
#define RR95_DETAIL_ART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool rr_detail_art_is_detail(uint32_t width, uint32_t height);
bool rr_detail_art_has_region(const char *path);
bool rr_detail_art_is_postcard(const char *path);
bool rr_detail_art_is_postcard_left(const char *path);
bool rr_detail_art_size(const char *path, uint32_t *width, uint32_t *height);

bool rr_detail_art_canvas(const char *path, uint32_t base_width, uint32_t base_height, uint32_t width,
                          uint32_t height, uint32_t *canvas_width, uint32_t *canvas_height);
bool rr_detail_art_left_canvas(const char *path, uint32_t width, uint32_t height, uint32_t *canvas_width);

bool rr_detail_art_base(const char *path, char *base, size_t base_size);

bool rr_detail_art_place(const char *path, uint32_t base_width, uint32_t base_height, uint32_t width,
                         uint32_t height, uint32_t *x, uint32_t *y);

void rr_detail_art_compose(uint8_t *rgba, const uint8_t *detail_rgba, size_t pixels);

#endif
