#ifndef RR_RESULT_H
#define RR_RESULT_H

#include "MENU.H"

#pragma pack(push, 1)
typedef struct RaceResult {
    int nPrize; // 0x00
    DWORD dwTime; // 0x04
    int nResult; // 0x08
    char bLocal; // 0x0c
    BYTE _pad0d; // 0x0d
    short nRacer; // 0x0e
    char szName[0x4c - 0x10]; // 0x10
} RaceResult;

#pragma pack(pop)

STATIC_ASSERT(sizeof(RaceResult) == 0x4c, RaceResultSize);
#include "RIDERSTATUS.H"
typedef struct RiderStatusPacket RiderStatusPacket;

enum { RESULT_ROWS = 15, RESULT_UNFINISHED = 0xffffffffUL, RESULT_TEXT = 0x8000, RESULT_LOCAL_TEXT = 0x8040 };

extern RaceResult g_aRaceResults[RESULT_ROWS];
extern MenuControl g_resultsControls[16];
extern char g_aszResultRowLines[RESULT_ROWS][64];
extern BYTE g_abLocalPlayer[32], g_bIsNetworkHost, g_bHasJoinedNetwork;
extern int g_nMaxRacerCount;
extern DWORD g_dwGameMode;
extern char **g_pLocaleStrings;

char *GetPlayerDisplayName(void);
char *__fastcall FormatFraction(const char *, int, int);
int GetNetworkClientCount(void);
void __fastcall AddRaceResult(int nRacer, const char *pszName, int nResult, int nPosition, DWORD dwTime, char bLocal);
void __fastcall RecordRaceResult(int nRacer, const char *pszName, int nResult, DWORD dwTime, char bLocal);
void __fastcall FormatRaceResultEntry(char *pszDest, int nPosition, const char *pszTime, const char *pszName);
void __fastcall FormatRaceResultLine(char *pszDest, int nPosition, const char *pszTime, const char *pszName);
void __fastcall SendRiderStatusMessage(int nRacer, const char *pszName, BYTE bResult, BYTE bPosition, DWORD dwTime);
void __fastcall RouteNetworkMessage(int nClient, DWORD dwTag, const void *pData, DWORD dwSize);

#endif
