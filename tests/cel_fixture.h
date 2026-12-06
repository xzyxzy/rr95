#ifndef RR95_TEST_CEL_FIXTURE_H
#define RR95_TEST_CEL_FIXTURE_H

#include "pglc_fixture.h"

enum {
    CEL_TEST_CCB = 0x43434220, CEL_TEST_PLUT = 0x504c5554, CEL_TEST_AACL = 0x4141434c,
    CEL_TEST_PDAT = 0x50444154, CEL_TEST_RPDT = 0x52504454, CEL_TEST_RRPD = 0x52525044,
    CEL_TEST_CCB_BYTES = 0xb4, CEL_TEST_FRAME_BYTES = 0x190, CEL_TEST_CAPACITY = 0x300
};

static inline void cel_test_template(BYTE *wire, DWORD flags)
{
    pglc_test_put32(wire, 0, flags);
    pglc_test_put32(wire, 4, 0xbad00004);
    pglc_test_put32(wire, 0x10, 0x20000);
    pglc_test_put32(wire, 0x30, 0x11ad0033);
    pglc_test_put32(wire, 0x34, 123);
    pglc_test_put32(wire, 0x38, 17);
    pglc_test_put32(wire, 0x3c, 0x80000004);
    pglc_test_put32(wire, 0x40, 0x1234020c);
    pglc_test_put32(wire, 0x68, 0xbad00068);
}

static inline size_t cel_test_make(BYTE *wire, DWORD data_tag, unsigned colors, BYTE marker)
{
    size_t data = CEL_TEST_CCB_BYTES + 12 + colors * 2;
    BYTE *frame = wire + data + 8;
    memset(wire, 0, CEL_TEST_CAPACITY);
    pglc_test_put32(wire, 0, CEL_TEST_CCB);
    pglc_test_put32(wire, 4, CEL_TEST_CCB_BYTES);
    cel_test_template(wire + 12, 0x18084000);
    pglc_test_put32(wire, CEL_TEST_CCB_BYTES, CEL_TEST_PLUT);
    pglc_test_put32(wire, CEL_TEST_CCB_BYTES + 4, 12 + colors * 2);
    pglc_test_put32(wire, CEL_TEST_CCB_BYTES + 8, colors);
    for (unsigned i = 0; i < colors; ++i)
        pglc_test_put16(wire, CEL_TEST_CCB_BYTES + 12 + i * 2, (WORD)(0x2300 + i));
    pglc_test_put32(wire, data, data_tag);
    pglc_test_put32(wire, data + 4, 8 + CEL_TEST_FRAME_BYTES);
    pglc_test_frame(frame, 16, 16, marker);
    pglc_test_put16(frame, 4, 2);
    pglc_test_put16(frame, 6, 3);
    return data + 8 + CEL_TEST_FRAME_BYTES;
}

static inline size_t cel_test_aacl(BYTE *wire, int palette_first)
{
    const unsigned colors = 32, node_bytes = CEL_TEST_CCB_BYTES - 12;
    size_t node = palette_first ? 2 * colors : 0, palette = palette_first ? 0 : node_bytes;
    size_t size = 16 + node_bytes + colors * 2;
    memset(wire, 0, CEL_TEST_CAPACITY);
    pglc_test_put32(wire, 0, CEL_TEST_AACL);
    pglc_test_put32(wire, 4, (DWORD)size);
    pglc_test_put32(wire, 8, (DWORD)node);
    pglc_test_put32(wire, 12, (DWORD)palette);
    cel_test_template(wire + 16 + node, 0x18084000);
    for (unsigned i = 0; i < colors; ++i)
        pglc_test_put16(wire, 16 + palette + i * 2, (WORD)(0x2300 + i));
    return size;
}

#endif
