#if defined(_WIN64)
#include "../compat/codec_workspace.h"
#else
#include <windows.h>
#endif
#include <stddef.h>
#include "CRCTABLE.H"
#include "HUFFTAB.H"

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

// Every name declared ahead of the functions, parameter names included, sets the
// declaration count the decoder functions below match at.
typedef DWORD (__fastcall *DecodeReadFn)(void *pBuffer, DWORD *pnSize, DWORD *pContext);
typedef void (__fastcall *DecodeWriteFn)(void *pBuffer, DWORD *pnSize, DWORD *pContext);

#pragma pack(push, 1)
#define HUFFMAN_TABLE_ENTRIES 256

typedef struct HuffmanState {
    DWORD _pad000; // 0x0000
    DWORD dwLiteralMode; // 0x0004
    DWORD dwOutputPos; // 0x0008
    DWORD dwDictionaryBits; // 0x000c
    DWORD dwDistanceMask; // 0x0010
    DWORD dwBitBuffer; // 0x0014
    DWORD dwBitCount; // 0x0018
    DWORD dwInputPos; // 0x001c
    DWORD dwInputSize; // 0x0020
    DWORD *pContext; // 0x0024
    DecodeReadFn pfnRead; // 0x0028
    DecodeWriteFn pfnWrite; // 0x002c
    BYTE abWindow[0x2204]; // 0x0030
    BYTE abInput[0x800]; // 0x2234
    BYTE abDistanceTable[256]; // 0x2a34
    BYTE abLengthTable[256]; // 0x2b34
    BYTE abLiteralTable0[HUFFMAN_TABLE_ENTRIES]; // 0x2c34
    BYTE abLiteralTable4[HUFFMAN_TABLE_ENTRIES]; // 0x2d34
    BYTE abLiteralTable6[128]; // 0x2e34
    BYTE abLiteralTable8[HUFFMAN_TABLE_ENTRIES]; // 0x2eb4
    BYTE abLiteralBits[256]; // 0x2fb4
    BYTE abDistanceBits[64]; // 0x30b4
    BYTE abLengthBits[16]; // 0x30f4
    BYTE abExtraBits[16]; // 0x3104
    WORD awLengthBase[16]; // 0x3114
} HuffmanState;
#pragma pack(pop)
#if defined(_WIN64)
STATIC_ASSERT(sizeof(HuffmanState) == RR95_HUFFMAN_WORKSPACE_SIZE, HuffmanStateSize);
STATIC_ASSERT(offsetof(HuffmanState, abInput) == 0x2240, HuffmanInputOffset);
#else
STATIC_ASSERT(sizeof(HuffmanState) == 0x3134, HuffmanStateSize);
STATIC_ASSERT(offsetof(HuffmanState, abInput) == 0x2234, HuffmanInputOffset);
#endif

enum { CMP_BINARY, CMP_ASCII };
enum { HUFFMAN_MATCH = 0x100, HUFFMAN_END = 0x305, HUFFMAN_ERROR = 0x306 };
DWORD __fastcall crc32(BYTE *pBytes, DWORD *pnSize, DWORD *pdwCrc);
int __fastcall explode(DecodeReadFn pfnRead, DecodeWriteFn pfnWrite,
                       void *pWorkspace, DWORD *pContext);
DWORD __fastcall DecompressHuffmanData(HuffmanState *pState);
DWORD __fastcall ReadHuffmanSymbol(HuffmanState *pState);
DWORD __fastcall ReadHuffmanDistance(HuffmanState *pState, DWORD nLength);
int __fastcall ReadHuffmanBits(HuffmanState *pState, DWORD nBits);
void __fastcall BuildHuffmanCodeTable(int nCount, BYTE *pBits, BYTE *pCodes, BYTE *pTable);
void __fastcall OptimizeHuffmanTable(HuffmanState *pState);
void __fastcall CopyMemoryBlock(BYTE *pDest, BYTE *pSource, DWORD nBytes);

// crc32 @ 0x004555a0 -- __fastcall(ECX = bytes, EDX = length pointer), RET 4.
// A reflected CRC32 update over the bytes, through g_adwCrc32Table.
// FUNCTION: ROADRASH 0x004555a0
DWORD __fastcall crc32(BYTE *pBytes, DWORD *pnSize, DWORD *pdwCrc)
{
    DWORD dwCrc;
    int nRemaining;
    dwCrc = *pdwCrc;
    nRemaining = *pnSize;
    while (nRemaining--) {
        dwCrc = g_adwCrc32Table[(*pBytes++ ^ dwCrc) & 0xff] ^ (dwCrc >> 8);
    }
    return dwCrc;
}

// explode @ 0x004555e0 -- __fastcall(ECX = read, EDX = write), RET 8.
// FUNCTION: ROADRASH 0x004555e0
int __fastcall explode(DecodeReadFn pfnRead, DecodeWriteFn pfnWrite,
                       void *pWorkspace, DWORD *pContext)
{
    HuffmanState *pState = (HuffmanState *)pWorkspace;
    pState->pfnRead = pfnRead;
    pState->pfnWrite = pfnWrite;
    pState->pContext = pContext;
    pState->dwInputPos = 0x800;
    pState->dwInputSize = pState->pfnRead(pState->abInput, &pState->dwInputPos, pState->pContext);
    if (pState->dwInputSize <= 4) return 3;

    pState->dwLiteralMode = pState->abInput[0];
    pState->dwDictionaryBits = pState->abInput[1];
    pState->dwBitBuffer = pState->abInput[2];
    pState->dwBitCount = 0;
    pState->dwInputPos = 3;
    if (pState->dwDictionaryBits < 4 || pState->dwDictionaryBits > 6) return 1;
    pState->dwDistanceMask = 0xffff >> (16 - pState->dwDictionaryBits);
    if (pState->dwLiteralMode != CMP_BINARY) {
        if (pState->dwLiteralMode != CMP_ASCII) return 2;
        CopyMemoryBlock(pState->abLiteralBits, g_abLiteralCodeLengths, 256);
        OptimizeHuffmanTable(pState);
    }
    CopyMemoryBlock(pState->abLengthBits, g_abLengthCodeLengths, 16);
    BuildHuffmanCodeTable(16, pState->abLengthBits, g_abLengthCodes, pState->abLengthTable);
    CopyMemoryBlock(pState->abExtraBits, g_abLengthExtraBits, 16);
    CopyMemoryBlock((BYTE *)pState->awLengthBase, (BYTE *)g_awLengthBase, 32);
    CopyMemoryBlock(pState->abDistanceBits, g_abDistCodeLengths, 64);
    BuildHuffmanCodeTable(64, pState->abDistanceBits, g_abDistCodes, pState->abDistanceTable);
    return DecompressHuffmanData(pState) == HUFFMAN_ERROR ? 4 : 0;
}

// DecompressHuffmanData @ 0x00455750 -- __fastcall(ECX = decoder state).
// FUNCTION: ROADRASH 0x00455750
DWORD __fastcall DecompressHuffmanData(HuffmanState *pState)
{
    DWORD nSymbol;
    DWORD nBytes;
    DWORD nDistance;
    BYTE *pSource;
    BYTE *pDest;

    pState->dwOutputPos = 0x1000;
    while ((nSymbol = ReadHuffmanSymbol(pState)) < HUFFMAN_END) {
        if (nSymbol < HUFFMAN_MATCH) {
            pState->abWindow[pState->dwOutputPos++] = (BYTE)nSymbol;
        } else {
            nSymbol -= 0xfe;
            nDistance = ReadHuffmanDistance(pState, nSymbol);
            if (!nDistance) {
                nSymbol = HUFFMAN_ERROR;
                break;
            }
            pDest = pState->abWindow + pState->dwOutputPos;
            pSource = pDest - nDistance;
            pState->dwOutputPos += nSymbol;
            do {
                *pDest++ = *pSource++;
            } while (--nSymbol);
        }
        if (pState->dwOutputPos >= 0x2000) {
            nSymbol = 0x1000;
            pState->pfnWrite(pState->abWindow + 0x1000, &nSymbol, pState->pContext);
            CopyMemoryBlock(pState->abWindow, pState->abWindow + 0x1000,
                            pState->dwOutputPos - 0x1000);
            pState->dwOutputPos -= 0x1000;
        }
    }
    nBytes = pState->dwOutputPos - 0x1000;
    pState->pfnWrite(pState->abWindow + 0x1000, &nBytes, pState->pContext);
    return nSymbol;
}

// ReadHuffmanSymbol @ 0x00455840 -- __fastcall(ECX = decoder state).
// FUNCTION: ROADRASH 0x00455840
DWORD __fastcall ReadHuffmanSymbol(HuffmanState *pState)
{
    DWORD nSymbol;
    DWORD nExtra;
    BYTE nBits;

    if (pState->dwBitBuffer & 1) {
        if (ReadHuffmanBits(pState, 1)) return HUFFMAN_ERROR;
        nSymbol = pState->abLengthTable[pState->dwBitBuffer & 0xff];
        if (ReadHuffmanBits(pState, pState->abLengthBits[nSymbol])) return HUFFMAN_ERROR;
        nBits = pState->abExtraBits[nSymbol];
        if (nBits) {
            nExtra = ((1U << nBits) - 1) & pState->dwBitBuffer;
            if (ReadHuffmanBits(pState, nBits) && nSymbol + nExtra != 0x10e) {
                return HUFFMAN_ERROR;
            }
            nSymbol = pState->awLengthBase[nSymbol] + nExtra;
        }
        nSymbol += HUFFMAN_MATCH;
    } else {
        if (ReadHuffmanBits(pState, 1)) return HUFFMAN_ERROR;
        if (!pState->dwLiteralMode) {
            nSymbol = pState->dwBitBuffer & 0xff;
            if (ReadHuffmanBits(pState, 8)) return HUFFMAN_ERROR;
        } else {
            if (pState->dwBitBuffer & 0xff) {
                nSymbol = pState->abLiteralTable0[pState->dwBitBuffer & 0xff];
                if (nSymbol == 0xff) {
                    if (pState->dwBitBuffer & 0x3f) {
                        if (ReadHuffmanBits(pState, 4)) return HUFFMAN_ERROR;
                        nSymbol = pState->abLiteralTable4[pState->dwBitBuffer & 0xff];
                    } else {
                        if (ReadHuffmanBits(pState, 6)) return HUFFMAN_ERROR;
                        nSymbol = pState->abLiteralTable6[pState->dwBitBuffer & 0x7f];
                    }
                }
            } else {
                if (ReadHuffmanBits(pState, 8)) return HUFFMAN_ERROR;
                nSymbol = pState->abLiteralTable8[pState->dwBitBuffer & 0xff];
            }
            if (ReadHuffmanBits(pState, pState->abLiteralBits[nSymbol])) return HUFFMAN_ERROR;
        }
    }
    return nSymbol;
}

// ReadHuffmanDistance @ 0x004559f0 -- __fastcall(ECX = state, EDX = match length).
// Returns the 1-based match distance, or 0 when the input runs out.
// FUNCTION: ROADRASH 0x004559f0
DWORD __fastcall ReadHuffmanDistance(HuffmanState *pState, DWORD nLength)
{
    DWORD nDistance = pState->abDistanceTable[pState->dwBitBuffer & 0xff];
    if (ReadHuffmanBits(pState, pState->abDistanceBits[nDistance])) return 0;
    if (nLength == 2) {
        nDistance <<= 2;
        nDistance |= pState->dwBitBuffer & 3;
        if (ReadHuffmanBits(pState, 2)) return 0;
    } else {
        nDistance <<= pState->dwDictionaryBits;
        nDistance |= pState->dwDistanceMask & pState->dwBitBuffer;
        if (ReadHuffmanBits(pState, pState->dwDictionaryBits)) return 0;
    }
    return nDistance + 1;
}

// ReadHuffmanBits @ 0x00455a70 -- __fastcall(ECX = state, EDX = bits to consume).
// FUNCTION: ROADRASH 0x00455a70
int __fastcall ReadHuffmanBits(HuffmanState *pState, DWORD nBits)
{
    DWORD nAvailable = pState->dwBitCount;
    if (nAvailable >= nBits) {
        pState->dwBitBuffer >>= nBits;
        pState->dwBitCount = nAvailable - nBits;
        return 0;
    }
    pState->dwBitBuffer >>= nAvailable;
    if (pState->dwInputPos == pState->dwInputSize) {
        pState->dwInputPos = 0x800;
        pState->dwInputSize = pState->pfnRead(pState->abInput, &pState->dwInputPos, pState->pContext);
        if (!pState->dwInputSize) return 1;
        pState->dwInputPos = 0;
    }
#if defined(_WIN64)
    pState->dwBitBuffer |= (DWORD)pState->abInput[pState->dwInputPos++] << 8;
#else
    pState->dwBitBuffer |= (DWORD)*(BYTE *)((DWORD)pState->abInput + pState->dwInputPos++) << 8;
#endif
    pState->dwBitBuffer >>= nBits - pState->dwBitCount;
    pState->dwBitCount = pState->dwBitCount - nBits + 8;
    return 0;
}

// BuildHuffmanCodeTable @ 0x00455b00 -- __fastcall(ECX = count, EDX = bit lengths), RET 8.
// FUNCTION: ROADRASH 0x00455b00
void __fastcall BuildHuffmanCodeTable(int nCount, BYTE *pBits, BYTE *pCodes, BYTE *pTable)
{
    DWORD nCode;
    DWORD nStep;
    int nIndex;
    for (nIndex = nCount - 1; nIndex >= 0; nIndex--) {
        nStep = 1U << pBits[nIndex];
        nCode = pCodes[nIndex];
        do {
            pTable[nCode] = (BYTE)nIndex;
            nCode += nStep;
        } while (nCode < HUFFMAN_TABLE_ENTRIES);
    }
}

// OptimizeHuffmanTable @ 0x00455b40 -- __fastcall(ECX = decoder state).
// FUNCTION: ROADRASH 0x00455b40
void __fastcall OptimizeHuffmanTable(HuffmanState *pState)
{
    int nIndex;
    int nStep;
    DWORD nCode;
    HuffmanState *pS = pState;
    BYTE *pBits;

    for (nIndex = 255; nIndex >= 0; nIndex--) {
        pBits = pS->abLiteralBits + nIndex;
        if (*pBits <= 8) {
            nStep = 1 << *pBits;
            nCode = g_awLiteralCodes[nIndex];
            do {
                pS->abLiteralTable0[nCode] = (BYTE)nIndex;
                nCode += nStep;
            } while (nCode < HUFFMAN_TABLE_ENTRIES);
        } else if (g_awLiteralCodes[nIndex] & 0xff) {
            pS->abLiteralTable0[g_awLiteralCodes[nIndex] & 0xff] = 0xff;
            if (g_awLiteralCodes[nIndex] & 0x3f) {
                *pBits -= 4;
                nStep = 1 << *pBits;
                nCode = g_awLiteralCodes[nIndex] >> 4;
                do {
                    pS->abLiteralTable4[nCode] = (BYTE)nIndex;
                    nCode += nStep;
                } while (nCode < HUFFMAN_TABLE_ENTRIES);
            } else {
                *pBits -= 6;
                nStep = 1 << *pBits;
                nCode = g_awLiteralCodes[nIndex] >> 6;
                do {
                    pS->abLiteralTable6[nCode] = (BYTE)nIndex;
                    nCode += nStep;
                } while (nCode < sizeof(pS->abLiteralTable6));
            }
        } else {
            *pBits -= 8;
            nStep = 1 << *pBits;
            nCode = g_awLiteralCodes[nIndex] >> 8;
            do {
                pS->abLiteralTable8[nCode] = (BYTE)nIndex;
                nCode += nStep;
            } while (nCode < HUFFMAN_TABLE_ENTRIES);
        }
    }
}

// CopyMemoryBlock @ 0x00455c40 -- __fastcall(ECX = destination, EDX = source), RET 4.
// FUNCTION: ROADRASH 0x00455c40
void __fastcall CopyMemoryBlock(BYTE *pDest, BYTE *pSource, DWORD nBytes)
{
    DWORD nDwords = nBytes >> 2;
    while (nDwords) {
        *(DWORD *)pDest = *(DWORD *)pSource;
        pSource += 4;
        pDest += 4;
        --nDwords;
    }
    nBytes &= 3;
    while (nBytes) {
        *pDest++ = *pSource++;
        --nBytes;
    }
}

// The library's copyright string follows the decoder's tables. This copy ends
// "Reserved." where the two in IMPLODE.C end "Reserved".
// GLOBAL: ROADRASH 0x00477a20
char g_szDclExplodeCopyright[] = "PKWARE Data Compression Library for Win32\r\nCopyright 1989-1995 PKWARE Inc.  All Rights Reserved.\r\nPatent No. 5,051,745\r\nPKWARE Data Compression Library Reg. U.S. Pat. and Tm. Off.\r\nVersion 1.11";
