// LOCLIB.C's uninitialized globals, in retail's order.
extern "C" {
#include <windows.h>
#include <string.h>
#include "../PHONEFMT.H"
#include <stdio.h>
#include "../TILESTREAM.H"
#include "../SOUNDLOAD.H"

// GLOBAL: ROADRASH 0x00497130
char g_szLocalizedString[256];
// GLOBAL: ROADRASH 0x00497230
char g_szFractionText[16];
// GetLocaleInfo receives seven bytes at each zero-initialized eight-byte slot.
// GLOBAL: ROADRASH 0x00497240
char g_szLocaleDecimalSep[8]; // LOCALE_SDECIMAL
// GLOBAL: ROADRASH 0x00497248
char g_szLocaleMeasurement[8]; // LOCALE_IMEASURE
// GLOBAL: ROADRASH 0x00497250
char g_szWeightFormat[32];
// GLOBAL: ROADRASH 0x00497270
char g_szHeightFormatString[32];
// GLOBAL: ROADRASH 0x00497290
char g_szHeightText[32];
// GLOBAL: ROADRASH 0x004972b0
char g_szWeightString[32];
}
