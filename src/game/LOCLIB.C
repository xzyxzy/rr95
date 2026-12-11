#include "../compat/language_bridge.h"
#include "../compat/units_bridge.h"
#include "../compat/upstream_declarations.h"
#include <windows.h>

// Retail keeps LOCLIB.C's string base and text paths right after the JPEG memory manager's strings.
// LOCLIB's four font-error literals follow the header format directly, so nothing is defined after it.
// GLOBAL: ROADRASH 0x0046c3c8
int g_nLocaleStringBase = -1;
// GLOBAL: ROADRASH 0x0046c3cc
char g_szTextDir[] = "Text/";
// GLOBAL: ROADRASH 0x0046c3d4
char g_szTextDllExt[] = ".dll";
// GLOBAL: ROADRASH 0x0046c3dc
char g_szStringTableHeaderFormat[] = "%d %d";

extern char g_szLocalizedString[256];

void InitializeLocaleStringId(void);

// LoadLocalizedString @ 0x0042f270 -- __fastcall(ECX = resource offset).
// The returned buffer is shared; the module argument is deliberately null.
// FUNCTION: ROADRASH 0x0042f270
char *__fastcall LoadLocalizedString(int nString)
{
    if (g_nLocaleStringBase == -1) {
        InitializeLocaleStringId();
    }
    LoadString(0, g_nLocaleStringBase + nString, g_szLocalizedString, 256);
    return g_szLocalizedString;
}

// InitializeLocaleStringId @ 0x0042f2b0 -- __cdecl, primary language only.
// FUNCTION: ROADRASH 0x0042f2b0
void InitializeLocaleStringId(void)
{
    switch (rr95_language_error_locale(GetThreadLocale()) & 0x3ff) {
    default: g_nLocaleStringBase = 0; return;
    case LANG_GERMAN: g_nLocaleStringBase = 32; return;
    case LANG_SPANISH: g_nLocaleStringBase = 64; return;
    case LANG_FINNISH: g_nLocaleStringBase = 80; return;
    case LANG_FRENCH: g_nLocaleStringBase = 16; return;
    case LANG_ITALIAN: g_nLocaleStringBase = 48; return;
    }
}

#include <string.h>
#include "PHONEFMT.H"

extern char g_szLocaleDecimalSep[8];
extern char g_szLocaleMeasurement[8];

HINSTANCE __fastcall LoadLocaleTextLibrary(LCID dwLocale); // 0x0042f410
char *__fastcall LoadLocalizedString(int nString);        // 0x0042f270

// LoadLocaleLibrary @ 0x0042f340 -- no arguments, EAX = locale DLL handle.
// WinMain keeps the handle as g_hInstance. Try the thread LCID,
// its default sublanguage, then US English. Only the final fallback reports an
// error/warning. Copy the message before resolving the caption: the text helper
// reuses storage. Keep the signed/width-specific language operations from the SDK.
// FUNCTION: ROADRASH 0x0042f340
HINSTANCE LoadLocaleLibrary(void)
{
    char szMessage[256];
    LCID dwLocale = GetThreadLocale();
    HINSTANCE hLibrary;
    int nCaption;
    int nMessage;

    GetLocaleInfo(dwLocale, LOCALE_IMEASURE, g_szLocaleMeasurement, 7);
    GetLocaleInfo(dwLocale, LOCALE_SDECIMAL, g_szLocaleDecimalSep, 7); dwLocale = rr95_language_requested_locale(dwLocale);
    hLibrary = LoadLocaleTextLibrary(dwLocale);
    if (!hLibrary) {
        dwLocale = MAKELANGID(PRIMARYLANGID(dwLocale), SUBLANG_DEFAULT);
        hLibrary = LoadLocaleTextLibrary(dwLocale);
        if (!hLibrary) {
            hLibrary = LoadLocaleTextLibrary(0x409);
            if (!hLibrary) {
                nMessage = 6;
                nCaption = 0;
            } else {
                nMessage = 7;
                nCaption = 1;
            }
            strcpy(szMessage, LoadLocalizedString(nMessage));
            if (rr95_language_report_fallback(!hLibrary)) ShowErrorMessage(LoadLocalizedString(nCaption), szMessage);
        }
    }
    return hLibrary;
}

// LoadLocaleTextLibrary @ 0x0042f410 -- __fastcall(ECX = LCID).
// FUNCTION: ROADRASH 0x0042f410
HINSTANCE __fastcall LoadLocaleTextLibrary(LCID dwLocale)
{
    char szLanguage[8];
    GetLocaleInfo(dwLocale, LOCALE_SABBREVLANGNAME, szLanguage, 7);
    return rr95_language_locale_loaded(dwLocale, LoadLibrary(BuildAssetPath(g_szTextDir, szLanguage, g_szTextDllExt)));
}

#include <stdio.h>

extern char g_szFractionText[16];

// FormatFraction @ 0x0042f450 -- __fastcall(ECX = format, EDX = numerator), stack divisor.
// FUNCTION: ROADRASH 0x0042f450
char *__fastcall FormatFraction(const char *pszFormat, int nValue, int nDivisor)
{
    sprintf(g_szFractionText, pszFormat, nValue / nDivisor, (BYTE)g_szLocaleDecimalSep[0], nValue % nDivisor);
    return g_szFractionText;
}

// IsMetricUnits @ 0x0042f490 -- __cdecl, AL boolean; LOCALE_IMEASURE '1' is imperial.
// FUNCTION: ROADRASH 0x0042f490
char IsMetricUnits(void)
{
    return rr95_units_metric(g_szLocaleMeasurement[0] != '1');
}

extern HINSTANCE g_hInstance;

// Read-only doubles at 0x004626a8/0x004626b0. The sole readers are the FMULs in
// FormatWeight @ 0x0042f4a0 and FormatHeight @ 0x0042f510. Keep them const so VC4
// emits native .rdata rather than inserting writable doubles among the strings.
// GLOBAL: ROADRASH 0x004626a8
const double g_dKgPerPound = 0.454;
// GLOBAL: ROADRASH 0x004626b0
const double g_dCmPerInch = 2.54;

extern char g_szWeightFormat[32];
extern char g_szHeightFormatString[32];
extern char g_szHeightText[32];
extern char g_szWeightString[32];

enum { HEIGHT_IMPERIAL = 4000, WEIGHT_IMPERIAL, HEIGHT_METRIC, WEIGHT_METRIC };

// FormatWeight @ 0x0042f4a0 -- __fastcall(ECX = weight in pounds), EAX = shared formatted buffer.
// The retail conversion constant is the double 0.454, truncated through the CRT's __ftol.
// FUNCTION: ROADRASH 0x0042f4a0
char *__fastcall FormatWeight(int nWeight)
{
    UINT nString = WEIGHT_IMPERIAL;

    if (IsMetricUnits()) {
        nString = WEIGHT_METRIC;
        nWeight = (int)(nWeight * g_dKgPerPound);
    }
    LoadString(g_hInstance, nString, g_szWeightFormat, sizeof(g_szWeightFormat));
    sprintf(g_szWeightString, g_szWeightFormat, nWeight);
    return g_szWeightString;
}

// FormatHeight @ 0x0042f510 -- __fastcall(ECX = height in inches), EAX = shared formatted buffer.
// '+' formats quotient, unsigned separator byte, remainder; '-' omits the separator argument.
// Other resource prefixes leave the prior output intact, including after a failed LoadString.
// FUNCTION: ROADRASH 0x0042f510
char *__fastcall FormatHeight(int nHeight)
{
    UINT nString;
    int nUnits;

    if (IsMetricUnits()) {
        nString = HEIGHT_METRIC;
        nUnits = 100;
        nHeight = (int)(nHeight * g_dCmPerInch);
    } else {
        nString = HEIGHT_IMPERIAL;
        nUnits = 12;
    }
    LoadString(g_hInstance, nString, g_szHeightFormatString, sizeof(g_szHeightFormatString));
    switch (g_szHeightFormatString[0]) {
    case '+':
        sprintf(g_szHeightText, g_szHeightFormatString + 1, nHeight / nUnits, (BYTE)g_szLocaleDecimalSep[0], nHeight % nUnits);
        break;
    case '-':
        sprintf(g_szHeightText, g_szHeightFormatString + 1, nHeight / nUnits, nHeight % nUnits);
        break;
    }
    return g_szHeightText;
}

#include "TILESTREAM.H"

void __fastcall PoolFree(void *pAllocation);      // 0x00414980

// LoadLocalizedStrings @ 0x0042f5d0 -- __fastcall(ECX = module, EDX = base ID),
// stack = char ** receiving the owned backing buffer. WinMain and ShowSplashScreen
// use the returned pointer table. Load resource IDs count..1; zero is reserved.
// A trailing signed -1 replaces the last two bytes with resource 3000 plus the
// signed preceding byte, and continuations can chain. No invented count checks.
// FUNCTION: ROADRASH 0x0042f5d0
char **__fastcall LoadLocalizedStrings(HINSTANCE hModule, UINT nBaseId,
                                      char **ppBuffer)
{
    int nRemaining;
    int nCount;
    char **ppStrings;
    char szCounts[16];
    char *pCursor;
    int nLength;
    char cContinue;

    if (hModule && LoadString(hModule, nBaseId, szCounts, 16)) {
#if defined(_WIN64)
        if (sscanf(szCounts, g_szStringTableHeaderFormat, &nRemaining, &nCount) != 2 || nRemaining <= 0 || nCount <= 0 || (size_t)nCount + 1 > UINT_MAX / sizeof(*ppStrings)) return 0;
        ppStrings = (char **)rr95_language_alloc(nBaseId, (unsigned)(((size_t)nCount + 1) * sizeof(*ppStrings)));
#else
        sscanf(szCounts, g_szStringTableHeaderFormat, &nRemaining, &nCount);
        ppStrings = (char **)rr95_language_alloc(nBaseId, nCount * 4 + 4);
#endif
        if (ppStrings) {
            pCursor = *ppBuffer = (char *)rr95_language_alloc(nBaseId, nRemaining);
            if (pCursor) {
                cContinue = -1;
                do {
                    nLength = LoadString(hModule, nCount + nBaseId, pCursor, nRemaining);
                    if (nLength) {
                        ppStrings[nCount] = pCursor;
                        while (*(nLength + pCursor - 1) == cContinue) {
                            nRemaining += 2 - nLength;
                            pCursor += nLength - 2;
                            nLength = LoadString(hModule, *pCursor + 3000, pCursor, nRemaining);
                        }
                        pCursor += nLength + 1;
                        nRemaining -= nLength + 1;
                    } else {
                        ppStrings[nCount] = 0;
                    }
                } while (--nCount);
                ppStrings[0] = 0;
                return rr95_language_table_loaded(hModule, nBaseId, ppStrings, *ppBuffer);
            } else {
                rr95_language_free(ppStrings);
            }
        }
    }
    return 0;
}

// FreeLocalizedStrings @ 0x0042f700 -- __fastcall(ECX = table, EDX = backing buffer).
// FUNCTION: ROADRASH 0x0042f700
void __fastcall FreeLocalizedStrings(void *pTable, void *pBuffer)
{
    if (pTable) {
        rr95_language_free(pTable);
    }
    if (pBuffer) {
        rr95_language_free(pBuffer);
    }
}

#include "SOUNDLOAD.H"

extern char g_szFontBadloc[];
extern char g_szFuturaRegularFile[], g_szFuturaDemiFile[], g_szFuturaBoldFile[];
// LoadLocaleFonts @ 0x0042f720 -- __cdecl, AL success; unwind only loaded fonts.
// FUNCTION: ROADRASH 0x0042f720
char LoadLocaleFonts(void)
{
    if (AddFontResource(BuildAssetPath(g_szTextDir, "Badloc", g_szTextDllExt))) {
        if (AddFontResource(BuildAssetPath(g_szTextDir, g_szFuturaBoldFile, g_szTextDllExt))) {
            if (AddFontResource(BuildAssetPath(g_szTextDir, g_szFuturaDemiFile, g_szTextDllExt))) {
                if (AddFontResource(BuildAssetPath(g_szTextDir, g_szFuturaRegularFile, g_szTextDllExt))) {
                    return 1;
                }
                ShowErrorMessage(g_pLocaleStrings[372], "Futura Regular: %s", strerror(GetLastError()));
                RemoveFontResource(BuildAssetPath(g_szTextDir, g_szFuturaDemiFile, g_szTextDllExt));
            } else {
                ShowErrorMessage(g_pLocaleStrings[372], "Futura Demi: %s", strerror(GetLastError()));
            }
            RemoveFontResource(BuildAssetPath(g_szTextDir, g_szFuturaBoldFile, g_szTextDllExt));
        } else {
            ShowErrorMessage(g_pLocaleStrings[372], "Futura Bold: %s", strerror(GetLastError()));
        }
        RemoveFontResource(BuildAssetPath(g_szTextDir, "Badloc", g_szTextDllExt));
        return 0;
    }
    ShowErrorMessage(g_pLocaleStrings[372], "Badloc: %s", strerror(GetLastError()));
    return 0;
}

// FONTNAMES.C owns the three font file names. Retail places them after the
// literals above, and cl 10 emits a unit's own data block ahead of its literals.

// ReleaseLocaleFonts @ 0x0042f8b0 -- __cdecl; remove all four font resources.
// FUNCTION: ROADRASH 0x0042f8b0
void ReleaseLocaleFonts(void)
{
    RemoveFontResource(BuildAssetPath(g_szTextDir, g_szFuturaRegularFile, g_szTextDllExt));
    RemoveFontResource(BuildAssetPath(g_szTextDir, g_szFuturaDemiFile, g_szTextDllExt));
    RemoveFontResource(BuildAssetPath(g_szTextDir, g_szFuturaBoldFile, g_szTextDllExt));
    RemoveFontResource(BuildAssetPath(g_szTextDir, "Badloc", g_szTextDllExt));
}

// Unreferenced .rdata pair following the conversion doubles in the image.
// Its role is unknown; retain the values without treating them as conversion factors.
// GLOBAL: ROADRASH 0x004626b8
const DWORD DAT_004626b8[2] = {512, 576};
// Unreferenced zero word after that pair, ahead of the runtime's lookup table.
// GLOBAL: ROADRASH 0x004626c0
const DWORD DAT_004626c0 = 0;
