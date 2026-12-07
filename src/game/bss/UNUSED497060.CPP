#include <windows.h>

// Retail leaves these 48 bytes untouched: no instruction or data refers to them. Deleting this file moves
// every later global down by 48 bytes.
extern "C" {
BYTE g_abUnused497060[48];
}
