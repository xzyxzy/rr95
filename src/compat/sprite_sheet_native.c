#include "texture_image_native.h"
#include "POOLEDALLOC.H"

DWORD __fastcall AllocPooledBuffer(DWORD, BYTE, DWORD **, struct PooledAlloc *);
void __fastcall FreePooledBuffer(struct PooledAlloc *);
HANDLE __fastcall OpenAssetFile(const char *);

struct DynamicFrame *rr95_load_sprite_sheet_mip(const char *path, BYTE prefer_vxd, struct PooledAlloc *record)
{
    HANDLE file = OpenAssetFile(path);
    struct DynamicFrame *frame = NULL;
    LARGE_INTEGER file_size;
    DWORD length, read, *buffer = NULL;
    const DWORD overhead = sizeof(*frame) + RR95_MIP_LEVEL_LIMIT * sizeof(BYTE *);
    BYTE **levels, *image;

    if (file == INVALID_HANDLE_VALUE) return NULL;
    if (!GetFileSizeEx(file, &file_size) || !ReadFile(file, &length, sizeof(length), &read, NULL) ||
        read != sizeof(length) || !length || length > UINT32_MAX - overhead ||
        (LONGLONG)length + (LONGLONG)sizeof(length) > file_size.QuadPart) goto done;
    AllocPooledBuffer(length + overhead, prefer_vxd, &buffer, record);
    if (!buffer) goto done;
    frame = (struct DynamicFrame *)buffer;
    levels = (BYTE **)(frame + 1);
    image = (BYTE *)(levels + RR95_MIP_LEVEL_LIMIT);
    *frame = (struct DynamicFrame){0};
    if (!ReadFile(file, image, length, &read, NULL) || read != length ||
        !rr95_bind_mip_pixels(frame, levels, image, length)) {
        FreePooledBuffer(record);
        frame = NULL;
        goto done;
    }
    frame->dwMagic = DYNAMIC_FRAME_MAGIC;
    frame->nRight = (short)(frame->nWidth - 1);
    frame->nBottom = (short)(frame->nHeight - 1);
    frame->ppMipPixels = levels;
 done:
    CloseHandle(file);
    return frame;
}
