#ifndef RR_DECODECTX_H
#define RR_DECODECTX_H

// DecompressAssetBlock @ 0x0040e530 allocates this 0x20-byte record. The wrapper
// supplies the two buffers and sizes; InitializeDecompressor @ 0x0040e4d0 resets
// the offsets, written count and CRC before the PKWARE callbacks use it.
#pragma pack(push, 1)
struct DecodeContext {
    BYTE *pInput;          /* 0x00 */
    BYTE *pOutput;         /* 0x04 */
    DWORD dwInputOffset;  /* 0x08 */
    DWORD dwOutputOffset; /* 0x0c */
    DWORD dwInputLeft;    /* 0x10 */
    DWORD dwWritten;      /* 0x14 */
    DWORD dwOutputSize;   /* 0x18 */
    DWORD dwCrc;          /* 0x1c */
};
#pragma pack(pop)

#ifndef STATIC_ASSERT
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#if defined(_WIN64)
STATIC_ASSERT(sizeof(struct DecodeContext) == 0x28, DecodeContextSize);
#else
STATIC_ASSERT(sizeof(struct DecodeContext) == 0x20, DecodeContextSize);
#endif

#endif
