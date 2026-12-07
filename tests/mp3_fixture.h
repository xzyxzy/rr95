#ifndef RR95_TEST_MP3_FIXTURE_H
#define RR95_TEST_MP3_FIXTURE_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Synthetic MPEG Layer III silence: zero-length granules, no retail audio. */
static size_t test_mp3(uint8_t *out, unsigned frames, int mono, int tagged, int variable)
{
    size_t at = 0;
    if (tagged) {
        const uint8_t tag[20] = {'I', 'D', '3', 4, 0, 0, 0, 0, 0, 10};
        memcpy(out, tag, sizeof tag);
        at += sizeof tag;
    }
    for (unsigned i = 0; i < frames; ++i) {
        unsigned high = variable && (i & 1);
        size_t bytes = high ? 522 : 417;
        memset(out + at, 0, bytes);
        out[at] = 0xff;
        out[at + 1] = 0xfb;
        out[at + 2] = high ? 0xa0 : 0x90;
        out[at + 3] = mono ? 0xc0 : 0;
        at += bytes;
    }
    return at;
}

#endif
