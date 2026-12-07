#ifndef RACEINPUT_H
#define RACEINPUT_H

#include "INPUT.H"
#include "RACEWIRE.H"

enum { RACE_CONTROL_COUNT = 19 };
#pragma pack(push, 1)
typedef struct RaceControlAction {
    DWORD dwMask; // 0x00
    BYTE bDigital; // 0x04
    BYTE _pad05[8 - 5]; // 0x05..0x07
} RaceControlAction;
#pragma pack(pop)
STATIC_ASSERT(sizeof(RaceControlAction) == 8, RaceControlActionSize);

extern RaceControlAction g_aControlActions[RACE_CONTROL_COUNT];
extern DWORD g_adwJoyHatAngles[4];
extern DWORD g_dwControlBindingCount;
extern BYTE g_abControlByVk[256], g_bJoystickEnabled;
extern int g_nJoyThrottleAxis, g_nJoySteerAxis;
extern char g_szChatDraftText[60];
void DetectJoystick(void);
DWORD PollInput(void);
char __fastcall ProcessJoystickInput(int nControl, JOYINFOEX *pInfo);
void __fastcall SetAxisValue(int nControl, int nValue);
void __fastcall ResetAxis(int nControl);
DWORD ReadKeyboardInput(void);

#endif
