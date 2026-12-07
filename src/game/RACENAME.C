#include "MENU.H"
#include <stdio.h>

// GLOBAL: ROADRASH 0x004688c0
char g_szThrashName[] = "Thrash";
// GLOBAL: ROADRASH 0x004688c8
char g_szPlayerNumberFormat[] = "%s %d";
// GLOBAL: ROADRASH 0x004688d0
char g_szAkaNameFormat[] = "%s (%s %s)";
extern char g_szPlayerCharacterAkaName[80];
extern char g_szPlayerNumberName[0x70];

extern char **g_pLocaleStrings;
extern BYTE g_abLocalPlayer[32];
extern DWORD g_dwGameMode;

// GetBikerName @ 0x0041bf90 -- __fastcall(CL = character index), EAX = text pointer.
// The out-of-range path returns the zero-extended index, as in the retail switch.
// FUNCTION: ROADRASH 0x0041bf90
char *__fastcall GetBikerName(BYTE bCharacter)
{
    switch (bCharacter) {
    case 0: return g_szThrashName;
    case 1: return g_pLocaleStrings[358];
    case 2: return g_pLocaleStrings[359];
    case 3: return g_pLocaleStrings[360];
    case 4: return g_pLocaleStrings[361];
    case 5: return g_pLocaleStrings[362];
    case 6: return g_pLocaleStrings[363];
    case 7: return g_pLocaleStrings[364];
    case 8: return g_pLocaleStrings[365];
    default: return (char *)(DWORD)bCharacter;
    }
}

// FormatNumberedPlayerName @ 0x0041c030 -- __fastcall(CL = rider index), static formatted buffer.
// FUNCTION: ROADRASH 0x0041c030
char *__fastcall FormatNumberedPlayerName(BYTE bIndex)
{
    sprintf(g_szPlayerNumberName, g_szPlayerNumberFormat, g_pLocaleStrings[191], bIndex + 1);
    return g_szPlayerNumberName;
}

extern char g_szAkaNameFormat[], g_szPlayerNumberName[0x70];
char *__fastcall FormatNumberedPlayerName(BYTE);

// GetFinishBannerName @ 0x0041c060 -- __cdecl; player's displayed race-win name.
// Big Game uses character locale ids 32..39, not GetBikerName's 358..365. The
// optional A.K.A. text writes at +0x20 in the adjacent name-buffer region.
// Retail reads an uninitialized stack index if Big Game has a character outside
// 1..8. That invalid state has no defined result; do not invent a fallback id.
#pragma warning(disable:4701)

// FUNCTION: ROADRASH 0x0041c060
char *GetFinishBannerName(void)
{
    int nTextId;
    char *pszName;

    if (g_dwGameMode == GAME_MODE_BIG_GAME) {
        switch (g_abLocalPlayer[PLAYER_CHARACTER]) {
        case 1: nTextId = 32; break;
        case 2: nTextId = 33; break;
        case 3: nTextId = 34; break;
        case 4: nTextId = 35; break;
        case 5: nTextId = 36; break;
        case 6: nTextId = 37; break;
        case 7: nTextId = 38; break;
        case 8: nTextId = 39; break;
        }
        pszName = g_pLocaleStrings[nTextId];
        if (g_abLocalPlayer[PLAYER_NAME]) {
            sprintf(g_szPlayerNumberName + 0x20, g_szAkaNameFormat, pszName,
                    g_pLocaleStrings[219], g_abLocalPlayer + PLAYER_NAME);
            return g_szPlayerNumberName + 0x20;
        }
    } else {
        if (g_abLocalPlayer[PLAYER_NAME]) return (char *)g_abLocalPlayer + PLAYER_NAME;
        pszName = FormatNumberedPlayerName(g_abLocalPlayer[PLAYER_CLIENT]);
    }
    return pszName;
}

// GetPlayerDisplayName @ 0x0041c140 -- __cdecl; the local player's display name.
// Modes 2/3 use the biker name with an optional A.K.A. suffix; other modes use the custom name or Player N.
// FUNCTION: ROADRASH 0x0041c140
char *GetPlayerDisplayName(void)
{
    char *pszName;

    if (g_dwGameMode == GAME_MODE_BIG_GAME || g_dwGameMode == GAME_MODE_NETWORK) {
        pszName = GetBikerName(g_abLocalPlayer[PLAYER_CHARACTER]);
        if (g_abLocalPlayer[PLAYER_NAME]) {
            sprintf(g_szPlayerCharacterAkaName, g_szAkaNameFormat, pszName, g_pLocaleStrings[219], &g_abLocalPlayer[PLAYER_NAME]);
            return g_szPlayerCharacterAkaName;
        }
        return pszName;
    }
    if (g_abLocalPlayer[PLAYER_NAME]) return (char *)&g_abLocalPlayer[PLAYER_NAME];
    return FormatNumberedPlayerName(g_abLocalPlayer[PLAYER_CLIENT]);
}

#pragma warning(default:4701)

#include "HUDSTATE.H"
#include "SAVEGAME.H"

#include "NETSESSION.H"
#include "RESULT.H"
extern BYTE g_abLocalPlayer[SAVE_STATE_BYTES], g_bDemoMode;
char *__fastcall GetBikerName(BYTE bCharacter);

extern char g_szLocalPlayerName[40];
extern char g_szRivalName[40];
extern int g_nTachoNeedleAngle;
extern int g_nSpeedReading;

// GetHudPlayerName @ 0x0041c1b0 -- __cdecl; selects the HUD's player/display-name text.
// The demo label, the custom alias, the biker's name in Big Game, or else the numbered player name.
// FUNCTION: ROADRASH 0x0041c1b0
char *GetHudPlayerName(void)
{
    if (g_bDemoMode) return g_pLocaleStrings[377];
    if (g_abLocalPlayer[PLAYER_NAME]) return (char *)g_abLocalPlayer + PLAYER_NAME;
    if (g_dwGameMode == GAME_MODE_BIG_GAME) return GetBikerName(g_abLocalPlayer[PLAYER_CHARACTER]);
    return FormatNumberedPlayerName(g_abLocalPlayer[PLAYER_CLIENT]);
}
