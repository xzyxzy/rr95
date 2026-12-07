#ifndef RR95_RIDER_LIVERY_H
#define RR95_RIDER_LIVERY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    RR_LIVERY_HELMET, RR_LIVERY_STRIPE, RR_LIVERY_SUIT, RR_LIVERY_BIKE, RR_LIVERY_PARTS
};

enum {
    RR_LIVERY_ROWS = 15,
    RR_LIVERY_OWN_ROW = 255,
    RR_LIVERY_BRIGHTNESS = 3,
    RR_LIVERY_NAME = 24,
    RR_LIVERY_TEXT = 160,
    RR_LIVERY_SWATCHES = 31,
    RR_LIVERY_SHADES = 8,
    RR_LIVERY_SHADE_STEP = 32
};

#define RR_LIVERY_TRUE UINT32_C(0x01000000)

typedef enum RRPaintSource {
    RR_PAINT_CURRENT, RR_PAINT_PC, RR_PAINT_FIXED, RR_PAINT_SATURN, RR_PAINT_COLOR, RR_PAINT_SOURCES
} RRPaintSource;

typedef struct RRPartPaint {
    uint8_t source;
    uint8_t row;
    int8_t brightness;
    uint32_t rgb;
} RRPartPaint;

typedef struct RRLivery {
    RRPartPaint parts[RR_LIVERY_PARTS];
    bool stripe_off;
    bool off;
    char name[RR_LIVERY_NAME];
} RRLivery;

typedef uint8_t RRSkinRows[RR_LIVERY_ROWS][256];

typedef struct RRLiveryContext {
    const RRSkinRows *sets[RR_PAINT_COLOR];
    uint8_t rgb[256][3];
    float lab[256][3];
    float tone[256];
    uint8_t candidates[256];
    int candidate_count;
    bool ready;
} RRLiveryContext;

extern const uint32_t rr95_livery_swatches[RR_LIVERY_SWATCHES];
extern const uint8_t rr95_livery_part_first[RR_LIVERY_PARTS];
extern const uint8_t rr95_livery_part_count[RR_LIVERY_PARTS];

bool rr95_livery_context_init(RRLiveryContext *context, const RRSkinRows *pc, const RRSkinRows *fixed,
                              const RRSkinRows *saturn, const uint8_t palette[1024]);
void rr95_livery_build(const RRLiveryContext *context, const RRLivery *livery, const RRSkinRows *current, int own_row,
                       uint8_t out[256]);
uint8_t rr95_livery_nearest(const RRLiveryContext *context, uint32_t rgb);
uint32_t rr95_livery_shade(const RRLiveryContext *context, uint32_t rgb, float tone);
uint32_t rr95_livery_true_shade(uint32_t rgb, float tone);
/* Hue in degrees from 0 to 360, saturation and value from 0 to 1; a gray reads as hue 0. */
uint32_t rr95_livery_hsv_rgb(float hue, float saturation, float value);
void rr95_livery_rgb_hsv(uint32_t rgb, float *hue, float *saturation, float *value);

/*
 * The exact colors a livery's free-color parts stand for, by unpainted frame index: RR_LIVERY_TRUE | 0xRRGGBB
 * where a Color part paints that index, 0 elsewhere. Each shade is the chosen color scaled by the stock shade's
 * brightness against its part's base, before the palette snap rr95_livery_build makes. False with no such part.
 */
bool rr95_livery_true_colors(const RRLiveryContext *context, const RRLivery *livery, uint32_t out[256]);

void rr95_livery_original(RRLivery *livery);
void rr95_livery_scheme(RRLivery *livery, RRPaintSource source, uint8_t row);
void rr95_livery_random(RRLivery *livery, uint32_t *seed);
bool rr95_livery_is_original(const RRLivery *livery);
bool rr95_livery_in_use(const RRLivery *livery);
bool rr95_livery_same(const RRLivery *a, const RRLivery *b);

size_t rr95_livery_format(const RRLivery *livery, bool with_name, char *out, size_t capacity);
bool rr95_livery_parse(const char *text, RRLivery *out);
void rr95_livery_clean_name(char *name);

bool rr95_livery_read_file(const char *path, RRLivery *out);
bool rr95_livery_write_file(const char *path, const RRLivery *livery);

#endif
