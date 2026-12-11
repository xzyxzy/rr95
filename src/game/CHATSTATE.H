#ifndef CHATSTATE_H
#define CHATSTATE_H

#include <windows.h>

#ifndef STATIC_ASSERT
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STATIC_ASSERT(cond, name) _Static_assert(cond, #name)
#else
#define STATIC_ASSERT(cond, name) typedef char name[(cond) ? 1 : -1]
#endif
#endif

#define CHAT_MESSAGE_COUNT 8
#define CHAT_MESSAGE_BYTES 60

#if defined(_WIN64)
#pragma pack(push, 8)
#else
#pragma pack(push, 1)
#endif
typedef struct ChatRegistryState {
    BYTE abChatMessages[CHAT_MESSAGE_COUNT][CHAT_MESSAGE_BYTES]; // 0x000
    DWORD (__fastcall *pfnCallback)(DWORD *); // 0x1e0
} ChatRegistryState;
#pragma pack(pop)
#if defined(_WIN64)
STATIC_ASSERT(sizeof(ChatRegistryState) == 0x1e8 && offsetof(ChatRegistryState, pfnCallback) == 0x1e0, ChatRegistryStateSize);
#else
STATIC_ASSERT(sizeof(ChatRegistryState) == 0x1e4, ChatRegistryStateSize);
#endif

extern ChatRegistryState g_QuickChatRegistryState;

#endif
