#ifndef RENDERDD_H
#define RENDERDD_H

#include <windows.h>
#include <unknwn.h>
#include <ddraw.h>
#include <stddef.h>

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

// Use the period SDK's original DirectDraw interfaces, not reconstructed COM tables.
// InitializeDirectDraw @ 0x00449730 passes two 0x13c-byte DDCAPS records to GetCaps.
// CreatePrimarySurface @ 0x00448a30 uses DDSURFACEDESC.ddsCaps at 0x68;
// the lock/bitmap path reads lpSurface at 0x24 and ddpfPixelFormat at 0x48.
STATIC_ASSERT(sizeof(DDPIXELFORMAT) == 0x20, DDPixelFormatSize);
STATIC_ASSERT(sizeof(DDSURFACEDESC) == 0x6c, DDSurfaceDescSize);
STATIC_ASSERT(sizeof(DDCAPS) == 0x13c, DDDeviceCapsSize);
STATIC_ASSERT(sizeof(DDCOLORKEY) == 8, DDColorKeySize);
STATIC_ASSERT(sizeof(DDBLTFX) == 0x64, DDBltFxSize);
STATIC_ASSERT(offsetof(DDSURFACEDESC, lpSurface) == 0x24, DDSurfacePixelsOffset);
STATIC_ASSERT(offsetof(DDSURFACEDESC, ddpfPixelFormat) == 0x48, DDSurfaceFormatOffset);
STATIC_ASSERT(offsetof(DDSURFACEDESC, ddsCaps) == 0x68, DDSurfaceCapsOffset);
STATIC_ASSERT(offsetof(DDCAPS, dwVidMemTotal) == 0x3c, DDVideoMemoryOffset);
STATIC_ASSERT(offsetof(DDBLTFX, dwFillColor) == 0x50, DDFillColorOffset);

#if !defined(__cplusplus) || defined(CINTERFACE)
// DrawHorizonBitmap @ 0x0044c800 and the HUD blitters call vtable + 0x1c.
STATIC_ASSERT(offsetof(IDirectDrawSurfaceVtbl, BltFast) == 0x1c, DDBltFastSlot);
#endif

#endif
