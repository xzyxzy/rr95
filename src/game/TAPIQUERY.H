#ifndef TAPIQUERY_H
#define TAPIQUERY_H

#include <windows.h>
#include <tapi.h>

extern HLINEAPP g_hLineApp;
DWORD *__fastcall AllocOrClearLocalBuffer(DWORD *pBuffer, DWORD dwSize, const char *pszContext);
int __fastcall HandleLineError(LONG nResult);
DWORD __fastcall NegotiateApiVersion(DWORD dwDevice);
LPLINEDEVCAPS __fastcall GetLineDeviceCaps(LPLINEDEVCAPS pCaps, DWORD dwDevice, DWORD dwVersion);
LPLINEADDRESSSTATUS __fastcall GetLineAddressStatus(LPLINEADDRESSSTATUS pStatus, HLINE hLine, DWORD dwAddress);
LPLINEADDRESSCAPS __fastcall GetLineAddressCaps(LPLINEADDRESSCAPS pCaps, DWORD dwDevice, DWORD dwAddress,
                                              DWORD dwVersion, DWORD dwExtension);

#endif
