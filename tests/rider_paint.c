#include "../src/features/rider_paint.h"

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static bool neutral(uint32_t rgb)
{
    for (int i = 0; i < RR_PAINT_NEUTRALS; ++i)
        if (rr95_paint_neutrals[i] == rgb) return true;
    return false;
}

static bool in_range(uint32_t rgb)
{
    if (neutral(rgb)) return true;
    float hue, saturation, value;
    rr95_livery_rgb_hsv(rgb, &hue, &saturation, &value);
    return saturation >= 0.40f && saturation <= 0.96f && value >= 0.33f && value <= 0.91f &&
           saturation * value <= 0.80f;
}

static int kinds(const RRLivery *livery)
{
    int count = 0;
    for (int part = 0; part < RR_LIVERY_PARTS; ++part) {
        bool repeat = false;
        for (int other = 0; other < part; ++other)
            repeat |= livery->parts[other].rgb == livery->parts[part].rgb &&
                      livery->parts[other].brightness == livery->parts[part].brightness;
        count += !repeat;
    }
    return count;
}

static void test_shape(void)
{
    uint32_t seed = 12345;
    int styles[RR_PAINT_STYLES] = {0}, outside = 0, bad_tonal = 0, flat_accents = 0;
    for (int i = 0; i < 20000; ++i) {
        RRLivery livery;
        RRPaintStyle style = rr95_paint_pick(&seed, &livery);
        CHECK((unsigned)style < RR_PAINT_STYLES);
        if ((unsigned)style >= RR_PAINT_STYLES) continue;
        ++styles[style];
        CHECK(!livery.off);
        for (int part = 0; part < RR_LIVERY_PARTS; ++part) {
            CHECK(livery.parts[part].source == RR_PAINT_COLOR);
            CHECK(livery.parts[part].brightness >= -RR_LIVERY_BRIGHTNESS && livery.parts[part].brightness <= RR_LIVERY_BRIGHTNESS);
            outside += !in_range(livery.parts[part].rgb);
        }
        if (style == RR_PAINT_TONAL) {
            for (int part = 1; part < RR_LIVERY_PARTS; ++part)
                bad_tonal += livery.parts[part].rgb != livery.parts[0].rgb;
        } else if (style == RR_PAINT_ACCENTS) {
            flat_accents += kinds(&livery) < 2;
        }
    }
    CHECK(outside == 0);
    CHECK(bad_tonal == 0);
    CHECK(flat_accents == 0);
    CHECK(styles[RR_PAINT_TONAL] > 3600 && styles[RR_PAINT_TONAL] < 4400);
    CHECK(styles[RR_PAINT_ACCENTS] > 12400 && styles[RR_PAINT_ACCENTS] < 13600);
    CHECK(styles[RR_PAINT_WILD] > 2600 && styles[RR_PAINT_WILD] < 3400);
    printf("styles: %d one color, %d accents, %d random of 20000\n", styles[RR_PAINT_TONAL], styles[RR_PAINT_ACCENTS],
           styles[RR_PAINT_WILD]);
}

static void test_repeatable_and_varied(void)
{
    static RRLivery first[236], second[236];
    uint32_t a = 777, b = 777, c = 778;
    for (int i = 0; i < 236; ++i) {
        rr95_paint_pick(&a, &first[i]);
        rr95_paint_pick(&b, &second[i]);
    }
    CHECK(!memcmp(first, second, sizeof first));
    int same = 0;
    for (int i = 0; i < 236; ++i)
        for (int j = 0; j < i; ++j) same += rr95_livery_same(&first[i], &first[j]);
    CHECK(same == 0);
    RRLivery other;
    rr95_paint_pick(&c, &other);
    CHECK(!rr95_livery_same(&other, &first[0]));
}

int main(void)
{
    test_shape();
    test_repeatable_and_varied();
    if (failures) fprintf(stderr, "%d rider paint checks failed\n", failures);
    return failures != 0;
}
