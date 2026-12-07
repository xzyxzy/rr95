#include <windows.h>

// SelfReference @ 0x00401000 -- __cdecl; beginning of the paged-in code interval.
// This marker must precede the game objects, not the other two paging helpers.
// FUNCTION: ROADRASH 0x00401000
void *SelfReference(void)
{
    return SelfReference;
}
