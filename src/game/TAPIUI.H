#ifndef TAPIUI_H
#define TAPIUI_H

#include "PHONEFMT.H"

enum { TAPI_DIAL_DIALOG = 400, TAPI_ANSWER_DIALOG = 401,
       TAPI_DEVICE_ICON = 4012, TAPI_NAME_LABEL = 4013, TAPI_AREA_LABEL = 4014,
       TAPI_NUMBER_LABEL = 4015, TAPI_COUNTRY_LABEL = 4016,
       TAPI_LOCATION_LABEL = 4017, TAPI_CARD_LABEL = 4018, TAPI_PHONEBOOK_GROUP = 4019,
       TAPI_LOCATION_GROUP = 4020,
       TAPI_REFRESH_LOCATIONS = 4022, TAPI_REFRESH_DEVICES = 4023 };
enum { TAPI_DEVICE_READY = 0, TAPI_DEVICE_UNAVAILABLE = 1,
       TAPI_DEVICE_BAD_MEDIA = 3, TAPI_DEVICE_CANNOT_CALL = 4,
       TAPI_DEVICE_ALLOCATED = 5, TAPI_ADDRESS_CANNOT_CALL = 6,
       TAPI_DEVICE_NO_COMM_HANDLE = 7, TAPI_DEVICE_RETIRED = 8 };

extern DWORD g_dwModemMode, g_dwLineDeviceCount, g_dwLineApiVersion, g_dwLineDevConfigSize;
extern int g_nLineInitBusy, g_nTelephonyActive, g_nUseCanonicalNumber, g_nNetworkDialogAccepted;
extern HWND g_hNetworkDialog;
extern HINSTANCE g_hTapiInstance;
extern HCALL g_hCall;
extern HLINE g_hLine;
extern HLOCAL g_hLineDevConfig;
extern BYTE g_abLineDeviceRetired[256], g_bRaceChallengeInProgress, g_bIsNetworkHost, g_dwSessionCounter;
extern char g_szDataModemClass[], g_szTapiAppName[], g_szRegTapi[];

void ClearGlobalNetworkState(void);
void __fastcall SetNetworkDialogState(BYTE bEnabled);
void HandleNetworkDialogInit(void);
void __fastcall EnableNetworkDialogControls(BYTE bEnabled);
void __fastcall PopulateLineDeviceList(HWND hWnd);
DWORD __fastcall NegotiateLineVersion(DWORD dwDevice);
int __fastcall ValidateLineDevice(HWND hWnd);
int __fastcall CheckLineDeviceStatus(DWORD dwDevice);
BOOL CALLBACK NetworkDialogProc(HWND hWnd, UINT nMessage, WPARAM wParam, LPARAM lParam);

#endif
