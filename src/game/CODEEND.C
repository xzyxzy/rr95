#include <windows.h>

// GetCodeEnd @ 0x00455580 -- __cdecl; returns its own address, the end of the
// game-code interval ProcessGameFrame pages in. Link after TILEBUILD and before
// the PKWARE library, separately from the start marker and page-sampling loop.
// FUNCTION: ROADRASH 0x00455580
void *GetCodeEnd(void)
{
    return GetCodeEnd;
}
