#ifndef KEYCOMMAND_H
#define KEYCOMMAND_H

#include <windows.h>

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

#pragma pack(push, 1)
typedef struct KeyCommand {
    void (__cdecl *pfnAction)(void); // 0x00
    BYTE *pFlag;                    // 0x04
    const char *pSequence;           // 0x08: signed byte pairs sum to a character
    int nOffset;                    // 0x0c: byte offset, advances by two
} KeyCommand;
#pragma pack(pop)
STATIC_ASSERT(sizeof(KeyCommand) == 0x10, KeyCommandSize);

extern KeyCommand g_aOfflineKeyCommands[8], g_aKeyCommands[6];
extern BYTE g_bKeyCommandsUnlocked, g_bHudDebugInfoEnabled;
void __fastcall DispatchKeyCommand(char bKey);
void __fastcall ProcessKeyCommand(char bKey, KeyCommand *pCommands);

#endif
