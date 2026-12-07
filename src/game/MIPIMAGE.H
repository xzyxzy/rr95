#ifndef RR_MIPIMAGE_H
#define RR_MIPIMAGE_H

// A MIP image's 12-byte frame record: its pixels, an offset from dwBase until relocated.
struct MipFrame {
    BYTE *pPixels;           // 0x00
    DWORD adwUnused04[2];    // 0x04
};

// A MIP image, as a dynamic frame's tail (DYNFRAME.H, from dwMipBase) or a .MIP file.
struct MipImage {
    DWORD dwBase;                // 0x00, zero; the frame offsets count from here
    int nWidth;                  // 0x04
    int nHeight;                 // 0x08
    int nFrameCount;             // 0x0c
    DWORD dwFlatColor;           // 0x10
    DWORD adwUnusedMasks[2];     // 0x14
    struct MipFrame aFrames[1];  // 0x1c
};

#endif
