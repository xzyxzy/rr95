#ifndef TAPICALL_H
#define TAPICALL_H

#include "TAPIUI.H"

extern int g_nCallState, g_nCallStateChanged, g_nCallConnected;
extern int g_nAwaitedLineRequest, g_nLineRequestResult, g_nLineReplyReceived;

char InitializeTelephony(void);
int __fastcall InitializeTapiLine(int nUnused);

int TeardownTelephonyLine(void);
int ShutdownTelephonyLine(void);
int __fastcall CreateSerialConnection(HANDLE hPort);
void SetRaceTermination(void);
void __fastcall EndMessageDialog(int nResult);

void CALLBACK TapiLineCallback(DWORD dwDevice, DWORD dwMessage, DWORD dwInstance,
                           DWORD dwParam1, DWORD dwParam2, DWORD dwParam3);
void __fastcall SetNetworkCompleteFlag(DWORD, DWORD, DWORD dwInstance, int nRequest, int nResult, DWORD dwUnused);
void __fastcall CloseNetworkConnection(DWORD dwDevice, DWORD dwUnusedEdx, DWORD dwInstance,
                                       DWORD dwParam1, DWORD dwParam2, DWORD dwParam3);
void __fastcall ProcessNetworkCallback(DWORD dwDevice, DWORD dwUnusedEdx, DWORD dwInstance,
                                       DWORD dwState, DWORD dwParam2, DWORD dwParam3);
void __fastcall UpdateNetworkProgress(DWORD, DWORD, DWORD dwInstance, DWORD dwDevice, DWORD dwUnused2, DWORD dwUnused3);
void __fastcall HandleNetworkEvent(HCALL hCall, DWORD dwUnusedEdx, DWORD dwInstance,
                                   DWORD dwState, DWORD dwMode, DWORD dwPrivilege);

#endif
