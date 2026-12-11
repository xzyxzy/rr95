#ifndef MENU_H
#define MENU_H

#include <windows.h>

#if defined(_WIN64)
#include <stddef.h>
#endif
#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

enum {
    GAME_MODE_THRASH = 1,
    GAME_MODE_BIG_GAME = 2,
    GAME_MODE_NETWORK = 3,
    CONTROL_NO_FOCUS = 0x40000,
    DIALOG_WINDOW_COUNT = 26,
    RESTROOM_CONTROL_COUNT = 13
};

// The player record, g_abLocalPlayer: 32 bytes the save file stores and each session roster slot
// copies, kept as bytes. These are its slots. The level counts from 0 to LAST_LEVEL, the course from 1
// to COURSE_COUNT, and bit n - 1 of PLAYER_COURSES_WON is set once course n is won at this level.
// RECORDS.H repeats these: one header for both moves ResolveCollision, among many others.
#define PLAYER_CLIENT 0
#define PLAYER_CHARACTER 1
#define PLAYER_LEVEL 2
#define PLAYER_COURSES_WON 3
#define PLAYER_BIKE 4
#define PLAYER_COURSE 5
#define PLAYER_FINISH_PLACE 6
#define PLAYER_CASH 8
#define PLAYER_NAME 12
#define LEVEL_COUNT 5
#define LAST_LEVEL (LEVEL_COUNT - 1)
#define COURSE_COUNT 5
#define ALL_COURSES_WON ((1 << COURSE_COUNT) - 1)

#if defined(_WIN64)
#pragma pack(push, 8)
#else
#pragma pack(push, 1)
#endif
typedef struct MenuControl {
    HWND hWnd; // 0x00
    int nNextScreen; // 0x04
    DWORD dwCtrlId; // 0x08
    int nX; // 0x0c
    int nY; // 0x10
    int nW; // 0x14
    int nH; // 0x18
    BYTE abNav[8]; // 0x1c
    DWORD dwFlags; // 0x24
    BYTE bEnabled; // 0x28
    BYTE _pad029[0x2c - 0x29]; // 0x29
    void *pCallback; // 0x2c
    DWORD dwHelpId; // 0x30
    DWORD dwDrawFlags; // 0x34
} MenuControl;
#pragma pack(pop)

#if defined(_WIN64)
STATIC_ASSERT(sizeof(MenuControl) == 0x40 && offsetof(MenuControl, dwFlags) == 0x28 && offsetof(MenuControl, pCallback) == 0x30, MenuControlSize);
#else
STATIC_ASSERT(sizeof(MenuControl) == 0x38, MenuControlSize);
#endif

#endif
