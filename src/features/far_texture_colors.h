#ifndef RR95_FAR_TEXTURE_COLORS_H
#define RR95_FAR_TEXTURE_COLORS_H

#include "rr95/settings.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { RR_FAR_TEXTURE_MAX_LEVELS = 9, RR_FAR_TEXTURE_THRESHOLD = 32, RR_FAR_TEXTURE_ALGORITHM = 1 };

typedef enum RRFarTextureMode {
    RR_FAR_TEXTURE_STRAYS,
    RR_FAR_TEXTURE_REBUILD
} RRFarTextureMode;

typedef struct RRFarTextureRecord {
    const unsigned char *base;
    size_t size;
    uint32_t *offsets;
    uint8_t *values;
    uint32_t count, capacity;
    bool failed;
} RRFarTextureRecord;

typedef struct RRFarTextureEntry {
    uint32_t family, size, images, count;
    uint64_t key;
    uint32_t *offsets;
    uint8_t *values;
} RRFarTextureEntry;

typedef struct RRFarTextureCache {
    RRFarTextureEntry *entries;
    uint32_t count, capacity;
} RRFarTextureCache;

bool rr95_far_texture_colors_startup(RRSettings *settings);
bool rr95_far_texture_colors_enabled(void);
void rr95_far_texture_colors_cache_in(const char *directory);
const char *rr95_far_texture_colors_cache_path(void);
void rr95_far_texture_colors_forget(void);
void rr95_far_texture_colors_begin_sized(int family, void *data, size_t size);

unsigned rr_far_texture_rebuild(unsigned char *const *levels, int count, int width, int height, bool transparent,
                                const unsigned char *palette, RRFarTextureMode mode);
unsigned rr_far_texture_rebuild_recorded(unsigned char *const *levels, int count, int width, int height,
                                         bool transparent, const unsigned char *palette, RRFarTextureMode mode,
                                         RRFarTextureRecord *record);

uint64_t rr_far_texture_key(const unsigned char *palette, const void *data, size_t size);
void rr_far_texture_record_free(RRFarTextureRecord *record);
const RRFarTextureEntry *rr_far_texture_cache_find(const RRFarTextureCache *cache, uint32_t family, uint32_t size,
                                                   uint64_t key);
bool rr_far_texture_cache_store(RRFarTextureCache *cache, uint32_t family, uint32_t size, uint64_t key,
                                uint32_t images, RRFarTextureRecord *record);
void rr_far_texture_cache_apply(const RRFarTextureEntry *entry, unsigned char *data, size_t size);
bool rr_far_texture_cache_parse(RRFarTextureCache *cache, const unsigned char *bytes, size_t length);
bool rr_far_texture_cache_encode(const RRFarTextureCache *cache, unsigned char **bytes, size_t *length);
void rr_far_texture_cache_clear(RRFarTextureCache *cache);

#endif
