#ifndef RR95_TEST_PGLC_FIXTURE_H
#define RR95_TEST_PGLC_FIXTURE_H

#include <windows.h>
#include <string.h>
#include "DYNFRAME.H"
#include "RENDERNODE.H"

enum {
    PGLC_TEST_HEAD = 0x60, PGLC_TEST_CCB = 0xb4, PGLC_TEST_PALETTE = 0x120, PGLC_TEST_PRE = 0x140,
    PGLC_TEST_CELL0 = 0x160, PGLC_TEST_STRIDE = 0x1c0, PGLC_TEST_BYTES = PGLC_TEST_CELL0 + 4 * PGLC_TEST_STRIDE,
    PGLC_TEST_TEXELS = 0x50, PGLC_TEST_CELL_TABLE = 0x1c, PGLC_TEST_FIRST_ROW = 0x28, PGLC_TEST_DIMS = 0x48
};

enum PglcFixtureKind { PGLC_TEST_GRID, PGLC_TEST_LITERAL, PGLC_TEST_LOG_WIDTH, PGLC_TEST_LOG_HEIGHT };

static inline void pglc_test_put16(BYTE *out, size_t offset, WORD value)
{
    out[offset] = (BYTE)value;
    out[offset + 1] = (BYTE)(value >> 8);
}

static inline void pglc_test_put32(BYTE *out, size_t offset, DWORD value)
{
    pglc_test_put16(out, offset, (WORD)value);
    pglc_test_put16(out, offset + 2, (WORD)(value >> 16));
}

static inline void pglc_test_frame(BYTE *wire, int width, int height, BYTE marker)
{
    pglc_test_put32(wire, 0, DYNAMIC_FRAME_MAGIC);
    pglc_test_put16(wire, 8, (WORD)(width - 1));
    pglc_test_put16(wire, 10, (WORD)(height - 1));
    pglc_test_put32(wire, 0x0c, 2);
    pglc_test_put32(wire, 0x10, 0x456789ab);
    pglc_test_put32(wire, 0x20, width);
    pglc_test_put32(wire, 0x24, height);
    pglc_test_put32(wire, 0x28, 2);
    pglc_test_put32(wire, 0x2c, 0x42);
    pglc_test_put32(wire, 0x38, PGLC_TEST_TEXELS - 0x1c);
    pglc_test_put32(wire, 0x44, PGLC_TEST_TEXELS - 0x1c + width * height);
    memset(wire + PGLC_TEST_TEXELS, marker, width * height);
    memset(wire + PGLC_TEST_TEXELS + width * height, marker + 0x40, width * height / 4);
}

/* Fixed-width bytes only. Run x86 relocation or the x64 decoder on identical data. */
static inline void pglc_test_make(BYTE *wire, enum PglcFixtureKind kind, BYTE marker)
{
    unsigned i;
    BYTE *node;
    memset(wire, 0, PGLC_TEST_BYTES);
    pglc_test_put32(wire, 0, RESOURCE_MAGIC);
    pglc_test_put32(wire, 4, PGLC_TEST_HEAD);
    pglc_test_put32(wire, 8, PGLC_TEST_HEAD);
    pglc_test_put32(wire, 12, PGLC_TEST_PALETTE - 0x0c);
    pglc_test_put32(wire, 16, PGLC_TEST_PRE - 8);
    wire[0x14] = kind ? RESOURCE_MIPMAP : 0;
    if (kind >= PGLC_TEST_LOG_WIDTH) wire[0x14] |= RESOURCE_LOG_DIMENSIONS;
    if (kind == PGLC_TEST_LOG_HEIGHT) wire[0x14] |= RESOURCE_HEIGHT_LOD;
    wire[0x15] = PGLC_TEST_CELL_TABLE / 4;
    wire[0x16] = PGLC_TEST_DIMS / 4;
    wire[0x18] = 1; /* Two columns or two levels. */
    wire[0x19] = !kind;
    wire[0x1a] = wire[0x1b] = 3;
    pglc_test_put32(wire, PGLC_TEST_HEAD, 0x43434220);
    pglc_test_put32(wire, PGLC_TEST_HEAD + 4, PGLC_TEST_CCB);
    node = wire + PGLC_TEST_HEAD + 0x0c;
    pglc_test_put32(node, 0, 0x7f660120);
    pglc_test_put32(node, 4, 0xbad00004);  /* Never publish serialized link/source words. */
    pglc_test_put32(node, 8, 0xbad00008);
    pglc_test_put32(node, 12, 0xbad0000c);
    pglc_test_put32(node, 0x10, 0x20000);
    pglc_test_put32(node, 0x30, 0x11ad0033);
    pglc_test_put32(node, 0x34, 123);
    pglc_test_put32(node, 0x38, 17);
    pglc_test_put32(node, 0x68, 0xbad00068);
    pglc_test_put16(wire, PGLC_TEST_PALETTE, 0xabcd);
    pglc_test_put32(wire, PGLC_TEST_PRE, 0x1234);
    if (kind) {
        for (i = 0; i < 2; ++i) {
            int size = 8 << i;
            size_t cell = PGLC_TEST_CELL0 + i * PGLC_TEST_STRIDE;
            BYTE dim = kind == PGLC_TEST_LITERAL ? (BYTE)size : (BYTE)(3 + i);
            wire[PGLC_TEST_DIMS + 2 * i] = kind == PGLC_TEST_LOG_HEIGHT ? 0xff : dim;
            wire[PGLC_TEST_DIMS + 2 * i + 1] = kind == PGLC_TEST_LOG_WIDTH ? 0xff : dim;
            pglc_test_put32(wire, PGLC_TEST_CELL_TABLE + i * 4, (DWORD)cell - 8);
            pglc_test_frame(wire + cell, size, size, (BYTE)(marker + i));
        }
    } else {
        pglc_test_put32(wire, PGLC_TEST_CELL_TABLE, PGLC_TEST_FIRST_ROW);
        pglc_test_put32(wire, PGLC_TEST_CELL_TABLE + 4, PGLC_TEST_FIRST_ROW + 8);
        for (i = 0; i < 4; ++i) {
            size_t cell = PGLC_TEST_CELL0 + i * PGLC_TEST_STRIDE;
            pglc_test_put32(wire, PGLC_TEST_FIRST_ROW + i * 4, (DWORD)cell - 8);
            pglc_test_frame(wire + cell, 8 << (i & 1), 8 << (i >> 1), (BYTE)(marker + i));
        }
    }
}

#endif
