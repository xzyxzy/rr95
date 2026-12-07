#include <windows.h>

// Retail leaves these 4 bytes untouched: no instruction or data refers to them. LINK drops a communal
// that nothing references, so the Makefile keeps this one with -INCLUDE:. Deleting this file and that
// flag moves every later global down.
BYTE g_abUnused4c802c[4];
