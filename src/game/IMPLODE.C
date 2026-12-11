// PKWARE DCL 1.11 encoder routines and the retained CRC/encoder data owner.
// Compiled with VC2 in the normal build. Code addresses below belong to EA's
// anniversary image; GLOBAL annotations retain the ROADRASH.EXE data addresses.
// See tools/filecheck/encoder/README.md for verification and provenance.
//
// Function and local declaration order are load-bearing with unmodified VC2. There
// are no dummy declarations, inline-assembly replacements, or post-compile patches.

#if defined(_WIN64)
#include "../compat/codec_workspace.h"
#else
#include <windows.h>
#endif
#include <stddef.h>

typedef DWORD (__fastcall *EncodeReadFn)(void *pBuffer, DWORD *pnSize, DWORD *pContext);
typedef void (__fastcall *EncodeWriteFn)(void *pBuffer, DWORD *pnSize, DWORD *pContext);

// Other entry points of the same DCL API, also present in retail.
DWORD __fastcall crc32(BYTE *pBytes, DWORD *pnSize, DWORD *pdwCrc);
int __fastcall explode(EncodeReadFn pfnRead, EncodeWriteFn pfnWrite,
                       void *pWorkspace, DWORD *pContext);

#pragma pack(push, 1)
typedef struct ImplodeState {
    DWORD dwDistance; // 0x0000
    DWORD dwOutputBytes; // 0x0004
    DWORD dwOutputBits; // 0x0008
    DWORD dwDictionaryBits; // 0x000c
    DWORD dwDistanceMask; // 0x0010
    DWORD dwLiteralMode; // 0x0014
    DWORD dwDictionarySize; // 0x0018
    BYTE abDistanceBits[0x40]; // 0x001c
    BYTE abDistanceCodes[0x40]; // 0x005c
    BYTE abCodeBits[0x306]; // 0x009c
    WORD awCodes[0x306]; // 0x03a2
    BYTE _pad09ae[0x09b0 - 0x09ae]; // 0x09ae .. 0x09af
    DWORD *pContext; // 0x09b0
    EncodeReadFn pfnRead; // 0x09b4
    EncodeWriteFn pfnWrite; // 0x09b8
    short awPrefix[0x204]; // 0x09bc
    BYTE _pad0dc4[0x0dc8 - 0x0dc4]; // 0x0dc4 .. 0x0dc7
    WORD awHashIndex[0x900]; // 0x0dc8
    BYTE _pad1fc8[0x1fca - 0x1fc8]; // 0x1fc8 .. 0x1fc9, outside the hash loops
    BYTE abOutput[0x802]; // 0x1fca
    BYTE abWindow[0x2204]; // 0x27cc
    WORD awHashOffsets[0x2204]; // 0x49d0
} ImplodeState;
#pragma pack(pop)

enum { CMP_BINARY, CMP_ASCII };
#define BYTE_PAIR_HASH(p) ((p)[0] * 4 + (p)[1] * 5)
// Declarations and definitions have separate orders. VC2 uses declaration numbers when
// ordering the two length-table operands; the definitions below retain the retail data image.
extern BYTE g_abImplodeDistCodeLengths[64];
extern BYTE g_abImplodeDistCodes[64];
extern BYTE g_abImplodeLengthCodeLengths[16];
extern BYTE g_abImplodeLengthExtraBits[16];
extern BYTE g_abImplodeLengthCodes[16];
extern BYTE g_abImplodeLiteralCodeLengths[256];
extern WORD g_awImplodeLiteralCodes[256];
extern char g_szDclImplodeCopyright[];

int __fastcall implode(EncodeReadFn pfnRead, EncodeWriteFn pfnWrite, void *pWorkspace,
                       DWORD *pContext, DWORD *pType, DWORD *pDictSize);
void __fastcall WriteCmpData(ImplodeState *pState);
DWORD __fastcall FindRep(ImplodeState *pState, BYTE *pInput);
void __fastcall OutputBits(ImplodeState *pState, DWORD nBits, DWORD dwBits);
void __fastcall CopyImplodeMemory(BYTE *pDest, BYTE *pSource, DWORD nBytes);
void __fastcall FillImplodeMemory(BYTE *pDest, BYTE nValue, DWORD nBytes);
void __fastcall FlushBuf(ImplodeState *pState);
void __fastcall SortBuffer(ImplodeState *pState, BYTE *pBegin, BYTE *pEnd);

// implode @ 0x0040afb0 (anniversary) -- __fastcall(ECX = read callback, EDX = write callback), RET 16.
// Builds literal/length codes, copies distance tables, then drives the encoder. The literal
// code is derived from its index; VC2 creates the observed WORD induction value itself.
int __fastcall implode(EncodeReadFn pfnRead, EncodeWriteFn pfnWrite, void *pWorkspace,
                       DWORD *pContext, DWORD *pType, DWORD *pDictSize)
{
    ImplodeState *pState = (ImplodeState *)pWorkspace;
    DWORD nSymbol;
    DWORD nIndex;
    DWORD nExtra;

    pState->pfnRead = pfnRead;
    pState->pfnWrite = pfnWrite;
    pState->dwDictionarySize = *pDictSize;
    pState->dwLiteralMode = *pType;
    pState->pContext = pContext;
    pState->dwDictionaryBits = 4;
    pState->dwDistanceMask = 0x0f;
    switch (*pDictSize) {
    case 0x1000:
        pState->dwDictionaryBits++;
        pState->dwDistanceMask |= 0x20;
    case 0x800:
        pState->dwDictionaryBits++;
        pState->dwDistanceMask |= 0x10;
    case 0x400:
        break;
    default:
        return 1;
    }
    switch (*pType) {
    case CMP_BINARY:
        for (nSymbol = 0; nSymbol < 0x100; nSymbol++) {
            pState->abCodeBits[nSymbol] = 9;
            pState->awCodes[nSymbol] = (WORD)(nSymbol * 2);
        }
        break;
    case CMP_ASCII:
        for (nSymbol = 0; nSymbol < 0x100; nSymbol++) {
            pState->abCodeBits[nSymbol] = (BYTE)(g_abImplodeLiteralCodeLengths[nSymbol] + 1);
            pState->awCodes[nSymbol] = (WORD)(g_awImplodeLiteralCodes[nSymbol] * 2);
        }
        break;
    default:
        return 2;
    }
    for (nIndex = 0; nIndex < 0x10; nIndex++) {
        for (nExtra = 0; nExtra < (DWORD)(1 << g_abImplodeLengthExtraBits[nIndex]);) {
            pState->abCodeBits[nSymbol] = (BYTE)(g_abImplodeLengthExtraBits[nIndex] + g_abImplodeLengthCodeLengths[nIndex] + 1);
            pState->awCodes[nSymbol++] = (WORD)((nExtra++ << (g_abImplodeLengthCodeLengths[nIndex] + 1)) |
                                                (g_abImplodeLengthCodes[nIndex] * 2) | 1);
        }
    }
    CopyImplodeMemory(pState->abDistanceCodes, g_abImplodeDistCodes, 0x40);
    CopyImplodeMemory(pState->abDistanceBits, g_abImplodeDistCodeLengths, 0x40);
    WriteCmpData(pState);
    return 0;
}

// WriteCmpData @ 0x0040b1b0 (anniversary) -- __fastcall(ECX = encoder workspace).
// Streams dictionary windows, chooses current versus look-ahead matches, and emits the
// end marker. The local declaration order preserves VC2 operand ordering and allocation.
void __fastcall WriteCmpData(ImplodeState *pState)
{
    DWORD nSize;
    DWORD bEnded;
    DWORD nTotal;
    DWORD nRead;
    DWORD nSaveDistance;
    DWORD nPhase;
    DWORD nLeft;
    DWORD nLength;
    DWORD nSaveLength;
    BYTE *pInput;
    BYTE *pEnd;

    nPhase = 0;
    bEnded = 0;
    pInput = pState->abWindow + pState->dwDictionarySize + 0x204;
    pState->abOutput[0] = (BYTE)pState->dwLiteralMode;
    pState->abOutput[1] = (BYTE)pState->dwDictionaryBits;
    pState->dwOutputBytes = 2;
    FillImplodeMemory(pState->abOutput + 2, 0, sizeof(pState->abOutput) - 2);
    pState->dwOutputBits = 0;

    while (!bEnded) {
        nLeft = 0x1000;
        nTotal = 0;
        while (nLeft) {
            nSize = nLeft;
            nRead = pState->pfnRead(pState->abWindow + pState->dwDictionarySize + nTotal + 0x204, &nSize, pState->pContext);
            if (!nRead) {
                if (!nTotal && !nPhase) {
                    OutputBits(pState, pState->abCodeBits[0x305], pState->awCodes[0x305]);
                    if (pState->dwOutputBits) pState->dwOutputBytes++;
                    pState->pfnWrite(pState->abOutput, &pState->dwOutputBytes, pState->pContext);
                    return;
                }
                bEnded = 1;
                break;
            }
            nTotal += nRead;
            nLeft -= nRead;
        }
        pEnd = pState->abWindow + pState->dwDictionarySize + nTotal;
        if (bEnded) pEnd += 0x204;
        switch (nPhase) {
        case 0:
            SortBuffer(pState, pInput, pEnd + 1);
            nPhase++;
            if (pState->dwDictionarySize != 0x1000) nPhase++;
            break;
        case 1:
            SortBuffer(pState, pInput - pState->dwDictionarySize + 0x204, pEnd + 1);
            nPhase++;
            break;
        default:
            SortBuffer(pState, pInput - pState->dwDictionarySize, pEnd + 1);
            break;
        }
        while (pInput < pEnd) {
            nLength = FindRep(pState, pInput);
            while (nLength) {
                if (nLength == 2 && pState->dwDistance >= 0x100) break;
                if (bEnded && pInput + nLength > pEnd) {
                    nLength = pEnd - pInput;
                    if (nLength < 2) break;
                    if (nLength == 2 && pState->dwDistance >= 0x100) break;
                    goto flush;
                }
                if (nLength >= 8 || pEnd <= pInput + 1) goto flush;
                nSaveLength = nLength;
                nSaveDistance = pState->dwDistance;
                nLength = FindRep(pState, pInput + 1);
                if (nSaveLength < nLength && (nLength > nSaveLength + 1 || nSaveDistance > 0x80)) {
                    OutputBits(pState, pState->abCodeBits[*pInput], pState->awCodes[*pInput]);
                    pInput++;
                    continue;
                }
                nLength = nSaveLength;
                pState->dwDistance = nSaveDistance;
            flush:
                OutputBits(pState, pState->abCodeBits[nLength + 0xfe], pState->awCodes[nLength + 0xfe]);
                if (nLength == 2) {
                    OutputBits(pState, pState->abDistanceBits[pState->dwDistance >> 2],
                               pState->abDistanceCodes[pState->dwDistance >> 2]);
                    OutputBits(pState, 2, pState->dwDistance & 3);
                } else {
                    OutputBits(pState, pState->abDistanceBits[pState->dwDistance >> pState->dwDictionaryBits],
                               pState->abDistanceCodes[pState->dwDistance >> pState->dwDictionaryBits]);
                    OutputBits(pState, pState->dwDictionaryBits, pState->dwDistanceMask & pState->dwDistance);
                }
                pInput += nLength;
                goto next;
            }
            OutputBits(pState, pState->abCodeBits[*pInput], pState->awCodes[*pInput]);
            pInput++;
        next:;
        }
        if (!bEnded) {
            CopyImplodeMemory(pState->abWindow, pState->abWindow + 0x1000, pState->dwDictionarySize + 0x204);
            pInput -= 0x1000;
        }
    }
    OutputBits(pState, pState->abCodeBits[0x305], pState->awCodes[0x305]);
    if (pState->dwOutputBits) pState->dwOutputBytes++;
    pState->pfnWrite(pState->abOutput, &pState->dwOutputBytes, pState->pContext);
}

// FindRep @ 0x0040b5c0 (anniversary) -- __fastcall(ECX = workspace, EDX = input cursor).
// Finds a bounded match through the hash-index chains, switching to prefix-table search for
// longer matches. One candidate-length variable spans both phases; splitting it changes code.
DWORD __fastcall FindRep(ImplodeState *pState, BYTE *pInput)
{
    int nLength = 1;
    BYTE *pPrev;
    BYTE *pLimit;
    int nLength2;
    DWORD nOffsetIndex;
    BYTE *pMatch;
    DWORD nMinOffset;
    BYTE *pScan;
    short nPrefix;
    DWORD nHash;
    BYTE *pPrevEnd;
    short nPos;
    WORD *pOffsets;
    WORD *pHashOffsets;

    nHash = BYTE_PAIR_HASH(pInput);
    nOffsetIndex = pState->awHashIndex[nHash];
    nMinOffset = pInput - pState->dwDictionarySize - pState->abWindow + 1;
    pHashOffsets = pState->awHashOffsets + nOffsetIndex;
    if (*pHashOffsets < nMinOffset) {
        do {
            pHashOffsets++;
            nOffsetIndex++;
        } while (*pHashOffsets < nMinOffset);
        pState->awHashIndex[nHash] = (WORD)nOffsetIndex;
    }
    pLimit = pInput - 1;
    pPrev = pState->abWindow + pState->awHashOffsets[nOffsetIndex];
    if (pPrev >= pLimit) return 0;
    pHashOffsets = pState->awHashOffsets + nOffsetIndex;
    pScan = pInput;
    for (;;) {
        if (pPrev[nLength - 1] == pScan[nLength - 1] && *pPrev == *pScan) {
            pPrev++;
            pScan++;
            nLength2 = 2;
            while (nLength2 < 0x204) {
                pPrev++;
                pScan++;
                if (*pPrev != *pScan) break;
                nLength2++;
            }
            pScan = pInput;
            if (nLength2 >= nLength) {
                pState->dwDistance = pInput - pPrev + nLength2 - 1;
                if ((nLength = nLength2) > 10) break;
            }
        }
        pHashOffsets++;
        nOffsetIndex++;
        pPrev = pState->abWindow + *pHashOffsets;
        if (pPrev >= pLimit) return nLength >= 2 ? nLength : 0;
    }
    if (nLength2 == 0x204) {
        pState->dwDistance--;
        return nLength2;
    }
    if (pState->abWindow + pState->awHashOffsets[nOffsetIndex + 1] >= pLimit) return nLength;

    pState->awPrefix[0] = -1;
    nPos = 1;
    nPrefix = 0;
    pState->awPrefix[1] = 0;
    do {
        if (pInput[nPos] != pInput[nPrefix]) {
            nPrefix = pState->awPrefix[nPrefix];
            if (nPrefix != -1) continue;
        }
        pState->awPrefix[++nPos] = ++nPrefix;
    } while (nPos < nLength);

    nLength2 = nLength;
    pPrevEnd = pState->abWindow + pState->awHashOffsets[nOffsetIndex] + nLength;
    for (;;) {
        nLength2 = pState->awPrefix[nLength2];
        if (nLength2 == -1) nLength2 = 0;
        pOffsets = pState->awHashOffsets + nOffsetIndex;
        do {
            pOffsets++;
            nOffsetIndex++;
            pMatch = pState->abWindow + *pOffsets;
            if (pMatch >= pLimit) return nLength;
        } while (pMatch + nLength2 < pPrevEnd);
        if (pInput[nLength - 2] == pMatch[nLength - 2]) {
            if (pMatch + nLength2 != pPrevEnd) {
                pPrevEnd = pMatch;
                nLength2 = 0;
            }
        } else {
            pOffsets = pState->awHashOffsets + nOffsetIndex;
            do {
                pOffsets++;
                nOffsetIndex++;
                pMatch = pState->abWindow + *pOffsets;
                if (pMatch >= pLimit) return nLength;
            } while (pMatch[nLength - 2] != pInput[nLength - 2] || *pMatch != *pInput);
            nLength2 = 2;
            pPrevEnd = pMatch + 2;
        }
        while (*pPrevEnd == pInput[nLength2]) {
            if (++nLength2 >= 0x204) break;
            pPrevEnd++;
        }
        if (nLength2 >= nLength) {
            pState->dwDistance = pInput - pMatch - 1;
            if (nLength2 > nLength) {
                if (nLength2 == 0x204) return nLength2;
                nLength = nLength2;
                do {
                    if (pInput[nPos] != pInput[nPrefix]) {
                        nPrefix = pState->awPrefix[nPrefix];
                        if (nPrefix != -1) continue;
                    }
                    pState->awPrefix[++nPos] = ++nPrefix;
                } while (nPos < nLength2);
            }
        }
    }
    return nLength;
}

// CopyImplodeMemory @ 0x0040ba20 (anniversary) -- __fastcall(ECX = destination, EDX = source), RET 4.
// Forward DWORD copies followed by trailing bytes; this is the private DCL helper,
// not a substituted CRT memcpy or overlap-aware memmove. Its definition precedes OutputBits.
void __fastcall CopyImplodeMemory(BYTE *pDest, BYTE *pSource, DWORD nBytes)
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

// OutputBits @ 0x0040b980 (anniversary) -- __fastcall(ECX = workspace, EDX = bit count), RET 4.
// The third argument holds the bits. Counts above eight recurse on the low byte first.
// Keep the old output-bit count cached across the byte store; field += introduces a reload.
void __fastcall OutputBits(ImplodeState *pState, DWORD nBits, DWORD dwBits)
{
    DWORD nOutBits;

    if (nBits > 8) {
        OutputBits(pState, 8, dwBits);
        dwBits >>= 8;
        nBits -= 8;
    }
    nOutBits = pState->dwOutputBits;
    pState->abOutput[pState->dwOutputBytes] |= (BYTE)(dwBits << nOutBits);
    pState->dwOutputBits = nOutBits + nBits;
    if (pState->dwOutputBits > 8) {
        pState->dwOutputBytes++;
        dwBits >>= 8 - nOutBits;
        pState->abOutput[pState->dwOutputBytes] = (BYTE)dwBits;
        pState->dwOutputBits &= 7;
    } else {
        pState->dwOutputBits &= 7;
        if (!pState->dwOutputBits) pState->dwOutputBytes++;
    }
    if (pState->dwOutputBytes >= 0x800) FlushBuf(pState);
}

// FlushBuf @ 0x0040baf0 (anniversary) -- __fastcall(ECX = encoder workspace).
// Writes a 0x800-byte block, preserves the spill bytes, clears the output area and restores
// the partial output. pOutput is the buffer pointer kept across the callback and fill helper.
void __fastcall FlushBuf(ImplodeState *pState)
{
    BYTE bFirst;
    BYTE bLast;
    DWORD nSize = 0x800;
    BYTE *pOutput = pState->abOutput;

    pState->pfnWrite(pOutput, &nSize, pState->pContext);
    bLast = pState->abOutput[pState->dwOutputBytes];
    bFirst = pState->abOutput[0x800];
    pState->dwOutputBytes -= 0x800;
    FillImplodeMemory(pOutput, 0, sizeof(pState->abOutput));
    if (pState->dwOutputBytes) pState->abOutput[0] = bFirst;
    if (pState->dwOutputBits) pState->abOutput[pState->dwOutputBytes] = bLast;
}

// FillImplodeMemory @ 0x0040ba60 (anniversary) -- __fastcall(ECX = destination, EDX = byte value), RET 4.
// Replicates the byte into a DWORD, fills DWORDs, then the remainder. VC2 lowers the
// two loops to REP STOS sequences; their original unsigned loop semantics are retained.
void __fastcall FillImplodeMemory(BYTE *pDest, BYTE nValue, DWORD nBytes)
{
    DWORD dwFill;
    DWORD nDwords;
    DWORD *pdwDest;

    nDwords = nBytes >> 2;
    pdwDest = (DWORD *)pDest;
    dwFill = ((DWORD)nValue << 24) | ((DWORD)nValue << 16) | ((DWORD)nValue << 8) | nValue;
    if (nDwords) {
        do {
            *pdwDest++ = dwFill;
        } while (--nDwords);
    }
    pDest = (BYTE *)pdwDest;
    nBytes &= 3;
    if (nBytes) {
        do {
            *pDest++ = nValue;
        } while (--nBytes);
    }
}

// SortBuffer @ 0x0040bb90 (anniversary) -- __fastcall(ECX = workspace, EDX = begin), RET 4.
// The end pointer is on the stack. Count byte-pair hashes, form prefix sums, and place
// window offsets in reverse order. The two hash-index loops stop before the unknown padding.
void __fastcall SortBuffer(ImplodeState *pState, BYTE *pBegin, BYTE *pEnd)
{
    WORD *pIndex;
    WORD nTotal = 0;
    DWORD *pClear;
    BYTE *pByte;

    pClear = (DWORD *)pState->awHashIndex;
    do {
        *pClear++ = 0;
    } while (pClear < (DWORD *)(pState->awHashIndex + 0x900));
    pByte = pBegin;
    do {
        pState->awHashIndex[BYTE_PAIR_HASH(pByte)]++;
        pByte++;
    } while (pByte < pEnd);
    pIndex = pState->awHashIndex;
    do {
        nTotal += *pIndex;
        *pIndex++ = nTotal;
    } while ((pState->awHashIndex + 0x900) > pIndex);
    pByte = pEnd - 1;
    do {
        pIndex = &pState->awHashIndex[BYTE_PAIR_HASH(pByte)];
        --*pIndex;
        pState->awHashOffsets[*pIndex] = (WORD)(pByte - pState->abWindow);
    } while (--pByte >= pBegin);
}

// GLOBAL: ROADRASH 0x00476d10
char g_szDclCrcCopyright[] = "PKWARE Data Compression Library for Win32\r\nCopyright 1989-1995 PKWARE Inc.  All Rights Reserved\r\nPatent No. 5,051,745\r\nPKWARE Data Compression Library Reg. U.S. Pat. and Tm. Off.\r\nVersion 1.11";

// GLOBAL: ROADRASH 0x00476dd8
DWORD g_adwCrc32Table[256] = {
    0x00000000, 0x77073096, 0xee0e612c, 0x990951ba, 0x076dc419, 0x706af48f, 0xe963a535, 0x9e6495a3,
    0x0edb8832, 0x79dcb8a4, 0xe0d5e91e, 0x97d2d988, 0x09b64c2b, 0x7eb17cbd, 0xe7b82d07, 0x90bf1d91,
    0x1db71064, 0x6ab020f2, 0xf3b97148, 0x84be41de, 0x1adad47d, 0x6ddde4eb, 0xf4d4b551, 0x83d385c7,
    0x136c9856, 0x646ba8c0, 0xfd62f97a, 0x8a65c9ec, 0x14015c4f, 0x63066cd9, 0xfa0f3d63, 0x8d080df5,
    0x3b6e20c8, 0x4c69105e, 0xd56041e4, 0xa2677172, 0x3c03e4d1, 0x4b04d447, 0xd20d85fd, 0xa50ab56b,
    0x35b5a8fa, 0x42b2986c, 0xdbbbc9d6, 0xacbcf940, 0x32d86ce3, 0x45df5c75, 0xdcd60dcf, 0xabd13d59,
    0x26d930ac, 0x51de003a, 0xc8d75180, 0xbfd06116, 0x21b4f4b5, 0x56b3c423, 0xcfba9599, 0xb8bda50f,
    0x2802b89e, 0x5f058808, 0xc60cd9b2, 0xb10be924, 0x2f6f7c87, 0x58684c11, 0xc1611dab, 0xb6662d3d,
    0x76dc4190, 0x01db7106, 0x98d220bc, 0xefd5102a, 0x71b18589, 0x06b6b51f, 0x9fbfe4a5, 0xe8b8d433,
    0x7807c9a2, 0x0f00f934, 0x9609a88e, 0xe10e9818, 0x7f6a0dbb, 0x086d3d2d, 0x91646c97, 0xe6635c01,
    0x6b6b51f4, 0x1c6c6162, 0x856530d8, 0xf262004e, 0x6c0695ed, 0x1b01a57b, 0x8208f4c1, 0xf50fc457,
    0x65b0d9c6, 0x12b7e950, 0x8bbeb8ea, 0xfcb9887c, 0x62dd1ddf, 0x15da2d49, 0x8cd37cf3, 0xfbd44c65,
    0x4db26158, 0x3ab551ce, 0xa3bc0074, 0xd4bb30e2, 0x4adfa541, 0x3dd895d7, 0xa4d1c46d, 0xd3d6f4fb,
    0x4369e96a, 0x346ed9fc, 0xad678846, 0xda60b8d0, 0x44042d73, 0x33031de5, 0xaa0a4c5f, 0xdd0d7cc9,
    0x5005713c, 0x270241aa, 0xbe0b1010, 0xc90c2086, 0x5768b525, 0x206f85b3, 0xb966d409, 0xce61e49f,
    0x5edef90e, 0x29d9c998, 0xb0d09822, 0xc7d7a8b4, 0x59b33d17, 0x2eb40d81, 0xb7bd5c3b, 0xc0ba6cad,
    0xedb88320, 0x9abfb3b6, 0x03b6e20c, 0x74b1d29a, 0xead54739, 0x9dd277af, 0x04db2615, 0x73dc1683,
    0xe3630b12, 0x94643b84, 0x0d6d6a3e, 0x7a6a5aa8, 0xe40ecf0b, 0x9309ff9d, 0x0a00ae27, 0x7d079eb1,
    0xf00f9344, 0x8708a3d2, 0x1e01f268, 0x6906c2fe, 0xf762575d, 0x806567cb, 0x196c3671, 0x6e6b06e7,
    0xfed41b76, 0x89d32be0, 0x10da7a5a, 0x67dd4acc, 0xf9b9df6f, 0x8ebeeff9, 0x17b7be43, 0x60b08ed5,
    0xd6d6a3e8, 0xa1d1937e, 0x38d8c2c4, 0x4fdff252, 0xd1bb67f1, 0xa6bc5767, 0x3fb506dd, 0x48b2364b,
    0xd80d2bda, 0xaf0a1b4c, 0x36034af6, 0x41047a60, 0xdf60efc3, 0xa867df55, 0x316e8eef, 0x4669be79,
    0xcb61b38c, 0xbc66831a, 0x256fd2a0, 0x5268e236, 0xcc0c7795, 0xbb0b4703, 0x220216b9, 0x5505262f,
    0xc5ba3bbe, 0xb2bd0b28, 0x2bb45a92, 0x5cb36a04, 0xc2d7ffa7, 0xb5d0cf31, 0x2cd99e8b, 0x5bdeae1d,
    0x9b64c2b0, 0xec63f226, 0x756aa39c, 0x026d930a, 0x9c0906a9, 0xeb0e363f, 0x72076785, 0x05005713,
    0x95bf4a82, 0xe2b87a14, 0x7bb12bae, 0x0cb61b38, 0x92d28e9b, 0xe5d5be0d, 0x7cdcefb7, 0x0bdbdf21,
    0x86d3d2d4, 0xf1d4e242, 0x68ddb3f8, 0x1fda836e, 0x81be16cd, 0xf6b9265b, 0x6fb077e1, 0x18b74777,
    0x88085ae6, 0xff0f6a70, 0x66063bca, 0x11010b5c, 0x8f659eff, 0xf862ae69, 0x616bffd3, 0x166ccf45,
    0xa00ae278, 0xd70dd2ee, 0x4e048354, 0x3903b3c2, 0xa7672661, 0xd06016f7, 0x4969474d, 0x3e6e77db,
    0xaed16a4a, 0xd9d65adc, 0x40df0b66, 0x37d83bf0, 0xa9bcae53, 0xdebb9ec5, 0x47b2cf7f, 0x30b5ffe9,
    0xbdbdf21c, 0xcabac28a, 0x53b39330, 0x24b4a3a6, 0xbad03605, 0xcdd70693, 0x54de5729, 0x23d967bf,
    0xb3667a2e, 0xc4614ab8, 0x5d681b02, 0x2a6f2b94, 0xb40bbe37, 0xc30c8ea1, 0x5a05df1b, 0x2d02ef8d,
};
// GLOBAL: ROADRASH 0x004771d8
BYTE g_abImplodeDistCodeLengths[64] = {
    2, 4, 4, 5, 5, 5, 5, 6, 6, 6, 6, 6, 6, 6, 6, 6,
    6, 6, 6, 6, 6, 6, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
    7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8
};
// GLOBAL: ROADRASH 0x00477218
BYTE g_abImplodeDistCodes[64] = {
    0x03, 0x0d, 0x05, 0x19, 0x09, 0x11, 0x01, 0x3e,
    0x1e, 0x2e, 0x0e, 0x36, 0x16, 0x26, 0x06, 0x3a,
    0x1a, 0x2a, 0x0a, 0x32, 0x12, 0x22, 0x42, 0x02,
    0x7c, 0x3c, 0x5c, 0x1c, 0x6c, 0x2c, 0x4c, 0x0c,
    0x74, 0x34, 0x54, 0x14, 0x64, 0x24, 0x44, 0x04,
    0x78, 0x38, 0x58, 0x18, 0x68, 0x28, 0x48, 0x08,
    0xf0, 0x70, 0xb0, 0x30, 0xd0, 0x50, 0x90, 0x10,
    0xe0, 0x60, 0xa0, 0x20, 0xc0, 0x40, 0x80, 0x00
};
// GLOBAL: ROADRASH 0x00477258
BYTE g_abImplodeLengthExtraBits[16] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8};
// GLOBAL: ROADRASH 0x00477268
BYTE g_abImplodeLengthCodeLengths[16] = {3, 2, 3, 3, 4, 4, 4, 5, 5, 5, 5, 6, 6, 6, 7, 7};
// GLOBAL: ROADRASH 0x00477278
BYTE g_abImplodeLengthCodes[16] = {
    0x05, 0x03, 0x01, 0x06, 0x0a, 0x02, 0x0c, 0x14,
    0x04, 0x18, 0x08, 0x30, 0x10, 0x20, 0x40, 0x00
};
// GLOBAL: ROADRASH 0x00477288
BYTE g_abImplodeLiteralCodeLengths[256] = {
    11, 12, 12, 12, 12, 12, 12, 12, 12, 8, 7, 12, 12, 7, 12, 12,
    12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 13, 12, 12, 12, 12, 12,
    4, 10, 8, 12, 10, 12, 10, 8, 7, 7, 8, 9, 7, 6, 7, 8,
    7, 6, 7, 7, 7, 7, 8, 7, 7, 8, 8, 12, 11, 7, 9, 11,
    12, 6, 7, 6, 6, 5, 7, 8, 8, 6, 11, 9, 6, 7, 6, 6,
    7, 11, 6, 6, 6, 7, 9, 8, 9, 9, 11, 8, 11, 9, 12, 8,
    12, 5, 6, 6, 6, 5, 6, 6, 6, 5, 11, 7, 5, 6, 5, 5,
    6, 10, 5, 5, 5, 5, 8, 7, 8, 8, 10, 11, 11, 12, 12, 12,
    13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13,
    13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13,
    13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13,
    12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12,
    12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12,
    12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12,
    13, 12, 13, 13, 13, 12, 13, 13, 13, 12, 13, 13, 13, 13, 12, 13,
    13, 13, 12, 12, 12, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13
};
// GLOBAL: ROADRASH 0x00477388
WORD g_awImplodeLiteralCodes[256] = {
    0x0490, 0x0fe0, 0x07e0, 0x0be0, 0x03e0, 0x0de0, 0x05e0, 0x09e0,
    0x01e0, 0x00b8, 0x0062, 0x0ee0, 0x06e0, 0x0022, 0x0ae0, 0x02e0,
    0x0ce0, 0x04e0, 0x08e0, 0x00e0, 0x0f60, 0x0760, 0x0b60, 0x0360,
    0x0d60, 0x0560, 0x1240, 0x0960, 0x0160, 0x0e60, 0x0660, 0x0a60,
    0x000f, 0x0250, 0x0038, 0x0260, 0x0050, 0x0c60, 0x0390, 0x00d8,
    0x0042, 0x0002, 0x0058, 0x01b0, 0x007c, 0x0029, 0x003c, 0x0098,
    0x005c, 0x0009, 0x001c, 0x006c, 0x002c, 0x004c, 0x0018, 0x000c,
    0x0074, 0x00e8, 0x0068, 0x0460, 0x0090, 0x0034, 0x00b0, 0x0710,
    0x0860, 0x0031, 0x0054, 0x0011, 0x0021, 0x0017, 0x0014, 0x00a8,
    0x0028, 0x0001, 0x0310, 0x0130, 0x003e, 0x0064, 0x001e, 0x002e,
    0x0024, 0x0510, 0x000e, 0x0036, 0x0016, 0x0044, 0x0030, 0x00c8,
    0x01d0, 0x00d0, 0x0110, 0x0048, 0x0610, 0x0150, 0x0060, 0x0088,
    0x0fa0, 0x0007, 0x0026, 0x0006, 0x003a, 0x001b, 0x001a, 0x002a,
    0x000a, 0x000b, 0x0210, 0x0004, 0x0013, 0x0032, 0x0003, 0x001d,
    0x0012, 0x0190, 0x000d, 0x0015, 0x0005, 0x0019, 0x0008, 0x0078,
    0x00f0, 0x0070, 0x0290, 0x0410, 0x0010, 0x07a0, 0x0ba0, 0x03a0,
    0x0240, 0x1c40, 0x0c40, 0x1440, 0x0440, 0x1840, 0x0840, 0x1040,
    0x0040, 0x1f80, 0x0f80, 0x1780, 0x0780, 0x1b80, 0x0b80, 0x1380,
    0x0380, 0x1d80, 0x0d80, 0x1580, 0x0580, 0x1980, 0x0980, 0x1180,
    0x0180, 0x1e80, 0x0e80, 0x1680, 0x0680, 0x1a80, 0x0a80, 0x1280,
    0x0280, 0x1c80, 0x0c80, 0x1480, 0x0480, 0x1880, 0x0880, 0x1080,
    0x0080, 0x1f00, 0x0f00, 0x1700, 0x0700, 0x1b00, 0x0b00, 0x1300,
    0x0da0, 0x05a0, 0x09a0, 0x01a0, 0x0ea0, 0x06a0, 0x0aa0, 0x02a0,
    0x0ca0, 0x04a0, 0x08a0, 0x00a0, 0x0f20, 0x0720, 0x0b20, 0x0320,
    0x0d20, 0x0520, 0x0920, 0x0120, 0x0e20, 0x0620, 0x0a20, 0x0220,
    0x0c20, 0x0420, 0x0820, 0x0020, 0x0fc0, 0x07c0, 0x0bc0, 0x03c0,
    0x0dc0, 0x05c0, 0x09c0, 0x01c0, 0x0ec0, 0x06c0, 0x0ac0, 0x02c0,
    0x0cc0, 0x04c0, 0x08c0, 0x00c0, 0x0f40, 0x0740, 0x0b40, 0x0340,
    0x0300, 0x0d40, 0x1d00, 0x0d00, 0x1500, 0x0540, 0x0500, 0x1900,
    0x0900, 0x0940, 0x1100, 0x0100, 0x1e00, 0x0e00, 0x0140, 0x1600,
    0x0600, 0x1a00, 0x0e40, 0x0640, 0x0a40, 0x0a00, 0x1200, 0x0200,
    0x1c00, 0x0c00, 0x1400, 0x0400, 0x1800, 0x0800, 0x1000, 0x0000
};

// GLOBAL: ROADRASH 0x00477588
char g_szDclImplodeCopyright[] = "PKWARE Data Compression Library for Win32\r\nCopyright 1989-1995 PKWARE Inc.  All Rights Reserved\r\nPatent No. 5,051,745\r\nPKWARE Data Compression Library Reg. U.S. Pat. and Tm. Off.\r\nVersion 1.11";

// Workspace allocation at anniversary 0x0041fef0; field use in the codec bodies.
#if defined(_WIN64)
typedef char ImplodeStateSize[(sizeof(ImplodeState) == RR95_IMPLODE_WORKSPACE_SIZE) ? 1 : -1];
typedef char ImplodeWindowOffset[(offsetof(ImplodeState, abWindow) == 0x27d8) ? 1 : -1];
#else
typedef char ImplodeStateSize[(sizeof(ImplodeState) == 0x8dd8) ? 1 : -1];
typedef char ImplodeWindowOffset[(offsetof(ImplodeState, abWindow) == 0x27cc) ? 1 : -1];
#endif
