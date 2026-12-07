#ifndef PHONEFMT_H
#define PHONEFMT_H

#include "PHONEBOOK.H"
#include "TAPIQUERY.H"

enum { TAPI_CANONICAL_NUMBER = 4008, TAPI_LOCATION_LIST = 4009,
       TAPI_CALLING_CARD = 4010, TAPI_DEVICE_LIST = 4011 };
extern DWORD g_dwLineDeviceId;
extern char g_szPhoneAddress[1024], g_szDisplayableNumber[1024], g_szDialableNumber[1024];

void __fastcall EnumerateLocations(HWND hWnd, const char *pszLocation, DWORD *pdwCountry, char *pszAreaCode);
LPLINETRANSLATEOUTPUT __fastcall TranslateAddress(LPLINETRANSLATEOUTPUT pOutput, DWORD dwDevice,
                                                DWORD dwVersion, const char *pszAddress);
void __fastcall PopulateCountryList(HWND hWnd, DWORD dwCountry);
void __cdecl ShowErrorMessage(const char *pszCaption, const char *pszFormat, ...);

#endif
