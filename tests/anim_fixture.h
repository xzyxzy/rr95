#ifndef RR95_TEST_ANIM_FIXTURE_H
#define RR95_TEST_ANIM_FIXTURE_H

#include "pglc_fixture.h"

#define anim_put pglc_test_put32

enum {
    ANIM_TEST_RRAN = 0x5252414e, ANIM_TEST_RRFD = 0x52524644, ANIM_TEST_ANIM = 0x414e494d,
    ANIM_TEST_PLUT = 0x504c5554, ANIM_TEST_CCB = 0x43434220, ANIM_TEST_RRPD = 0x52525044,
    ANIM_TEST_CANS = 0x43414e53, ANIM_TEST_CAR = 0x43617273, ANIM_TEST_CAR1 = 0x43617231,
    ANIM_TEST_CAR2 = 0x43617232, ANIM_TEST_RAW = 0x27002e00,
    ANIM_TEST_RRAN_BYTES = 3072, ANIM_TEST_CANS_BYTES = 640
};

/* Short CCB, counted palette, RRPD placeholders, signed anchors and one box.
 * Dynamic triplets share the first image; three raw frames share the last. */
static inline size_t anim_test_shape(BYTE *out, unsigned count, int dynamic)
{
    size_t info = 28 + count * 28, ccb = info + 48, anchor = ccb + 0x50;
    size_t box = anchor + count * 8, plut = box + 16, next = plut + 20;
    memset(out, 0, ANIM_TEST_RRAN_BYTES);
    anim_put(out, 0, ANIM_TEST_RRAN); anim_put(out, 4, 20);
    anim_put(out, 8, (DWORD)info); anim_put(out, 12, (DWORD)ccb); anim_put(out, 16, (DWORD)plut);
    anim_put(out, 20, ANIM_TEST_RRFD); anim_put(out, 24, 8 + count * 28);
    anim_put(out, info, ANIM_TEST_ANIM); anim_put(out, info + 4, 48); anim_put(out, info + 16, count);
    anim_put(out, ccb, ANIM_TEST_CCB); anim_put(out, ccb + 4, 0x50); anim_put(out, ccb + 12, 0x7fa70200);
    pglc_test_template(out + ccb + 12, 0);
    anim_put(out, plut, ANIM_TEST_PLUT); anim_put(out, plut + 4, 20); anim_put(out, plut + 8, 4);
    pglc_test_put16(out, plut + 12, 0x1234);
    anim_put(out, box, (DWORD)-8); anim_put(out, box + 8, 8); anim_put(out, box + 12, 32);
    for (unsigned i = 0; i < count; ++i) {
        size_t frame = 28 + i * 28, source_bytes = dynamic && !(i % 3) ? 0x190 : 4;
        anim_put(out, frame, (DWORD)ccb + 12);
        anim_put(out, frame + 4, (DWORD)next);
        anim_put(out, frame + 8, (DWORD)(anchor + 8 * i));
        anim_put(out, frame + 12, i == 2 ? (DWORD)box : 0);
        anim_put(out, frame + 16, i == 2);
        anim_put(out, frame + 20, 0xbaba0010); anim_put(out, frame + 24, 0xdada0008);
        anim_put(out, anchor + i * 8, (DWORD)(int)-3); anim_put(out, anchor + i * 8 + 4, i + 7);
        anim_put(out, next, ANIM_TEST_RRPD); anim_put(out, next + 4, (DWORD)(source_bytes + 8));
        if (source_bytes > 4) {
            pglc_test_frame(out + next + 8, 16, 16, (BYTE)(0x20 + i));
            anim_put(out, next + 8 + 12, i ? 0 : 1);
        } else anim_put(out, next + 8, ANIM_TEST_RAW + i);
        next += source_bytes + 8;
    }
    return next;
}

static inline size_t anim_test_cans(BYTE *out)
{
    static const DWORD ids[] = {ANIM_TEST_CAR, ANIM_TEST_CAR1, ANIM_TEST_CAR2};
    enum { GROUPS = 3, CELS = 2, START = 16, ATTR = START + GROUPS * (16 + CELS * 28) + 12,
           ATTD = ATTR + 12 + GROUPS * (4 + CELS * 4), ACTN = ATTD + 12, END = ACTN + 12 + (GROUPS + 1) * 16 };
    memset(out, 0, ANIM_TEST_CANS_BYTES);
    anim_put(out, 0, ANIM_TEST_CANS); anim_put(out, 4, ATTR - 12); anim_put(out, 8, 4);
    anim_put(out, 12, GROUPS);
    anim_put(out, ATTR - 12, 0x5352434e); anim_put(out, ATTR - 8, 12); /* SRCN */
    anim_put(out, ATTR, 0x41545452); anim_put(out, ATTR + 4, ATTD - ATTR); anim_put(out, ATTR + 8, GROUPS);
    anim_put(out, ATTD, 0x41545444); anim_put(out, ATTD + 4, 12);
    anim_put(out, ACTN, 0x4143544e); anim_put(out, ACTN + 4, END - ACTN); anim_put(out, ACTN + 8, GROUPS);
    for (unsigned i = 0; i < GROUPS; ++i) {
        const size_t group = START + i * (16 + CELS * 28), flags = ATTR + 12 + i * (4 + CELS * 4);
        anim_put(out, group, i + 1); anim_put(out, group + 4, CELS); anim_put(out, group + 8, 40 + 20 * i);
        pglc_test_put16(out, group + 18, (WORD)(i + 1));
        pglc_test_put16(out, group + 18 + 28, (WORD)(3 - i));
        anim_put(out, flags, CELS); anim_put(out, flags + 4, 0x10000000u + i);
        anim_put(out, flags + 8, 0x20000000u + i);
        anim_put(out, ACTN + 12 + i * 16, ids[i]);
    }
    return END;
}

#endif
