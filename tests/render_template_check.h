#ifndef RR95_TEST_RENDER_TEMPLATE_CHECK_H
#define RR95_TEST_RENDER_TEMPLATE_CHECK_H

#include "pglc_fixture.h"
#include "RENDERREC.H"

/* Zero when the node carries every word pglc_test_template wrote, otherwise
 * the wire offset of the first one that differs. */
static inline unsigned pglc_test_template_mismatch(const struct RenderNode *node, int corners)
{
    const int steps[7] = {node->nY, node->nHdx, node->nHdy, node->nVdx, node->nVdy, node->nHddx, node->nHddy};
    const BYTE bytes[4] = {node->bFlipX, node->bFlipY, node->bFlatColor, node->bColor};
    unsigned i;
    if (node->nX != PGLC_TEST_X) return 0x10;
    for (i = 0; i < 7; ++i) if (steps[i] != pglc_test_step(i)) return 0x14 + 4 * i;
    if (node->dwPixc != PGLC_TEST_PIXC) return 0x30;
    if (node->dwRemapIndex != PGLC_TEST_REMAP) return 0x38;
    if (!corners) return 0;
    for (i = 0; i < 8; ++i) if (node->aCorners[i] != pglc_test_corner(i)) return 0x44 + 4 * i;
    for (i = 0; i < 4; ++i) if (bytes[i] != pglc_test_template_byte(i)) return 0x64 + i;
    return 0;
}

#endif
