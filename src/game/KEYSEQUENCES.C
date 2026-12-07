#include <windows.h>

// Encoded key-command byte pairs @ 0x00463460..0x0046351f, including the
// individual zero terminators. Retail places the pack-name strings next,
// before the nitro parameters and dispatch tables, so keep this data owner
// before PACKNAME and KEYCOMMAND in the native link.
// GLOBAL: ROADRASH 0x00463460
char g_szKeyCommandSequences[0xc0] = {
    25,89,22,83,77,25,44,58,4,110,93,4,48,54,94,8,0,0,0,0,
    72,34,17,80,63,51,56,41,39,77,81,16,29,72,0,0,
    103,14,73,37,16,87,99,5,2,31,0,0,
    94,5,50,47,48,60,28,80,8,95,63,38,62,49,8,106,38,65,25,76,44,2,0,0,
    65,39,66,35,19,86,37,73,33,89,0,0,
    92,15,31,8,54,62,61,43,27,90,1,109,103,4,14,19,0,0,0,0,
    34,82,101,3,45,74,33,64,21,78,36,71,5,28,0,0,
    19,96,31,81,3,108,90,21,90,20,27,6,0,0,0,0,
    16,82,90,24,56,49,67,31,42,59,5,8,0,0,0,0,
    62,59,47,54,70,45,22,22,109,2,28,71,3,96,24,81,7,95,87,14,59,55,5,8,0,0,0,0,
    43,77,15,106,72,50,108,14,120,1,0,0
};
