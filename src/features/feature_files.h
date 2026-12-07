#ifndef RR95_FEATURE_FILES_H
#define RR95_FEATURE_FILES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool rr95_exe_path(char *out, size_t size, const char *relative);
bool rr95_file_exists(const char *path);
uint64_t rr95_now_ms(void);
bool rr95_load_premultiplied_png(const char *path, uint32_t **pixels, uint32_t *width, uint32_t *height);

#endif
