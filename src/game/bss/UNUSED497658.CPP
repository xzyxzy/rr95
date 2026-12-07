#include <windows.h>

// Retail leaves these 16 bytes untouched: no instruction or data refers to them. Deleting this file moves
// every later global down by 16 bytes.
extern "C" {
BYTE g_abUnused497658[16];
}
