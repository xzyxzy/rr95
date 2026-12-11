#ifndef TAPIDIAL_H
#define TAPIDIAL_H

#include "TAPICALL.H"

#if defined(_WIN64)
#pragma pack(push, 8)
#else
#pragma pack(push, 1)
#endif
typedef struct DialToken {
    LONG nError;                        // 0x00
    DWORD dwCapability;                 // 0x04
    const char *pszToken;                // 0x08
    int nPrompt;                        // 0x0c
} DialToken;
#pragma pack(pop)
#if defined(_WIN64)
STATIC_ASSERT(sizeof(DialToken) == 0x18 && offsetof(DialToken, pszToken) == 0x08, DialTokenSize);
#else
STATIC_ASSERT(sizeof(DialToken) == 0x10, DialTokenSize);
#endif

extern DialToken g_aDialTokens[5];
extern char g_szEmpty[];
LPLINECALLPARAMS __fastcall InitializeCallParams(LPLINECALLPARAMS pParams, const char *pszDisplay);
int __fastcall DialPhoneNumber(LPLINEDEVCAPS pCaps, char *pszDial, const char *pszDisplay);
LPLINECALLSTATUS __fastcall GetCallStatus(LPLINECALLSTATUS pStatus, HCALL hCall);
int __fastcall WaitForLineCallback(int nRequest);
int __fastcall RunMessageLoop(int nState);
int ShowOutOfMemoryError(void);
int __fastcall CreateDirectConnection(short nPort);
DWORD InitiateNetworkConnection(void);
int ShowNetworkSetupDialog(void);

#endif
