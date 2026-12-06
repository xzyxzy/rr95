#ifndef RR95_COMPAT_WINDOWS_SDK_LAYOUTS_H
#define RR95_COMPAT_WINDOWS_SDK_LAYOUTS_H

/* Forced into x64 game/shim compilation before the imported headers.
 * RENDERDD.H validates the original Win32 SDK ABI. Its declarations are SDK
 * includes only: game callers already use typed fields, sizeof and COM macros.
 * Validate the native SDK ABI here and retain the imported header unchanged.
 * This does not replace assertions about serialized or legacy game records.
 */
#include <winsock2.h>
#include <windows.h>
#include <unknwn.h>
#include <ddraw.h>
#include <stddef.h>

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(condition, name) _Static_assert(condition, #name)
#else
#define STATIC_ASSERT(condition, name) typedef char name[(condition) ? 1 : -1]
#endif
#endif

#ifdef __cplusplus
#define RR95_SDK_ASSERT(condition, message) static_assert(condition, message)
#else
#define RR95_SDK_ASSERT(condition, message) _Static_assert(condition, message)
#endif

RR95_SDK_ASSERT(sizeof(void *) == 8, "native Windows x64 pointer size");
RR95_SDK_ASSERT(sizeof(DDPIXELFORMAT) == 0x20, "native DDPIXELFORMAT size");
RR95_SDK_ASSERT(sizeof(DDSURFACEDESC) == 0x78, "native DDSURFACEDESC size");
RR95_SDK_ASSERT(sizeof(DDCAPS) == 0x13c, "DirectDraw 3 DDCAPS size");
RR95_SDK_ASSERT(sizeof(DDCOLORKEY) == 8, "native DDCOLORKEY size");
RR95_SDK_ASSERT(sizeof(DDBLTFX) == 0x80, "native DDBLTFX size");
RR95_SDK_ASSERT(offsetof(DDSURFACEDESC, lpSurface) == 0x28, "native surface pointer offset");
RR95_SDK_ASSERT(offsetof(DDSURFACEDESC, ddpfPixelFormat) == 0x50, "native pixel format offset");
RR95_SDK_ASSERT(offsetof(DDSURFACEDESC, ddsCaps) == 0x70, "native surface caps offset");
RR95_SDK_ASSERT(offsetof(DDCAPS, dwVidMemTotal) == 0x3c, "native video memory offset");
RR95_SDK_ASSERT(offsetof(DDBLTFX, dwFillColor) == 0x68, "native fill color offset");
#if !defined(__cplusplus) || defined(CINTERFACE)
RR95_SDK_ASSERT(offsetof(IDirectDrawSurfaceVtbl, BltFast) == 7 * sizeof(void *), "native BltFast slot");
#endif

#undef RR95_SDK_ASSERT
#ifndef RENDERDD_H
#define RENDERDD_H
#endif

#endif
