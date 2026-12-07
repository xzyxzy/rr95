#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#define RR_TRACK_RECORDS
#define RR_RENDERREC_TILES_ONLY
#include "texture_span_bounds.h"
#include "TRACKREC.H"
#include "TILENODE.H"
#include "TILEGEOM.H"
#include "TILEFORK.H"
#include "fixed_math.h"
#include "render_coordinates.h"
#include "CAMERAFRAME.H"
#include "bike_shadows_bridge.h"
#include "distance_haze_bridge.h"
#include "../src/renderer/twin_target.h"

#define REQUIRE(condition) do { \
    if (!(condition)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); exit(1); } \
} while (0)

int RefMulHigh(int, int);
int RefMulShift8(int, int);
int RefFixedMul(int, int);
int RefDivShift8(int, int);
int RefFixedDiv(int, int);
void RefFillBuffer(int, BYTE, BYTE *);
int CheckSpanAbi(TextureSpanFn, int, DWORD, DWORD, DWORD, DWORD);
int CheckForkAbi(struct RingSegment *, DWORD);

#define DECLARE_REFERENCES(pitch) \
    void __fastcall RefOpaque##pitch(int, DWORD, DWORD, DWORD, DWORD); \
    void __fastcall RefTransparent##pitch(int, DWORD, DWORD, DWORD, DWORD);
DECLARE_REFERENCES(1)
DECLARE_REFERENCES(2)
DECLARE_REFERENCES(4)
DECLARE_REFERENCES(8)
DECLARE_REFERENCES(16)
DECLARE_REFERENCES(32)
DECLARE_REFERENCES(64)
DECLARE_REFERENCES(128)
DECLARE_REFERENCES(256)

#define SPAN_TABLE(prefix) {prefix##1, prefix##2, prefix##4, prefix##8, prefix##16, \
                            prefix##32, prefix##64, prefix##128, prefix##256}
static TextureSpanFn reference_spans[2][9] = {SPAN_TABLE(RefOpaque), SPAN_TABLE(RefTransparent)};
static TextureSpanFn production_spans[2][9] = {
    SPAN_TABLE(BlitOpaqueTextureSpanPitch), SPAN_TABLE(BlitTransparentTextureSpanPitch)
};

BYTE *g_pTextureLineSource;
BYTE g_abFloorLog2[257];
BYTE *g_pTexelSpanDest;
TextureVertex g_aTextureQuadVertices[4];
#include "race_texture_rows.h"
TextureSpanFn g_pfnTextureSpan;
DWORD g_dwRenderLeftBound, g_dwRenderTop, g_dwRenderWidth, g_dwRenderBottom;
int g_dwRenderPitch;
BYTE *g_pFrameBuffer;
int g_nViewWidth;
int g_anRenderCameraSnapshot[10];
extern int g_anPerspectiveScale[0x1100];

static uint32_t random_state = UINT32_C(0x27182818);
static uint32_t random_word(void)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state;
}

static void check_arithmetic_pair(int32_t a, int32_t b)
{
    unsigned shift;
    REQUIRE(MulHigh(a, b) == RefMulHigh(a, b));
    REQUIRE(MulShift8(a, b) == RefMulShift8(a, b));
    REQUIRE(FixedMul(a, b) == RefFixedMul(a, b));
    if (!b) return;
    for (shift = 8; shift <= 16; shift += 8) {
        int64_t q = ((int64_t)a * (INT64_C(1) << shift)) / b;
        if (q >= INT32_MIN && q <= INT32_MAX) {
            if (shift == 8) REQUIRE(DivShift8(a, b) == RefDivShift8(a, b));
            else REQUIRE(FixedDiv(a, b) == RefFixedDiv(a, b));
        }
    }
}

static void arithmetic_tests(void)
{
    static const int32_t edges[] = {INT32_MIN, INT32_MIN + 1, -65537, -65536, -257, -256,
                                   -1, 0, 1, 255, 256, 65535, 65536, INT32_MAX - 1, INT32_MAX};
    unsigned i, j;
    for (i = 0; i < sizeof(edges) / sizeof(edges[0]); ++i) {
        for (j = 0; j < sizeof(edges) / sizeof(edges[0]); ++j) check_arithmetic_pair(edges[i], edges[j]);
    }
    for (i = 0; i < 100000; ++i) check_arithmetic_pair((int32_t)random_word(), (int32_t)random_word());
}

static DWORD fault_status(const char *operation)
{
    char executable[MAX_PATH], command[MAX_PATH + 80];
    STARTUPINFOA startup;
    PROCESS_INFORMATION process;
    DWORD result;
    REQUIRE(GetModuleFileNameA(NULL, executable, sizeof(executable)) > 0);
    REQUIRE(snprintf(command, sizeof(command), "\"%s\" --fault %s", executable, operation) > 0);
    memset(&startup, 0, sizeof(startup));
    startup.cb = sizeof(startup);
    REQUIRE(CreateProcessA(NULL, command, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &startup, &process));
    if (WaitForSingleObject(process.hProcess, 10000) != WAIT_OBJECT_0) {
        TerminateProcess(process.hProcess, 1);
        REQUIRE(0 && "fault child timed out");
    }
    REQUIRE(GetExitCodeProcess(process.hProcess, &result));
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return result;
}

static void fault_tests(void)
{
    static const char *cases[] = {"div8-zero", "div16-zero", "div8-overflow", "div16-overflow"};
    unsigned i;
    for (i = 0; i < 4; ++i) {
        char name[64];
        DWORD original, replacement;
        snprintf(name, sizeof(name), "reference-%s", cases[i]);
        original = fault_status(name);
        snprintf(name, sizeof(name), "production-%s", cases[i]);
        replacement = fault_status(name);
        REQUIRE(original == EXCEPTION_INT_DIVIDE_BY_ZERO || original == EXCEPTION_INT_OVERFLOW);
        REQUIRE(replacement == original);
    }
}

static int run_fault(const char *name)
{
    bool reference = strncmp(name, "reference-", 10) == 0;
    const char *operation = name + (reference ? 10 : 11);
    volatile int result;
    if (strcmp(operation, "div8-zero") == 0) {
        result = reference ? RefDivShift8(1, 0) : DivShift8(1, 0);
    } else if (strcmp(operation, "div16-zero") == 0) {
        result = reference ? RefFixedDiv(1, 0) : FixedDiv(1, 0);
    } else if (strcmp(operation, "div8-overflow") == 0) {
        result = reference ? RefDivShift8(INT32_MIN, -1) : DivShift8(INT32_MIN, -1);
    } else if (strcmp(operation, "div16-overflow") == 0) {
        result = reference ? RefFixedDiv(INT32_MAX, 1) : FixedDiv(INT32_MAX, 1);
    } else {
        return 2;
    }
    (void)result;
    return 3; /* A returning IDIV is a test failure. */
}

static BYTE texture[65536];
static BYTE original_alias[65536 + 512], replacement_alias[65536 + 512];

static void span_case(unsigned transparent, unsigned pitch, int count, unsigned alignment,
                      DWORD u, DWORD v, DWORD du, DWORD dv)
{
    BYTE original[512], replacement[512];
    BYTE *destination;
    memset(original, 0xa5, sizeof(original));
    memcpy(replacement, original, sizeof(original));
    g_pTextureLineSource = texture;
    g_pTexelSpanDest = original + 16 + alignment;
    destination = g_pTexelSpanDest;
    REQUIRE(CheckSpanAbi(reference_spans[transparent][pitch], count, v, u, du, dv) == 0);
    REQUIRE(g_pTexelSpanDest == destination && g_pTextureLineSource == texture);
    g_pTexelSpanDest = replacement + 16 + alignment;
    destination = g_pTexelSpanDest;
    REQUIRE(CheckSpanAbi(production_spans[transparent][pitch], count, v, u, du, dv) == 0);
    REQUIRE(g_pTexelSpanDest == destination && g_pTextureLineSource == texture);
    REQUIRE(memcmp(original, replacement, sizeof(original)) == 0);
}

static void span_tests(void)
{
    static const int counts[] = {INT32_MIN, -7, -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 15, 16, 17, 255};
    unsigned pattern, transparent, pitch, alignment, mode, i;
    for (pattern = 0; pattern < 3; ++pattern) {
        for (i = 0; i < sizeof(texture); ++i) {
            texture[i] = pattern == 0 ? 0 : pattern == 1 ? (BYTE)(1 + i % 255) : (BYTE)random_word();
        }
        for (transparent = 0; transparent < 2; ++transparent) {
            for (pitch = 0; pitch < 9; ++pitch) {
                for (alignment = 0; alignment < 4; ++alignment) {
                    for (mode = 0; mode < 2; ++mode) {
                        for (i = 0; i < sizeof(counts) / sizeof(counts[0]); ++i) {
                            span_case(transparent, pitch, counts[i], alignment, random_word(), random_word(),
                                      random_word(), mode ? random_word() | 1 : 0);
                        }
                    }
                }
                for (i = 0; i < 128; ++i) {
                    span_case(transparent, pitch, (int)(random_word() % 256), random_word() & 3,
                              random_word(), random_word(), random_word(), (i & 1) ? random_word() | 1 : 0);
                }
            }
        }
    }
    for (transparent = 0; transparent < 2; ++transparent) {
        for (pitch = 0; pitch < 9; ++pitch) {
            for (mode = 0; mode < 2; ++mode) {
                int distance;
                for (distance = -3; distance <= 8; ++distance) {
                    for (i = 0; i < sizeof(original_alias); ++i) original_alias[i] = (BYTE)(i % 13 ? i : 0);
                    memcpy(replacement_alias, original_alias, sizeof(original_alias));
                    g_pTextureLineSource = original_alias;
                    g_pTexelSpanDest = original_alias + 128 + distance;
                    reference_spans[transparent][pitch](17, 0, 128U << 16, 1U << 16, mode);
                    g_pTextureLineSource = replacement_alias;
                    g_pTexelSpanDest = replacement_alias + 128 + distance;
                    production_spans[transparent][pitch](17, 0, 128U << 16, 1U << 16, mode);
                    REQUIRE(memcmp(original_alias, replacement_alias, sizeof(original_alias)) == 0);
                }
            }
        }
    }
}

static void shade_case(unsigned pitch, int count, unsigned alignment, DWORD u, DWORD v, DWORD du, DWORD dv,
                       const BYTE *lut)
{
    BYTE under[512], marks[512], expected[512], shaded[512], opaque[512], stock[512];
    unsigned i;
    for (i = 0; i < sizeof(under); ++i) under[i] = (BYTE)random_word();
    memset(marks, 0, sizeof(marks));
    g_pTextureLineSource = texture;
    g_pTexelSpanDest = marks + 16 + alignment;
    reference_spans[1][pitch](count, v, u, du, dv);
    for (i = 0; i < sizeof(under); ++i) expected[i] = marks[i] ? lut[under[i]] : under[i];
    memcpy(shaded, under, sizeof(under));
    memcpy(opaque, under, sizeof(under));
    memcpy(stock, under, sizeof(under));
    rr95_bike_shadow_lut = lut;
    g_pTexelSpanDest = shaded + 16 + alignment;
    REQUIRE(CheckSpanAbi(production_spans[1][pitch], count, v, u, du, dv) == 0);
    g_pTexelSpanDest = opaque + 16 + alignment;
    production_spans[0][pitch](count, v, u, du, dv);
    rr95_bike_shadow_lut = NULL;
    REQUIRE(memcmp(shaded, expected, sizeof(shaded)) == 0);
    g_pTexelSpanDest = stock + 16 + alignment;
    reference_spans[0][pitch](count, v, u, du, dv);
    REQUIRE(memcmp(opaque, stock, sizeof(opaque)) == 0);
}

static void shade_tests(void)
{
    static const int counts[] = {INT32_MIN, -1, 0, 1, 3, 4, 5, 17, 255};
    BYTE lut[256];
    unsigned i, pitch, mode, alignment;
    for (i = 0; i < 256; ++i) lut[i] = (BYTE)(i * 37 + 11);
    for (i = 0; i < sizeof(texture); ++i) texture[i] = random_word() & 1 ? 0x56 : 0;
    for (pitch = 0; pitch < 9; ++pitch) {
        for (mode = 0; mode < 2; ++mode) {
            for (alignment = 0; alignment < 4; ++alignment) {
                for (i = 0; i < sizeof(counts) / sizeof(counts[0]); ++i) {
                    shade_case(pitch, counts[i], alignment, random_word(), random_word(), random_word(),
                               mode ? random_word() | 1 : 0, lut);
                }
            }
        }
    }
    REQUIRE(rr95_bike_shadow_lut == NULL);
}

static RRHazeRecord haze_test_record;
static unsigned char haze_step[512], haze_written[512], haze_low[512], haze_fraction[512];

static void haze_record_reset(BYTE *frame, long row_pitch, long width)
{
    unsigned i;
    for (i = 0; i < sizeof(haze_step); ++i) {
        haze_step[i] = (unsigned char)(i % 3 ? 2 : 0);
        haze_written[i] = 0x5a;
        haze_low[i] = 0xc3;
        haze_fraction[i] = 0x3c;
    }
    haze_test_record.low = haze_low;
    haze_test_record.fraction = haze_fraction;
    rr95_haze_ramp.low = (unsigned char)(1 + random_word() % 22);
    rr95_haze_ramp.at = (float)(random_word() % 600) - 200.0f;
    rr95_haze_ramp.dx = ((float)(random_word() % 2001) - 1000.0f) / 64.0f;
    rr95_haze_ramp.dy = ((float)(random_word() % 2001) - 1000.0f) / 16.0f;
    haze_test_record.frame = frame;
    haze_test_record.pitch = row_pitch;
    haze_test_record.width = width;
    haze_test_record.rows = (long)(sizeof(haze_step) / (size_t)width);
    /* The fixture starts with live haze marks on every row. */
    haze_test_record.top = 0;
    haze_test_record.bottom = haze_test_record.rows;
    haze_test_record.step = haze_step;
    haze_test_record.written = haze_written;
}

static long haze_expected_cell(const BYTE *at, long count, long *room)
{
    long offset = (long)(at - haze_test_record.frame), y, x;
    *room = 0;
    if (offset < 0 || count <= 0) return -1;
    y = offset / haze_test_record.pitch;
    x = offset % haze_test_record.pitch;
    if (y >= haze_test_record.rows || x >= haze_test_record.width) return -1;
    *room = haze_test_record.width - x < count ? haze_test_record.width - x : count;
    return y * haze_test_record.width + x;
}

static unsigned char haze_expected_fraction(float at)
{
    return at <= 0 ? 0 : at >= 255 ? 255 : (unsigned char)(at + 0.5f);
}

static float haze_expected_start(long cell)
{
    return rr95_haze_ramp.at + rr95_haze_ramp.dx * (float)(cell % haze_test_record.width) +
           rr95_haze_ramp.dy * (float)(cell / haze_test_record.width);
}

static void haze_record_case(unsigned transparent, unsigned pitch, int count, unsigned alignment, long row_pitch,
                             long width, unsigned char mark, DWORD u, DWORD v, DWORD du, DWORD dv)
{
    unsigned char low[512], fraction[512];
    float at = 0;
    BYTE under[512], marks[512], drawn[512], stock[512];
    unsigned char step[512], written[512];
    long room, cell, i, n = count < 0 ? 1 : count;
    for (i = 0; i < (long)sizeof(under); ++i) under[i] = (BYTE)random_word();
    memset(marks, 0, sizeof(marks));
    g_pTextureLineSource = texture;
    g_pTexelSpanDest = marks + 16 + alignment;
    reference_spans[transparent][pitch](count, v, u, du, dv);
    memcpy(drawn, under, sizeof(under));
    memcpy(stock, under, sizeof(under));
    haze_record_reset(drawn + 8, row_pitch, width);
    memcpy(step, haze_step, sizeof(step));
    memcpy(written, haze_written, sizeof(written));
    memcpy(low, haze_low, sizeof(low));
    memcpy(fraction, haze_fraction, sizeof(fraction));
    cell = haze_expected_cell(drawn + 16 + alignment, n, &room);
    if (room > 0) at = haze_expected_start(cell);
    for (i = 0; i < room; ++i, at += rr95_haze_ramp.dx) {
        BYTE pixel = marks[16 + alignment + i];
        if (transparent && !pixel) continue;
        step[cell + i] = (unsigned char)(pixel && pixel != RR95_HAZE_SKY_INDEX ? mark : 0);
        if (!mark) continue;
        written[cell + i] = pixel;
        low[cell + i] = rr95_haze_ramp.low;
        fraction[cell + i] = haze_expected_fraction(at);
    }
    rr95_haze_record = &haze_test_record;
    rr95_haze_mark = mark;
    g_pTexelSpanDest = drawn + 16 + alignment;
    REQUIRE(CheckSpanAbi(production_spans[transparent][pitch], count, v, u, du, dv) == 0);
    rr95_haze_record = NULL;
    rr95_haze_mark = 0;
    g_pTexelSpanDest = stock + 16 + alignment;
    reference_spans[transparent][pitch](count, v, u, du, dv);
    REQUIRE(memcmp(drawn, stock, sizeof(drawn)) == 0);
    REQUIRE(memcmp(haze_step, step, sizeof(step)) == 0);
    REQUIRE(memcmp(haze_written, written, sizeof(written)) == 0);
    REQUIRE(memcmp(haze_low, low, sizeof(low)) == 0);
    REQUIRE(memcmp(haze_fraction, fraction, sizeof(fraction)) == 0);
    REQUIRE(haze_test_record.top == 0 && haze_test_record.bottom == haze_test_record.rows);
}

static void haze_lut_case(unsigned transparent, unsigned pitch, int count, unsigned alignment, const BYTE *lut,
                          DWORD u, DWORD v, DWORD du, DWORD dv)
{
    BYTE under[512], marks[512], expected[512], hazed[512];
    unsigned i;
    for (i = 0; i < sizeof(under); ++i) under[i] = (BYTE)random_word();
    memset(marks, 0, sizeof(marks));
    g_pTextureLineSource = texture;
    g_pTexelSpanDest = marks + 16 + alignment;
    reference_spans[transparent][pitch](count, v, u, du, dv);
    for (i = 0; i < sizeof(under); ++i) expected[i] = marks[i] ? lut[marks[i]] : under[i];
    memcpy(hazed, under, sizeof(under));
    rr95_haze_lut = lut;
    g_pTexelSpanDest = hazed + 16 + alignment;
    REQUIRE(CheckSpanAbi(production_spans[transparent][pitch], count, v, u, du, dv) == 0);
    rr95_haze_lut = NULL;
    REQUIRE(memcmp(hazed, expected, sizeof(hazed)) == 0);
}

static void haze_shadow_case(unsigned pitch, int count, unsigned alignment, const BYTE *shadow, DWORD u, DWORD v,
                             DWORD du, DWORD dv)
{
    BYTE under[512], marks[512], drawn[512];
    unsigned char step[512], written[512];
    long room, cell, i, n = count < 0 ? 1 : count;
    for (i = 0; i < (long)sizeof(under); ++i) under[i] = (BYTE)random_word();
    memset(marks, 0, sizeof(marks));
    g_pTextureLineSource = texture;
    g_pTexelSpanDest = marks + 16 + alignment;
    reference_spans[1][pitch](count, v, u, du, dv);
    memcpy(drawn, under, sizeof(under));
    haze_record_reset(drawn, 64, 48);
    memcpy(step, haze_step, sizeof(step));
    memcpy(written, haze_written, sizeof(written));
    cell = haze_expected_cell(drawn + 16 + alignment, n, &room);
    for (i = 0; i < room; ++i)
        if (marks[16 + alignment + i] && step[cell + i]) written[cell + i] = shadow[under[16 + alignment + i]];
    rr95_haze_record = &haze_test_record;
    rr95_bike_shadow_lut = shadow;
    g_pTexelSpanDest = drawn + 16 + alignment;
    production_spans[1][pitch](count, v, u, du, dv);
    rr95_bike_shadow_lut = NULL;
    rr95_haze_record = NULL;
    for (i = 0; i < (long)sizeof(under); ++i) REQUIRE(drawn[i] == (marks[i] ? shadow[under[i]] : under[i]));
    REQUIRE(memcmp(haze_step, step, sizeof(step)) == 0);
    REQUIRE(memcmp(haze_written, written, sizeof(written)) == 0);
}

static void haze_tests(void)
{
    static const int counts[] = {INT32_MIN, -1, 0, 1, 3, 4, 5, 17, 255};
    static const long row_pitches[] = {7, 64, 640, 300}, widths[] = {5, 64, 512, 1};
    BYTE lut[256], shadow[256], original[512], replacement[512];
    unsigned i, j, pitch, transparent, mode, alignment, count;
    for (i = 0; i < 256; ++i) {
        lut[i] = (BYTE)(i == 0 ? 0 : (i * 7 + 29) | 1);
        shadow[i] = (BYTE)(i * 37 + 11);
    }
    for (transparent = 0; transparent < 2; ++transparent) {
        for (i = 0; i < sizeof(texture); ++i)
            texture[i] = (BYTE)(transparent ? (random_word() & 1 ? 1 + random_word() % 255 : 0) : 1 + random_word() % 255);
        for (i = 0; i < 64; ++i) texture[random_word() % sizeof(texture)] = RR95_HAZE_SKY_INDEX;
        for (pitch = 0; pitch < 9; ++pitch) {
            for (mode = 0; mode < 2; ++mode) {
                for (alignment = 0; alignment < 4; ++alignment) {
                    for (i = 0; i < sizeof(counts) / sizeof(counts[0]); ++i) {
                        DWORD dv = mode ? random_word() | 1 : 0;
                        unsigned shape = (i + alignment) % 4;
                        haze_lut_case(transparent, pitch, counts[i], alignment, lut, random_word(), random_word(),
                                      random_word(), dv);
                        haze_record_case(transparent, pitch, counts[i], alignment, row_pitches[shape], widths[shape],
                                         (unsigned char)(i % 3), random_word(), random_word(), random_word(), dv);
                    }
                }
            }
        }
    }
    for (i = 0; i < sizeof(texture); ++i) texture[i] = random_word() & 1 ? 0x56 : 0;
    for (pitch = 0; pitch < 9; ++pitch)
        for (mode = 0; mode < 2; ++mode)
            for (alignment = 0; alignment < 4; ++alignment)
                for (i = 0; i < sizeof(counts) / sizeof(counts[0]); ++i)
                    haze_shadow_case(pitch, counts[i], alignment, shadow, random_word(), random_word(), random_word(),
                                     mode ? random_word() | 1 : 0);
    for (count = 0; count < 70; ++count) {
        for (alignment = 0; alignment < 4; ++alignment) {
            for (j = 0; j < 3; ++j) {
                BYTE color = (BYTE)(j == 2 ? RR95_HAZE_SKY_INDEX : random_word());
                unsigned char step[512], written[512], low[512], fraction[512];
                long room, cell, k;
                float at;
                memset(original, 0xa5, sizeof(original));
                memcpy(replacement, original, sizeof(original));
                memset(original + 16 + alignment, color, count);
                haze_record_reset(replacement + 8, 64, 40);
                memcpy(step, haze_step, sizeof(step));
                memcpy(written, haze_written, sizeof(written));
                memcpy(low, haze_low, sizeof(low));
                memcpy(fraction, haze_fraction, sizeof(fraction));
                cell = haze_expected_cell(replacement + 16 + alignment, (long)count, &room);
                if (cell >= 0) {
                    BYTE mark = color && color != RR95_HAZE_SKY_INDEX ? (BYTE)j : 0;
                    memset(step + cell, mark, (size_t)room);
                    if (mark) {
                        memset(written + cell, color, (size_t)room);
                        at = haze_expected_start(cell);
                        for (k = 0; k < room; ++k, at += rr95_haze_ramp.dx) {
                            low[cell + k] = rr95_haze_ramp.low;
                            fraction[cell + k] = haze_expected_fraction(at);
                        }
                    }
                }
                rr95_haze_record = &haze_test_record;
                rr95_haze_mark = (unsigned char)j;
                FillBuffer((int)count, color, replacement + 16 + alignment);
                rr95_haze_record = NULL;
                rr95_haze_mark = 0;
                REQUIRE(memcmp(original, replacement, sizeof(original)) == 0);
                REQUIRE(memcmp(haze_step, step, sizeof(step)) == 0);
                REQUIRE(memcmp(haze_written, written, sizeof(written)) == 0);
                REQUIRE(memcmp(haze_low, low, sizeof(low)) == 0);
                REQUIRE(memcmp(haze_fraction, fraction, sizeof(fraction)) == 0);
                memset(original, 0xa5, sizeof(original));
                memcpy(replacement, original, sizeof(original));
                for (i = 0; i < count; ++i) original[16 + alignment + i] = lut[color];
                rr95_haze_lut = lut;
                FillBuffer((int)count, color, replacement + 16 + alignment);
                rr95_haze_lut = NULL;
                REQUIRE(memcmp(original, replacement, sizeof(original)) == 0);
            }
        }
    }
    REQUIRE(rr95_haze_lut == NULL && rr95_haze_record == NULL && rr95_haze_mark == 0);
}

static uint32_t twin_lut[256];

static void twin_target(BYTE *pixels, size_t bytes, int pitch, uint32_t *twin, uint8_t quad_tag)
{
    rr_twin_target.side = NULL;
    rr_twin_target.base = pixels;
    rr_twin_target.bytes = bytes;
    rr_twin_target.pitch = pitch;
    rr_twin_target.twin = twin;
    rr_twin_target.lut = twin_lut;
    rr_twin_target.quad_tag = quad_tag;
}

/* A span drawn with a twin target writes the same bytes as without one, and the twin gets the
 * reference color and tag of exactly the pixels it wrote; a 3DO shadow span blends what the twin
 * held by the 3DO rule instead and, under the frame check, records the index under it. */
static void twin_span_case(unsigned transparent, unsigned pitch, int count, unsigned alignment, DWORD u, DWORD v,
                           DWORD du, DWORD dv, const BYTE *shade, uint8_t quad_tag)
{
    BYTE plain[512], twinned[512], marks[512], before[512];
    uint32_t twin[512], side[512];
    unsigned i;
    uint32_t tag = shade ? RR_TWIN_TAG_SHADE : quad_tag ? quad_tag : transparent ? RR_TWIN_TAG_SPRITE
                                                                                   : RR_TWIN_TAG_SCENERY;
    for (i = 0; i < sizeof(plain); ++i) plain[i] = (BYTE)random_word();
    memcpy(twinned, plain, sizeof(plain));
    memcpy(before, plain, sizeof(plain));
    for (i = 0; i < 512; ++i) twin[i] = UINT32_C(0xee000000) | (i * 0x10307u & 0xffffffu);
    for (i = 0; i < 512; ++i) side[i] = UINT32_C(0xabcdef01);
    memset(marks, 0, sizeof(marks));
    g_pTextureLineSource = texture;
    g_pTexelSpanDest = marks + 16 + alignment;
    reference_spans[transparent][pitch](count, v, u, du, dv);
    if (!transparent) memset(marks + 16 + alignment, 1, count < 0 ? 1 : (size_t)count);
    rr95_bike_shadow_lut = shade;
    g_pTexelSpanDest = plain + 16 + alignment;
    production_spans[transparent][pitch](count, v, u, du, dv);
    twin_target(twinned, sizeof(twinned), 512, twin, quad_tag);
    if (shade) rr_twin_target.side = side;
    g_pTexelSpanDest = twinned + 16 + alignment;
    REQUIRE(CheckSpanAbi(production_spans[transparent][pitch], count, v, u, du, dv) == 0);
    memset(&rr_twin_target, 0, sizeof(rr_twin_target));
    rr95_bike_shadow_lut = NULL;
    REQUIRE(memcmp(plain, twinned, sizeof(plain)) == 0);
    for (i = 0; i < 512; ++i) {
        uint32_t old = UINT32_C(0xee000000) | (i * 0x10307u & 0xffffffu);
        if (marks[i] && shade) {
            REQUIRE(twin[i] == (rr_twin_shade(old) | tag << 24));
            REQUIRE(side[i] == RR_TWIN_SIDE(before[i], twinned[i], 1));
        } else if (marks[i]) {
            REQUIRE(twin[i] == (twin_lut[twinned[i]] | tag << 24));
        } else {
            REQUIRE(twin[i] == old && side[i] == UINT32_C(0xabcdef01));
        }
    }
}

/* Two 3DO shadows over the same pixels darken the twin twice, as the 3DO does, and a shadow span that
 * leaves the target blends the pixels inside it and leaves the twin alone outside it. */
static void twin_shade_overlap_tests(void)
{
    BYTE lut[256], rows[160], before[160], once[160];
    uint32_t twin[160], side[160];
    unsigned i;
    for (i = 0; i < 256; ++i) lut[i] = (BYTE)(i * 53 + 7);
    for (i = 0; i < sizeof(texture); ++i) texture[i] = 1;
    for (i = 0; i < sizeof(rows); ++i) before[i] = rows[i] = (BYTE)random_word();
    for (i = 0; i < sizeof(rows); ++i) {
        twin[i] = twin_lut[rows[i]] | (uint32_t)RR_TWIN_TAG_ROAD << 24;
        side[i] = 0;
    }
    twin_target(rows, 120, 40, twin, RR_TWIN_TAG_SHADOW);
    rr_twin_target.side = side;
    rr95_bike_shadow_lut = lut;
    g_pTextureLineSource = texture;
    g_pTexelSpanDest = rows + 10;
    BlitTransparentTextureSpanPitch1(20, 0, 0, 1U << 16, 0);
    memcpy(once, rows, sizeof(rows));
    g_pTexelSpanDest = rows + 20;
    BlitTransparentTextureSpanPitch16(20, 0, 0, 1U << 16, 0);
    g_pTexelSpanDest = rows + 110;
    BlitTransparentTextureSpanPitch1(25, 0, 0, 1U << 16, 0);
    rr95_bike_shadow_lut = NULL;
    memset(&rr_twin_target, 0, sizeof(rr_twin_target));
    for (i = 0; i < sizeof(rows); ++i) {
        uint32_t color = twin_lut[before[i]];
        unsigned depth = (i >= 10 && i < 30) + (i >= 20 && i < 40) + (i >= 110 && i < 135);
        BYTE index = before[i];
        for (unsigned d = 0; d < depth; ++d) index = lut[index];
        REQUIRE(rows[i] == index);
        if (i >= 120) {
            REQUIRE(twin[i] == (twin_lut[before[i]] | (uint32_t)RR_TWIN_TAG_ROAD << 24) && side[i] == 0);
            continue;
        }
        for (unsigned d = 0; d < depth; ++d) color = rr_twin_shade(color);
        if (!depth) {
            REQUIRE(twin[i] == (color | (uint32_t)RR_TWIN_TAG_ROAD << 24) && side[i] == 0);
        } else {
            REQUIRE(twin[i] == (color | (uint32_t)RR_TWIN_TAG_SHADE << 24));
            REQUIRE(side[i] == RR_TWIN_SIDE(before[i], index, depth));
        }
    }
    REQUIRE(once[25] == lut[before[25]] && rows[25] == lut[lut[before[25]]]);
}

static void twin_tests(void)
{
    static const int counts[] = {INT32_MIN, -1, 0, 1, 3, 4, 5, 17, 255};
    BYTE lut[256], rows[160], before[160];
    uint32_t twin[160];
    unsigned i, transparent, pitch, alignment, mode, tag;
    for (i = 0; i < 256; ++i) {
        twin_lut[i] = random_word() & UINT32_C(0xffffff);
        lut[i] = (BYTE)(i * 53 + 7);
    }
    for (i = 0; i < sizeof(texture); ++i) texture[i] = random_word() & 3 ? (BYTE)random_word() : 0;
    for (transparent = 0; transparent < 2; ++transparent)
        for (pitch = 0; pitch < 9; ++pitch)
            for (alignment = 0; alignment < 4; ++alignment)
                for (mode = 0; mode < 2; ++mode)
                    for (tag = 0; tag < 2; ++tag)
                        for (i = 0; i < sizeof(counts) / sizeof(counts[0]); ++i)
                            twin_span_case(transparent, pitch, counts[i], alignment, random_word(), random_word(),
                                           random_word(), mode ? random_word() | 1 : 0, NULL,
                                           tag ? RR_TWIN_TAG_RIDER : 0);
    for (pitch = 0; pitch < 9; ++pitch)
        for (i = 0; i < sizeof(counts) / sizeof(counts[0]); ++i)
            twin_span_case(1, pitch, counts[i], i & 3, random_word(), random_word(), random_word(),
                           (i & 1) ? random_word() | 1 : 0, lut, RR_TWIN_TAG_SHADOW);
    twin_shade_overlap_tests();
    for (i = 0; i < sizeof(texture); ++i) texture[i] = random_word() & 3 ? (BYTE)random_word() : 0;

    /* Spans that cross a row stay on the fast path; one that leaves the target is matched pixel by pixel
     * inside it and leaves the twin alone outside it. */
    for (i = 0; i < sizeof(rows); ++i) before[i] = rows[i] = (BYTE)random_word();
    for (i = 0; i < sizeof(rows); ++i) twin[i] = twin_lut[rows[i]] | (uint32_t)RR_TWIN_TAG_SKY << 24;
    twin_target(rows, 120, 40, twin, 0);
    g_pTextureLineSource = texture;
    g_pTexelSpanDest = rows + 30;
    BlitOpaqueTextureSpanPitch1(25, 0, 0, 1U << 16, 0);
    g_pTexelSpanDest = rows + 110;
    BlitOpaqueTextureSpanPitch1(25, 0, 0, 1U << 16, 0);
    memset(&rr_twin_target, 0, sizeof(rr_twin_target));
    for (i = 0; i < 120; ++i) REQUIRE((twin[i] & UINT32_C(0xffffff)) == twin_lut[rows[i]]);
    for (i = 30; i < 55; ++i) REQUIRE(twin[i] >> 24 == RR_TWIN_TAG_SCENERY);
    for (i = 120; i < sizeof(rows); ++i) REQUIRE(twin[i] == (twin_lut[before[i]] | (uint32_t)RR_TWIN_TAG_SKY << 24));
    REQUIRE(memcmp(rows, before, 30) == 0 && memcmp(rows + 55, before + 55, 55) == 0);

    /* FillBuffer: same bytes, road-tagged twin; a fill that leaves the target is matched inside it. */
    for (i = 0; i < sizeof(rows); ++i) twin[i] = UINT32_C(0xee000000);
    twin_target(rows, 120, 40, twin, 0);
    FillBuffer(13, 0x9c, rows + 75);
    FillBuffer(12, 0x3a, rows + 112);
    memset(&rr_twin_target, 0, sizeof(rr_twin_target));
    for (i = 0; i < sizeof(rows); ++i) {
        if (i >= 75 && i < 88) REQUIRE(rows[i] == 0x9c && twin[i] == (twin_lut[0x9c] | (uint32_t)RR_TWIN_TAG_ROAD << 24));
        else if (i >= 112 && i < 120) REQUIRE(rows[i] == 0x3a && twin[i] == (twin_lut[0x3a] | (uint32_t)RR_TWIN_TAG_SYNC << 24));
        else if (i >= 120 && i < 124) REQUIRE(rows[i] == 0x3a && twin[i] == UINT32_C(0xee000000));
        else REQUIRE(twin[i] == UINT32_C(0xee000000));
    }
    REQUIRE(rr_twin_target.twin == NULL);
}

static BYTE paint_origin[65536], offset_low[65536], offset_high[65536];
static BYTE paint_remap[256];
static uint32_t paint_colors[256];

/* Which texel each pixel of a span reads, from the original opaque span run over textures of offsets. */
static void paint_offsets(unsigned pitch, int count, DWORD u, DWORD v, DWORD du, DWORD dv, unsigned *offsets)
{
    BYTE low[512], high[512];
    int n = count < 0 ? 1 : count, i;
    g_pTextureLineSource = offset_low;
    g_pTexelSpanDest = low;
    reference_spans[0][pitch](count, v, u, du, dv);
    g_pTextureLineSource = offset_high;
    g_pTexelSpanDest = high;
    reference_spans[0][pitch](count, v, u, du, dv);
    for (i = 0; i < n; ++i) offsets[i] = low[i] | (unsigned)high[i] << 8;
}

/* A true-color rider span writes the same 8-bit bytes as any span; its twin takes the true color of each
 * texel's unpainted index where that index is painted and the texel is what the paint row gave it, with the
 * index and the 8-bit pixel in side, and the palette color everywhere else, texels outside the quad included. */
static void twin_paint_case(unsigned transparent, unsigned pitch, int count, unsigned alignment, DWORD u, DWORD v,
                            DWORD du, DWORD dv, size_t first, size_t bytes, int sided)
{
    BYTE plain[512], twinned[512];
    uint32_t twin[512], side[512];
    unsigned offsets[512];
    int n = count < 0 ? 1 : count, i;
    RRTwinPaint paint = {texture + first, bytes, paint_origin + first, paint_remap, paint_colors};
    for (i = 0; i < 512; ++i) {
        plain[i] = twinned[i] = (BYTE)random_word();
        twin[i] = UINT32_C(0xee000000) | (i * 0x10307u & 0xffffffu);
        side[i] = UINT32_C(0xabcdef01);
    }
    paint_offsets(pitch, count, u, v, du, dv, offsets);
    g_pTextureLineSource = texture;
    g_pTexelSpanDest = plain + 16 + alignment;
    reference_spans[transparent][pitch](count, v, u, du, dv);
    twin_target(twinned, sizeof(twinned), 512, twin, RR_TWIN_TAG_RIDER);
    if (sided) rr_twin_target.side = side;
    rr_twin_target.paint = &paint;
    g_pTexelSpanDest = twinned + 16 + alignment;
    REQUIRE(CheckSpanAbi(production_spans[transparent][pitch], count, v, u, du, dv) == 0);
    memset(&rr_twin_target, 0, sizeof(rr_twin_target));
    REQUIRE(memcmp(plain, twinned, sizeof(plain)) == 0);
    for (i = 0; i < 512; ++i) {
        uint32_t old = UINT32_C(0xee000000) | (i * 0x10307u & 0xffffffu);
        int at = i - 16 - (int)alignment;
        if (at < 0 || at >= n || (transparent && !texture[offsets[at]])) {
            REQUIRE(twin[i] == old && side[i] == UINT32_C(0xabcdef01));
            continue;
        }
        unsigned offset = offsets[at];
        BYTE pixel = texture[offset], origin = offset >= first && offset - first < bytes ? paint_origin[offset] : 0;
        if (paint_colors[origin] & RR_TWIN_TRUE && paint_remap[origin] == pixel) {
            REQUIRE(twin[i] == ((paint_colors[origin] & 0xffffffu) | (uint32_t)RR_TWIN_TAG_LIVERY << 24));
            REQUIRE(side[i] == (sided ? RR_TWIN_SIDE(origin, pixel, 0) : UINT32_C(0xabcdef01)));
        } else {
            REQUIRE(twin[i] == (twin_lut[pixel] | (uint32_t)RR_TWIN_TAG_RIDER << 24) && side[i] == UINT32_C(0xabcdef01));
        }
    }
}

static void twin_paint_tests(void)
{
    static const int counts[] = {INT32_MIN, -1, 0, 1, 3, 4, 5, 17, 255};
    unsigned i, transparent, pitch, alignment, mode, painted = 0, kept = 0;
    for (i = 0; i < 256; ++i) {
        paint_remap[i] = (BYTE)(i ? random_word() % 255 + 1 : 0);
        paint_colors[i] = i && i % 4 ? RR_TWIN_TRUE | (random_word() & 0xffffffu) : 0;
    }
    for (i = 0; i < sizeof(texture); ++i) {
        offset_low[i] = (BYTE)i;
        offset_high[i] = (BYTE)(i >> 8);
        paint_origin[i] = random_word() & 7 ? (BYTE)random_word() : 0;
        texture[i] = random_word() % 10 ? paint_remap[paint_origin[i]] : (BYTE)random_word();
        if (paint_colors[paint_origin[i]] && texture[i] == paint_remap[paint_origin[i]]) ++painted;
        else if (texture[i]) ++kept;
    }
    REQUIRE(painted > 20000 && kept > 10000);
    for (transparent = 0; transparent < 2; ++transparent)
        for (pitch = 0; pitch < 9; ++pitch)
            for (alignment = 0; alignment < 4; ++alignment)
                for (mode = 0; mode < 2; ++mode)
                    for (i = 0; i < sizeof(counts) / sizeof(counts[0]); ++i) {
                        twin_paint_case(transparent, pitch, counts[i], alignment, random_word(), random_word(),
                                        random_word(), mode ? random_word() | 1 : 0, 0, sizeof(texture), i & 1);
                        twin_paint_case(transparent, pitch, counts[i], alignment, random_word(), random_word(),
                                        random_word(), mode ? random_word() | 1 : 0, 4096, 30000, 1);
                    }
    for (i = 0; i < sizeof(texture); ++i) texture[i] = random_word() & 3 ? (BYTE)random_word() : 0;
}

/* With distance haze on, the twin follows the haze: a nearest-color haze span and fill put the hazed
 * index's color in the twin, and a 3DO shadow over hazed pixels blends the twin and still updates what
 * the haze recorded as written. */
static void twin_haze_tests(void)
{
    BYTE lut[256], shadow[256], rows[160], plain[160], before[160];
    uint32_t twin[160];
    unsigned i, pitch;
    for (i = 0; i < 256; ++i) {
        lut[i] = (BYTE)(i == 0 ? 0 : (i * 7 + 29) | 1);
        shadow[i] = (BYTE)(i * 37 + 11);
    }
    for (pitch = 0; pitch < 9; ++pitch) {
        unsigned transparent = pitch & 1;
        for (i = 0; i < sizeof(texture); ++i) texture[i] = random_word() & 3 ? (BYTE)random_word() : 0;
        for (i = 0; i < sizeof(rows); ++i) before[i] = plain[i] = rows[i] = (BYTE)random_word();
        for (i = 0; i < sizeof(rows); ++i) twin[i] = UINT32_C(0xee000000);
        g_pTextureLineSource = texture;
        rr95_haze_lut = lut;
        g_pTexelSpanDest = plain + 20;
        production_spans[transparent][pitch](37, 0, 0, 1U << 16, 0);
        twin_target(rows, sizeof(rows), 40, twin, 0);
        g_pTexelSpanDest = rows + 20;
        production_spans[transparent][pitch](37, 0, 0, 1U << 16, 0);
        memset(&rr_twin_target, 0, sizeof(rr_twin_target));
        rr95_haze_lut = NULL;
        REQUIRE(memcmp(plain, rows, sizeof(rows)) == 0);
        for (i = 0; i < sizeof(rows); ++i) {
            if (i >= 20 && i < 57 && rows[i] != before[i])
                REQUIRE(twin[i] == (twin_lut[rows[i]] | (uint32_t)(transparent ? RR_TWIN_TAG_SPRITE : RR_TWIN_TAG_SCENERY) << 24));
            else if (i < 20 || i >= 57)
                REQUIRE(twin[i] == UINT32_C(0xee000000));
        }
    }

    for (i = 0; i < sizeof(rows); ++i) twin[i] = UINT32_C(0xee000000);
    twin_target(rows, sizeof(rows), 40, twin, 0);
    rr95_haze_lut = lut;
    FillBuffer(9, 0x44, rows + 3);
    rr95_haze_lut = NULL;
    memset(&rr_twin_target, 0, sizeof(rr_twin_target));
    for (i = 3; i < 12; ++i) REQUIRE(rows[i] == lut[0x44] && twin[i] == (twin_lut[lut[0x44]] | (uint32_t)RR_TWIN_TAG_ROAD << 24));

    for (i = 0; i < sizeof(texture); ++i) texture[i] = random_word() & 1 ? 0x56 : 0;
    for (i = 0; i < sizeof(rows); ++i) before[i] = rows[i] = (BYTE)random_word();
    for (i = 0; i < sizeof(rows); ++i) twin[i] = twin_lut[rows[i]] | (uint32_t)RR_TWIN_TAG_ROAD << 24;
    haze_record_reset(rows, 40, 40);
    rr95_haze_record = &haze_test_record;
    twin_target(rows, sizeof(rows), 40, twin, RR_TWIN_TAG_SHADOW);
    rr95_bike_shadow_lut = shadow;
    g_pTextureLineSource = texture;
    g_pTexelSpanDest = rows + 45;
    BlitTransparentTextureSpanPitch1(30, 0, 0, 1U << 16, 0);
    rr95_bike_shadow_lut = NULL;
    rr95_haze_record = NULL;
    memset(&rr_twin_target, 0, sizeof(rr_twin_target));
    for (i = 0; i < sizeof(rows); ++i) {
        int shaded = i >= 45 && i < 75 && texture[i - 45];
        REQUIRE(rows[i] == (shaded ? shadow[before[i]] : before[i]));
        if (shaded) {
            REQUIRE(twin[i] == (rr_twin_shade(twin_lut[before[i]]) | (uint32_t)RR_TWIN_TAG_SHADE << 24));
            REQUIRE(haze_written[i] == (haze_step[i] ? rows[i] : 0x5a));
        } else {
            REQUIRE(twin[i] == (twin_lut[before[i]] | (uint32_t)RR_TWIN_TAG_ROAD << 24) && haze_written[i] == 0x5a);
        }
    }
}

static void fill_tests(void)
{
    static const BYTE colors[] = {0, 1, 127, 255};
    BYTE original[512], replacement[512];
    unsigned color, alignment, count;
    FillBuffer(0, 1, NULL);
    for (color = 0; color < sizeof(colors); ++color) {
        for (alignment = 0; alignment < 4; ++alignment) {
            for (count = 0; count < 256; ++count) {
                memset(original, 0xa5, sizeof(original));
                memcpy(replacement, original, sizeof(original));
                RefFillBuffer((int)count, colors[color], original + 16 + alignment);
                FillBuffer((int)count, colors[color], replacement + 16 + alignment);
                REQUIRE(memcmp(original, replacement, sizeof(original)) == 0);
            }
        }
    }
}

static void edge_tests(void)
{
    static const int starts[] = {-3, 0, 1, 10};
    static const int ends[] = {-1, 0, 7, 479, 485, 539, 719, 735, 1079, 1095};
    TextureRow original[RR_RACE_MAX_HEIGHT], replacement[RR_RACE_MAX_HEIGHT];
    unsigned i, j, sample;
    for (sample = 0; sample < 32; ++sample) {
        g_aTextureQuadVertices[0].nX = (short)random_word();
        g_aTextureQuadVertices[0].wU = (WORD)random_word();
        g_aTextureQuadVertices[0].wV = (WORD)random_word();
        g_aTextureQuadVertices[1].nX = (short)random_word();
        g_aTextureQuadVertices[1].wU = (WORD)random_word();
        g_aTextureQuadVertices[1].wV = (WORD)random_word();
        for (i = 0; i < sizeof(starts) / sizeof(starts[0]); ++i) {
            for (j = 0; j < sizeof(ends) / sizeof(ends[0]); ++j) {
                int start = starts[i], end = ends[j], y;
                int32_t height = (int32_t)((uint32_t)(end - start) << 16);
                int32_t x = (int32_t)((uint32_t)(int)g_aTextureQuadVertices[0].nX << 16);
                int32_t u = (int32_t)((uint32_t)g_aTextureQuadVertices[0].wU << 16);
                int32_t v = (int32_t)((uint32_t)g_aTextureQuadVertices[0].wV << 16);
                memset(original, 0xa5, sizeof(original));
                memcpy(replacement, original, sizeof(original));
                if (height) {
                    int32_t reciprocal = RefFixedDiv(0x10000, height);
                    int32_t dx = RefFixedMul((int32_t)(((uint32_t)(int)g_aTextureQuadVertices[1].nX << 16) - (uint32_t)x), reciprocal);
                    int32_t du = RefFixedMul((int32_t)(((uint32_t)g_aTextureQuadVertices[1].wU << 16) - (uint32_t)u), reciprocal);
                    int32_t dv = RefFixedMul((int32_t)(((uint32_t)g_aTextureQuadVertices[1].wV << 16) - (uint32_t)v), reciprocal);
                    int clamped = (uint32_t)end > RR_RACE_MAX_HEIGHT - 1 ? RR_RACE_MAX_HEIGHT - 1 : end;
                    for (y = start; y <= clamped; ++y) {
                        if (y >= 0) { original[y].nX = x; original[y].nU = u; original[y].nV = v; }
                        x = (int32_t)((uint32_t)x + (uint32_t)dx);
                        u = (int32_t)((uint32_t)u + (uint32_t)du);
                        v = (int32_t)((uint32_t)v + (uint32_t)dv);
                    }
                }
                InterpolateTextureEdge(replacement, 0, 1, start, end);
                REQUIRE(memcmp(original, replacement, sizeof(original)) == 0);
            }
        }
    }
}

static void mip_span_tests(void)
{
    enum { UNIT = 65536, PITCH = 32, ROWS = 3 };
    static const struct { int count, v, u, du, dv; } cases[] = {
        {30, 126, 0, 67704, -5}, /* Pacific Highway: the final four samples cross above row zero. */
        {12, 2 * UNIT, 36 * UNIT, -UNIT, 0},
        {10, -UNIT, -2 * UNIT, UNIT, UNIT / 2},
        {10, 4 * UNIT, 32 * UNIT, -UNIT, -UNIT},
        {5, UNIT, UNIT, 0, 0}, {-1, -1, -1, 0, 0}, {0, 0, 0, 0, 0}
    };
    for (int i = 2; i <= 256; ++i) g_abFloorLog2[i] = g_abFloorLog2[i / 2] + 1;
    /* Padding makes an incorrect wrapped read deterministic without depending on a crash. */
    memset(texture, 0xee, sizeof(texture));
    for (int i = 0; i < PITCH * ROWS; ++i) texture[i] = i % 5 ? (BYTE)(i + 1) : 0;
    g_pTextureLineSource = texture;
    for (int transparent = 0; transparent <= 1; ++transparent) {
        TextureSpanFn draw = rr95_mip_span(production_spans[transparent], 64, 5, 1);
        REQUIRE(draw);
        for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i) {
            BYTE dst[40], expected[40], written[40];
            memset(expected, 0xa5, sizeof expected);
            memcpy(dst, expected, sizeof dst);
            haze_record_reset(dst, 40, 40);
            memcpy(written, haze_written, sizeof written);
            rr95_haze_record = &haze_test_record;
            rr95_haze_mark = 1;
            g_pTexelSpanDest = dst + 2;
            draw(cases[i].count, cases[i].v, cases[i].u, cases[i].du, cases[i].dv);
            rr95_haze_record = NULL;
            rr95_haze_mark = 0;
            REQUIRE(g_pTexelSpanDest == dst + 2);
            for (int j = 0; j < (cases[i].count < 0 ? 1 : cases[i].count); ++j) {
                int x = (cases[i].u + j * cases[i].du) >> 16, y = (cases[i].v + j * cases[i].dv) >> 16;
                x = x < 0 ? 0 : x >= PITCH ? PITCH - 1 : x;
                y = y < 0 ? 0 : y >= ROWS ? ROWS - 1 : y;
                BYTE pixel = texture[y * PITCH + x];
                if (pixel || !transparent) written[2 + j] = expected[2 + j] = pixel;
            }
            REQUIRE(!memcmp(dst, expected, sizeof dst) && !memcmp(haze_written, written, sizeof written));
        }
    }
    REQUIRE(!rr95_mip_span(production_spans[0], 512, 5, 0));
    REQUIRE(!rr95_mip_span(production_spans[0], 64, 0, 0));
    REQUIRE(!rr95_mip_span(production_spans[0], 64, 5, -1));
}

static void draw_span_tests(void)
{
    BYTE original[80], replacement[80];
    TextureRow left[3] = {{-2 * 65536, 0, 0}, {12 * 65536, 8 * 65536, 0}, {4 * 65536, 0, 0}};
    TextureRow right[3] = {{10 * 65536, 12 * 65536, 0}, {2 * 65536, 0, 0}, {20 * 65536, 16 * 65536, 0}};
    TextureRow expected_left[3], expected_right[3];
    unsigned transparent;
    g_dwRenderWidth = 16;
    g_dwRenderPitch = 20;
    g_pTextureLineSource = texture;
    for (transparent = 0; transparent < 2; ++transparent) {
        memset(original, 0xa5, sizeof(original));
        memcpy(replacement, original, sizeof(original));
        memcpy(rr95_left_edge, left, sizeof(left));
        memcpy(rr95_right_edge, right, sizeof(right));
        g_pFrameBuffer = original;
        g_pfnTextureSpan = reference_spans[transparent][2];
        DrawTextureSpans(0, 2);
        memcpy(expected_left, rr95_left_edge, sizeof(left));
        memcpy(expected_right, rr95_right_edge, sizeof(right));
        memcpy(rr95_left_edge, left, sizeof(left));
        memcpy(rr95_right_edge, right, sizeof(right));
        g_pFrameBuffer = replacement;
        g_pfnTextureSpan = production_spans[transparent][2];
        DrawTextureSpans(0, 2);
        REQUIRE(memcmp(original, replacement, sizeof(original)) == 0);
        REQUIRE(memcmp(expected_left, rr95_left_edge, sizeof(left)) == 0);
        REQUIRE(memcmp(expected_right, rr95_right_edge, sizeof(right)) == 0);
    }
}

static int32_t add32(int32_t a, int32_t b) { return (int32_t)((uint32_t)a + (uint32_t)b); }
static int32_t sub32(int32_t a, int32_t b) { return (int32_t)((uint32_t)a - (uint32_t)b); }
static int32_t scale32(int32_t a, int32_t b) { return (int32_t)((uint32_t)a * (uint32_t)b) >> 16; }

/* Independent typed model; forward overlapping copies deliberately propagate the inserted point. */
static void reference_fork(struct RingSegment *segment)
{
    struct RoadTile *left = segment->apTiles[0], *right = segment->apTiles[1];
    int depth = segment->bForkDepth;
    unsigned i;
    if (depth > 0) {
        struct TileNode *node = left->pNode;
        int scale, sum;
        if (left->bShape == TILE_SHAPE_RHIL || depth > 2) {
            left->anShoulderHeight[1] = 0;
            right->anShoulderHeight[0] = 0;
        }
        if (left->bShape == TILE_SHAPE_RHIL) {
            for (i = 0; i < 3; ++i) { left->aptProfile[i * 2 + 1].y = 0; right->aptProfile[i * 2].y = 0; }
        }
        node = node->apLink[segment->nForkEvent == FORK_EVENT_MERGE_SPAN ||
                            segment->nForkEvent == FORK_EVENT_BEFORE_MERGE ? 0 : 1];
        scale = (int32_t)((uint32_t)sub32(node->pSnapshot->nClearTile, depth) << 16) / node->pSnapshot->nClearTile;
        if (scale < 0) scale = 0;
        sum = add32(left->anShoulderWidth[1], right->anShoulderWidth[0]);
        if (sum > segment->nBranchGap) {
            left->anShoulderWidth[1] = right->anShoulderWidth[0] = segment->nBranchGap / 2;
            if (scale < 0x8000) scale = 0x8000;
        }
        left->anShoulderWidth[1] = scale32(left->anShoulderWidth[1], scale);
        right->anShoulderWidth[0] = scale32(right->anShoulderWidth[0], scale);
        left->anOuterEdge[1] = add32(left->anRoadEdge[1], left->anShoulderWidth[1]);
        right->anOuterEdge[0] = sub32(right->anRoadEdge[0], right->anShoulderWidth[0]);
    } else if (left->bShape == TILE_SHAPE_RHIL) {
        POINT l[4], r[4], point;
        int li = 1, ri = 1;
        bool found = false;
        l[0].x = left->anOuterEdge[1]; l[0].y = 0;
        r[0].x = add32(right->anOuterEdge[0], segment->nBranchGap); r[0].y = 0;
        for (i = 0; i < 3; ++i) {
            l[i + 1] = left->aptProfile[i * 2 + 1];
            r[i + 1] = right->aptProfile[i * 2];
            r[i + 1].x = add32(r[i + 1].x, segment->nBranchGap);
        }
        for (i = 0; i < 3 && !found; ++i) {
            if (l[li].x < r[ri].x && li < 3) ++li;
            found = l[li].x >= r[ri].x;
            if (!found && ri < 3) ++ri;
        }
        if (!found) found = r[ri].x <= l[li].x;
        if (found) {
            int slope;
            point.x = add32(r[ri - 1].x, l[li - 1].x) / 2;
            slope = (int32_t)((uint32_t)sub32(l[li].y, l[li - 1].y) * 65536U) / sub32(l[li].x, l[li - 1].x);
            point.y = add32(scale32(sub32(point.x, l[li - 1].x), slope), l[li - 1].y);
            if (!depth) point.y = 0;
            for (i = (unsigned)li; i < 4; ++i) l[i] = point;
            for (i = (unsigned)ri; i < 4; ++i) r[i] = point;
        } else {
            li = ri = 4;
        }
        segment->bHillBandsA = (signed char)li;
        segment->bHillBandsB = (signed char)ri;
        for (i = 0; i < 3; ++i) {
            left->aptProfile[i * 2 + 1] = l[i + 1];
            right->aptProfile[i * 2] = r[i + 1];
            right->aptProfile[i * 2].x = sub32(right->aptProfile[i * 2].x, segment->nBranchGap);
        }
    }
}

static void fork_tests(void)
{
    struct RingSegment actual, expected;
    struct TileNode road, next, previous;
    struct ForkSnapshot next_snapshot, previous_snapshot;
    int depth, shape, event, sample;
    memset(&road, 0, sizeof(road));
    memset(&next, 0, sizeof(next));
    memset(&previous, 0, sizeof(previous));
    memset(&next_snapshot, 0, sizeof(next_snapshot));
    memset(&previous_snapshot, 0, sizeof(previous_snapshot));
    road.apLink[0] = &next; road.apLink[1] = &previous;
    next.pSnapshot = &next_snapshot; previous.pSnapshot = &previous_snapshot;
    next_snapshot.nClearTile = 8; previous_snapshot.nClearTile = 16;
    for (depth = -3; depth <= 18; ++depth) {
        for (shape = 0; shape <= 4; shape += 4) {
            for (event = 0; event <= 6; ++event) {
                for (sample = 0; sample < 8; ++sample) {
                    unsigned i;
                    memset(&actual, 0x5a, sizeof(actual));
                    actual.apTiles[0] = &actual.aTiles[0]; actual.apTiles[1] = &actual.aTiles[1];
                    actual.bForkDepth = (signed char)depth;
                    actual.nForkEvent = event;
                    actual.nBranchGap = sample < 4 ? 4 : 200;
                    actual.aTiles[0].pNode = &road;
                    actual.aTiles[0].bShape = (BYTE)shape;
                    actual.aTiles[0].anShoulderWidth[1] = sample == 7 ? INT32_MAX : 64;
                    actual.aTiles[1].anShoulderWidth[0] = 32;
                    actual.aTiles[0].anRoadEdge[1] = 100;
                    actual.aTiles[1].anRoadEdge[0] = -100;
                    actual.aTiles[0].anOuterEdge[1] = 0;
                    actual.aTiles[1].anOuterEdge[0] = sample & 1 ? 100 : 4;
                    for (i = 0; i < 3; ++i) {
                        actual.aTiles[0].aptProfile[i * 2 + 1].x = (int)((i + 1) * 10);
                        actual.aTiles[0].aptProfile[i * 2 + 1].y = (int)((i + 1) * 10);
                        actual.aTiles[1].aptProfile[i * 2].x = (int)((i + 1) * 10) - 5;
                        actual.aTiles[1].aptProfile[i * 2].y = (int)((i + 1) * 7);
                    }
                    expected = actual;
                    expected.apTiles[0] = &expected.aTiles[0]; expected.apTiles[1] = &expected.aTiles[1];
                    reference_fork(&expected);
                    REQUIRE(CheckForkAbi(&actual, random_word()) == 0);
                    expected.apTiles[0] = &actual.aTiles[0]; expected.apTiles[1] = &actual.aTiles[1];
                    if (memcmp(&actual, &expected, sizeof(actual))) {
                        fprintf(stderr, "fork depth=%d shape=%d event=%d sample=%d\n", depth, shape, event, sample);
                        for (i = 0; i < sizeof(actual); ++i) {
                            if (((BYTE *)&actual)[i] != ((BYTE *)&expected)[i])
                                fprintf(stderr, "offset %x: actual=%02x expected=%02x\n", i,
                                        ((BYTE *)&actual)[i], ((BYTE *)&expected)[i]);
                        }
                        REQUIRE(0 && "fork profile mismatch");
                    }
                }
            }
        }
    }
}

static void projection_tests(void)
{
    static const int32_t edges[] = {INT32_MIN, INT32_MIN + 1, -65536, -1, 0, 1, 65536, INT32_MAX};
    static const int widths[] = {1, 639, 640, 641, 1920};
    unsigned i;
    for (i = 0; i < 10000; ++i) {
        struct { uint32_t before; POINT point; uint32_t after; } output;
        struct { uint32_t before; int coordinates[2]; uint32_t after; } direct;
        int camera[10];
        int32_t x = i < 64 ? edges[i % 8] : (int32_t)random_word();
        int32_t y = i < 64 ? edges[i / 8] : (int32_t)random_word();
        DWORD depth = i < 4 ? (i & 1 ? 0x21ff : 0) : random_word() % 0x2200;
        uint32_t factor = (uint32_t)g_anPerspectiveScale[(depth & ~1UL) >> 1];
        int32_t expected_x, expected_y;
        g_nViewWidth = widths[i % 5];
        g_nRenderCameraX = (int32_t)random_word();
        g_nRenderCameraY = (int32_t)random_word();
        memcpy(camera, g_anRenderCameraSnapshot, sizeof(camera));
        expected_x = (int32_t)(((uint32_t)x - (uint32_t)g_nRenderCameraX) * factor +
                               ((uint32_t)g_nViewWidth & ~1U) * UINT32_C(0x8000));
        expected_y = (int32_t)(((uint32_t)g_nRenderCameraY - (uint32_t)y) * factor + UINT32_C(0x5a0000));
        output.before = direct.before = UINT32_C(0x13579bdf);
        output.after = direct.after = UINT32_C(0xfdb97531);
        WorldToScreenCoord(x, y, depth, direct.coordinates);
        rr95_world_to_screen_point(x, y, depth, &output.point);
        REQUIRE(direct.coordinates[0] == expected_x && direct.coordinates[1] == expected_y);
        REQUIRE(output.point.x == expected_x && output.point.y == expected_y);
        REQUIRE(output.before == UINT32_C(0x13579bdf) && direct.before == output.before);
        REQUIRE(output.after == UINT32_C(0xfdb97531) && direct.after == output.after);
        REQUIRE(memcmp(camera, g_anRenderCameraSnapshot, sizeof(camera)) == 0);
        REQUIRE((uint32_t)g_anPerspectiveScale[(depth & ~1UL) >> 1] == factor);
        REQUIRE(g_nViewWidth == widths[i % 5]);
    }
}

int main(int argc, char **argv)
{
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    if (argc == 3 && strcmp(argv[1], "--fault") == 0) return run_fault(argv[2]);
    arithmetic_tests();
    fault_tests();
    span_tests();
    shade_tests();
    haze_tests();
    twin_tests();
    twin_paint_tests();
    twin_haze_tests();
    fill_tests();
    edge_tests();
    draw_span_tests();
    mip_span_tests();
    fork_tests();
    projection_tests();
    puts("Arithmetic, IDIV faults, 18 spans, overlap/tails, shadow shading, distance haze spans and fills, full-color twin doors, true-color rider spans, edges, fork profiles, typed projection and i686 ABI checks passed.");
    return 0;
}
