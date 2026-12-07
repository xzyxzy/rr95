// The TAPI registry value name that PopulateLineDeviceList below reads and
// NetworkDialogProc in TAPISESSION.C writes follows NetworkDialogProc's Answer literal
// at its retail address; the line-device literals below follow it. TAPISESSION.C owns
// the one-byte empty string.
// GLOBAL: ROADRASH 0x004676ac
char g_szRegTapi[] = "TAPI";

#include "TAPIUI.H"
#include "TAPIDIAL.H"


// PopulateLineDeviceList @ 0x00412250 -- __fastcall(ECX = network dialog).
// Unavailable, unnamed and empty names have distinct fallback text. A saved registry
// name overrides the old combo selection, and unterminated provider names are clamped.
// FUNCTION: ROADRASH 0x00412250
void __fastcall PopulateLineDeviceList(HWND hWnd)
{
    DWORD dwOffset;
    LPLINEDEVCAPS pCaps = 0;
    // STRING: ROADRASH 0x004676d8
    char szUnavailable[] = "Line Unavailable";
    // STRING: ROADRASH 0x004676c8
    char szUnnamed[] = "Line Unnamed";
    // STRING: ROADRASH 0x004676b4
    char szEmpty[] = "Line Name is Empty";
    DWORD dwSelected = 0;
    char szSaved[80];
    DWORD dwSize, dwDevice, dwVersion;
    HKEY hKey;
    char *pszName;

    szSaved[0] = g_szEmpty[0];
    memset(szSaved + 1, 0, sizeof(szSaved) - 1);
    if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &hKey)) {
        dwSize = sizeof(szSaved);
        RegQueryValueEx(hKey, g_szRegTapi, 0, 0, (BYTE *)szSaved, &dwSize);
        RegCloseKey(hKey);
    }
    if (SendDlgItemMessage(hWnd, TAPI_DEVICE_LIST, CB_GETCOUNT, 0, 0)) {
        dwSelected = SendDlgItemMessage(hWnd, TAPI_DEVICE_LIST, CB_GETCURSEL, 0, 0);
        SendDlgItemMessage(hWnd, TAPI_DEVICE_LIST, CB_RESETCONTENT, 0, 0);
    }
    for (dwDevice = 0; dwDevice < g_dwLineDeviceCount; ++dwDevice) {
        dwVersion = NegotiateLineVersion(dwDevice);
        if (dwVersion) {
            pCaps = GetLineDeviceCaps(pCaps, dwDevice, dwVersion);
            if (pCaps) {
                if (!pCaps->dwLineNameSize || !(dwOffset = pCaps->dwLineNameOffset) || pCaps->dwStringFormat != STRINGFORMAT_ASCII) {
                    pszName = szUnnamed;
                } else {
                    pszName = (char *)pCaps + dwOffset;
                    if (pszName[0]) {
                        if (pszName[pCaps->dwLineNameSize - 1]) pszName[pCaps->dwLineNameSize - 1] = 0;
                    } else pszName = szEmpty;
                }
            } else pszName = szUnavailable;
        } else pszName = szUnavailable;
        SendDlgItemMessage(hWnd, TAPI_DEVICE_LIST, CB_ADDSTRING, 0, (LPARAM)pszName);
        if (!strcmp(pszName, szSaved)) dwSelected = dwDevice;
    }
    if (pCaps) LocalFree(pCaps);
    SendDlgItemMessage(hWnd, TAPI_DEVICE_LIST, CB_SETCURSEL, dwSelected, 0);
}

// NegotiateLineVersion @ 0x00412490 -- __fastcall(ECX = device id).
// Device enumeration accepts TAPI 1.3 through 1.4, unlike the connection's 1.4-only query.
// Read the application handle only for an API attempt, not speculatively after an error.
// FUNCTION: ROADRASH 0x00412490
DWORD __fastcall NegotiateLineVersion(DWORD dwDevice)
{
    DWORD dwVersion;
    LINEEXTENSIONID extension;
    LONG nResult;
    HLINEAPP volatile *pLineApp = &g_hLineApp;

    do {
        nResult = lineNegotiateAPIVersion(*pLineApp, dwDevice, 0x10003, 0x10004, &dwVersion, &extension);
        if (nResult == LINEERR_INCOMPATIBLEAPIVERSION) return 0;
        if (!HandleLineError(nResult)) return 0;
    } while (nResult);
    return dwVersion;
}

// ValidateLineDevice @ 0x004124f0 -- __fastcall(ECX = dialog); EAX is success.
// A modem requires a translated nonempty number; a direct port does not.
// FUNCTION: ROADRASH 0x004124f0
int __fastcall ValidateLineDevice(HWND hWnd)
{
    HICON hIcon = 0;
    DWORD dwDevice;
    int nStatus;

    dwDevice = SendDlgItemMessage(hWnd, TAPI_DEVICE_LIST, CB_GETCURSEL, 0, 0);
    if (!lineGetIcon(dwDevice, "comm", &hIcon))
        SendDlgItemMessage(hWnd, TAPI_DEVICE_ICON, STM_SETICON, (WPARAM)hIcon, 0);
    else SetDlgItemText(hWnd, TAPI_DEVICE_ICON, g_szTapiAppName);
    nStatus = CheckLineDeviceStatus(dwDevice);
    if (!g_dwModemMode) EnableWindow(GetDlgItem(hWnd, IDOK), nStatus == TAPI_DEVICE_READY);
    else EnableWindow(GetDlgItem(hWnd, IDOK), g_szPhoneAddress[0] ? nStatus == TAPI_DEVICE_READY : 0);
    switch (nStatus) {
    case TAPI_DEVICE_READY:
        g_dwLineDeviceId = dwDevice;
        return 1;
    case TAPI_DEVICE_UNAVAILABLE: ShowErrorMessage(0, g_pLocaleStrings[486]); break;
    case TAPI_DEVICE_BAD_MEDIA: ShowErrorMessage(0, g_pLocaleStrings[461]); break;
    case TAPI_DEVICE_CANNOT_CALL: ShowErrorMessage(0, g_pLocaleStrings[462]); break;
    case TAPI_DEVICE_ALLOCATED: ShowErrorMessage(0, g_pLocaleStrings[463]); break;
    case TAPI_ADDRESS_CANNOT_CALL: ShowErrorMessage(0, g_pLocaleStrings[463]); break;
    case TAPI_DEVICE_NO_COMM_HANDLE: ShowErrorMessage(0, g_pLocaleStrings[487]); break;
    case TAPI_DEVICE_RETIRED: ShowErrorMessage(g_pLocaleStrings[460], g_pLocaleStrings[458]); break;
    }
    g_dwLineDeviceId = 0xffffffff;
    return 0;
}

// CheckLineDeviceStatus @ 0x00412680 -- __fastcall(ECX = device id), status 0..8.
// The LPT and retired-modem early returns leave pCaps allocated in the original.
// The lineGetID loop retries a fixed 0x18-byte buffer, without dwNeededSize growth.
// FUNCTION: ROADRASH 0x00412680
int __fastcall CheckLineDeviceStatus(DWORD dwDevice)
{
    LPLINEDEVCAPS pCaps;
    LPVARSTRING pId = 0;
    LPLINEADDRESSSTATUS pStatus = 0;
    int nStatus = TAPI_DEVICE_READY;
    HLINE hLine = 0;
    DWORD dwVersion;
    char *pszName;
    LONG nResult;

    dwVersion = NegotiateApiVersion(dwDevice);
    if (!dwVersion) return TAPI_DEVICE_UNAVAILABLE;
    pCaps = GetLineDeviceCaps(0, dwDevice, dwVersion);
    if (!pCaps) return TAPI_DEVICE_UNAVAILABLE;
    if (pCaps->dwBearerModes & LINEBEARERMODE_VOICE) {
        if (g_abLineDeviceRetired[dwDevice]) return TAPI_DEVICE_RETIRED;
        HandleNetworkDialogInit();
    } else {
        pszName = (char *)pCaps + pCaps->dwLineNameOffset;
        ClearGlobalNetworkState();
        if (!_strnicmp(pszName + pCaps->dwLineNameSize - 5, "lpt", 3))
            return TAPI_DEVICE_UNAVAILABLE;
    }
    if (!(pCaps->dwMediaModes & LINEMEDIAMODE_DATAMODEM)) { nStatus = TAPI_DEVICE_BAD_MEDIA; goto done; }
    if (!(pCaps->dwLineFeatures & LINEFEATURE_MAKECALL)) { nStatus = TAPI_DEVICE_CANNOT_CALL; goto done; }
    do {
        nResult = lineOpen(g_hLineApp, dwDevice, &hLine, dwVersion, 0, 0,
                           LINECALLPRIVILEGE_NONE, LINEMEDIAMODE_DATAMODEM, 0);
        if (nResult == LINEERR_ALLOCATED) { nStatus = TAPI_DEVICE_ALLOCATED; goto done; }
        if (!HandleLineError(nResult)) { nStatus = TAPI_DEVICE_UNAVAILABLE; goto done; }
    } while (nResult);
    pStatus = GetLineAddressStatus(0, hLine, 0);
    if (!pStatus) { nStatus = TAPI_DEVICE_UNAVAILABLE; goto done; }
    if (!(pStatus->dwAddressFeatures & LINEADDRFEATURE_MAKECALL)) { nStatus = TAPI_ADDRESS_CANNOT_CALL; goto done; }
    do {
        pId = (LPVARSTRING)AllocOrClearLocalBuffer((DWORD *)pId, 0x18, "VerifyUsableLine:lineGetID: ");
        if (!pId) { nStatus = TAPI_DEVICE_UNAVAILABLE; goto done; }
        nResult = lineGetID(hLine, 0, 0, LINECALLSELECT_LINE, pId, g_szDataModemClass);
        if (!HandleLineError(nResult)) { nStatus = TAPI_DEVICE_NO_COMM_HANDLE; goto done; }
    } while (nResult);
done:
    if (hLine) lineClose(hLine);
    if (pStatus) LocalFree(pStatus);
    if (pCaps) LocalFree(pCaps);
    if (pId) LocalFree(pId);
    return nStatus;
}

enum { PHONE_API_VERSION = 0x10004 };

// EnumerateLocations @ 0x00412870 -- __fastcall(ECX = dialog, EDX = location name or zero).
// Optional country-id and area-code outputs are on the stack, RET 8. Named lookup
// changes TAPI's current location; a null name fills the list and selects the current one.
// FUNCTION: ROADRASH 0x00412870
void __fastcall EnumerateLocations(HWND hWnd, const char *pszLocation, DWORD *pdwCountry, char *pszAreaCode)
{
    LPLINETRANSLATECAPS pCaps = 0;
    DWORD dwSize = sizeof(LINETRANSLATECAPS);
    DWORD dwCard = 0xffffffff;
    LINELOCATIONENTRY *pLocations;
    LRESULT nIndex;
    LONG nResult;
    DWORD dwIndex;
    LINECARDENTRY *pCards;

    do {
        pCaps = (LPLINETRANSLATECAPS)AllocOrClearLocalBuffer((DWORD *)pCaps, dwSize, "FillLocationInfo");
        if (!pCaps) return;
        nResult = lineGetTranslateCaps(g_hLineApp, PHONE_API_VERSION, pCaps);
        if (!HandleLineError(nResult)) {
            LocalFree(pCaps);
            return;
        }
        if (pCaps->dwTotalSize < pCaps->dwNeededSize) {
            dwSize = pCaps->dwNeededSize;
            nResult = -1;
        }
    } while (nResult);
    pLocations = (LINELOCATIONENTRY *)((BYTE *)pCaps + pCaps->dwLocationListOffset);
    if (pszLocation) {
        for (dwIndex = 0; dwIndex < pCaps->dwNumLocations; ++dwIndex) {
            if (!strcmp((char *)pCaps + pLocations[dwIndex].dwLocationNameOffset, pszLocation)) {
                LINELOCATIONENTRY *pLocation = pLocations + dwIndex;

                lineSetCurrentLocation(g_hLineApp, pLocation->dwPermanentLocationID);
                if (pdwCountry) *pdwCountry = pLocation->dwCountryID;
                if (pszAreaCode) strcpy(pszAreaCode, (char *)pCaps + pLocation->dwCityCodeOffset);
                dwCard = pLocation->dwPreferredCardID;
                break;
            }
        }
        if (dwCard == 0xffffffff) {
            SetDlgItemText(hWnd, TAPI_CALLING_CARD, "Invalid Location Selected");
            LocalFree(pCaps);
            return;
        }
    } else {
        SendDlgItemMessage(hWnd, TAPI_LOCATION_LIST, CB_RESETCONTENT, 0, 0);
        for (dwIndex = 0; dwIndex < pCaps->dwNumLocations; ++dwIndex) {
            nIndex = SendDlgItemMessage(hWnd, TAPI_LOCATION_LIST, CB_ADDSTRING, 0,
                                        (LPARAM)((char *)pCaps + pLocations[dwIndex].dwLocationNameOffset));
            if (pLocations[dwIndex].dwPermanentLocationID == pCaps->dwCurrentLocationID) {
                if (pdwCountry) *pdwCountry = pLocations[dwIndex].dwCountryID;
                if (pszAreaCode) strcpy(pszAreaCode, (char *)pCaps + pLocations[dwIndex].dwCityCodeOffset);
                SendDlgItemMessage(hWnd, TAPI_LOCATION_LIST, CB_SETCURSEL, nIndex, 0);
                dwCard = pLocations[dwIndex].dwPreferredCardID;
            }
        }
    }
    pCards = (LINECARDENTRY *)((BYTE *)pCaps + pCaps->dwCardListOffset);
    for (dwIndex = 0, dwSize = pCaps->dwNumCards; dwIndex < dwSize; ++dwIndex) {
        if (pCards[dwIndex].dwPermanentCardID == dwCard) {
            SetDlgItemText(hWnd, TAPI_CALLING_CARD, (char *)pCaps + pCards[dwIndex].dwCardNameOffset);
            break;
        }
    }
    LocalFree(pCaps);
}

// TranslatePhoneNumber @ 0x00412b00 -- __fastcall(ECX = network dialog).
// Country entries have the "name (code)" form supplied by PopulateCountryList.
// Failed translation leaves the previous three global strings untouched.
// FUNCTION: ROADRASH 0x00412b00
void __fastcall TranslatePhoneNumber(HWND hWnd)
{
    char szText[512];
    char szAddress[1024];
    int nLength;
    int nSource;
    DWORD dwDevice;
    LPLINETRANSLATEOUTPUT pOutput;

    szAddress[0] = g_szEmpty[0];
    memset(szAddress + 1, 0, sizeof(szAddress) - 1);
    nLength = 0;
    if (!SendDlgItemMessage(hWnd, PHONEBOOK_NUMBER, WM_GETTEXTLENGTH, 0, 0)) {
        EnableWindow(GetDlgItem(hWnd, IDOK), 0);
        return;
    }
    if (IsDlgButtonChecked(hWnd, TAPI_CANONICAL_NUMBER)) {
        szAddress[nLength++] = '+';
        GetDlgItemText(hWnd, PHONEBOOK_COUNTRY, szText, 511);
        nSource = strlen(szText);
        while (szText[--nSource] != '(') {}
        for (++nSource; szText[nSource] != ')'; ++nSource) szAddress[nLength++] = szText[nSource];
        if (GetDlgItemText(hWnd, PHONEBOOK_AREA, szText, 511))
            nLength += wsprintf(szAddress + nLength, " (%s)", szText);
        szAddress[nLength++] = ' ';
    }
    GetDlgItemText(hWnd, PHONEBOOK_NUMBER, szText, 511);
    strcat(szAddress + nLength, szText);
    dwDevice = SendDlgItemMessage(hWnd, TAPI_DEVICE_LIST, CB_GETCURSEL, 0, 0);
    pOutput = TranslateAddress(0, dwDevice, PHONE_API_VERSION, szAddress);
    if (!pOutput) {
        EnableWindow(GetDlgItem(hWnd, IDOK), 0);
        return;
    }
    if (g_dwLineDeviceId != 0xffffffff) EnableWindow(GetDlgItem(hWnd, IDOK), 1);
    strcpy(g_szPhoneAddress, szAddress);
    strcpy(g_szDialableNumber, (char *)pOutput + pOutput->dwDialableStringOffset);
    strcpy(g_szDisplayableNumber, (char *)pOutput + pOutput->dwDisplayableStringOffset);
    LocalFree(pOutput);
}

// TranslateAddress @ 0x00412d60 -- __fastcall(ECX = reusable output, EDX = device id).
// API version and address are stack arguments, RET 8. Invalid-address errors show
// their own message before the general error handler decides whether to retry.
// FUNCTION: ROADRASH 0x00412d60
LPLINETRANSLATEOUTPUT __fastcall TranslateAddress(LPLINETRANSLATEOUTPUT pOutput, DWORD dwDevice, DWORD dwVersion, const char *pszAddress)
{
    DWORD dwSize;
    LONG nResult;

    for (dwSize = 0x428; ; dwSize = pOutput->dwNeededSize) {
        pOutput = (LPLINETRANSLATEOUTPUT)AllocOrClearLocalBuffer((DWORD *)pOutput, dwSize, "lineTranslateOutput");
        if (!pOutput) return 0;
        do {
            nResult = lineTranslateAddress(g_hLineApp, dwDevice, dwVersion, pszAddress, 0,
                                           LINETRANSLATEOPTION_CANCELCALLWAITING, pOutput);
            if (nResult == LINEERR_INVALADDRESS) ShowErrorMessage(0, g_pLocaleStrings[479]);
            if (!HandleLineError(nResult)) {
                LocalFree(pOutput);
                return 0;
            }
        } while (nResult);
        if (pOutput->dwTotalSize >= pOutput->dwNeededSize) return pOutput;
    }
}

// PopulateCountryList @ 0x004139e0 follows PhonebookDialogProc at the end of this file.

// UpdateRedialFields @ 0x00412e00 through LoadPhonebookRegistry @ 0x004134c0
// follow the phone-number formatting above. Redial and the seven registry value
// names are pooled literals at their readers, Redial first, in retail's order;
// PHONEBOOK.H keeps their declarations.
#include <stdio.h>


// GetSelectedPhonebookName @ 0x00411c50 lives in TAPISESSION.C.

// UpdateRedialFields @ 0x00412e00 -- __fastcall(ECX = dialog, EDX = record or zero).
// The redial registry value contains the key name, not the full 0x1d0-byte record.
// FUNCTION: ROADRASH 0x00412e00
void __fastcall UpdateRedialFields(HWND hWnd, const PhonebookRecord *pEntry)
{
    HKEY hKey;

    if (pEntry) {
        if (pEntry != &g_CurrentPhonebookEntry) memcpy(&g_CurrentPhonebookEntry, pEntry, sizeof(g_CurrentPhonebookEntry));
        SetDlgItemText(hWnd, PHONEBOOK_COUNTRY, pEntry->szCountry);
        SetDlgItemText(hWnd, PHONEBOOK_AREA, pEntry->szAreaCode);
        SetDlgItemText(hWnd, PHONEBOOK_NUMBER, pEntry->szNumber);
    } else {
        memset(&g_CurrentPhonebookEntry, 0, sizeof(g_CurrentPhonebookEntry));
        SetDlgItemText(hWnd, PHONEBOOK_COUNTRY, g_szEmpty);
        SetDlgItemText(hWnd, PHONEBOOK_AREA, g_szEmpty);
        SetDlgItemText(hWnd, PHONEBOOK_NUMBER, g_szEmpty);
    }
    if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &hKey)) {
        // STRING: ROADRASH 0x00467764
        RegSetValueEx(hKey, "Redial", 0, REG_SZ, (const BYTE *)g_CurrentPhonebookEntry.szKey, strlen(g_CurrentPhonebookEntry.szKey) + 1);
        RegCloseKey(hKey);
    }
    TranslatePhoneNumber(hWnd);
}

// CreatePhonebookEntry @ 0x00412f00 -- __fastcall(ECX = dialog, EDX = writable record).
// Persist is a stack byte, RET 4. Allocation and linking precede registry writes;
// failed persistence still leaves the entry available in memory and in the combo.
// FUNCTION: ROADRASH 0x00412f00
LRESULT __fastcall CreatePhonebookEntry(HWND hWnd, PhonebookRecord *pEntry, char bPersist)
{
    HKEY hGame, hBook, hEntry;
    PhonebookNode *pNode;
    int nKey;
    LRESULT nIndex = -1;

    pNode = malloc(sizeof(PhonebookNode));
    if (pNode) {
        pNode->pNext = g_pPhonebookHead;
        g_pPhonebookHead = pNode;
        if (bPersist && !RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &hGame)) {
            if (!RegOpenKeyEx(hGame, "Phonebook", 0, KEY_ALL_ACCESS, &hBook)) {
                for (nKey = 0; ; ) {
                    sprintf(pEntry->szKey, "Entry%04d", nKey++);
                    if (RegOpenKeyEx(hBook, pEntry->szKey, 0, KEY_ALL_ACCESS, &hEntry)) break;
                    RegCloseKey(hEntry);
                }
                if (!RegCreateKeyEx(hBook, pEntry->szKey, 0, "RoadRash", 0, KEY_ALL_ACCESS, 0, &hEntry, 0)) {
                    RegSetValueEx(hEntry, "Name", 0, REG_SZ, (BYTE *)pEntry->szName, strlen(pEntry->szName) + 1);
                    RegSetValueEx(hEntry, "AreaCode", 0, REG_SZ, (BYTE *)pEntry->szAreaCode, strlen(pEntry->szAreaCode) + 1);
                    RegSetValueEx(hEntry, "Number", 0, REG_SZ, (BYTE *)pEntry->szNumber, strlen(pEntry->szNumber) + 1);
                    RegSetValueEx(hEntry, "Country", 0, REG_SZ, (BYTE *)pEntry->szCountry, strlen(pEntry->szCountry) + 1);
                    RegCloseKey(hEntry);
                }
                RegCloseKey(hBook);
            }
            RegCloseKey(hGame);
        }
        memcpy(&pNode->entry, pEntry, sizeof(*pEntry));
        EnablePhonebookControls(hWnd, 1);
        nIndex = SendMessage(GetDlgItem(hWnd, PHONEBOOK_NAME), CB_ADDSTRING, 0, (LPARAM)pEntry->szName);
    }
    return nIndex;
}

// EnablePhonebookControls @ 0x00413100 -- __fastcall(ECX = dialog, DL = enabled).
// FUNCTION: ROADRASH 0x00413100
void __fastcall EnablePhonebookControls(HWND hWnd, BYTE bEnabled)
{
    EnableWindow(GetDlgItem(hWnd, PHONEBOOK_NAME), bEnabled);
    EnableWindow(GetDlgItem(hWnd, PHONEBOOK_EDIT), bEnabled);
    EnableWindow(GetDlgItem(hWnd, PHONEBOOK_DELETE), bEnabled);
}

// FindPhonebookEntry @ 0x00413140 -- __fastcall(ECX = case-sensitive display name).
// FUNCTION: ROADRASH 0x00413140
PhonebookNode *__fastcall FindPhonebookEntry(const char *pszName)
{
    PhonebookNode *pNode = g_pPhonebookHead;

    while (pNode) {
        if (!strcmp(pszName, pNode->entry.szName)) return pNode;
        pNode = pNode->pNext;
    }
    return 0;
}

// SavePhonebookEntry @ 0x00413190 -- __fastcall(ECX = existing display name).
// Copy the complete selected record before trying to persist its four strings.
// FUNCTION: ROADRASH 0x00413190
void __fastcall SavePhonebookEntry(const char *pszName)
{
    HKEY hGame, hBook, hEntry;
    PhonebookNode *pNode = FindPhonebookEntry(pszName);

    if (pNode) {
        memcpy(&pNode->entry, &g_CurrentPhonebookEntry, sizeof(g_CurrentPhonebookEntry));
        if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &hGame)) {
            if (!RegOpenKeyEx(hGame, "Phonebook", 0, KEY_ALL_ACCESS, &hBook)) {
                if (!RegOpenKeyEx(hBook, pNode->entry.szKey, 0, KEY_ALL_ACCESS, &hEntry)) {
                    RegSetValueEx(hEntry, "Name", 0, REG_SZ, (BYTE *)g_CurrentPhonebookEntry.szName, strlen(g_CurrentPhonebookEntry.szName) + 1);
                    RegSetValueEx(hEntry, "AreaCode", 0, REG_SZ, (BYTE *)g_CurrentPhonebookEntry.szAreaCode, strlen(g_CurrentPhonebookEntry.szAreaCode) + 1);
                    RegSetValueEx(hEntry, "Number", 0, REG_SZ, (BYTE *)g_CurrentPhonebookEntry.szNumber, strlen(g_CurrentPhonebookEntry.szNumber) + 1);
                    RegSetValueEx(hEntry, "Country", 0, REG_SZ, (BYTE *)g_CurrentPhonebookEntry.szCountry, strlen(g_CurrentPhonebookEntry.szCountry) + 1);
                    RegCloseKey(hEntry);
                }
                RegCloseKey(hBook);
            }
            RegCloseKey(hGame);
        }
    }
}

// DeletePhonebookEntry @ 0x004132f0 -- __fastcall(ECX = dialog, EDX = display name).
// The node search is exact but the combo search is CB_FINDSTRING. A missing combo
// entry suppresses the registry deletion, not removal of the in-memory node.
// FUNCTION: ROADRASH 0x004132f0
void __fastcall DeletePhonebookEntry(HWND hWnd, const char *pszName)
{
    PhonebookNode *pNode, *pPrevious;
    HWND hCombo;
    int nIndex, nCount;
    char szName[64];
    HKEY hGame;

    hCombo = GetDlgItem(hWnd, PHONEBOOK_NAME);
    pPrevious = 0;
    pNode = g_pPhonebookHead;
    while (pNode) {
        if (!strcmp(pszName, pNode->entry.szName)) {
            nIndex = SendMessage(hCombo, CB_FINDSTRING, (WPARAM)-1, (LPARAM)pszName);
            if (pPrevious) pPrevious->pNext = pNode->pNext;
            else g_pPhonebookHead = pNode->pNext;
            if (nIndex != -1) {
                nCount = SendMessage(hCombo, CB_DELETESTRING, nIndex, 0);
                if (nIndex < nCount) SendMessage(hCombo, CB_SETCURSEL, nIndex, 0);
                else if (nIndex) SendMessage(hCombo, CB_SETCURSEL, nIndex - 1, 0);
                else {
                    SendMessage(hCombo, CB_RESETCONTENT, 0, 0);
                    EnablePhonebookControls(hWnd, 0);
                }
                GetDlgItemText(hWnd, PHONEBOOK_NAME, szName, 63);
                UpdateRedialFields(hWnd, (PhonebookRecord *)FindPhonebookEntry(szName));
                if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &hGame)) {
                    HKEY hBook;

                    if (!RegOpenKeyEx(hGame, "Phonebook", 0, KEY_ALL_ACCESS, &hBook)) {
                        RegDeleteKey(hBook, pNode->entry.szKey);
                        RegCloseKey(hBook);
                    }
                    RegCloseKey(hGame);
                }
            }
            free(pNode);
            return;
        }
        pPrevious = pNode;
        pNode = pNode->pNext;
    }
}

// FreePhonebookEntries @ 0x00413490 -- __cdecl; reads each pNext link before freeing.
// FUNCTION: ROADRASH 0x00413490
void FreePhonebookEntries(void)
{
    PhonebookNode *pNext;

    while (g_pPhonebookHead) {
        pNext = g_pPhonebookHead->pNext;
        free(g_pPhonebookHead);
        g_pPhonebookHead = pNext;
    }
}

// LoadPhonebookRegistry @ 0x004134c0 -- __fastcall(ECX = dialog).
// The 16-byte redial key is loaded first, then matched against enumerated entries.
// FUNCTION: ROADRASH 0x004134c0
void __fastcall LoadPhonebookRegistry(HWND hWnd)
{
    HKEY hGame, hBook, hEntry;
    DWORD dwIndex, dwKeySize, dwNameSize, dwAreaSize, dwNumberSize, dwCountrySize;
    char szKey[16];
    LRESULT nIndex;

    if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &hGame)) {
        {
            DWORD dwRedialSize = 16;

            RegQueryValueEx(hGame, "Redial", 0, 0, (BYTE *)&g_CurrentPhonebookEntry, &dwRedialSize);
        }
        if (!RegCreateKeyEx(hGame, "Phonebook", 0, "RoadRash", 0, KEY_ALL_ACCESS, 0, &hBook, 0)) {
            for (dwIndex = 0; dwKeySize = 16, !RegEnumKeyEx(hBook, dwIndex, szKey, &dwKeySize, 0, 0, 0, 0); ++dwIndex) {
                if (!RegOpenKeyEx(hBook, szKey, 0, KEY_ALL_ACCESS, &hEntry)) {
                    PhonebookRecord entry;

                    dwNameSize = 64;
                    RegQueryValueEx(hEntry, "Name", 0, 0, (BYTE *)entry.szName, &dwNameSize);
                    dwAreaSize = 128;
                    RegQueryValueEx(hEntry, "AreaCode", 0, 0, (BYTE *)entry.szAreaCode, &dwAreaSize);
                    dwNumberSize = 128;
                    RegQueryValueEx(hEntry, "Number", 0, 0, (BYTE *)entry.szNumber, &dwNumberSize);
                    dwCountrySize = 128;
                    RegQueryValueEx(hEntry, "Country", 0, 0, (BYTE *)entry.szCountry, &dwCountrySize);
                    RegCloseKey(hEntry);
                    strcpy(entry.szKey, szKey);
                    nIndex = CreatePhonebookEntry(hWnd, &entry, 0);
                    if (!strcmp(g_CurrentPhonebookEntry.szKey, szKey)) {
                        SendDlgItemMessage(hWnd, PHONEBOOK_NAME, CB_SETCURSEL, nIndex, 0);
                        UpdateRedialFields(hWnd, &entry);
                    }
                }
            }
            RegCloseKey(hBook);
        }
        RegCloseKey(hGame);
    }
    EnablePhonebookControls(hWnd, (BYTE)(g_pPhonebookHead != 0));
}


void __fastcall SetControlFont(HWND hWnd);

// PhonebookDialogProc @ 0x00413700 -- __stdcall(HWND, UINT, WPARAM, LPARAM), RET 16.
// 0x0041370d is inside this callback, not a second function.
// Adding uses the current location's country; editing keeps the existing name disabled.
// FUNCTION: ROADRASH 0x00413700
BOOL CALLBACK PhonebookDialogProc(HWND hWnd, UINT nMessage, WPARAM wParam, LPARAM lParam)
{
    TapiControlLayout *pLayout;
    HWND hControl;
    const char *pszText;

    switch (nMessage) {
    case WM_INITDIALOG:
        pLayout = g_aPhonebookDialogLayout;
        do {
            hControl = pLayout->nId ? GetDlgItem(hWnd, pLayout->nId) : hWnd;
            SetControlFont(hControl);
            if (pLayout->wWidth) {
                if (pLayout->nTextId) {
                    pszText = g_pLocaleStrings[pLayout->nTextId];
                    if (*pszText == '+') {
                        SetWindowText(hControl, pszText + 1);
                        MoveWindow(hControl, pLayout->wX, pLayout->wY - 8, pLayout->wWidth, pLayout->wHeight + 8, 0);
                        ShowWindow(hControl, SW_SHOWNORMAL);
                        continue;
                    }
                    SetWindowText(hControl, pszText);
                }
                MoveWindow(hControl, pLayout->wX, pLayout->wY, pLayout->wWidth, pLayout->wHeight, 0);
                ShowWindow(hControl, SW_SHOWNORMAL);
            } else ShowWindow(hControl, SW_HIDE);
        } while ((pLayout++)->nId);
        if (lParam) {
            hControl = GetDlgItem(hWnd, PHONEBOOK_COUNTRY);
            PopulateCountryList(hWnd, 0);
            SendMessage(hControl, CB_SETCURSEL, SendMessage(hControl, CB_FINDSTRING, (WPARAM)-1, (LPARAM)g_CurrentPhonebookEntry.szCountry), 0);
            SetDlgItemText(hWnd, PHONEBOOK_NAME, g_CurrentPhonebookEntry.szName);
            SetDlgItemText(hWnd, PHONEBOOK_AREA, g_CurrentPhonebookEntry.szAreaCode);
            SetDlgItemText(hWnd, PHONEBOOK_NUMBER, g_CurrentPhonebookEntry.szNumber);
            SetWindowText(hWnd, g_pLocaleStrings[307]);
            hControl = GetDlgItem(hWnd, PHONEBOOK_NAME);
            EnableWindow(hControl, 0);
        } else {
            DWORD dwCountry = 0;

            EnumerateLocations(hWnd, 0, &dwCountry, g_CurrentPhonebookEntry.szAreaCode);
            PopulateCountryList(hWnd, dwCountry);
            SetWindowText(hWnd, g_pLocaleStrings[308]);
            hControl = GetDlgItem(hWnd, PHONEBOOK_NAME);
            EnableWindow(hControl, 1);
            SendMessage(hControl, EM_LIMITTEXT, 63, 0);
        }
        g_hActiveDialog = hWnd;
        return 1;
    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDOK: {
            char szName[64];

            if (GetDlgItemText(hWnd, PHONEBOOK_NAME, szName, 63)) {
                strcpy(g_CurrentPhonebookEntry.szName, szName);
                GetDlgItemText(hWnd, PHONEBOOK_COUNTRY, g_CurrentPhonebookEntry.szCountry, 127);
                GetDlgItemText(hWnd, PHONEBOOK_AREA, g_CurrentPhonebookEntry.szAreaCode, 127);
                GetDlgItemText(hWnd, PHONEBOOK_NUMBER, g_CurrentPhonebookEntry.szNumber, 127);
                EndDialog(hWnd, IDOK);
                return 1;
            }
            ShowErrorMessage(0, g_pLocaleStrings[488]);
            return 1;
        }
        case IDCANCEL:
            EndDialog(hWnd, IDCANCEL);
            return 1;
        }
    }
    return 0;
}


// PopulateCountryList @ 0x004139e0 -- __fastcall(ECX = dialog, EDX = selected country id).
// The displayed parenthesized number is dwCountryCode, not dwCountryID.
// Keep the size update before the retry result so VC4 emits MOV ESI,EAX first.
// FUNCTION: ROADRASH 0x004139e0
void __fastcall PopulateCountryList(HWND hWnd, DWORD dwCountry)
{
    LPLINECOUNTRYLIST pList = 0;
    DWORD dwSize = sizeof(LINECOUNTRYLIST);
    DWORD dwIndex;
    LINECOUNTRYENTRY *pCountries;
    LONG nResult;
    LRESULT nIndex;
    char szText[256];

    do {
        pList = (LPLINECOUNTRYLIST)AllocOrClearLocalBuffer((DWORD *)pList, dwSize, "FillCountryCodeList");
        if (!pList) return;
        nResult = lineGetCountry(0, PHONE_API_VERSION, pList);
        if (!HandleLineError(nResult)) {
            LocalFree(pList);
            return;
        }
        if (pList->dwTotalSize < pList->dwNeededSize) {
            dwSize = pList->dwNeededSize;
            nResult = -1;
        }
    } while (nResult);
    pCountries = (LINECOUNTRYENTRY *)((BYTE *)pList + pList->dwCountryListOffset);
    for (dwIndex = 0; dwIndex < pList->dwNumCountries; ++dwIndex) {
        wsprintf(szText, "%s (%lu)", (char *)pList + pCountries[dwIndex].dwCountryNameOffset,
                 pCountries[dwIndex].dwCountryCode);
        nIndex = SendDlgItemMessage(hWnd, PHONEBOOK_COUNTRY, CB_ADDSTRING, 0, (LPARAM)szText);
        if (pCountries[dwIndex].dwCountryID == dwCountry)
            SendDlgItemMessage(hWnd, PHONEBOOK_COUNTRY, CB_SETCURSEL, nIndex, 0);
    }
    LocalFree(pList);
}
