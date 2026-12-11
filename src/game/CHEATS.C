#include "../compat/achievements_bridge.h"
// Cheat action callbacks, pack-rider name selection and key-command dispatch.
#include "RACEWIRE.H"

extern DWORD g_adwCheatNitroParams[6];
void __fastcall PublishNitroParamsToGlobals(DWORD *);

// ApplyCheatNitroParams @ 0x00402cf0 -- __cdecl; a tail-call thunk with ECX = the six cheat nitro words.
// Reached only through g_aOfflineKeyCommands.
// FUNCTION: ROADRASH 0x00402cf0
void ApplyCheatNitroParams(void)
{
    PublishNitroParamsToGlobals(g_adwCheatNitroParams);
}

// GivePlayerChain @ 0x00402d00 -- __cdecl; table callback installs weapon slot two.
// Reload the player/rider pointer between stores, as the image does.
// FUNCTION: ROADRASH 0x00402d00
void GivePlayerChain(void)
{
    g_pPlayerRacer->pRider->nAttack = 2;
    g_pPlayerRacer->pRider->nWeapon =
        g_pPlayerRacer->pRider->nAttack;
}

// GivePlayerClub @ 0x00402d30 -- __cdecl; table callback installs weapon slot one.
// FUNCTION: ROADRASH 0x00402d30
void GivePlayerClub(void)
{
    g_pPlayerRacer->pRider->nAttack = 1;
    g_pPlayerRacer->pRider->nWeapon =
        g_pPlayerRacer->pRider->nAttack;
}

#include "PHONEBOOK.H"

#define PACK_RIDER_COUNT 6

// Retail's pooled gang-name strings precede this initialized-data block.
// The nitro parameters at 0x004635a0 directly precede the name-table indices.
// GLOBAL: ROADRASH 0x004635a0
DWORD g_adwCheatNitroParams[6] = {256, 384, 240, 10, 120, 15};

// First name-table index of each course's six pack riders.
// GLOBAL: ROADRASH 0x004635b8
int g_anCoursePackNameBase[6] = {320, 326, 332, 338, 344, 0};
// GLOBAL: ROADRASH 0x004635d0
char *g_apszHonestPhilGangNames[PACK_RIDER_COUNT] = {
    "Honest Phil", "Tamil Vistini", "Magenta", "Kinsel Andara", "Ryder Zanta Storm", "Vida"
};
// GLOBAL: ROADRASH 0x004635e8
char *g_apszVeldaarGangNames[PACK_RIDER_COUNT] = {"Veldaar", "Nu\xfcgi", "Loki", "Lars", "Knrph", "J\xf6rgi"};
extern BYTE g_bVeldaarGangRiderNamesPending;
extern BYTE g_bCoursePackNamesPending;
extern BYTE g_bHonestPhilGangRiderNamesPending;

#include "RACESELECT.H"
extern int g_anRacerNameLocaleIds[RACER_SLOT_COUNT]; // shared table in RACERS.C

// InstallPackRiderNames @ 0x00402d60 -- __cdecl; fills racer-name slots 10..15 from the requested set.
// FUNCTION: ROADRASH 0x00402d60
void InstallPackRiderNames(void)
{
    char **ppNames;
    int i;

    if (g_bCoursePackNamesPending) {
        for (i = 0; i < PACK_RIDER_COUNT; i++) g_anRacerNameLocaleIds[i + 10] = g_anCoursePackNameBase[(signed char)g_bCurrentCourseIndex] + i;
        g_bCoursePackNamesPending = 0;
        return;
    }
    if (g_bHonestPhilGangRiderNamesPending) {
        g_bHonestPhilGangRiderNamesPending = 0;
        ppNames = g_apszHonestPhilGangNames;
    } else if (g_bVeldaarGangRiderNamesPending) {
        g_bVeldaarGangRiderNamesPending = 0;
        ppNames = g_apszVeldaarGangNames;
    }
    for (i = 0; i < PACK_RIDER_COUNT; i++) {
        g_anRacerNameLocaleIds[10 + i] = i + 160;
        g_pLocaleStrings[160 + i] = *ppNames++;
    }
}

// SelectPackRiderNameSet @ 0x00402e10 -- __fastcall(ECX = roll); 42 and 69 pick the two gangs.
// FUNCTION: ROADRASH 0x00402e10
void __fastcall SelectPackRiderNameSet(int nRoll)
{
    switch (nRoll) {
    case 42:
        g_bHonestPhilGangRiderNamesPending = 1;
        break;
    case 69:
        g_bVeldaarGangRiderNamesPending = 1;
        break;
    default:
        g_bCoursePackNamesPending = 1;
        break;
    }
    InstallPackRiderNames();
}

#include "KEYCOMMAND.H"
#include "ACTORNET.H"

extern BYTE g_bDemoMode;
void UnlockKeyCommands(void);
void LockKeyCommands(void);

// Native data owners preserve retail's intervening pack-name strings/tables.
extern char g_szKeyCommandSequences[0xc0];
// The null sequence in entry one terminates offline dispatch until the unlock action.
// GLOBAL: ROADRASH 0x00463600
KeyCommand g_aOfflineKeyCommands[8] = {
    {UnlockKeyCommands, 0, g_szKeyCommandSequences + 0xb4, 0},
    {LockKeyCommands, 0, 0, 0},
    {DespawnCopRacer, 0, g_szKeyCommandSequences + 0x98, 0},
    {DespawnCopRacer, 0, g_szKeyCommandSequences + 0x88, 0},
    {ApplyCheatNitroParams, 0, g_szKeyCommandSequences + 0x78, 0},
    {GivePlayerChain, 0, g_szKeyCommandSequences + 0x68, 0},
    {GivePlayerClub, 0, g_szKeyCommandSequences + 0x54, 0},
    {0, 0, 0, 0}
};
// GLOBAL: ROADRASH 0x00463680
KeyCommand g_aKeyCommands[6] = {
    {0, &g_bHudDebugInfoEnabled, g_szKeyCommandSequences + 0x48, 0},
    {0, &g_bDemoMode, g_szKeyCommandSequences + 0x30, 0},
    {InstallPackRiderNames, &g_bVeldaarGangRiderNamesPending, g_szKeyCommandSequences + 0x24, 0},
    {InstallPackRiderNames, &g_bHonestPhilGangRiderNamesPending, g_szKeyCommandSequences + 0x14, 0},
    {InstallPackRiderNames, &g_bCoursePackNamesPending, g_szKeyCommandSequences, 0},
    {0, 0, 0, 0}
};
// GLOBAL: ROADRASH 0x004636e0
char g_szRelockKeySequence[12] = {87,25,87,21,41,76,37,66,49,55,0,0};

// The three earlier offline actions are defined above, before the two pack-rider
// name functions. Dispatch resumes here at 0x00402e40.

// UnlockKeyCommands @ 0x00402e40 -- __cdecl; makes the rest of the offline command table reachable.
// FUNCTION: ROADRASH 0x00402e40
void UnlockKeyCommands(void)
{
    g_aOfflineKeyCommands[1].pSequence = g_szRelockKeySequence;
    g_aOfflineKeyCommands[1].nOffset = 0;
    g_bKeyCommandsUnlocked = 1; rr_ach_race_cheated();
}

// LockKeyCommands @ 0x00402e60 -- __cdecl; restores the early sequence terminator.
// FUNCTION: ROADRASH 0x00402e60
void LockKeyCommands(void)
{
    g_aOfflineKeyCommands[1].pSequence = 0;
    g_aOfflineKeyCommands[1].nOffset = 0;
    g_bKeyCommandsUnlocked = 0;
}

// DispatchKeyCommand @ 0x00402e80 -- __fastcall(CL = signed input character).
// Space is ignored; the period CRT's isupper macro retains its multibyte-locale branch.
// FUNCTION: ROADRASH 0x00402e80
void __fastcall DispatchKeyCommand(char bKey)
{
    if (bKey != ' ') {
        if (isupper(bKey)) bKey += ' ';
        ProcessKeyCommand(bKey, g_aKeyCommands);
        if (!(g_bHasJoinedNetwork | g_bIsNetworkHost)) ProcessKeyCommand(bKey, g_aOfflineKeyCommands);
    }
}

// ProcessKeyCommand @ 0x00402ef0 -- __fastcall(CL = signed character, EDX = command table).
// A mismatch resets without retrying the first pair. Completion toggles before the callback.
// FUNCTION: ROADRASH 0x00402ef0
void __fastcall ProcessKeyCommand(char bKey, KeyCommand *pCommands)
{
    KeyCommand *pCommand;
    const char *pPair;

    for (pCommand = pCommands; pCommand->pSequence; ++pCommand) {
        pPair = pCommand->pSequence + pCommand->nOffset;
        if (pPair[1] + pPair[0] == bKey) {
            pCommand->nOffset += 2;
            if (!pCommand->pSequence[pCommand->nOffset]) {
                if (pCommand->pFlag) *pCommand->pFlag = !*pCommand->pFlag;
                if (pCommand->pfnAction) pCommand->pfnAction();
                pCommand->nOffset = 0;
            }
        } else {
            pCommand->nOffset = 0;
        }
    }
}
