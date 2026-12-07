#include "rider_paint.h"

const uint32_t rr95_paint_neutrals[RR_PAINT_NEUTRALS] = {0xf5f5f5, 0xd2c8be, 0xb4b4b8, 0x78787c, 0x404044, 0x161618};

typedef struct Tone {
    uint32_t rgb;
    int brightness;
} Tone;

enum { ACCENT_NEIGHBOR, ACCENT_COMPLEMENT, ACCENT_NEUTRAL, ACCENT_SHADE, ACCENT_KINDS };

uint32_t rr95_paint_next(uint32_t *seed)
{
    *seed = *seed * 1664525u + 1013904223u;
    return *seed >> 8;
}

static int below(uint32_t *seed, int count)
{
    return (int)(rr95_paint_next(seed) % (uint32_t)count);
}

static float unit(uint32_t *seed)
{
    return (float)(rr95_paint_next(seed) & 0xffff) / 65536.0f;
}

uint32_t rr95_paint_chromatic(uint32_t *seed, float hue)
{
    float value = 0.35f + unit(seed) * 0.55f;
    float saturation = 0.45f + unit(seed) * 0.5f;
    if (saturation * value > 0.78f) saturation = 0.78f / value;
    return rr95_livery_hsv_rgb(hue, saturation, value);
}

static uint32_t neutral(uint32_t *seed)
{
    return rr95_paint_neutrals[below(seed, RR_PAINT_NEUTRALS)];
}

static uint32_t any_color(uint32_t *seed)
{
    if (!below(seed, 4)) return neutral(seed);
    float hue = unit(seed) * 360;
    return rr95_paint_chromatic(seed, hue);
}

static void put(RRLivery *out, int part, Tone tone)
{
    out->parts[part].source = RR_PAINT_COLOR;
    out->parts[part].row = 0;
    out->parts[part].rgb = tone.rgb;
    out->parts[part].brightness = (int8_t)tone.brightness;
}

static int step(uint32_t *seed, int smallest)
{
    int size = smallest + below(seed, 2);
    return below(seed, 2) ? size : -size;
}

static Tone accent(uint32_t *seed, float hue, uint32_t base, int kind)
{
    Tone tone = {base, 0};
    if (kind == ACCENT_NEIGHBOR) {
        int side = step(seed, 1);
        float spread = 15 + unit(seed) * 15;
        tone.rgb = rr95_paint_chromatic(seed, hue + (float)side * spread);
    } else if (kind == ACCENT_COMPLEMENT) {
        float offset = 160 + unit(seed) * 40;
        tone.rgb = rr95_paint_chromatic(seed, hue + offset);
    } else if (kind == ACCENT_NEUTRAL) {
        int pick = below(seed, RR_PAINT_NEUTRALS);
        if (rr95_paint_neutrals[pick] == base) pick = (pick + 1 + below(seed, RR_PAINT_NEUTRALS - 1)) % RR_PAINT_NEUTRALS;
        tone.rgb = rr95_paint_neutrals[pick];
    } else {
        tone.brightness = step(seed, 2);
    }
    return tone;
}

RRPaintStyle rr95_paint_pick(uint32_t *seed, RRLivery *out)
{
    rr95_livery_original(out);
    int roll = below(seed, 100);
    if (roll < 15) {
        for (int part = 0; part < RR_LIVERY_PARTS; ++part) {
            Tone tone;
            tone.rgb = any_color(seed);
            tone.brightness = below(seed, 3) - 1;
            put(out, part, tone);
        }
        out->stripe_off = below(seed, 10) == 0;
        return RR_PAINT_WILD;
    }
    float hue = unit(seed) * 360;
    Tone base = {0, 0};
    base.rgb = below(seed, 10) ? rr95_paint_chromatic(seed, hue) : neutral(seed);
    put(out, RR_LIVERY_SUIT, base);
    if (roll < 35) {
        int helmet = step(seed, 1), bike = below(seed, 3) - 1;
        put(out, RR_LIVERY_HELMET, (Tone){base.rgb, helmet});
        put(out, RR_LIVERY_STRIPE, (Tone){base.rgb, -helmet});
        put(out, RR_LIVERY_BIKE, (Tone){base.rgb, bike});
        out->stripe_off = below(seed, 4) == 0;
        return RR_PAINT_TONAL;
    }
    int first = below(seed, ACCENT_KINDS);
    int second = (first + 1 + below(seed, ACCENT_KINDS - 1)) % ACCENT_KINDS;
    Tone one = accent(seed, hue, base.rgb, first), two = one;
    if (below(seed, 5) < 2) two = accent(seed, hue, base.rgb, second);
    bool swap = below(seed, 3) == 0, bike_accent = below(seed, 2) != 0;
    put(out, RR_LIVERY_HELMET, swap ? two : one);
    put(out, RR_LIVERY_STRIPE, swap ? one : two);
    put(out, RR_LIVERY_BIKE, bike_accent ? one : base);
    return RR_PAINT_ACCENTS;
}
