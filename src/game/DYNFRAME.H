#ifndef RR_DYNFRAME_H
#define RR_DYNFRAME_H

// A dynamic frame (DYNAMIC_FRAME_MAGIC): a header over a MIP image. The source rectangle's right and
// bottom are inclusive; the image's 12-byte frame records start at pPixels.
#define DYNAMIC_FRAME_MAGIC 12345678
#define DYNAMIC_FRAME_RECORD_DWORDS 3
struct DynamicFrame {
    DWORD dwMagic;         // 0x00
    short nLeft;           // 0x04
    short nTop;            // 0x06
    short nRight;          // 0x08
    short nBottom;         // 0x0a
    DWORD dwFlags;         // 0x0c
    DWORD adwFrameData[3]; // 0x10
    DWORD dwMipBase;       // 0x1c, the MIP image from here; its level offsets count from this dword, which is 0 and never read
    int nWidth;            // 0x20
    int nHeight;           // 0x24
    int nFrameCount;       // 0x28
    DWORD dwFlatColor;     // 0x2c, the palette index RasterizeQuadQueue fills with when g_dwFlatPolygonMask selects the flat path
    DWORD adwUnusedMasks[2]; // 0x30, 2^count - 1 and -2^(count + 1), the first level's mask pair; never read
    BYTE *pPixels;         // 0x38, the first frame record's pixels
#if defined(_WIN64)
    BYTE **ppMipPixels;         // 0x38, the first frame record's pixels
#endif
};

#endif
