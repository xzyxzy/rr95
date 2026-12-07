#include <windows.h>

// Existing unidentified four-byte allocation at 0x00497058; no recorded retail reference.
// Deleting this allocation shifts every later global. Sharing this holder gives it no screen-state meaning.
extern "C" {
BYTE g_abUnused497058[4];
}

// MENUSCREENS.C's pending screen, also initialized by ROOTWINDOW.C, in retail's order.
extern "C" {
// GLOBAL: ROADRASH 0x0049705c
int g_dwPendingNextScreen;
}
