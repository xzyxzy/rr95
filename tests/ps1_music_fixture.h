#ifndef RR95_PS1_MUSIC_FIXTURE_H
#define RR95_PS1_MUSIC_FIXTURE_H

#include <stdint.h>
#include <string.h>

enum { PS1_HEADER_BYTES = 32 + 2048 + 512 + 512, PS1_BODY_BYTES = 48 };
typedef struct PS1Fixture {
    uint8_t header[PS1_HEADER_BYTES], body[PS1_BODY_BYTES], score[256];
    uint32_t score_bytes;
} PS1Fixture;
static void ps1_le16(uint8_t *p, unsigned value) { p[0] = (uint8_t)value; p[1] = (uint8_t)(value >> 8); }
static void ps1_le32(uint8_t *p, uint32_t value)
{ ps1_le16(p, value); ps1_le16(p + 2, value >> 16); }
static PS1Fixture ps1_fixture(unsigned program, unsigned pan, bool reverb)
{
    PS1Fixture f = {0};
    memcpy(f.header, "pBAV", 4); ps1_le32(f.header + 4, 6);
    ps1_le32(f.header + 12, sizeof f.header + sizeof f.body);
    ps1_le16(f.header + 18, 1); ps1_le16(f.header + 20, 1); ps1_le16(f.header + 22, 1);
    f.header[24] = 127; f.header[25] = 64;
    uint8_t *p = f.header + 32 + program * 16;
    p[0] = 1; p[1] = 127; p[4] = 64;
    p = f.header + 32 + 2048;
    p[0] = 10; p[1] = reverb ? 4 : 0; p[2] = 127; p[3] = (uint8_t)pan; p[4] = 60; p[7] = 127;
    p[12] = p[13] = 2;
    ps1_le16(p + 16, 0x000f); ps1_le16(p + 18, 0x5fc8);
    ps1_le16(p + 20, program); ps1_le16(p + 22, 1);
    ps1_le16(f.header + sizeof f.header - 510, sizeof f.body / 8);
    f.body[16] = 3; f.body[17] = 4;
    f.body[32] = 3; f.body[33] = 3;
    for (int i = 18; i < 32; ++i) f.body[i] = 0x77;
    for (int i = 34; i < 48; ++i) f.body[i] = 0x99;
    const uint8_t score[] = {
        'p','Q','E','S',0,0,0,1,1,0xe0,7,0xa1,0x20,4,2,
        0,0xc0,(uint8_t)program,1,0x90,60,127,0x78,60,0,0x82,0x68,0xff,0x2f,0
    };
    memcpy(f.score, score, sizeof score); f.score_bytes = sizeof score;
    return f;
}
#endif
