#ifndef RR95_CODEC_WORKSPACE_H
#define RR95_CODEC_WORKSPACE_H

#include <windows.h>

/* The packed DCL runtime states each contain one context pointer and two
 * callback pointers. All other fields, tables and compressed bytes retain
 * their original widths. These are allocation sizes, never disk formats. */
enum {
    RR95_CODEC_POINTER_GROWTH = 3 * (sizeof(void *) - sizeof(DWORD)),
    RR95_HUFFMAN_WORKSPACE_SIZE = 0x3134 + RR95_CODEC_POINTER_GROWTH,
    RR95_IMPLODE_WORKSPACE_SIZE = 0x8dd8 + RR95_CODEC_POINTER_GROWTH
};

#endif
