#include <windows.h>
#include <tapi.h>
#include "PHONEBOOK.H"
#include "TAPIUI.H"
#include "TAPICALL.H"

extern int g_nLineShutdownBusy;

// ShutdownTelephonyLine @ 0x00410230 -- __cdecl; guard against reentrant teardown.
// Each retry copies g_hLineApp into a local before lineShutdown, as retail does.
// FUNCTION: ROADRASH 0x00410230
int ShutdownTelephonyLine(void)
{
    LONG nResult;
    HLINEAPP hLineApp;
    if (!g_hLineApp) {
        return 1;
    }
    if (g_nLineShutdownBusy) {
        return 1;
    }
    g_nLineShutdownBusy = 1;
    TeardownTelephonyLine();
    do {
        hLineApp = g_hLineApp;
        nResult = lineShutdown(hLineApp);
        if (!HandleLineError(nResult)) {
            break;
        }
    } while (nResult);
    g_nTelephonyActive = 0;
    g_nCallConnected = 0;
    g_hLineApp = 0;
    g_hCall = 0;
    g_hLine = 0;
    g_nLineShutdownBusy = 0;
    return 1;
}

#include "TAPIDIAL.H"

// The native teardown guard at 0x004666dc is defined below with the telephony state.
extern int g_bTelephonyInit;
void CloseSerialConnection(void);

// TeardownTelephonyLine @ 0x004102b0 -- __cdecl; reentrancy guard spans call and line release.
// FUNCTION: ROADRASH 0x004102b0
int TeardownTelephonyLine(void)
{
    LPLINECALLSTATUS pStatus = 0;
    if (g_bTelephonyInit) {
        return 1;
    }
    if (g_hNetworkDialog) {
        PostMessage(g_hNetworkDialog, WM_COMMAND, IDCANCEL, 0);
    }
    if (!g_nTelephonyActive) {
        return 1;
    }
    g_bTelephonyInit = 1;
    CloseSerialConnection();
    g_dwSessionCounter = 0;
    if (g_hCall) {
        LONG nResult;
        pStatus = GetCallStatus(0, g_hCall);
        if (!pStatus) {
            ShutdownTelephonyLine();
            g_bTelephonyInit = 0;
            return 0;
        }
        if (!(pStatus->dwCallState & LINECALLSTATE_IDLE)) {
            int nResult;
            do {
                nResult = WaitForLineCallback(lineDrop(g_hCall, 0, 0));
                if (nResult == 2 || nResult == 1 || nResult == (int)LINEERR_INVALCALLSTATE || !HandleLineError(nResult)) {
                    break;
                }
            } while (nResult);
            RunMessageLoop(1);
        }
        do {
            nResult = lineDeallocateCall(g_hCall);
            if (!HandleLineError(nResult)) {
                break;
            }
        } while (nResult);
    }
    if (g_hLine) {
        LONG nResult;
        do {
            nResult = lineClose(g_hLine);
            if (!HandleLineError(nResult)) {
                break;
            }
        } while (nResult);
    }
    if (g_hLineDevConfig) {
        LocalFree(g_hLineDevConfig);
    }
    g_hLineDevConfig = 0;
    g_hCall = 0;
    g_hLine = 0;
    g_nCallConnected = 0;
    g_nTelephonyActive = 0;
    g_bTelephonyInit = 0;
    if (pStatus) {
        LocalFree(pStatus);
    }
    g_abLineDeviceRetired[g_dwLineDeviceId] = 1;
    return 1;
}

// InitiateNetworkConnection @ 0x00410420 -- __cdecl; EAX is 0, modem 1, or direct 2.
// The native dialog result is tested against zero, including DialogBoxParam's -1.
// Direct-port names contribute only their final character, as in the original.
// FUNCTION: ROADRASH 0x00410420
DWORD InitiateNetworkConnection(void)
{
    LPLINEADDRESSSTATUS pAddress = 0;
    LPLINEDEVCAPS pCaps = 0;
    LONG nResult;

    if (!InitializeTelephony()) return 0;
    if (!DialogBoxParam(0, MAKEINTRESOURCE(TAPI_DIAL_DIALOG), g_dwMainWindow,
                         NetworkDialogProc, TAPI_DIAL_DIALOG)) {
        TeardownTelephonyLine();
    } else {
        g_dwLineApiVersion = NegotiateApiVersion(g_dwLineDeviceId);
        if (!g_dwLineApiVersion) {
            ShowErrorMessage(g_pLocaleStrings[458], g_pLocaleStrings[459]);
            TeardownTelephonyLine();
        } else {
            pCaps = GetLineDeviceCaps(0, g_dwLineDeviceId, g_dwLineApiVersion);
            if (!pCaps) {
                TeardownTelephonyLine();
                ShowErrorMessage(g_pLocaleStrings[460], g_pLocaleStrings[458]);
            } else if (!(pCaps->dwBearerModes & LINEBEARERMODE_VOICE)) {
                const char *pszName = (char *)pCaps + pCaps->dwLineNameOffset;
                short nPort = pszName[strlen(pszName) - 1] - '0';
                ClearGlobalNetworkState();
                if (CreateDirectConnection(nPort)) {
                    g_dwSessionCounter = 1;
                    EndMessageDialog(IDOK);
                }
            } else {
                HandleNetworkDialogInit();
                if (!(pCaps->dwMediaModes & LINEMEDIAMODE_DATAMODEM)) {
                    TeardownTelephonyLine();
                    ShowErrorMessage(g_pLocaleStrings[460], g_pLocaleStrings[461]);
                } else if (!(pCaps->dwLineFeatures & LINEFEATURE_MAKECALL)) {
                    TeardownTelephonyLine();
                    ShowErrorMessage(g_pLocaleStrings[460], g_pLocaleStrings[462]);
                } else {
                    do {
                        nResult = lineOpen(g_hLineApp, g_dwLineDeviceId, &g_hLine, g_dwLineApiVersion,
                                           0, 0, LINECALLPRIVILEGE_NONE, LINEMEDIAMODE_DATAMODEM, 0);
                        if (nResult == LINEERR_ALLOCATED) {
                            TeardownTelephonyLine();
                            ShowErrorMessage(g_pLocaleStrings[458], g_pLocaleStrings[463]);
                            goto done;
                        }
                        if (!HandleLineError(nResult)) {
                            ShowErrorMessage(g_pLocaleStrings[460], g_pLocaleStrings[458]);
                            TeardownTelephonyLine();
                            goto done;
                        }
                    } while (nResult);
                    do {
                        nResult = lineSetStatusMessages(g_hLine, 0xbfffff, 0x1ff);
                        if (!HandleLineError(nResult)) break;
                    } while (nResult);
                    pAddress = GetLineAddressStatus(0, g_hLine, 0);
                    if (!pAddress) {
                        TeardownTelephonyLine();
                        ShowErrorMessage(g_pLocaleStrings[460], g_pLocaleStrings[458]);
                    } else if (!(pAddress->dwAddressFeatures & LINEADDRFEATURE_MAKECALL)) {
                        TeardownTelephonyLine();
                        ShowErrorMessage(g_pLocaleStrings[460], g_pLocaleStrings[463]);
                    } else {
                        if (g_hLineDevConfig) lineSetDevConfig(g_dwLineDeviceId, g_hLineDevConfig, g_dwLineDevConfigSize, g_szDataModemClass);
                        if (!DialPhoneNumber(pCaps, g_szDialableNumber, g_szDisplayableNumber)) TeardownTelephonyLine();
                    }
                }
            }
        }
    }
done:
    if (pAddress) LocalFree(pAddress);
    if (pCaps) LocalFree(pCaps);
    if (g_nTelephonyActive) return g_dwModemMode ? 1 : 2;
    return g_nTelephonyActive;
}

// ShowNetworkSetupDialog @ 0x00410a40 follows the line initialization and the
// modem-control functions below.

int ConfirmDialPrompt(void);

// InitializeTelephony @ 0x00410720 -- __cdecl; callers consume only AL.
// FUNCTION: ROADRASH 0x00410720
char InitializeTelephony(void)
{
    g_hTapiInstance = GetModuleHandle(0);
    if (g_nTelephonyActive) return 0;
    if (!g_hLineApp && !InitializeTapiLine(0)) return 0;
    if (g_dwLineDeviceCount < 1 && !ConfirmDialPrompt()) return 0;
    g_nTelephonyActive = 1;
    return 1;
}

// InitializeTapiLine @ 0x00410780 -- __fastcall(ECX = unused zero).
// REINIT gets exactly one five-second message-pumping retry. NODEVICE goes to
// ConfirmDialPrompt instead.
// FUNCTION: ROADRASH 0x00410780
int __fastcall InitializeTapiLine(int nUnused)
{
    MSG message;
    int nFirstRetry = 1;
    LONG nResult;

    if (g_hLineApp) return 1;
    if (g_nLineInitBusy) return 0;
    g_nLineInitBusy = 1;
    do {
        nResult = lineInitialize(&g_hLineApp, g_hTapiInstance, TapiLineCallback, g_szTapiAppName, &g_dwLineDeviceCount);
        if (nResult == LINEERR_REINIT) {
            DWORD dwStart;

            if (!nFirstRetry) {
                ShowErrorMessage(0, g_pLocaleStrings[457]);
                g_nLineInitBusy = 0;
                return 0;
            }
            dwStart = GetTickCount();
            while (GetTickCount() - dwStart < 5000) {
                if (PeekMessage(&message, 0, 0, 0, PM_REMOVE)) {
                    TranslateMessage(&message);
                    DispatchMessage(&message);
                }
            }
            nFirstRetry = 0;
        } else if (nResult == LINEERR_NODEVICE) {
            if (!ConfirmDialPrompt()) {
                g_nLineInitBusy = 0;
                return 0;
            }
        } else if (!HandleLineError(nResult)) {
            g_nLineInitBusy = 0;
            return 0;
        }
    } while (nResult);
    g_hCall = 0;
    g_hLine = 0;
    g_nLineInitBusy = 0;
    return 1;
}

// Needed to compile, and its declarations keep SetNetworkDialogState on retail's registers.
#include <shlobj.h>
#include <stdio.h>

// ClearGlobalNetworkState @ 0x004108e0 -- __cdecl; select direct-port controls.
// FUNCTION: ROADRASH 0x004108e0
void ClearGlobalNetworkState(void)
{
    g_dwModemMode = 0;
    SetNetworkDialogState(0);
    EnableNetworkDialogControls(0);
}

// SetNetworkDialogState @ 0x00410900 -- __fastcall(CL = enabled).
// The saved-entry controls require both modem mode and a nonempty phonebook.
// FUNCTION: ROADRASH 0x00410900
void __fastcall SetNetworkDialogState(BYTE bEnabled)
{
    EnableWindow(GetDlgItem(g_hNetworkDialog, TAPI_PHONEBOOK_GROUP), bEnabled);
    EnableWindow(GetDlgItem(g_hNetworkDialog, TAPI_NAME_LABEL), bEnabled);
    EnableWindow(GetDlgItem(g_hNetworkDialog, TAPI_NUMBER_LABEL), bEnabled);
    EnableWindow(GetDlgItem(g_hNetworkDialog, PHONEBOOK_NUMBER), bEnabled);
    EnableWindow(GetDlgItem(g_hNetworkDialog, PHONEBOOK_NAME), bEnabled && g_pPhonebookHead);
    EnableWindow(GetDlgItem(g_hNetworkDialog, PHONEBOOK_EDIT), bEnabled && g_pPhonebookHead);
    EnableWindow(GetDlgItem(g_hNetworkDialog, PHONEBOOK_DELETE), bEnabled && g_pPhonebookHead);
    EnableWindow(GetDlgItem(g_hNetworkDialog, PHONEBOOK_ADD), bEnabled);
    EnableWindow(GetDlgItem(g_hNetworkDialog, TAPI_LOCATION_GROUP), bEnabled);
    EnableWindow(GetDlgItem(g_hNetworkDialog, TAPI_CANONICAL_NUMBER), bEnabled);
}

// HandleNetworkDialogInit @ 0x00410a10 -- __cdecl; select modem controls and retain
// the canonical-number checkbox's current state for country/location controls.
// FUNCTION: ROADRASH 0x00410a10
void HandleNetworkDialogInit(void)
{
    g_dwModemMode = 1;
    SetNetworkDialogState(1);
    EnableNetworkDialogControls((BYTE)IsDlgButtonChecked(g_hNetworkDialog, TAPI_CANONICAL_NUMBER));
}

// EnableNetworkDialogControls @ 0x00411bb0 follows the modem-panel helpers
// further down this file. The busy-word storage is defined below.

#define DIAL_TOKEN_COUNT 5

// Native state @ 0x004666c8..0x0046753b: the modem mode and line words that
// open retail's telephony block, independent words, the three 0x400-byte phone
// buffers, tokens and the two dialog layouts. The dial-token literals precede
// the block. Other data-only owners hold the diagnostic strings and the
// registry key; local extern declarations in TAPIQUERY (now part of this file)
// preserve its bodies.
// GLOBAL: ROADRASH 0x004666c8
DWORD g_dwModemMode = 1;
// GLOBAL: ROADRASH 0x004666cc
HLINEAPP g_hLineApp = 0;
// GLOBAL: ROADRASH 0x004666d0
DWORD g_dwLineDeviceCount = 0;
// GLOBAL: ROADRASH 0x004666d4
HWND g_hNetworkDialog = 0;
// GLOBAL: ROADRASH 0x004666d8
int g_nLineShutdownBusy = 0;
// GLOBAL: ROADRASH 0x004666dc
int g_bTelephonyInit = 0;
// GLOBAL: ROADRASH 0x004666e0
int g_nLineInitBusy = 0;

// GLOBAL: ROADRASH 0x004666e4
int g_nTelephonyActive = 0;
// GLOBAL: ROADRASH 0x004666e8
HCALL g_hCall = 0;
// GLOBAL: ROADRASH 0x004666ec
HLINE g_hLine = 0;
// GLOBAL: ROADRASH 0x004666f0
DWORD g_dwLineDeviceId = 0;
// GLOBAL: ROADRASH 0x004666f4
DWORD g_dwLineApiVersion = 0;
// GLOBAL: ROADRASH 0x004666f8
int g_nCallState = 0;
// The three consecutive 0x400-byte strings are written by TranslatePhoneNumber.
// GLOBAL: ROADRASH 0x00466700
char g_szPhoneAddress[1024] = {0};
// GLOBAL: ROADRASH 0x00466b00
char g_szDisplayableNumber[1024] = {0};
// GLOBAL: ROADRASH 0x00466f00
char g_szDialableNumber[1024] = {0};
// The connected flag and configuration handle are separate four-byte slots.
// GLOBAL: ROADRASH 0x00467300
int g_nCallConnected = 0;
// GLOBAL: ROADRASH 0x00467304
HLOCAL g_hLineDevConfig = 0;
// GLOBAL: ROADRASH 0x00467308
DialToken g_aDialTokens[DIAL_TOKEN_COUNT] = {
    {LINEERR_DIALBILLING, LINEDEVCAPFLAGS_DIALBILLING, "$", 489},
    {LINEERR_DIALDIALTONE, LINEDEVCAPFLAGS_DIALDIALTONE, "W", 490},
    {LINEERR_DIALDIALTONE, LINEDEVCAPFLAGS_DIALDIALTONE, "w", 490},
    {LINEERR_DIALQUIET, LINEDEVCAPFLAGS_DIALQUIET, "@", 491},
    {LINEERR_DIALPROMPT, 0, "?", 492}
};
// Pixel layouts applied by NetworkDialogProc and PhonebookDialogProc.
// Each final record has id zero and describes the containing window.
// GLOBAL: ROADRASH 0x00467358
TapiControlLayout g_aDialDialogLayout[24] = {
    {8, 4, 438, 148, 4019, 298},
    {16, 26, 100, 24, 4013, 301},
    {120, 24, 168, 24, 4001, 0},
    {16, 58, 100, 24, 4014, 302},
    {120, 58, 152, 24, 4002, 0},
    {16, 90, 100, 24, 4015, 303},
    {120, 90, 230, 24, 4003, 0},
    {16, 122, 100, 24, 4016, 304},
    {120, 122, 296, 24, 4004, 0},
    {298, 24, 64, 24, 4006, 237},
    {370, 24, 64, 24, 4007, 224},
    {370, 58, 64, 24, 4005, 238},
    {8, 160, 438, 118, 4020, 299},
    {100, 180, 338, 24, 4008, 10},
    {16, 214, 100, 24, 4017, 297},
    {120, 212, 312, 24, 4009, 0},
    {16, 246, 100, 24, 4018, 291},
    {120, 246, 312, 24, 4010, 0},
    {8, 286, 438, 56, 4021, 300},
    {120, 306, 312, 24, 4011, 0},
    {48, 304, 32, 24, 4012, 0},
    {42, 354, 152, 24, 1, 205},
    {254, 354, 152, 24, 2, 204},
    {92, 34, 456, 412, 0, 393}
};
// GLOBAL: ROADRASH 0x004674d8
TapiControlLayout g_aAnswerDialogLayout[6] = {
    {8, 8, 406, 56, 4021, 300},
    {120, 28, 284, 24, 4011, 0},
    {48, 26, 32, 24, 4012, 0},
    {42, 76, 152, 24, 1, 205},
    {232, 76, 152, 24, 2, 204},
    {107, 154, 426, 136, 0, 393}
};
// The existing unreferenced image word follows the answer layout. It is not
// a seventh layout record: NetworkDialogProc stops at the id-zero window row.
// The canonical-number and accepted-dialog words follow further down.
// GLOBAL: ROADRASH 0x00467538
int DAT_00467538 = -1;

// Independent dialog state @ 0x0046753c / 0x00467540, both initially zero.
// NetworkDialogProc @ 0x00411c60 reads/writes these as separate DWORDs.
// These flags share this file with the modem-panel and answer-setup
// functions. Flag-only probes also link those functions and pin their unused dependencies.
// GLOBAL: ROADRASH 0x0046753c
int g_nUseCanonicalNumber = 0;
// GLOBAL: ROADRASH 0x00467540
int g_nNetworkDialogAccepted = 0;

// Retail keeps the phonebook dialog layout and the data-modem class right after the network dialog's accept flag.
// GLOBAL: ROADRASH 0x00467548
TapiControlLayout g_aPhonebookDialogLayout[11] = {
    {8, 10, 100, 24, 4013, 301},
    {112, 8, 284, 24, 4001, 0},
    {8, 42, 100, 24, 4014, 302},
    {112, 40, 152, 24, 4002, 0},
    {8, 74, 100, 24, 4015, 303},
    {112, 72, 284, 24, 4003, 0},
    {8, 106, 100, 24, 4016, 304},
    {112, 104, 284, 24, 4004, 0},
    {42, 148, 152, 24, 1, 205},
    {232, 148, 152, 24, 2, 204},
    {113, 32, 414, 214, 0, 0}
};
// GLOBAL: ROADRASH 0x004675f8
char g_szDataModemClass[] = "comm/datamodem";

// The application name and the pooled empty string follow the phonebook layout at
// retail. InitializeCallParams, HandleNetworkEvent, the four line getters below and
// LaunchModemControlPanel pass their allocation-diagnostic names and the modem
// command as literals, which follow from 0x00467618 in code order.
// GLOBAL: ROADRASH 0x00467608
char g_szTapiAppName[] = "TapiComm";
// GLOBAL: ROADRASH 0x00467614
char g_szEmpty[1] = {0};

// ShowNetworkSetupDialog @ 0x00410a40 -- __cdecl; the answer-dialog result is retained
// even when subsequent line setup fails. Only modem mode requests OWNER privilege.
// FUNCTION: ROADRASH 0x00410a40
int ShowNetworkSetupDialog(void)
{
    LPLINEDEVCAPS pCaps = 0;
    int nDialog = 0;
    LONG nResult;

    if (InitializeTelephony()) {
        nDialog = DialogBoxParam(0, MAKEINTRESOURCE(TAPI_ANSWER_DIALOG), g_dwMainWindow,
                                 NetworkDialogProc, TAPI_ANSWER_DIALOG);
        if (nDialog) {
            g_dwLineApiVersion = NegotiateApiVersion(g_dwLineDeviceId);
            if (g_dwLineApiVersion) {
                pCaps = GetLineDeviceCaps(0, g_dwLineDeviceId, g_dwLineApiVersion);
                if (g_dwModemMode == 1) {
                    do {
                        nResult = lineOpen(g_hLineApp, g_dwLineDeviceId, &g_hLine, g_dwLineApiVersion,
                                           0, 0, LINECALLPRIVILEGE_OWNER, LINEMEDIAMODE_DATAMODEM, 0);
                        if (nResult == LINEERR_ALLOCATED) {
                            TeardownTelephonyLine();
                            ShowErrorMessage(g_pLocaleStrings[458], g_pLocaleStrings[463]);
                            break;
                        }
                        if (!HandleLineError(nResult)) {
                            ShowErrorMessage(g_pLocaleStrings[460], g_pLocaleStrings[458]);
                            TeardownTelephonyLine();
                            break;
                        }
                    } while (nResult);
                } else {
                    const char *pszName = (char *)pCaps + pCaps->dwLineNameOffset;
                    short nPort = pszName[strlen(pszName) - 1] - '0';
                    ClearGlobalNetworkState();
                    if (CreateDirectConnection(nPort)) {
                        g_dwSessionCounter = 1;
                        EndMessageDialog(IDOK);
                    }
                }
            }
            if (pCaps) {
                LocalFree(pCaps);
                return nDialog;
            }
        } else TeardownTelephonyLine();
    }
    return nDialog;
}

// DialPhoneNumber @ 0x00410ba0 -- __fastcall(ECX = device caps, EDX = dial string),
// display string on the stack, RET 4. Unsupported tokens split calls into semicolon
// fragments. A rejected token re-splits at the already-advanced cursor, retaining
// the current output pointer; it can therefore write into the input string.
// Failed call-parameter allocation leaks the address caps in the original.
// FUNCTION: ROADRASH 0x00410ba0
int __fastcall DialPhoneNumber(LPLINEDEVCAPS pCaps, char *pszDial, const char *pszDisplay)
{
    LPLINECALLSTATUS pStatus = 0;
    LPLINEADDRESSCAPS pAddress;
    LPLINECALLPARAMS pParams;
    char szUnsupported[81];
    int nSpan;
    char *pBuffer, *pDial, *pRemaining;
    int nLength, nPosition, nToken;
    int bFirst;
    char cPrompt;
    DWORD dwFlags;
    LONG nResult;

    szUnsupported[0] = g_szEmpty[0];
    memset(szUnsupported + 1, 0, sizeof(szUnsupported) - 1);
    nPosition = 0;
    bFirst = 1;
    pAddress = GetLineAddressCaps(0, g_dwLineDeviceId, 0, g_dwLineApiVersion, 0);
    if (!pAddress) return 0;
    pParams = InitializeCallParams(0, pszDisplay);
    if (!pParams) return 0;
    dwFlags = pCaps->dwDevCapFlags;
    for (nToken = 0; nToken < DIAL_TOKEN_COUNT; ++nToken) {
        if (!(dwFlags & g_aDialTokens[nToken].dwCapability))
            strcat(szUnsupported, g_aDialTokens[nToken].pszToken);
    }
    nLength = strlen(pszDial);
    pDial = (char *)LocalAlloc(LPTR, nLength + 1);
    pBuffer = pDial;
    if (!pDial) {
        GetLastError();
        ShowOutOfMemoryError();
        goto fail;
    }
    while (nPosition < nLength) {
resplit:
        pRemaining = pszDial + nPosition;
        nSpan = strcspn(pRemaining, szUnsupported);
        if (nPosition + nSpan < nLength) {
            if (!(pAddress->dwAddrCapFlags & LINEADDRCAPFLAGS_PARTIALDIAL)) {
                ShowErrorMessage(0, g_pLocaleStrings[464]);
                goto fail;
            }
            cPrompt = pRemaining[nSpan];
            memcpy(pDial, pRemaining, nSpan);
            pDial[nSpan] = ';';
            pDial[nSpan + 1] = 0;
            nPosition += nSpan + 1;
        } else {
            pDial = pRemaining;
            cPrompt = 0;
            nPosition = nLength;
        }
        do {
            if (bFirst) nResult = lineMakeCall(g_hLine, &g_hCall, pDial, 0, pParams);
            else nResult = lineDial(g_hCall, pDial, 0);
            nResult = WaitForLineCallback(nResult);
            if (nResult >= (LONG)LINEERR_DIALBILLING) {
                if (nResult <= (LONG)LINEERR_DIALQUIET) {
                    for (nToken = 0; nToken < DIAL_TOKEN_COUNT; ++nToken) {
                        if (g_aDialTokens[nToken].nError == nResult)
                            strcat(szUnsupported, g_aDialTokens[nToken].pszToken);
                    }
                    goto resplit;
                }
                if (nResult == 1) goto fail;
            }
            if (!HandleLineError(nResult)) goto fail;
        } while (nResult);
        bFirst = 0;
        if (cPrompt) {
            const char *pszPrompt = g_szEmpty;
            for (;;) {
                pStatus = GetCallStatus(pStatus, g_hCall);
                if (!pStatus) goto fail;
                if (pStatus->dwCallFeatures & LINECALLFEATURE_DIAL) break;
                if (RunMessageLoop(0)) goto fail;
            }
            for (nToken = 0; nToken < DIAL_TOKEN_COUNT; ++nToken) {
                if (g_aDialTokens[nToken].pszToken[0] == cPrompt)
                    pszPrompt = g_pLocaleStrings[g_aDialTokens[nToken].nPrompt];
            }
            ShowErrorMessage(g_pLocaleStrings[465], pszPrompt);
        }
    }
    LocalFree(pParams);
    LocalFree(pBuffer);
    LocalFree(pAddress);
    if (pStatus) LocalFree(pStatus);
    return 1;
fail:
    if (pStatus) LocalFree(pStatus);
    if (pBuffer) LocalFree(pBuffer);
    if (pParams) LocalFree(pParams);
    if (pAddress) LocalFree(pAddress);
    return 0;
}

// InitializeCallParams @ 0x00410f00 -- __fastcall(ECX = old buffer, EDX = display text).
// The display string includes its terminator and starts after the 0x70-byte TAPI 1.4 header.
// FUNCTION: ROADRASH 0x00410f00
LPLINECALLPARAMS __fastcall InitializeCallParams(LPLINECALLPARAMS pParams, const char *pszDisplay)
{
    DWORD dwLength;

    if (!pszDisplay) pszDisplay = g_szEmpty;
    dwLength = strlen(pszDisplay) + 1;
    // STRING: ROADRASH 0x00467618
    pParams = (LPLINECALLPARAMS)AllocOrClearLocalBuffer((DWORD *)pParams, dwLength + 0x70, "CreateCallParams: ");
    if (!pParams) return 0;
    pParams->dwBearerMode = LINEBEARERMODE_VOICE;
    pParams->dwMediaMode = LINEMEDIAMODE_DATAMODEM;
    pParams->dwCallParamFlags = LINECALLPARAMFLAGS_IDLE;
    pParams->dwAddressMode = LINEADDRESSMODE_ADDRESSID;
    pParams->dwAddressID = 0;
    pParams->dwOrigAddressSize = 0;
    pParams->dwOrigAddressOffset = 0;
    pParams->DialParams.dwDialSpeed = 0;
    pParams->DialParams.dwDigitDuration = 0;
    pParams->DialParams.dwDialPause = 0;
    pParams->DialParams.dwWaitForDialtone = 0;
    pParams->dwDisplayableAddressOffset = 0x70;
    pParams->dwDisplayableAddressSize = dwLength;
    strcpy((char *)pParams + 0x70, pszDisplay);
    return pParams;
}


extern int g_nLineReplyWaitDone;

// WaitForLineCallback @ 0x00410fa0 -- __fastcall(ECX = asynchronous request ID).
// Pump messages until a callback resolves the request or the connection closes.
// FUNCTION: ROADRASH 0x00410fa0
int __fastcall WaitForLineCallback(int nRequest)
{
    MSG msg;
    g_nLineReplyWaitDone = 0;
    if (nRequest > 0) {
        g_nLineReplyReceived = 0;
        g_nLineRequestResult = (int)0x80000048;
        g_nAwaitedLineRequest = nRequest;
        GetTickCount();
        do {
            if (g_nLineReplyReceived) {
                g_nLineReplyWaitDone = 1;
                return g_nLineRequestResult;
            }
            if (PeekMessage(&msg, 0, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessage(&msg);
            }
        } while (g_nTelephonyActive && !g_nLineReplyWaitDone);
        g_nLineReplyWaitDone = 1;
        return 1;
    }
    g_nLineReplyWaitDone = 1;
    return nRequest;
}

extern int g_nCallStateWaitDone;

// RunMessageLoop @ 0x00411070 -- __fastcall(ECX = target call state).
// Timeout uses unsigned elapsed ticks; state 0 waits for the completion flag.
// FUNCTION: ROADRASH 0x00411070
int __fastcall RunMessageLoop(int nState)
{
    extern int g_nCallState;
    MSG msg;
    DWORD dwStart;
    g_nCallStateWaitDone = 0;
    dwStart = GetTickCount();
    g_nCallStateChanged = 0;
    for (;;) {
        if (nState && g_nCallState == nState) {
            break;
        }
        if (PeekMessage(&msg, 0, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        if (!nState && g_nCallStateChanged) {
            break;
        }
        if (!g_nTelephonyActive || g_nCallStateWaitDone) {
            g_nCallStateWaitDone = 1;
            return 1;
        }
        if (GetTickCount() - dwStart > 30000) {
            g_nCallStateWaitDone = 1;
            return 2;
        }
    }
    g_nCallStateWaitDone = 1;
    return 0;
}



// TapiLineCallback @ 0x00411150 -- __stdcall, the six-argument LINECALLBACK. Every dispatch target
// receives ECX = device and EDX = message ahead of the four stack arguments, RET 16.
// FUNCTION: ROADRASH 0x00411150
void CALLBACK TapiLineCallback(DWORD dwDevice, DWORD dwMessage, DWORD dwInstance, DWORD dwParam1, DWORD dwParam2, DWORD dwParam3)
{
    switch (dwMessage) {
    case LINE_CALLSTATE:
        if (dwParam1 == LINECALLSTATE_OFFERING && dwParam3 == LINECALLPRIVILEGE_OWNER) {
            g_hCall = (HCALL)dwDevice;
            if (lineAnswer((HCALL)dwDevice, 0, 0) < 0) g_hCall = 0;
        } else HandleNetworkEvent((HCALL)dwDevice, dwMessage, dwInstance, dwParam1, dwParam2, dwParam3);
        break;
    case LINE_CLOSE:
        CloseNetworkConnection(dwDevice, dwMessage, dwInstance, dwParam1, dwParam2, dwParam3);
        break;
    case LINE_LINEDEVSTATE:
        ProcessNetworkCallback(dwDevice, dwMessage, dwInstance, dwParam1, dwParam2, dwParam3);
        break;
    case LINE_REPLY:
        SetNetworkCompleteFlag(dwDevice, dwMessage, dwInstance, dwParam1, dwParam2, dwParam3);
        break;
    case LINE_CREATE:
        UpdateNetworkProgress(dwDevice, dwMessage, dwInstance, dwParam1, dwParam2, dwParam3);
        break;
    }
}

// SetNetworkCompleteFlag @ 0x00411280 -- retail __thiscall(ECX = device), RET 16.
// Record the reply result when it answers the request WaitForLineCallback awaits.
// FUNCTION: ROADRASH 0x00411280
void __fastcall SetNetworkCompleteFlag(DWORD dwDevice, DWORD dwUnusedEdx, DWORD dwInstance, int nRequest, int nResult, DWORD dwUnused)
{
    if (nRequest == g_nAwaitedLineRequest) {
        g_nLineReplyReceived = 1;
        g_nLineRequestResult = nResult;
    }
}

// CloseNetworkConnection @ 0x004112b0 -- retail __thiscall(ECX = device), RET 16.
// Clear the dead TAPI handles before teardown; all callback parameters are unused.
// FUNCTION: ROADRASH 0x004112b0
void __fastcall CloseNetworkConnection(DWORD dwDevice, DWORD dwUnusedEdx, DWORD dwInstance, DWORD dwParam1, DWORD dwParam2, DWORD dwParam3)
{
    g_hLine = 0;
    g_hCall = 0;
    TeardownTelephonyLine();
}

// ProcessNetworkCallback @ 0x004112d0 -- retail __thiscall(ECX = device), RET 16.
// LINEDEVSTATE_REINIT can carry another device-state notification in its last two
// parameters. Re-dispatching it locally mirrors the original tail-recursive loop.
// FUNCTION: ROADRASH 0x004112d0
void __fastcall ProcessNetworkCallback(DWORD dwDevice, DWORD dwUnusedEdx, DWORD dwInstance, DWORD dwState, DWORD dwParam2, DWORD dwParam3)
{
    switch (dwState) {
    case LINEDEVSTATE_DISCONNECTED:
        TeardownTelephonyLine();
        return;
    case LINEDEVSTATE_OUTOFSERVICE:
        TeardownTelephonyLine();
        return;
    case LINEDEVSTATE_MAINTENANCE:
        TeardownTelephonyLine();
        return;
    case LINEDEVSTATE_REINIT:
        switch (dwParam2) {
        case 0:
            ShutdownTelephonyLine();
            return;
        case LINE_LINEDEVSTATE:
            ProcessNetworkCallback(dwDevice, dwUnusedEdx, dwInstance, dwParam3, 0, 0);
            return;
        case LINE_CREATE:
            UpdateNetworkProgress(dwDevice, dwParam2, dwInstance, dwParam3, 0, 0);
            return;
        }
        return;
    case LINEDEVSTATE_TRANSLATECHANGE:
        if (g_hNetworkDialog) PostMessage(g_hNetworkDialog, WM_COMMAND, TAPI_REFRESH_LOCATIONS, 0);
        return;
    }
}

// UpdateNetworkProgress @ 0x00411380 -- retail __thiscall(ECX = device), RET 16.
// Grow the line-device count past a new device and refresh the dialog's device list.
// FUNCTION: ROADRASH 0x00411380
void __fastcall UpdateNetworkProgress(DWORD dwLine, DWORD dwUnusedEdx, DWORD dwInstance, DWORD dwDevice, DWORD dwUnused2, DWORD dwUnused3)
{
    // Read through a DWORD view: a plain read swaps the count's and the device's registers.
    if (*(DWORD *)&g_dwLineDeviceCount <= dwDevice) g_dwLineDeviceCount = dwDevice + 1;
    if (g_hNetworkDialog) PostMessage(g_hNetworkDialog, WM_COMMAND, TAPI_REFRESH_DEVICES, 0);
}

// HandleNetworkEvent @ 0x004113c0 -- retail __thiscall(ECX = HCALL), RET 16.
// C fastcall reserves EDX to keep the four callback parameters on the stack.
// OWNER privilege tears down the old line but still processes the state; other
// nonzero privileges return after teardown. Connection success consumes the COM
// handle without testing the serial object's initialization status.
// FUNCTION: ROADRASH 0x004113c0
void __fastcall HandleNetworkEvent(HCALL hCall, DWORD dwUnusedEdx, DWORD dwInstance, DWORD dwState, DWORD dwMode, DWORD dwPrivilege)
{
    if (hCall != g_hCall) {
        if (dwState == LINECALLSTATE_IDLE) {
            g_bRaceChallengeInProgress = 1;
            SetRaceTermination();
        }
        return;
    }
    g_nCallState = dwState;
    g_nCallStateChanged = 1;
    if (dwPrivilege) {
        switch (dwPrivilege) {
        case LINECALLPRIVILEGE_MONITOR:
            TeardownTelephonyLine();
            return;
        case LINECALLPRIVILEGE_OWNER:
            TeardownTelephonyLine();
            break;
        default:
            TeardownTelephonyLine();
            return;
        }
    }
    switch (dwState) {
    case LINECALLSTATE_IDLE:
        TeardownTelephonyLine();
        return;
    case LINECALLSTATE_OFFERING:
    case LINECALLSTATE_DIALTONE:
    case LINECALLSTATE_DIALING:
    case LINECALLSTATE_RINGBACK:
    case LINECALLSTATE_PROCEEDING:
        return;
    case LINECALLSTATE_BUSY:
        TeardownTelephonyLine();
        return;
    case LINECALLSTATE_SPECIALINFO:
        TeardownTelephonyLine();
        return;
    case LINECALLSTATE_CONNECTED:
        {
            LPVARSTRING pId = 0;
            DWORD dwSize = 0x418;
            HANDLE hPort = 0;
            LONG nResult;

            if (g_nCallConnected) return;
            g_nCallConnected = 1;
            do {
                // STRING: ROADRASH 0x0046762c
                pId = (LPVARSTRING)AllocOrClearLocalBuffer((DWORD *)pId, dwSize, "lineGetID: ");
                if (!pId) goto failed;
                nResult = lineGetID(0, 0, g_hCall, LINECALLSELECT_CALL, pId, g_szDataModemClass);
                if (!HandleLineError(nResult)) goto failed;
                if (pId->dwTotalSize < pId->dwNeededSize) {
                    dwSize = pId->dwNeededSize;
                    nResult = -1;
                }
            } while (nResult);
            hPort = *(HANDLE *)((BYTE *)pId + pId->dwStringOffset);
            if (CreateSerialConnection(hPort)) {
                LocalFree(pId);
                g_dwSessionCounter = 1;
                EndMessageDialog(IDOK);
                return;
            }
failed:
            if (hPort) CloseHandle(hPort);
            TeardownTelephonyLine();
            if (pId) LocalFree(pId);
        }
        return;
    case LINECALLSTATE_DISCONNECTED:
        {
            int nMessage;

            switch (dwMode) {
            case LINEDISCONNECTMODE_NORMAL: nMessage = 418; break;
            case LINEDISCONNECTMODE_UNKNOWN: nMessage = 466; break;
            case LINEDISCONNECTMODE_REJECT: nMessage = 467; break;
            case LINEDISCONNECTMODE_PICKUP: nMessage = 468; break;
            case LINEDISCONNECTMODE_FORWARDED: nMessage = 469; break;
            case LINEDISCONNECTMODE_BUSY: nMessage = 470; break;
            case LINEDISCONNECTMODE_NOANSWER: nMessage = 471; break;
            case LINEDISCONNECTMODE_BADADDRESS: nMessage = 472; break;
            case LINEDISCONNECTMODE_UNREACHABLE: nMessage = 473; break;
            case LINEDISCONNECTMODE_CONGESTION: nMessage = 474; break;
            case LINEDISCONNECTMODE_INCOMPATIBLE: nMessage = 475; break;
            case LINEDISCONNECTMODE_UNAVAIL: nMessage = 476; break;
            case LINEDISCONNECTMODE_NODIALTONE: nMessage = 477; break;
            default: nMessage = 466; break;
            }
            TeardownTelephonyLine();
            ShowErrorMessage(g_pLocaleStrings[478], g_pLocaleStrings[nMessage]);
            EndMessageDialog(IDCANCEL);
        }
        return;
    }
}

// AllocOrClearLocalBuffer @ 0x00411670 -- __fastcall(ECX = buffer, EDX = size), RET 4.
// Reuse clears the allocation's entire LocalSize, not merely the requested extent.
// FUNCTION: ROADRASH 0x00411670
DWORD *__fastcall AllocOrClearLocalBuffer(DWORD *pBuffer, DWORD nSize, const char *pszContext)
{
    DWORD nAllocated;
    for (;;) {
        if (pBuffer) {
            nAllocated = LocalSize(pBuffer);
            if (!nAllocated) {
                GetLastError();
                return 0;
            }
            if (nAllocated >= nSize) {
                memset(pBuffer, 0, nAllocated);
                break;
            }
            LocalFree(pBuffer);
            pBuffer = (DWORD *)0;
            continue;
        }
        if (!pBuffer) {
            nAllocated = nSize;
            pBuffer = (DWORD *)LocalAlloc(LPTR, nSize);
            if (!pBuffer) {
                GetLastError();
                ShowOutOfMemoryError();
                return 0;
            }
            break;
        }
    }
    (void)pszContext;
    *pBuffer = nAllocated;
    return pBuffer;
}


enum { TAPI_API_VERSION = 0x10004 };

// NegotiateApiVersion @ 0x004116f0 -- __fastcall(ECX = device id).
// An incompatible version returns zero without entering the general error dialog.
// Read the application handle only for an API attempt, not speculatively after an error.
// FUNCTION: ROADRASH 0x004116f0
DWORD __fastcall NegotiateApiVersion(DWORD dwDevice)
{
    DWORD dwVersion;
    LINEEXTENSIONID extension;
    LONG nResult;
    HLINEAPP volatile *pLineApp = &g_hLineApp;

    do {
        nResult = lineNegotiateAPIVersion(*pLineApp, dwDevice, TAPI_API_VERSION, TAPI_API_VERSION,
                                          &dwVersion, &extension);
        if (nResult == LINEERR_INCOMPATIBLEAPIVERSION) return 0;
        if (!HandleLineError(nResult)) return 0;
    } while (nResult);
    return dwVersion;
}

// GetLineDeviceCaps @ 0x00411750 -- __fastcall(ECX = reusable buffer, EDX = device id).
// API version is on the stack, RET 4. Grow using dwNeededSize; free on rejected errors.
// FUNCTION: ROADRASH 0x00411750
LPLINEDEVCAPS __fastcall GetLineDeviceCaps(LPLINEDEVCAPS pCaps, DWORD dwDevice, DWORD dwVersion)
{
    DWORD dwSize;
    LONG nResult;

    for (dwSize = 0x4f0; ; dwSize = pCaps->dwNeededSize) {
        // STRING: ROADRASH 0x00467638
        pCaps = (LPLINEDEVCAPS)AllocOrClearLocalBuffer((DWORD *)pCaps, dwSize, "lineGetDevCaps");
        if (!pCaps) return 0;
        do {
            nResult = lineGetDevCaps(g_hLineApp, dwDevice, dwVersion, 0, pCaps);
            if (!HandleLineError(nResult)) {
                LocalFree(pCaps);
                return 0;
            }
        } while (nResult);
        if (pCaps->dwTotalSize >= pCaps->dwNeededSize) return pCaps;
    }
}

// GetLineAddressStatus @ 0x004117d0 -- __fastcall(ECX = reusable buffer, EDX = line).
// Address id is on the stack, RET 4; its initial allocation is 0x440 bytes.
// FUNCTION: ROADRASH 0x004117d0
LPLINEADDRESSSTATUS __fastcall GetLineAddressStatus(LPLINEADDRESSSTATUS pStatus, HLINE hLine, DWORD dwAddress)
{
    DWORD dwSize;
    LONG nResult;

    for (dwSize = 0x440; ; dwSize = pStatus->dwNeededSize) {
        // STRING: ROADRASH 0x00467648
        pStatus = (LPLINEADDRESSSTATUS)AllocOrClearLocalBuffer((DWORD *)pStatus, dwSize, "lineGetAddressStatus");
        if (!pStatus) return 0;
        do {
            nResult = lineGetAddressStatus(hLine, dwAddress, pStatus);
            if (!HandleLineError(nResult)) {
                LocalFree(pStatus);
                return 0;
            }
        } while (nResult);
        if (pStatus->dwTotalSize >= pStatus->dwNeededSize) return pStatus;
    }
}


// GetCallStatus @ 0x00411840 -- __fastcall(ECX = reusable buffer, EDX = call).
// Grow according to TAPI's needed-size field; free on a rejected status.
// FUNCTION: ROADRASH 0x00411840
LPLINECALLSTATUS __fastcall GetCallStatus(LPLINECALLSTATUS pStatus, HCALL hCall)
{
    DWORD nSize;
    LONG nResult;

    for (nSize = 0x424; ; nSize = pStatus->dwNeededSize) {
        // STRING: ROADRASH 0x00467660
        pStatus = (LPLINECALLSTATUS)AllocOrClearLocalBuffer((DWORD *)pStatus, nSize, "lineGetCallStatus");
        if (!pStatus) {
            return 0;
        }
        do {
            nResult = lineGetCallStatus(hCall, pStatus);
            if (!HandleLineError(nResult)) {
                LocalFree(pStatus);
                return 0;
            }
        } while (nResult);
        if (pStatus->dwTotalSize >= pStatus->dwNeededSize) {
            return pStatus;
        }
    }
}

// GetLineAddressCaps @ 0x004118a0 -- __fastcall(ECX = reusable buffer, EDX = device id).
// Address, API version and extension version are stack arguments, RET 12.
// FUNCTION: ROADRASH 0x004118a0
LPLINEADDRESSCAPS __fastcall GetLineAddressCaps(LPLINEADDRESSCAPS pCaps, DWORD dwDevice, DWORD dwAddress, DWORD dwVersion, DWORD dwExtension)
{
    DWORD dwSize;
    LONG nResult;

    for (dwSize = 0x4b4; ; dwSize = pCaps->dwNeededSize) {
        // STRING: ROADRASH 0x00467674
        pCaps = (LPLINEADDRESSCAPS)AllocOrClearLocalBuffer((DWORD *)pCaps, dwSize, "lineGetAddressCaps");
        if (!pCaps) return 0;
        do {
            nResult = lineGetAddressCaps(g_hLineApp, dwDevice, dwAddress, dwVersion, dwExtension, pCaps);
            if (!HandleLineError(nResult)) {
                LocalFree(pCaps);
                return 0;
            }
        } while (nResult);
        if (pCaps->dwTotalSize >= pCaps->dwNeededSize) return pCaps;
    }
}

int PromptConfigureTelephony(void);
int ShowMissingTapiDriverError(void);
int ShowDuplicateTapiDriverError(void);
int ShutdownTelephonyOnReinit(void);
int ShowTapiOperationFailedError(void);
int PromptRetryConnection(void);

// HandleLineError @ 0x00411920 -- __fastcall(ECX = signed TAPI status).
// Retail tail-jumps to distinct error handlers; zero returns 1, positive returns 0.
// FUNCTION: ROADRASH 0x00411920
int __fastcall HandleLineError(LONG nError)
{
    if (nError > 0) {
        return 0;
    }
    switch (nError) {
    case (LONG)LINEERR_INIFILECORRUPT:
    case (LONG)LINEERR_INVALCARD:
    case (LONG)LINEERR_INVALLOCATION: return PromptConfigureTelephony();
    case (LONG)LINEERR_NODRIVER: return ShowMissingTapiDriverError();
    case (LONG)LINEERR_NOMEM: return ShowOutOfMemoryError();
    case (LONG)LINEERR_OPERATIONFAILED: return ShowTapiOperationFailedError();
    case (LONG)LINEERR_RESOURCEUNAVAIL: return PromptRetryConnection();
    case (LONG)LINEERR_REINIT: return ShutdownTelephonyOnReinit();
    case (LONG)LINEERR_NOMULTIPLEINSTANCE: return ShowDuplicateTapiDriverError();
    case 0: return 1;
    }
    return 0;
}

#include "MENUINPUT.H"

// PromptConfigureTelephony @ 0x004119c0 -- __cdecl; cancel suppresses the TAPI translation dialog.
// FUNCTION: ROADRASH 0x004119c0
int PromptConfigureTelephony(void)
{
    if (MessageBox(g_dwMainWindow, g_pLocaleStrings[493], g_pLocaleStrings[371], MB_OKCANCEL) != IDCANCEL) {
        lineTranslateDialog(g_hLineApp, 0, 0x10004, g_dwMainWindow, 0);
        return 1;
    }
    return 0;
}

// ShowMissingTapiDriverError @ 0x00411a10 -- __cdecl; a Telephony driver component is missing.
// FUNCTION: ROADRASH 0x00411a10
int ShowMissingTapiDriverError(void)
{
    ShowErrorMessage(0, g_pLocaleStrings[480]);
    return 0;
}

// ShowDuplicateTapiDriverError @ 0x00411a30 -- __cdecl; two copies of one Telephony driver are installed.
// FUNCTION: ROADRASH 0x00411a30
int ShowDuplicateTapiDriverError(void)
{
    ShowErrorMessage(0, g_pLocaleStrings[481]);
    return 0;
}

// ShutdownTelephonyOnReinit @ 0x00411a50 -- __cdecl; shutdown on reinitialization error.
// FUNCTION: ROADRASH 0x00411a50
int ShutdownTelephonyOnReinit(void)
{
    ShutdownTelephonyLine();
    return 0;
}

// ShowOutOfMemoryError @ 0x00411a60 -- __cdecl; out of memory, so the action is canceled.
// FUNCTION: ROADRASH 0x00411a60
int ShowOutOfMemoryError(void)
{
    ShowErrorMessage(0, g_pLocaleStrings[482]);
    return 0;
}

// ShowTapiOperationFailedError @ 0x00411a80 -- __cdecl; a TAPI operation failed for unknown reasons.
// FUNCTION: ROADRASH 0x00411a80
int ShowTapiOperationFailedError(void)
{
    ShowErrorMessage(0, g_pLocaleStrings[483]);
    return 0;
}

// PromptRetryConnection @ 0x00411aa0 -- __cdecl; MB_RETRYCANCEL, not MB_YESNO.
// FUNCTION: ROADRASH 0x00411aa0
int PromptRetryConnection(void)
{
    return MessageBox(g_dwMainWindow, g_pLocaleStrings[494], g_pLocaleStrings[371], MB_RETRYCANCEL) == IDRETRY;
}

// The prompt, panel launcher and control helper precede the selected-name getter
// @ 0x00411c50 and NetworkDialogProc @ 0x00411c60 below.
// This file also owns the adjacent canonical-number and accepted-dialog words, above.

void __fastcall SetControlFont(HWND hWnd);
int LaunchModemControlPanel(void);


// ConfirmDialPrompt @ 0x00411ad0 -- __cdecl; only IDYES launches the modem panel.
// FUNCTION: ROADRASH 0x00411ad0
int ConfirmDialPrompt(void)
{
    if (MessageBox(g_dwMainWindow, g_pLocaleStrings[495], g_pLocaleStrings[371], MB_YESNO) == IDYES) {
        if (LaunchModemControlPanel()) return 1;
    }
    return 0;
}

// LaunchModemControlPanel @ 0x00411b10 -- __cdecl.
// Only STARTF_USESHOWWINDOW fields are initialized. The original returns zero
// even after a successful launch and closes the thread handle before the process.
// FUNCTION: ROADRASH 0x00411b10
int LaunchModemControlPanel(void)
{
    PROCESS_INFORMATION process;
    STARTUPINFO startup;

    startup.cb = sizeof(startup);
    startup.lpReserved = 0;
    startup.lpDesktop = 0;
    startup.lpTitle = 0;
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_SHOWNORMAL;
    startup.cbReserved2 = 0;
    startup.lpReserved2 = 0;
    // STRING: ROADRASH 0x00467688
    if (CreateProcess(0, "CONTROL.EXE MODEM.CPL,,ADD", 0, 0, FALSE, NORMAL_PRIORITY_CLASS, 0, 0, &startup, &process)) {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return 0;
    }
    GetLastError();
    ShowErrorMessage(0, g_pLocaleStrings[484]);
    return 0;
}

// EnableNetworkDialogControls @ 0x00411bb0 -- __fastcall(CL = enabled).
// FUNCTION: ROADRASH 0x00411bb0
void __fastcall EnableNetworkDialogControls(BYTE bEnabled)
{
    EnableWindow(GetDlgItem(g_hNetworkDialog, TAPI_COUNTRY_LABEL), bEnabled);
    EnableWindow(GetDlgItem(g_hNetworkDialog, PHONEBOOK_COUNTRY), bEnabled);
    EnableWindow(GetDlgItem(g_hNetworkDialog, TAPI_AREA_LABEL), bEnabled);
    EnableWindow(GetDlgItem(g_hNetworkDialog, PHONEBOOK_AREA), bEnabled);
    EnableWindow(GetDlgItem(g_hNetworkDialog, TAPI_LOCATION_LABEL), bEnabled);
    EnableWindow(GetDlgItem(g_hNetworkDialog, TAPI_LOCATION_LIST), bEnabled);
    EnableWindow(GetDlgItem(g_hNetworkDialog, TAPI_CARD_LABEL), bEnabled);
    EnableWindow(GetDlgItem(g_hNetworkDialog, TAPI_CALLING_CARD), bEnabled);
}



// GetSelectedPhonebookName @ 0x00411c50 -- __cdecl; the selected phonebook entry's szName.
// FUNCTION: ROADRASH 0x00411c50
char *GetSelectedPhonebookName(void)
{
    return g_CurrentPhonebookEntry.szName;
}


// NetworkDialogProc keeps retail's register allocation only with the line callbacks above it in this
// file; compiled without them it needs four named forward declarations of the dialog and phonebook APIs.

// NetworkDialogProc @ 0x00411c60 -- __stdcall(HWND, UINT, WPARAM, LPARAM), RET 16.
// The initialization LPARAM chooses the dial or answer layout; command LPARAM is the
// originating control HWND.
// FUNCTION: ROADRASH 0x00411c60
BOOL CALLBACK NetworkDialogProc(HWND hWnd, UINT nMessage, WPARAM wParam, LPARAM lParam)
{
    TapiControlLayout *pLayout;
    HWND hControl;
    const char *pszText;
    char szText[1024];
    LRESULT nIndex;

    switch (nMessage) {
    case WM_INITDIALOG:
        pLayout = lParam == TAPI_DIAL_DIALOG ? g_aDialDialogLayout : g_aAnswerDialogLayout;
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
        g_hNetworkDialog = hWnd;
        g_hActiveDialog = hWnd;
        PopulateLineDeviceList(hWnd);
        if (g_hLineDevConfig) {
            LocalFree(g_hLineDevConfig);
            g_hLineDevConfig = 0;
        }
        if (g_nNetworkDialogAccepted) {
            LoadPhonebookRegistry(hWnd);
            EnumerateLocations(hWnd, 0, 0, 0);
            SendDlgItemMessage(hWnd, TAPI_CANONICAL_NUMBER, BM_SETCHECK, g_nUseCanonicalNumber, 0);
            SendDlgItemMessage(hWnd, TAPI_DEVICE_LIST, CB_SETCURSEL, g_dwLineDeviceId, 0);
        } else {
            LoadPhonebookRegistry(hWnd);
            EnumerateLocations(hWnd, 0, 0, 0);
            SendDlgItemMessage(hWnd, TAPI_CANONICAL_NUMBER, BM_SETCHECK, BST_CHECKED, 0);
        }
        // STRING: ROADRASH 0x004676a4
        if (lParam == TAPI_ANSWER_DIALOG) strcpy(g_szPhoneAddress, "Answer");
        EnableNetworkDialogControls((BYTE)IsDlgButtonChecked(hWnd, TAPI_CANONICAL_NUMBER));
        TranslatePhoneNumber(hWnd);
        ValidateLineDevice(hWnd);
        return 1;
    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDOK:
            {
                HKEY hKey;

                if (!IsWindowEnabled((HWND)lParam) || !ValidateLineDevice(hWnd)) return 1;
                TranslatePhoneNumber(hWnd);
                g_nUseCanonicalNumber = IsDlgButtonChecked(hWnd, TAPI_CANONICAL_NUMBER);
                g_nNetworkDialogAccepted = 1;
                GetDlgItemText(hWnd, TAPI_DEVICE_LIST, szText, 79);
                if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &hKey)) {
                    RegSetValueEx(hKey, g_szRegTapi, 0, REG_SZ, (BYTE *)szText, strlen(szText) + 1);
                    RegCloseKey(hKey);
                }
                FreePhonebookEntries();
                EndDialog(hWnd, 1);
            }
            return 1;
        case IDCANCEL:
            FreePhonebookEntries();
            EndDialog(hWnd, 0);
            return 1;
        case PHONEBOOK_NAME:
            if (HIWORD(wParam) == CBN_SELENDOK) {
                GetDlgItemText(hWnd, PHONEBOOK_NAME, szText, 40);
                UpdateRedialFields(hWnd, (PhonebookRecord *)FindPhonebookEntry(szText));
            }
            return 1;
        case PHONEBOOK_ADD:
            if (DialogBoxParam(0, MAKEINTRESOURCE(PHONEBOOK_DIALOG), hWnd, PhonebookDialogProc, 0) == IDOK) {
                SendMessage(GetDlgItem(hWnd, PHONEBOOK_NAME), CB_SETCURSEL, CreatePhonebookEntry(hWnd, &g_CurrentPhonebookEntry, 1), 0);
                UpdateRedialFields(hWnd, &g_CurrentPhonebookEntry);
            }
            return 1;
        case PHONEBOOK_EDIT:
            if (DialogBoxParam(0, MAKEINTRESOURCE(PHONEBOOK_DIALOG), hWnd, PhonebookDialogProc, 1) == IDOK) {
                SavePhonebookEntry(g_CurrentPhonebookEntry.szName);
                UpdateRedialFields(hWnd, &g_CurrentPhonebookEntry);
            }
            return 1;
        case PHONEBOOK_DELETE:
            {
                char szName[44];

                GetDlgItemText(hWnd, PHONEBOOK_NAME, szName, 40);
                sprintf(szText, g_pLocaleStrings[306], szName);
                if (MessageBox(g_dwMainWindow, szText, g_pLocaleStrings[305], MB_OKCANCEL) == IDOK)
                    DeletePhonebookEntry(hWnd, szName);
            }
            return 1;
        case TAPI_CANONICAL_NUMBER:
            if (HIWORD(wParam) == BN_CLICKED) {
                EnableNetworkDialogControls((BYTE)IsDlgButtonChecked(hWnd, TAPI_CANONICAL_NUMBER));
                TranslatePhoneNumber(hWnd);
            }
            return 1;
        case TAPI_LOCATION_LIST:
            if (HIWORD(wParam) == CBN_CLOSEUP) {
                nIndex = SendDlgItemMessage(hWnd, TAPI_LOCATION_LIST, CB_GETCURSEL, 0, 0);
                SendDlgItemMessage(hWnd, TAPI_LOCATION_LIST, CB_GETLBTEXT, nIndex, (LPARAM)szText);
                EnumerateLocations(hWnd, szText, 0, 0);
                TranslatePhoneNumber(hWnd);
            }
            return 1;
        case TAPI_DEVICE_LIST:
            if (HIWORD(wParam) == CBN_SELENDOK) {
                if (g_hLineDevConfig) {
                    LocalFree(g_hLineDevConfig);
                    g_hLineDevConfig = 0;
                }
                TranslatePhoneNumber(hWnd);
                ValidateLineDevice(hWnd);
            }
            return 1;
        case TAPI_REFRESH_LOCATIONS:
            EnumerateLocations(hWnd, 0, 0, 0);
            TranslatePhoneNumber(hWnd);
            return 1;
        case TAPI_REFRESH_DEVICES:
            PopulateLineDeviceList(hWnd);
            return 1;
        }
    }
    return 0;
}
