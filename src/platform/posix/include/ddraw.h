#ifndef __DDRAW_INCLUDED__
#define __DDRAW_INCLUDED__

#include <windows.h>
#include <unknwn.h>

RR95_EXTERN_C_BEGIN

#ifndef DIRECTDRAW_VERSION
#define DIRECTDRAW_VERSION 0x0300
#endif

typedef struct IDirectDraw IDirectDraw, *LPDIRECTDRAW;
typedef struct IDirectDrawSurface IDirectDrawSurface, *LPDIRECTDRAWSURFACE;
typedef struct IDirectDrawPalette IDirectDrawPalette, *LPDIRECTDRAWPALETTE;
typedef struct IDirectDrawClipper IDirectDrawClipper, *LPDIRECTDRAWCLIPPER;

typedef struct _DDCOLORKEY {
    DWORD dwColorSpaceLowValue;
    DWORD dwColorSpaceHighValue;
} DDCOLORKEY, *LPDDCOLORKEY;

typedef struct _DDSCAPS {
    DWORD dwCaps;
} DDSCAPS, *LPDDSCAPS;

typedef struct _DDPIXELFORMAT {
    DWORD dwSize;
    DWORD dwFlags;
    DWORD dwFourCC;
    union {
        DWORD dwRGBBitCount;
        DWORD dwYUVBitCount;
        DWORD dwZBufferBitDepth;
        DWORD dwAlphaBitDepth;
    };
    union {
        DWORD dwRBitMask;
        DWORD dwYBitMask;
    };
    union {
        DWORD dwGBitMask;
        DWORD dwUBitMask;
    };
    union {
        DWORD dwBBitMask;
        DWORD dwVBitMask;
    };
    union {
        DWORD dwRGBAlphaBitMask;
        DWORD dwYUVAlphaBitMask;
        DWORD dwRGBZBitMask;
        DWORD dwYUVZBitMask;
    };
} DDPIXELFORMAT, *LPDDPIXELFORMAT;

typedef struct _DDSURFACEDESC {
    DWORD dwSize;
    DWORD dwFlags;
    DWORD dwHeight;
    DWORD dwWidth;
    union {
        LONG lPitch;
        DWORD dwLinearSize;
    };
    DWORD dwBackBufferCount;
    union {
        DWORD dwMipMapCount;
        DWORD dwZBufferBitDepth;
        DWORD dwRefreshRate;
    };
    DWORD dwAlphaBitDepth;
    DWORD dwReserved;
    LPVOID lpSurface;
    DDCOLORKEY ddckCKDestOverlay;
    DDCOLORKEY ddckCKDestBlt;
    DDCOLORKEY ddckCKSrcOverlay;
    DDCOLORKEY ddckCKSrcBlt;
    DDPIXELFORMAT ddpfPixelFormat;
    DDSCAPS ddsCaps;
} DDSURFACEDESC, *LPDDSURFACEDESC;

#define DD_ROP_SPACE (256 / 32)
typedef struct _DDCAPS_DX3 {
    DWORD dwSize;
    DWORD dwCaps;
    DWORD dwCaps2;
    DWORD dwCKeyCaps;
    DWORD dwFXCaps;
    DWORD dwFXAlphaCaps;
    DWORD dwPalCaps;
    DWORD dwSVCaps;
    DWORD dwAlphaBltConstBitDepths;
    DWORD dwAlphaBltPixelBitDepths;
    DWORD dwAlphaBltSurfaceBitDepths;
    DWORD dwAlphaOverlayConstBitDepths;
    DWORD dwAlphaOverlayPixelBitDepths;
    DWORD dwAlphaOverlaySurfaceBitDepths;
    DWORD dwZBufferBitDepths;
    DWORD dwVidMemTotal;
    DWORD dwVidMemFree;
    DWORD dwMaxVisibleOverlays;
    DWORD dwCurrVisibleOverlays;
    DWORD dwNumFourCCCodes;
    DWORD dwAlignBoundarySrc;
    DWORD dwAlignSizeSrc;
    DWORD dwAlignBoundaryDest;
    DWORD dwAlignSizeDest;
    DWORD dwAlignStrideAlign;
    DWORD dwRops[DD_ROP_SPACE];
    DDSCAPS ddsCaps;
    DWORD dwMinOverlayStretch;
    DWORD dwMaxOverlayStretch;
    DWORD dwMinLiveVideoStretch;
    DWORD dwMaxLiveVideoStretch;
    DWORD dwMinHwCodecStretch;
    DWORD dwMaxHwCodecStretch;
    DWORD dwReserved1;
    DWORD dwReserved2;
    DWORD dwReserved3;
    DWORD dwSVBCaps;
    DWORD dwSVBCKeyCaps;
    DWORD dwSVBFXCaps;
    DWORD dwSVBRops[DD_ROP_SPACE];
    DWORD dwVSBCaps;
    DWORD dwVSBCKeyCaps;
    DWORD dwVSBFXCaps;
    DWORD dwVSBRops[DD_ROP_SPACE];
    DWORD dwSSBCaps;
    DWORD dwSSBCKeyCaps;
    DWORD dwSSBFXCaps;
    DWORD dwSSBRops[DD_ROP_SPACE];
    DWORD dwReserved4;
    DWORD dwReserved5;
    DWORD dwReserved6;
} DDCAPS_DX3, *LPDDCAPS_DX3, DDCAPS, *LPDDCAPS;

typedef struct _DDBLTFX {
    DWORD dwSize;
    DWORD dwDDFX;
    DWORD dwROP;
    DWORD dwDDROP;
    DWORD dwRotationAngle;
    DWORD dwZBufferOpCode;
    DWORD dwZBufferLow;
    DWORD dwZBufferHigh;
    DWORD dwZBufferBaseDest;
    DWORD dwZDestConstBitDepth;
    union {
        DWORD dwZDestConst;
        LPDIRECTDRAWSURFACE lpDDSZBufferDest;
    };
    DWORD dwZSrcConstBitDepth;
    union {
        DWORD dwZSrcConst;
        LPDIRECTDRAWSURFACE lpDDSZBufferSrc;
    };
    DWORD dwAlphaEdgeBlendBitDepth;
    DWORD dwAlphaEdgeBlend;
    DWORD dwReserved;
    DWORD dwAlphaDestConstBitDepth;
    union {
        DWORD dwAlphaDestConst;
        LPDIRECTDRAWSURFACE lpDDSAlphaDest;
    };
    DWORD dwAlphaSrcConstBitDepth;
    union {
        DWORD dwAlphaSrcConst;
        LPDIRECTDRAWSURFACE lpDDSAlphaSrc;
    };
    union {
        DWORD dwFillColor;
        DWORD dwFillDepth;
        DWORD dwFillPixel;
        LPDIRECTDRAWSURFACE lpDDSPattern;
    };
    DDCOLORKEY ddckDestColorkey;
    DDCOLORKEY ddckSrcColorkey;
} DDBLTFX, *LPDDBLTFX;

typedef struct _DDBLTBATCH {
    LPRECT lprDest;
    LPDIRECTDRAWSURFACE lpDDSSrc;
    LPRECT lprSrc;
    DWORD dwFlags;
    LPDDBLTFX lpDDBltFx;
} DDBLTBATCH, *LPDDBLTBATCH;

typedef struct _DDOVERLAYFX {
    DWORD dwSize;
    DWORD dwAlphaEdgeBlendBitDepth;
    DWORD dwAlphaEdgeBlend;
    DWORD dwReserved;
    DWORD dwAlphaDestConstBitDepth;
    union {
        DWORD dwAlphaDestConst;
        LPDIRECTDRAWSURFACE lpDDSAlphaDest;
    };
    DWORD dwAlphaSrcConstBitDepth;
    union {
        DWORD dwAlphaSrcConst;
        LPDIRECTDRAWSURFACE lpDDSAlphaSrc;
    };
    DDCOLORKEY dckDestColorkey;
    DDCOLORKEY dckSrcColorkey;
    DWORD dwDDFX;
    DWORD dwFlags;
} DDOVERLAYFX, *LPDDOVERLAYFX;

typedef HRESULT (CALLBACK *LPDDENUMMODESCALLBACK)(LPDDSURFACEDESC, LPVOID);
typedef HRESULT (CALLBACK *LPDDENUMSURFACESCALLBACK)(LPDIRECTDRAWSURFACE, LPDDSURFACEDESC, LPVOID);
typedef BOOL (CALLBACK *LPDDENUMCALLBACKA)(GUID *, LPSTR, LPSTR, LPVOID);
typedef LPDDENUMCALLBACKA LPDDENUMCALLBACK;

typedef struct IDirectDrawVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IDirectDraw *This, REFIID riid, void **object);
    ULONG (STDMETHODCALLTYPE *AddRef)(IDirectDraw *This);
    ULONG (STDMETHODCALLTYPE *Release)(IDirectDraw *This);
    HRESULT (STDMETHODCALLTYPE *Compact)(IDirectDraw *This);
    HRESULT (STDMETHODCALLTYPE *CreateClipper)(IDirectDraw *This, DWORD flags, LPDIRECTDRAWCLIPPER *clipper,
                                               IUnknown *outer);
    HRESULT (STDMETHODCALLTYPE *CreatePalette)(IDirectDraw *This, DWORD flags, LPPALETTEENTRY entries,
                                               LPDIRECTDRAWPALETTE *palette, IUnknown *outer);
    HRESULT (STDMETHODCALLTYPE *CreateSurface)(IDirectDraw *This, LPDDSURFACEDESC desc, LPDIRECTDRAWSURFACE *surface,
                                               IUnknown *outer);
    HRESULT (STDMETHODCALLTYPE *DuplicateSurface)(IDirectDraw *This, LPDIRECTDRAWSURFACE source,
                                                  LPDIRECTDRAWSURFACE *duplicate);
    HRESULT (STDMETHODCALLTYPE *EnumDisplayModes)(IDirectDraw *This, DWORD flags, LPDDSURFACEDESC desc,
                                                  LPVOID context, LPDDENUMMODESCALLBACK callback);
    HRESULT (STDMETHODCALLTYPE *EnumSurfaces)(IDirectDraw *This, DWORD flags, LPDDSURFACEDESC desc, LPVOID context,
                                              LPDDENUMSURFACESCALLBACK callback);
    HRESULT (STDMETHODCALLTYPE *FlipToGDISurface)(IDirectDraw *This);
    HRESULT (STDMETHODCALLTYPE *GetCaps)(IDirectDraw *This, LPDDCAPS driver, LPDDCAPS hel);
    HRESULT (STDMETHODCALLTYPE *GetDisplayMode)(IDirectDraw *This, LPDDSURFACEDESC desc);
    HRESULT (STDMETHODCALLTYPE *GetFourCCCodes)(IDirectDraw *This, LPDWORD count, LPDWORD codes);
    HRESULT (STDMETHODCALLTYPE *GetGDISurface)(IDirectDraw *This, LPDIRECTDRAWSURFACE *surface);
    HRESULT (STDMETHODCALLTYPE *GetMonitorFrequency)(IDirectDraw *This, LPDWORD frequency);
    HRESULT (STDMETHODCALLTYPE *GetScanLine)(IDirectDraw *This, LPDWORD line);
    HRESULT (STDMETHODCALLTYPE *GetVerticalBlankStatus)(IDirectDraw *This, LPBOOL in_blank);
    HRESULT (STDMETHODCALLTYPE *Initialize)(IDirectDraw *This, GUID *guid);
    HRESULT (STDMETHODCALLTYPE *RestoreDisplayMode)(IDirectDraw *This);
    HRESULT (STDMETHODCALLTYPE *SetCooperativeLevel)(IDirectDraw *This, HWND hwnd, DWORD flags);
    HRESULT (STDMETHODCALLTYPE *SetDisplayMode)(IDirectDraw *This, DWORD width, DWORD height, DWORD bpp);
    HRESULT (STDMETHODCALLTYPE *WaitForVerticalBlank)(IDirectDraw *This, DWORD flags, HANDLE event);
} IDirectDrawVtbl;
struct IDirectDraw {
    const IDirectDrawVtbl *lpVtbl;
};

typedef struct IDirectDrawSurfaceVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IDirectDrawSurface *This, REFIID riid, void **object);
    ULONG (STDMETHODCALLTYPE *AddRef)(IDirectDrawSurface *This);
    ULONG (STDMETHODCALLTYPE *Release)(IDirectDrawSurface *This);
    HRESULT (STDMETHODCALLTYPE *AddAttachedSurface)(IDirectDrawSurface *This, LPDIRECTDRAWSURFACE attached);
    HRESULT (STDMETHODCALLTYPE *AddOverlayDirtyRect)(IDirectDrawSurface *This, LPRECT rect);
    HRESULT (STDMETHODCALLTYPE *Blt)(IDirectDrawSurface *This, LPRECT dest, LPDIRECTDRAWSURFACE source, LPRECT src,
                                     DWORD flags, LPDDBLTFX fx);
    HRESULT (STDMETHODCALLTYPE *BltBatch)(IDirectDrawSurface *This, LPDDBLTBATCH batch, DWORD count, DWORD flags);
    HRESULT (STDMETHODCALLTYPE *BltFast)(IDirectDrawSurface *This, DWORD x, DWORD y, LPDIRECTDRAWSURFACE source,
                                         LPRECT src, DWORD flags);
    HRESULT (STDMETHODCALLTYPE *DeleteAttachedSurface)(IDirectDrawSurface *This, DWORD flags,
                                                       LPDIRECTDRAWSURFACE attached);
    HRESULT (STDMETHODCALLTYPE *EnumAttachedSurfaces)(IDirectDrawSurface *This, LPVOID context,
                                                      LPDDENUMSURFACESCALLBACK callback);
    HRESULT (STDMETHODCALLTYPE *EnumOverlayZOrders)(IDirectDrawSurface *This, DWORD flags, LPVOID context,
                                                    LPDDENUMSURFACESCALLBACK callback);
    HRESULT (STDMETHODCALLTYPE *Flip)(IDirectDrawSurface *This, LPDIRECTDRAWSURFACE target, DWORD flags);
    HRESULT (STDMETHODCALLTYPE *GetAttachedSurface)(IDirectDrawSurface *This, LPDDSCAPS caps,
                                                    LPDIRECTDRAWSURFACE *attached);
    HRESULT (STDMETHODCALLTYPE *GetBltStatus)(IDirectDrawSurface *This, DWORD flags);
    HRESULT (STDMETHODCALLTYPE *GetCaps)(IDirectDrawSurface *This, LPDDSCAPS caps);
    HRESULT (STDMETHODCALLTYPE *GetClipper)(IDirectDrawSurface *This, LPDIRECTDRAWCLIPPER *clipper);
    HRESULT (STDMETHODCALLTYPE *GetColorKey)(IDirectDrawSurface *This, DWORD flags, LPDDCOLORKEY key);
    HRESULT (STDMETHODCALLTYPE *GetDC)(IDirectDrawSurface *This, HDC *dc);
    HRESULT (STDMETHODCALLTYPE *GetFlipStatus)(IDirectDrawSurface *This, DWORD flags);
    HRESULT (STDMETHODCALLTYPE *GetOverlayPosition)(IDirectDrawSurface *This, LPLONG x, LPLONG y);
    HRESULT (STDMETHODCALLTYPE *GetPalette)(IDirectDrawSurface *This, LPDIRECTDRAWPALETTE *palette);
    HRESULT (STDMETHODCALLTYPE *GetPixelFormat)(IDirectDrawSurface *This, LPDDPIXELFORMAT format);
    HRESULT (STDMETHODCALLTYPE *GetSurfaceDesc)(IDirectDrawSurface *This, LPDDSURFACEDESC desc);
    HRESULT (STDMETHODCALLTYPE *Initialize)(IDirectDrawSurface *This, LPDIRECTDRAW dd, LPDDSURFACEDESC desc);
    HRESULT (STDMETHODCALLTYPE *IsLost)(IDirectDrawSurface *This);
    HRESULT (STDMETHODCALLTYPE *Lock)(IDirectDrawSurface *This, LPRECT rect, LPDDSURFACEDESC desc, DWORD flags,
                                      HANDLE event);
    HRESULT (STDMETHODCALLTYPE *ReleaseDC)(IDirectDrawSurface *This, HDC dc);
    HRESULT (STDMETHODCALLTYPE *Restore)(IDirectDrawSurface *This);
    HRESULT (STDMETHODCALLTYPE *SetClipper)(IDirectDrawSurface *This, LPDIRECTDRAWCLIPPER clipper);
    HRESULT (STDMETHODCALLTYPE *SetColorKey)(IDirectDrawSurface *This, DWORD flags, LPDDCOLORKEY key);
    HRESULT (STDMETHODCALLTYPE *SetOverlayPosition)(IDirectDrawSurface *This, LONG x, LONG y);
    HRESULT (STDMETHODCALLTYPE *SetPalette)(IDirectDrawSurface *This, LPDIRECTDRAWPALETTE palette);
    HRESULT (STDMETHODCALLTYPE *Unlock)(IDirectDrawSurface *This, LPVOID pointer);
    HRESULT (STDMETHODCALLTYPE *UpdateOverlay)(IDirectDrawSurface *This, LPRECT src, LPDIRECTDRAWSURFACE dest,
                                               LPRECT dest_rect, DWORD flags, LPDDOVERLAYFX fx);
    HRESULT (STDMETHODCALLTYPE *UpdateOverlayDisplay)(IDirectDrawSurface *This, DWORD flags);
    HRESULT (STDMETHODCALLTYPE *UpdateOverlayZOrder)(IDirectDrawSurface *This, DWORD flags,
                                                     LPDIRECTDRAWSURFACE reference);
} IDirectDrawSurfaceVtbl;
struct IDirectDrawSurface {
    const IDirectDrawSurfaceVtbl *lpVtbl;
};

typedef struct IDirectDrawPaletteVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IDirectDrawPalette *This, REFIID riid, void **object);
    ULONG (STDMETHODCALLTYPE *AddRef)(IDirectDrawPalette *This);
    ULONG (STDMETHODCALLTYPE *Release)(IDirectDrawPalette *This);
    HRESULT (STDMETHODCALLTYPE *GetCaps)(IDirectDrawPalette *This, LPDWORD caps);
    HRESULT (STDMETHODCALLTYPE *GetEntries)(IDirectDrawPalette *This, DWORD flags, DWORD start, DWORD count,
                                            LPPALETTEENTRY entries);
    HRESULT (STDMETHODCALLTYPE *Initialize)(IDirectDrawPalette *This, LPDIRECTDRAW dd, DWORD flags,
                                            LPPALETTEENTRY entries);
    HRESULT (STDMETHODCALLTYPE *SetEntries)(IDirectDrawPalette *This, DWORD flags, DWORD start, DWORD count,
                                            LPPALETTEENTRY entries);
} IDirectDrawPaletteVtbl;
struct IDirectDrawPalette {
    const IDirectDrawPaletteVtbl *lpVtbl;
};

typedef struct IDirectDrawClipperVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IDirectDrawClipper *This, REFIID riid, void **object);
    ULONG (STDMETHODCALLTYPE *AddRef)(IDirectDrawClipper *This);
    ULONG (STDMETHODCALLTYPE *Release)(IDirectDrawClipper *This);
    HRESULT (STDMETHODCALLTYPE *GetClipList)(IDirectDrawClipper *This, LPRECT rect, LPRGNDATA list, LPDWORD size);
    HRESULT (STDMETHODCALLTYPE *GetHWnd)(IDirectDrawClipper *This, HWND *hwnd);
    HRESULT (STDMETHODCALLTYPE *Initialize)(IDirectDrawClipper *This, LPDIRECTDRAW dd, DWORD flags);
    HRESULT (STDMETHODCALLTYPE *IsClipListChanged)(IDirectDrawClipper *This, BOOL *changed);
    HRESULT (STDMETHODCALLTYPE *SetClipList)(IDirectDrawClipper *This, LPRGNDATA list, DWORD flags);
    HRESULT (STDMETHODCALLTYPE *SetHWnd)(IDirectDrawClipper *This, DWORD flags, HWND hwnd);
} IDirectDrawClipperVtbl;
struct IDirectDrawClipper {
    const IDirectDrawClipperVtbl *lpVtbl;
};

#define IDirectDraw_QueryInterface(p, a, b) (p)->lpVtbl->QueryInterface(p, a, b)
#define IDirectDraw_AddRef(p) (p)->lpVtbl->AddRef(p)
#define IDirectDraw_Release(p) (p)->lpVtbl->Release(p)
#define IDirectDraw_Compact(p) (p)->lpVtbl->Compact(p)
#define IDirectDraw_CreateClipper(p, a, b, c) (p)->lpVtbl->CreateClipper(p, a, b, c)
#define IDirectDraw_CreatePalette(p, a, b, c, d) (p)->lpVtbl->CreatePalette(p, a, b, c, d)
#define IDirectDraw_CreateSurface(p, a, b, c) (p)->lpVtbl->CreateSurface(p, a, b, c)
#define IDirectDraw_DuplicateSurface(p, a, b) (p)->lpVtbl->DuplicateSurface(p, a, b)
#define IDirectDraw_EnumDisplayModes(p, a, b, c, d) (p)->lpVtbl->EnumDisplayModes(p, a, b, c, d)
#define IDirectDraw_EnumSurfaces(p, a, b, c, d) (p)->lpVtbl->EnumSurfaces(p, a, b, c, d)
#define IDirectDraw_FlipToGDISurface(p) (p)->lpVtbl->FlipToGDISurface(p)
#define IDirectDraw_GetCaps(p, a, b) (p)->lpVtbl->GetCaps(p, a, b)
#define IDirectDraw_GetDisplayMode(p, a) (p)->lpVtbl->GetDisplayMode(p, a)
#define IDirectDraw_GetFourCCCodes(p, a, b) (p)->lpVtbl->GetFourCCCodes(p, a, b)
#define IDirectDraw_GetGDISurface(p, a) (p)->lpVtbl->GetGDISurface(p, a)
#define IDirectDraw_GetMonitorFrequency(p, a) (p)->lpVtbl->GetMonitorFrequency(p, a)
#define IDirectDraw_GetScanLine(p, a) (p)->lpVtbl->GetScanLine(p, a)
#define IDirectDraw_GetVerticalBlankStatus(p, a) (p)->lpVtbl->GetVerticalBlankStatus(p, a)
#define IDirectDraw_Initialize(p, a) (p)->lpVtbl->Initialize(p, a)
#define IDirectDraw_RestoreDisplayMode(p) (p)->lpVtbl->RestoreDisplayMode(p)
#define IDirectDraw_SetCooperativeLevel(p, a, b) (p)->lpVtbl->SetCooperativeLevel(p, a, b)
#define IDirectDraw_SetDisplayMode(p, a, b, c) (p)->lpVtbl->SetDisplayMode(p, a, b, c)
#define IDirectDraw_WaitForVerticalBlank(p, a, b) (p)->lpVtbl->WaitForVerticalBlank(p, a, b)
#define IDirectDrawSurface_QueryInterface(p, a, b) (p)->lpVtbl->QueryInterface(p, a, b)
#define IDirectDrawSurface_AddRef(p) (p)->lpVtbl->AddRef(p)
#define IDirectDrawSurface_Release(p) (p)->lpVtbl->Release(p)
#define IDirectDrawSurface_AddAttachedSurface(p, a) (p)->lpVtbl->AddAttachedSurface(p, a)
#define IDirectDrawSurface_AddOverlayDirtyRect(p, a) (p)->lpVtbl->AddOverlayDirtyRect(p, a)
#define IDirectDrawSurface_Blt(p, a, b, c, d, e) (p)->lpVtbl->Blt(p, a, b, c, d, e)
#define IDirectDrawSurface_BltBatch(p, a, b, c) (p)->lpVtbl->BltBatch(p, a, b, c)
#define IDirectDrawSurface_BltFast(p, a, b, c, d, e) (p)->lpVtbl->BltFast(p, a, b, c, d, e)
#define IDirectDrawSurface_DeleteAttachedSurface(p, a, b) (p)->lpVtbl->DeleteAttachedSurface(p, a, b)
#define IDirectDrawSurface_EnumAttachedSurfaces(p, a, b) (p)->lpVtbl->EnumAttachedSurfaces(p, a, b)
#define IDirectDrawSurface_EnumOverlayZOrders(p, a, b, c) (p)->lpVtbl->EnumOverlayZOrders(p, a, b, c)
#define IDirectDrawSurface_Flip(p, a, b) (p)->lpVtbl->Flip(p, a, b)
#define IDirectDrawSurface_GetAttachedSurface(p, a, b) (p)->lpVtbl->GetAttachedSurface(p, a, b)
#define IDirectDrawSurface_GetBltStatus(p, a) (p)->lpVtbl->GetBltStatus(p, a)
#define IDirectDrawSurface_GetCaps(p, a) (p)->lpVtbl->GetCaps(p, a)
#define IDirectDrawSurface_GetClipper(p, a) (p)->lpVtbl->GetClipper(p, a)
#define IDirectDrawSurface_GetColorKey(p, a, b) (p)->lpVtbl->GetColorKey(p, a, b)
#define IDirectDrawSurface_GetDC(p, a) (p)->lpVtbl->GetDC(p, a)
#define IDirectDrawSurface_GetFlipStatus(p, a) (p)->lpVtbl->GetFlipStatus(p, a)
#define IDirectDrawSurface_GetOverlayPosition(p, a, b) (p)->lpVtbl->GetOverlayPosition(p, a, b)
#define IDirectDrawSurface_GetPalette(p, a) (p)->lpVtbl->GetPalette(p, a)
#define IDirectDrawSurface_GetPixelFormat(p, a) (p)->lpVtbl->GetPixelFormat(p, a)
#define IDirectDrawSurface_GetSurfaceDesc(p, a) (p)->lpVtbl->GetSurfaceDesc(p, a)
#define IDirectDrawSurface_Initialize(p, a, b) (p)->lpVtbl->Initialize(p, a, b)
#define IDirectDrawSurface_IsLost(p) (p)->lpVtbl->IsLost(p)
#define IDirectDrawSurface_Lock(p, a, b, c, d) (p)->lpVtbl->Lock(p, a, b, c, d)
#define IDirectDrawSurface_ReleaseDC(p, a) (p)->lpVtbl->ReleaseDC(p, a)
#define IDirectDrawSurface_Restore(p) (p)->lpVtbl->Restore(p)
#define IDirectDrawSurface_SetClipper(p, a) (p)->lpVtbl->SetClipper(p, a)
#define IDirectDrawSurface_SetColorKey(p, a, b) (p)->lpVtbl->SetColorKey(p, a, b)
#define IDirectDrawSurface_SetOverlayPosition(p, a, b) (p)->lpVtbl->SetOverlayPosition(p, a, b)
#define IDirectDrawSurface_SetPalette(p, a) (p)->lpVtbl->SetPalette(p, a)
#define IDirectDrawSurface_Unlock(p, b) (p)->lpVtbl->Unlock(p, b)
#define IDirectDrawSurface_UpdateOverlay(p, a, b, c, d, e) (p)->lpVtbl->UpdateOverlay(p, a, b, c, d, e)
#define IDirectDrawSurface_UpdateOverlayDisplay(p, a) (p)->lpVtbl->UpdateOverlayDisplay(p, a)
#define IDirectDrawSurface_UpdateOverlayZOrder(p, a, b) (p)->lpVtbl->UpdateOverlayZOrder(p, a, b)
#define IDirectDrawPalette_QueryInterface(p, a, b) (p)->lpVtbl->QueryInterface(p, a, b)
#define IDirectDrawPalette_AddRef(p) (p)->lpVtbl->AddRef(p)
#define IDirectDrawPalette_Release(p) (p)->lpVtbl->Release(p)
#define IDirectDrawPalette_GetCaps(p, a) (p)->lpVtbl->GetCaps(p, a)
#define IDirectDrawPalette_GetEntries(p, a, b, c, d) (p)->lpVtbl->GetEntries(p, a, b, c, d)
#define IDirectDrawPalette_Initialize(p, a, b, c) (p)->lpVtbl->Initialize(p, a, b, c)
#define IDirectDrawPalette_SetEntries(p, a, b, c, d) (p)->lpVtbl->SetEntries(p, a, b, c, d)
#define IDirectDrawClipper_QueryInterface(p, a, b) (p)->lpVtbl->QueryInterface(p, a, b)
#define IDirectDrawClipper_AddRef(p) (p)->lpVtbl->AddRef(p)
#define IDirectDrawClipper_Release(p) (p)->lpVtbl->Release(p)
#define IDirectDrawClipper_SetHWnd(p, a, b) (p)->lpVtbl->SetHWnd(p, a, b)

#define _FACDD 0x876
#define MAKE_DDHRESULT(code) MAKE_HRESULT(1, _FACDD, code)
#define DD_OK S_OK
#define DD_FALSE S_FALSE
#define DDERR_ALREADYINITIALIZED MAKE_DDHRESULT(5)
#define DDERR_CANNOTATTACHSURFACE MAKE_DDHRESULT(10)
#define DDERR_CANNOTDETACHSURFACE MAKE_DDHRESULT(20)
#define DDERR_CURRENTLYNOTAVAIL MAKE_DDHRESULT(40)
#define DDERR_EXCEPTION MAKE_DDHRESULT(55)
#define DDERR_GENERIC E_FAIL
#define DDERR_HEIGHTALIGN MAKE_DDHRESULT(90)
#define DDERR_INCOMPATIBLEPRIMARY MAKE_DDHRESULT(95)
#define DDERR_INVALIDCAPS MAKE_DDHRESULT(100)
#define DDERR_INVALIDCLIPLIST MAKE_DDHRESULT(110)
#define DDERR_INVALIDMODE MAKE_DDHRESULT(120)
#define DDERR_INVALIDOBJECT MAKE_DDHRESULT(130)
#define DDERR_INVALIDPARAMS E_INVALIDARG
#define DDERR_INVALIDPIXELFORMAT MAKE_DDHRESULT(145)
#define DDERR_INVALIDRECT MAKE_DDHRESULT(150)
#define DDERR_LOCKEDSURFACES MAKE_DDHRESULT(160)
#define DDERR_NO3D MAKE_DDHRESULT(170)
#define DDERR_NOALPHAHW MAKE_DDHRESULT(180)
#define DDERR_NOCLIPLIST MAKE_DDHRESULT(205)
#define DDERR_NOCOLORCONVHW MAKE_DDHRESULT(210)
#define DDERR_NOCOOPERATIVELEVELSET MAKE_DDHRESULT(212)
#define DDERR_NOCOLORKEY MAKE_DDHRESULT(215)
#define DDERR_NOCOLORKEYHW MAKE_DDHRESULT(220)
#define DDERR_NODIRECTDRAWSUPPORT MAKE_DDHRESULT(222)
#define DDERR_NOEXCLUSIVEMODE MAKE_DDHRESULT(225)
#define DDERR_NOFLIPHW MAKE_DDHRESULT(230)
#define DDERR_NOGDI MAKE_DDHRESULT(240)
#define DDERR_NOMIRRORHW MAKE_DDHRESULT(250)
#define DDERR_NOTFOUND MAKE_DDHRESULT(255)
#define DDERR_NOOVERLAYHW MAKE_DDHRESULT(260)
#define DDERR_NORASTEROPHW MAKE_DDHRESULT(280)
#define DDERR_NOROTATIONHW MAKE_DDHRESULT(290)
#define DDERR_NOSTRETCHHW MAKE_DDHRESULT(310)
#define DDERR_NOT4BITCOLOR MAKE_DDHRESULT(316)
#define DDERR_NOT4BITCOLORINDEX MAKE_DDHRESULT(317)
#define DDERR_NOT8BITCOLOR MAKE_DDHRESULT(320)
#define DDERR_NOTEXTUREHW MAKE_DDHRESULT(330)
#define DDERR_NOVSYNCHW MAKE_DDHRESULT(335)
#define DDERR_NOZBUFFERHW MAKE_DDHRESULT(340)
#define DDERR_NOZOVERLAYHW MAKE_DDHRESULT(350)
#define DDERR_OUTOFCAPS MAKE_DDHRESULT(360)
#define DDERR_OUTOFMEMORY E_OUTOFMEMORY
#define DDERR_OUTOFVIDEOMEMORY MAKE_DDHRESULT(380)
#define DDERR_OVERLAYCANTCLIP MAKE_DDHRESULT(382)
#define DDERR_OVERLAYCOLORKEYONLYONEACTIVE MAKE_DDHRESULT(384)
#define DDERR_PALETTEBUSY MAKE_DDHRESULT(387)
#define DDERR_COLORKEYNOTSET MAKE_DDHRESULT(400)
#define DDERR_SURFACEALREADYATTACHED MAKE_DDHRESULT(410)
#define DDERR_SURFACEALREADYDEPENDENT MAKE_DDHRESULT(420)
#define DDERR_SURFACEBUSY MAKE_DDHRESULT(430)
#define DDERR_CANTLOCKSURFACE MAKE_DDHRESULT(435)
#define DDERR_SURFACEISOBSCURED MAKE_DDHRESULT(440)
#define DDERR_SURFACELOST MAKE_DDHRESULT(450)
#define DDERR_SURFACENOTATTACHED MAKE_DDHRESULT(460)
#define DDERR_TOOBIGHEIGHT MAKE_DDHRESULT(470)
#define DDERR_TOOBIGSIZE MAKE_DDHRESULT(480)
#define DDERR_TOOBIGWIDTH MAKE_DDHRESULT(490)
#define DDERR_UNSUPPORTED E_NOTIMPL
#define DDERR_UNSUPPORTEDFORMAT MAKE_DDHRESULT(510)
#define DDERR_UNSUPPORTEDMASK MAKE_DDHRESULT(520)
#define DDERR_VERTICALBLANKINPROGRESS MAKE_DDHRESULT(537)
#define DDERR_WASSTILLDRAWING MAKE_DDHRESULT(540)
#define DDERR_XALIGN MAKE_DDHRESULT(560)
#define DDERR_INVALIDDIRECTDRAWGUID MAKE_DDHRESULT(561)
#define DDERR_DIRECTDRAWALREADYCREATED MAKE_DDHRESULT(562)
#define DDERR_NODIRECTDRAWHW MAKE_DDHRESULT(563)
#define DDERR_PRIMARYSURFACEALREADYEXISTS MAKE_DDHRESULT(564)
#define DDERR_NOEMULATION MAKE_DDHRESULT(565)
#define DDERR_REGIONTOOSMALL MAKE_DDHRESULT(566)
#define DDERR_CLIPPERISUSINGHWND MAKE_DDHRESULT(567)
#define DDERR_NOCLIPPERATTACHED MAKE_DDHRESULT(568)
#define DDERR_NOHWND MAKE_DDHRESULT(569)
#define DDERR_HWNDSUBCLASSED MAKE_DDHRESULT(570)
#define DDERR_HWNDALREADYSET MAKE_DDHRESULT(571)
#define DDERR_NOPALETTEATTACHED MAKE_DDHRESULT(572)
#define DDERR_NOPALETTEHW MAKE_DDHRESULT(573)
#define DDERR_BLTFASTCANTCLIP MAKE_DDHRESULT(574)
#define DDERR_NOBLTHW MAKE_DDHRESULT(575)
#define DDERR_NODDROPSHW MAKE_DDHRESULT(576)
#define DDERR_OVERLAYNOTVISIBLE MAKE_DDHRESULT(577)
#define DDERR_NOOVERLAYDEST MAKE_DDHRESULT(578)
#define DDERR_INVALIDPOSITION MAKE_DDHRESULT(579)
#define DDERR_NOTAOVERLAYSURFACE MAKE_DDHRESULT(580)
#define DDERR_EXCLUSIVEMODEALREADYSET MAKE_DDHRESULT(581)
#define DDERR_NOTFLIPPABLE MAKE_DDHRESULT(582)
#define DDERR_CANTDUPLICATE MAKE_DDHRESULT(583)
#define DDERR_NOTLOCKED MAKE_DDHRESULT(584)
#define DDERR_CANTCREATEDC MAKE_DDHRESULT(585)
#define DDERR_NODC MAKE_DDHRESULT(586)
#define DDERR_WRONGMODE MAKE_DDHRESULT(587)
#define DDERR_IMPLICITLYCREATED MAKE_DDHRESULT(588)
#define DDERR_NOTPALETTIZED MAKE_DDHRESULT(589)
#define DDERR_UNSUPPORTEDMODE MAKE_DDHRESULT(590)
#define DDERR_DCALREADYCREATED MAKE_DDHRESULT(620)

#define DDSD_CAPS 0x00000001
#define DDSD_HEIGHT 0x00000002
#define DDSD_WIDTH 0x00000004
#define DDSD_PITCH 0x00000008
#define DDSD_BACKBUFFERCOUNT 0x00000020
#define DDSD_ZBUFFERBITDEPTH 0x00000040
#define DDSD_ALPHABITDEPTH 0x00000080
#define DDSD_LPSURFACE 0x00000800
#define DDSD_PIXELFORMAT 0x00001000
#define DDSD_CKDESTOVERLAY 0x00002000
#define DDSD_CKDESTBLT 0x00004000
#define DDSD_CKSRCOVERLAY 0x00008000
#define DDSD_CKSRCBLT 0x00010000
#define DDSD_MIPMAPCOUNT 0x00020000
#define DDSD_REFRESHRATE 0x00040000
#define DDSD_ALL 0x000ff9ee
#define DDSCAPS_ALPHA 0x00000002
#define DDSCAPS_BACKBUFFER 0x00000004
#define DDSCAPS_COMPLEX 0x00000008
#define DDSCAPS_FLIP 0x00000010
#define DDSCAPS_FRONTBUFFER 0x00000020
#define DDSCAPS_OFFSCREENPLAIN 0x00000040
#define DDSCAPS_OVERLAY 0x00000080
#define DDSCAPS_PALETTE 0x00000100
#define DDSCAPS_PRIMARYSURFACE 0x00000200
#define DDSCAPS_SYSTEMMEMORY 0x00000800
#define DDSCAPS_TEXTURE 0x00001000
#define DDSCAPS_3DDEVICE 0x00002000
#define DDSCAPS_VIDEOMEMORY 0x00004000
#define DDSCAPS_VISIBLE 0x00008000
#define DDSCAPS_WRITEONLY 0x00010000
#define DDSCAPS_ZBUFFER 0x00020000
#define DDSCAPS_OWNDC 0x00040000
#define DDSCAPS_MODEX 0x00200000
#define DDPF_ALPHAPIXELS 0x00000001
#define DDPF_ALPHA 0x00000002
#define DDPF_FOURCC 0x00000004
#define DDPF_PALETTEINDEXED4 0x00000008
#define DDPF_PALETTEINDEXEDTO8 0x00000010
#define DDPF_PALETTEINDEXED8 0x00000020
#define DDPF_RGB 0x00000040
#define DDPF_COMPRESSED 0x00000080
#define DDPF_RGBTOYUV 0x00000100
#define DDPF_YUV 0x00000200
#define DDPF_ZBUFFER 0x00000400
#define DDSCL_FULLSCREEN 0x00000001
#define DDSCL_ALLOWREBOOT 0x00000002
#define DDSCL_NOWINDOWCHANGES 0x00000004
#define DDSCL_NORMAL 0x00000008
#define DDSCL_EXCLUSIVE 0x00000010
#define DDSCL_ALLOWMODEX 0x00000040
#define DDBLT_ALPHADEST 0x00000001
#define DDBLT_ALPHASRC 0x00000010
#define DDBLT_ASYNC 0x00000200
#define DDBLT_COLORFILL 0x00000400
#define DDBLT_DDFX 0x00000800
#define DDBLT_DDROPS 0x00001000
#define DDBLT_KEYDEST 0x00002000
#define DDBLT_KEYDESTOVERRIDE 0x00004000
#define DDBLT_KEYSRC 0x00008000
#define DDBLT_KEYSRCOVERRIDE 0x00010000
#define DDBLT_ROP 0x00020000
#define DDBLT_ROTATIONANGLE 0x00040000
#define DDBLT_ZBUFFER 0x00080000
#define DDBLT_WAIT 0x01000000
#define DDBLT_DEPTHFILL 0x02000000
#define DDBLTFAST_NOCOLORKEY 0x00000000
#define DDBLTFAST_SRCCOLORKEY 0x00000001
#define DDBLTFAST_DESTCOLORKEY 0x00000002
#define DDBLTFAST_WAIT 0x00000010
#define DDFLIP_WAIT 0x00000001
#define DDLOCK_SURFACEMEMORYPTR 0x00000000
#define DDLOCK_WAIT 0x00000001
#define DDLOCK_EVENT 0x00000002
#define DDLOCK_READONLY 0x00000010
#define DDLOCK_WRITEONLY 0x00000020
#define DDLOCK_NOSYSLOCK 0x00000800
#define DDGFS_CANFLIP 0x00000001
#define DDGFS_ISFLIPDONE 0x00000002
#define DDGBS_CANBLT 0x00000001
#define DDGBS_ISBLTDONE 0x00000002
#define DDCKEY_COLORSPACE 0x00000001
#define DDCKEY_DESTBLT 0x00000002
#define DDCKEY_DESTOVERLAY 0x00000004
#define DDCKEY_SRCBLT 0x00000008
#define DDCKEY_SRCOVERLAY 0x00000010
#define DDCAPS_3D 0x00000001
#define DDCAPS_BLT 0x00000040
#define DDCAPS_BLTQUEUE 0x00000080
#define DDCAPS_BLTFOURCC 0x00000100
#define DDCAPS_BLTSTRETCH 0x00000200
#define DDCAPS_GDI 0x00000400
#define DDCAPS_OVERLAY 0x00000800
#define DDCAPS_PALETTE 0x00008000
#define DDCAPS_PALETTEVSYNC 0x00010000
#define DDCAPS_READSCANLINE 0x00020000
#define DDCAPS_VBI 0x00080000
#define DDCAPS_ZBLTS 0x00100000
#define DDCAPS_ZOVERLAYS 0x00200000
#define DDCAPS_COLORKEY 0x00400000
#define DDCAPS_ALPHA 0x00800000
#define DDCAPS_COLORKEYHWASSIST 0x01000000
#define DDCAPS_NOHARDWARE 0x02000000
#define DDCAPS_BLTCOLORFILL 0x04000000
#define DDCAPS_BANKSWITCHED 0x08000000
#define DDCAPS_BLTDEPTHFILL 0x10000000
#define DDCAPS_CANCLIP 0x20000000
#define DDCAPS_CANCLIPSTRETCHED 0x40000000
#define DDCAPS_CANBLTSYSMEM 0x80000000
#define DDCKEYCAPS_DESTBLT 0x00000001
#define DDCKEYCAPS_SRCBLT 0x00000200
#define DDPCAPS_4BIT 0x00000001
#define DDPCAPS_8BITENTRIES 0x00000002
#define DDPCAPS_8BIT 0x00000004
#define DDPCAPS_INITIALIZE 0x00000008
#define DDPCAPS_PRIMARYSURFACE 0x00000010
#define DDPCAPS_PRIMARYSURFACELEFT 0x00000020
#define DDPCAPS_ALLOW256 0x00000040
#define DDPCAPS_VSYNC 0x00000080
#define DDWAITVB_BLOCKBEGIN 0x00000001
#define DDWAITVB_BLOCKBEGINEVENT 0x00000002
#define DDWAITVB_BLOCKEND 0x00000004
#define DDEDM_REFRESHRATES 0x00000001

HRESULT WINAPI DirectDrawCreate(GUID *guid, LPDIRECTDRAW *out, IUnknown *outer);
HRESULT WINAPI DirectDrawEnumerateA(LPDDENUMCALLBACKA callback, LPVOID context);
#define DirectDrawEnumerate DirectDrawEnumerateA

RR95_EXTERN_C_END

#endif
