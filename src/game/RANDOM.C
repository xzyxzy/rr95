#include <windows.h>
#include <stdlib.h>
#include "MENU.H"

extern DWORD g_dwGameMode;
extern int g_dwFixedRandomSeed;

// SeededRandomStub @ 0x00441730 -- __fastcall(ECX = seed); a random draw that always returns zero.
// FUNCTION: ROADRASH 0x00441730
int __fastcall SeededRandomStub(int *pSeed)
{
    return 0;
}

// SetRandomSeed @ 0x00441740 -- __fastcall(ECX = synchronized value); does not reseed LIBCMT rand.
// FUNCTION: ROADRASH 0x00441740
void __fastcall SetRandomSeed(unsigned int nSeed)
{
    g_dwFixedRandomSeed = nSeed;
}

// GetRandomInt @ 0x00441750 -- __cdecl; mode 3 returns the synchronized value.
// FUNCTION: ROADRASH 0x00441750
int GetRandomInt(void)
{
    if (g_dwGameMode == GAME_MODE_NETWORK) {
        return g_dwFixedRandomSeed;
    }
    return rand();
}
