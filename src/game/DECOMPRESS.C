#include "../compat/upstream_declarations.h"
#include <windows.h>
#include <string.h>
#include "DECODECTX.H"

extern DWORD g_dwDecompressReadWrapPoint, g_dwDecompressReadCount;

// ReadDecompressorInput @ 0x0040e3c0 -- __fastcall(ECX = output, EDX = requested size), RET 4.
// Callback clamps to input remaining and wraps the progress counter at its limit.
// FUNCTION: ROADRASH 0x0040e3c0
DWORD __fastcall ReadDecompressorInput(void *pOutput, DWORD *pnSize, DWORD *pUserData)
{
    volatile struct DecodeContext *pContext = (volatile struct DecodeContext *)pUserData;
    DWORD nRemaining;
    nRemaining = pContext->dwInputLeft;
    if (!nRemaining) {
        return 0;
    }
    if (*pnSize > nRemaining) {
        *pnSize = nRemaining;
    }
    memcpy(pOutput, pContext->pInput + pContext->dwInputOffset, *pnSize);
    pContext->dwInputOffset += *pnSize;
    pContext->dwInputLeft -= *pnSize;
    g_dwDecompressReadCount += *pnSize;
    if (g_dwDecompressReadCount >= g_dwDecompressReadWrapPoint) {
        g_dwDecompressReadCount = 0;
    }
    return *pnSize;
}

#include <stdio.h>

// DecompressChunk @ 0x0040e440 -- __fastcall(ECX = input, EDX = size), RET 4.
// Exit remains an ordinary CALL in retail; successful writes update CRC and counts.
// The generic PKWARE callback passes an opaque DWORD pointer on the stack.
// FUNCTION: ROADRASH 0x0040e440
void __fastcall DecompressChunk(void *pInput, DWORD *pnSize, DWORD *pUserData)
{
    struct DecodeContext *pContext = (struct DecodeContext *)pUserData;
    DWORD *pdwCrc;

    if (*pnSize + pContext->dwWritten > pContext->dwOutputSize) {
        puts("Uncompressed data will overflow buffer. Increase size of buffer!");
        exit(1);
    }
    memcpy(pContext->pOutput + pContext->dwOutputOffset, pInput, *pnSize);
    pContext->dwOutputOffset += *pnSize;
    pContext->dwWritten += *pnSize;
    pdwCrc = &pContext->dwCrc;
    *pdwCrc = crc32((BYTE *)pInput, pnSize, pdwCrc);
}

#if defined(_WIN64)
#include "../compat/codec_workspace.h"
#else
#include "INPUT.H"
#endif

extern DWORD g_dwDecompressReadCount; // DECWORK.C, alongside the workspace
extern DWORD g_dwDecompressReadWrapPoint;
#if defined(_WIN64)
extern BYTE g_abHuffmanWorkspace[RR95_HUFFMAN_WORKSPACE_SIZE];
#else
extern BYTE g_abHuffmanWorkspace[0x3134];
#endif
typedef DWORD (__fastcall *DecodeReadFn)(void *, DWORD *, DWORD *);
typedef void (__fastcall *DecodeWriteFn)(void *, DWORD *, DWORD *);
DWORD __fastcall ReadDecompressorInput(void *, DWORD *, DWORD *);
void __fastcall DecompressChunk(void *, DWORD *, DWORD *);

// InitializeDecompressor @ 0x0040e4d0 -- __fastcall(ECX = context, EDX = expected CRC).
// Decoder result is a dword; checksum failure replaces only a successful result.
// FUNCTION: ROADRASH 0x0040e4d0
int __fastcall InitializeDecompressor(struct DecodeContext *pContext, DWORD dwExpectedCrc)
{
    DWORD nLimit;
    int nResult;
    pContext->dwInputOffset = 0;
    pContext->dwOutputOffset = 0;
    pContext->dwWritten = 0;
    pContext->dwCrc = 0xffffffff;
    g_dwDecompressReadCount = 0;
    nLimit = pContext->dwInputLeft;
    if (nLimit >= 0x2000) {
        nLimit = 0x2000;
    }
    g_dwDecompressReadWrapPoint = nLimit;
    nResult = explode(ReadDecompressorInput, DecompressChunk, g_abHuffmanWorkspace, (DWORD *)pContext);
    pContext->dwCrc = ~pContext->dwCrc;
    if (!nResult && dwExpectedCrc != pContext->dwCrc) {
        nResult = 3;
    }
    return nResult;
}

int __fastcall InitializeDecompressor(struct DecodeContext *, DWORD);

// DecompressAssetBlock @ 0x0040e530 -- __fastcall(ECX = input, EDX = packed length), RET 12.
// The 32-byte decoder context has only four fields initialized by this wrapper.
// FUNCTION: ROADRASH 0x0040e530
int __fastcall DecompressAssetBlock(void *pSource, DWORD nPacked, DWORD nMode,
                                    void *pDest, DWORD nSize)
{
    struct DecodeContext context;
    int nResult;
    context.dwInputLeft = nPacked;
    context.dwOutputSize = nSize;
    context.pInput = (BYTE *)pSource;
    context.pOutput = (BYTE *)pDest;
    nResult = InitializeDecompressor(&context, nMode);
    if (nResult) {
        puts("Error in compressed data!");
    }
    return nResult;
}

// DECWORK.C, DECWRAP.C and BINDLABEL.C now own the uninitialized decoder/label
// group. Their reverse common allocation keeps the retail neighbor offsets
// without storing this 0x3380-byte region as explicit zeros in the executable.

// The archive builder's half of the same record. EA's anniversary image keeps these
// five procedures among the four above, with their two messages beside the decoder's.
// Its incremental link prunes nothing; retail's reference pass drops every procedure
// nothing calls. Addresses below belong to the anniversary image; see
// tools/filecheck/compressor/README.md for verification and limits.
// The encoder uses the record the other way round: 0x14 counts the unpacked input
// still to read and 0x10 the packed bytes written.

#include <stdlib.h>

#define CMP_BUFFER_SIZE 0x8dd8
enum { CMP_BINARY, CMP_ASCII };

// ExplodeAssetBlockIntoBuffer @ 0x004157b0 reads this head before a block's data.
// The writer stores the unpacked data's CRC where that reader keeps DecompressAssetBlock's mode.
struct AssetBlock {
    DWORD dwSize;        /* 0x00, unpacked */
    DWORD dwPackedSize;  /* 0x04, the bytes that follow */
    DWORD dwCrc;         /* 0x08 */
    DWORD dwPacked;      /* 0x0c, nonzero when the data is compressed */
};

// ReadCompressorInput @ 0x00420160 (anniversary) -- __fastcall(ECX = output, EDX = requested size), RET 4.
// Clamps to the unpacked bytes left and folds what it hands the encoder into the CRC.
DWORD __fastcall ReadCompressorInput(void *pOutput, DWORD *pnSize, DWORD *pUserData)
{
    struct DecodeContext *pContext = (struct DecodeContext *)pUserData;
    DWORD nRemaining;
    DWORD *pdwCrc;
    nRemaining = pContext->dwWritten;
    if (!nRemaining) {
        return 0;
    }
    if (*pnSize > nRemaining) {
        *pnSize = nRemaining;
    }
    memcpy(pOutput, pContext->pInput + pContext->dwInputOffset, *pnSize);
    pContext->dwInputOffset += *pnSize;
    pContext->dwWritten -= *pnSize;
    pdwCrc = &pContext->dwCrc;
    *pdwCrc = crc32((BYTE *)pOutput, pnSize, pdwCrc);
    return *pnSize;
}

// WriteCompressorOutput @ 0x004202a0 (anniversary) -- __fastcall(ECX = input, EDX = size), RET 4.
// Overflow exits as the decoder's writer does; packed output carries no CRC of its own.
void __fastcall WriteCompressorOutput(void *pInput, DWORD *pnSize, DWORD *pUserData)
{
    struct DecodeContext *pContext = (struct DecodeContext *)pUserData;
    if (*pnSize + pContext->dwInputLeft > pContext->dwOutputSize) {
        puts("Compressed data will overflow buffer. Increase size of buffer!");
        exit(1);
    }
    memcpy(pContext->pOutput + pContext->dwOutputOffset, pInput, *pnSize);
    pContext->dwOutputOffset += *pnSize;
    pContext->dwInputLeft += *pnSize;
}

// CompressBuffer @ 0x00420380 (anniversary) -- __fastcall(ECX = context, EDX = type), RET 4.
// The packed count is cleared before the workspace allocation, so a failed allocation
// returns -1 with only that field changed.
int __fastcall CompressBuffer(struct DecodeContext *pContext, DWORD dwType, DWORD dwDictSize)
{
    void *pWorkspace;
    int nResult;
    pContext->dwInputLeft = 0;
#if defined(_WIN64)
    pWorkspace = malloc(RR95_IMPLODE_WORKSPACE_SIZE);
#else
    pWorkspace = malloc(CMP_BUFFER_SIZE);
#endif
    if (!pWorkspace) {
        return -1;
    }
    pContext->dwInputOffset = 0;
    pContext->dwOutputOffset = 0;
    pContext->dwCrc = 0xffffffff;
    nResult = implode(ReadCompressorInput, WriteCompressorOutput, pWorkspace, (DWORD *)pContext,
                      &dwType, &dwDictSize);
    pContext->dwCrc = ~pContext->dwCrc;
    free(pWorkspace);
    return nResult;
}

// WritePackedAssetBlock @ 0x0041fef0 (anniversary) -- __fastcall(ECX unused, EDX = data), RET 8.
// Packs into a buffer the size of the input, then writes the head and the packed bytes.
// Returns the file position's advance. The anniversary build inlines CompressBuffer here.
long __fastcall WritePackedAssetBlock(DWORD dwUnused, void *pData, DWORD nSize, FILE *pFile)
{
    struct DecodeContext context;
    struct AssetBlock block;
    long nStart;
    nStart = ftell(pFile);
    context.pInput = (BYTE *)pData;
    context.dwWritten = nSize;
    context.dwOutputSize = nSize;
    context.pOutput = (BYTE *)malloc(nSize);
    if (!context.pOutput) {
        puts("Unable to allocate destination buffer.");
        exit(1);
    }
    CompressBuffer(&context, CMP_BINARY, 0x1000);
    block.dwSize = nSize;
    block.dwPackedSize = context.dwInputLeft;
    block.dwCrc = context.dwCrc;
    block.dwPacked = 1;
    fwrite(&block, 1, sizeof(block), pFile);
    fwrite(context.pOutput, 1, block.dwPackedSize, pFile);
    free(context.pOutput);
    return ftell(pFile) - nStart;
}

// WriteStoredAssetBlock @ 0x00420050 (anniversary) -- __fastcall(ECX unused, EDX = data), RET 8.
// A stored block: the packed size is the size, and the CRC and packed flag are zero.
long __fastcall WriteStoredAssetBlock(DWORD dwUnused, void *pData, DWORD nSize, FILE *pFile)
{
    struct AssetBlock block;
    long nStart;
    nStart = ftell(pFile);
    block.dwSize = nSize;
    block.dwPackedSize = nSize;
    block.dwCrc = 0;
    block.dwPacked = 0;
    fwrite(&block, 1, sizeof(block), pFile);
    fwrite(pData, 1, block.dwPackedSize, pFile);
    return ftell(pFile) - nStart;
}
