#ifndef RR95_SHIM_GDI_H
#define RR95_SHIM_GDI_H

#include <windows.h>

BOOL WINAPI rr95_gdi_TextOutA(HDC dc, int x, int y, LPCSTR text, int length);
int WINAPI rr95_gdi_DrawTextA(HDC dc, LPCSTR text, int length, LPRECT rect, UINT format);
int WINAPI rr95_gdi_DrawTextExA(HDC dc, LPSTR text, int length, LPRECT rect, UINT format, LPDRAWTEXTPARAMS params);

#endif
