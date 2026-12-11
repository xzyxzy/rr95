#if defined(_WIN64)
#include "../compat/texture_image_native.h"
#endif
// Generic MIP sheet I/O at 0x00432f90..0x00433090; the biker setup lives in RENDERLIST.C.
#include <windows.h>
#include "DYNFRAME.H"
#include "POOLEDALLOC.H"
#include "MIPIMAGE.H"

DWORD __fastcall AllocPooledBuffer(DWORD, BYTE, DWORD **, struct PooledAlloc *);
void __fastcall FreePooledBuffer(struct PooledAlloc *);
HANDLE __fastcall OpenAssetFile(const char *);

// LoadSpriteSheetMip @ 0x00432f90 -- __fastcall(ECX = path, DL = backend flag,
// stack = 12-byte pooled record), RET 4; EAX = the sheet or null.
// Reads the length dword, allocates it plus a 0x1c-byte chunk header, stamps the magic
// and the extents minus one (read before the payload arrives), reads the payload and
// relocates each frame's offset; a failed read frees the record.
// FUNCTION: ROADRASH 0x00432f90
struct DynamicFrame *__fastcall LoadSpriteSheetMip(const char *pszPath, BYTE bPreferVxd, struct PooledAlloc *pRecord)
{
#if defined(_WIN64)
    return rr95_load_sprite_sheet_mip(pszPath, bPreferVxd, pRecord);
#else
    struct DynamicFrame *pSheet = 0;
    DWORD dwLength;
    DWORD dwRead;
    HANDLE hFile;
    struct MipImage *pImage;
    int i;

    hFile = OpenAssetFile(pszPath);
    if (hFile != INVALID_HANDLE_VALUE) {
        if (ReadFile(hFile, &dwLength, sizeof(dwLength), &dwRead, 0)) {
            AllocPooledBuffer(dwLength + FIELD_OFFSET(struct DynamicFrame, dwMipBase), bPreferVxd, (DWORD **)&pSheet, pRecord);
            if (pSheet) {
                pImage = (struct MipImage *)&pSheet->dwMipBase;
                pSheet->dwFlags = 0;
                pSheet->nLeft = 0;
                pSheet->nTop = 0;
                pSheet->nRight = (short)(pSheet->nWidth - 1);
                pSheet->nBottom = (short)(pSheet->nHeight - 1);
                pSheet->dwMagic = DYNAMIC_FRAME_MAGIC;
                if (ReadFile(hFile, pImage, dwLength, &dwRead, 0)) {
                    for (i = 0; i < pImage->nFrameCount; i++) {
                        pImage->aFrames[i].pPixels += (DWORD)pImage;
                    }
                } else {
                    FreePooledBuffer(pRecord);
                    pSheet = 0;
                }
            }
        }
        CloseHandle(hFile);
    }
    return pSheet;
#endif
}

// FreeBikerSheetBuffer @ 0x00433090 -- __fastcall(ECX = 12-byte pooled record).
// Five-byte tail JMP into FreePooledBuffer; callers use the thunk address.
// FUNCTION: ROADRASH 0x00433090
void __fastcall FreeBikerSheetBuffer(struct PooledAlloc *pRecord)
{
    FreePooledBuffer(pRecord);
}
