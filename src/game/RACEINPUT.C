#include "../compat/cd_player_bridge.h"
#include "../compat/symmetric_steering_bridge.h"
#include "../compat/ps1_controls_bridge.h"
#include "../compat/taunt_bridge.h"
#include "RACEINPUT.H"

extern RaceControlAction g_aControlActions[RACE_CONTROL_COUNT];
extern BYTE g_bJoystickEnabled;
extern DWORD g_adwJoyHatAngles[4];
extern DWORD g_dwControlBindingCount;
extern int g_nJoyThrottleAxis;
extern int g_nJoySteerAxis;

// DetectJoystick @ 0x0044f7c0 -- __cdecl; binding configuration, not a device probe.
// Only the joystick selector byte in each of the eleven control pairs is tested.
// FUNCTION: ROADRASH 0x0044f7c0
void DetectJoystick(void)
{
    BYTE *pBinding = g_aControlBindings;

    do {
        if (*pBinding) {
            g_dwControlBindingCount = 19;
            g_bJoystickEnabled = 1;
            return;
        }
        pBinding += 2;
    } while (pBinding < g_aControlBindings + CONTROL_BINDING_COUNT * 2);
    g_dwControlBindingCount = 15;
    g_bJoystickEnabled = 0;
}

// PollInput @ 0x0044f800 -- __cdecl; chat suppresses keyboard, not joystick input.
// FUNCTION: ROADRASH 0x0044f800
DWORD PollInput(void)
{
    JOYINFOEX info;
    DWORD dwInput;
    int nControl;

    rr95_cd_player_poll(); if (g_szChatDraftText[0]) dwInput = 0;
    else dwInput = ReadKeyboardInput();
    if (rr95_ps1_controls_enabled()) return rr95_taunt_poll(rr95_ps1_controls_poll(dwInput)); if (g_bJoystickEnabled) {
        info.dwSize = sizeof(info);
        info.dwFlags = 0x8cb;
        if (!joyGetPosEx(0, &info)) {
            for (nControl = 0; (long)g_dwControlBindingCount > nControl; ++nControl) {
                if (ProcessJoystickInput(nControl, &info)) dwInput |= g_aControlActions[nControl].dwMask;
            }
        }
    }
    return rr95_taunt_poll(dwInput);
}

// ProcessJoystickInput @ 0x0044f880 -- __fastcall(ECX = control index, EDX = JOYINFOEX), AL boolean.
// Analog actions use a narrower deadzone than digital actions. Unknown selector
// bytes above 42 retain retail's unspecified stack value; valid bindings are 0..42.
// FUNCTION: ROADRASH 0x0044f880
char __fastcall ProcessJoystickInput(int nControl, JOYINFOEX *pInfo)
{
    BYTE bBinding = g_aControlBindings[nControl * 2];
    BYTE bDigital;
    DWORD dwValue[1], dwPos, dwLow, dwHigh;

    if (bBinding) {
        if (bBinding <= 32) {
            if (!(pInfo->dwButtons & (1UL << (bBinding - 1)))) return 0;
            ResetAxis(nControl);
            return 1;
        }
        if (bBinding <= 36) {
            if (g_adwJoyHatAngles[bBinding - 33] != pInfo->dwPOV) return 0;
            ResetAxis(nControl);
            return 1;
        }
        bDigital = g_aControlActions[nControl].bDigital;
        if (bDigital) { dwLow = 0x3fff; dwHigh = 0xbffd; }
        else { dwLow = 0x6fff; dwHigh = 0x8fff; }
        switch (bBinding) {
        case 37:
            dwValue[0] = pInfo->dwYpos;
            if (pInfo->dwYpos > dwLow) return 0;
            break;
        case 38:
            if (pInfo->dwXpos < dwHigh) return 0;
            dwValue[0] = pInfo->dwXpos - 0x7fff;
            break;
        case 39:
            if (pInfo->dwYpos < dwHigh) return 0;
            dwValue[0] = pInfo->dwYpos - 0x7fff;
            break;
        case 40:
            dwValue[0] = pInfo->dwXpos;
            if (pInfo->dwXpos > dwLow) return 0;
            break;
        case 41:
            dwPos = pInfo->dwRpos;
            if (dwPos < dwHigh) return 0;
            dwValue[0] = 0xffff - dwPos;
            break;
        case 42:
            dwPos = pInfo->dwRpos;
            if (dwPos > dwLow) return 0;
            dwValue[0] = 0x7fff - dwPos;
            break;
        }
        if (!bDigital) SetAxisValue(nControl, rr95_symmetric_steering_value(nControl, (int)dwValue[0]));
        return 1;
    }
    return 0;
}

// SetAxisValue @ 0x0044fa00 -- __fastcall(ECX = control index, EDX = signed raw value).
// Throttle multiplication wraps to a signed DWORD before division, as IMUL/IDIV do.
// FUNCTION: ROADRASH 0x0044fa00
void __fastcall SetAxisValue(int nControl, int nValue)
{
    if (nValue < 0) nValue = 0;
    switch (nControl) {
    case 0: g_nJoyThrottleAxis = (g_pPlayerRacer->nThrottleMax * nValue) / 0x7fff; break;
    case 2: case 9: g_nJoySteerAxis = nValue / 800; break;
    }
}

// ResetAxis @ 0x0044fa50 -- __fastcall(ECX = control index).
// Keyboard/button steering is asymmetric: left resets to zero, right to 0x6400.
// FUNCTION: ROADRASH 0x0044fa50
void __fastcall ResetAxis(int nControl)
{
    switch (nControl) {
    case 0: SetAxisValue(nControl, 0); break;
    case 2: SetAxisValue(nControl, 0); break;
    case 9: SetAxisValue(nControl, 0x6400); break;
    }
}

// ReadKeyboardInput @ 0x0044fa80 -- __cdecl; combines every translated held key.
// Multiple keys and multiple bindings may set the same action; neither scan stops early.
// The binding count stays cached between keys and reloads only after ResetAxis.
// Keep binding/count/action/index declarations ordered for VC4's original registers.
// FUNCTION: ROADRASH 0x0044fa80
DWORD ReadKeyboardInput(void)
{
    BYTE abKeys[256];
    DWORD dwInput = 0;
    unsigned int nKey = 0;
    BYTE *pBinding;
    int nCount;
    RaceControlAction *pAction;
    int nControl;

    if (GetKeyboardState(abKeys)) { dwInput = rr95_cd_player_keys(abKeys);
        nCount = (int)g_dwControlBindingCount;
        for (; nKey < (int)sizeof(abKeys); ++nKey) {
            if ((abKeys[nKey] & 0x80) && g_abControlByVk[nKey]) {
                nControl = 0;
                if (nControl < nCount) {
                    pAction = g_aControlActions;
                    pBinding = g_aControlBindings + 1;
                    do {
                        if (*pBinding == g_abControlByVk[nKey]) {
                            ResetAxis(nControl);
                            dwInput |= pAction->dwMask;
                            nCount = (int)g_dwControlBindingCount;
                        }
                        ++pAction;
                        pBinding += 2;
                        ++nControl;
                    } while (nControl < nCount);
                }
            }
        }
    }
    return dwInput;
}

// Control masks/digital flags and POV angles are read by this file's keyboard
// and joystick paths. DetectJoystick @ 0x0044f7c0 is the enable byte's sole writer;
// AISTATE and PLAYERINPUT also read that exported input state. The unreferenced
// trailing word retains its image value and has no assigned gameplay meaning.
// GLOBAL: ROADRASH 0x00476c00
RaceControlAction g_aControlActions[RACE_CONTROL_COUNT] = {
    { 0x0001, 0 }, { 0x0002, 1 }, { 0x0004, 0 }, { 0x0008, 1 },
    { 0x0010, 1 }, { 0x0020, 1 }, { 0x0040, 1 }, { 0x0080, 1 },
    { 0x0100, 1 }, { 0x0200, 0 }, { 0x0400, 1 }, { 0x0800, 1 },
    { 0x1000, 1 }, { 0x4000, 1 }, { 0x2000, 1 }, { 0x0800, 1 },
    { 0x1000, 1 }, { 0x4000, 1 }, { 0x2000, 1 }
};
// GLOBAL: ROADRASH 0x00476c98
BYTE g_bJoystickEnabled = 1;
// GLOBAL: ROADRASH 0x00476ca0
DWORD g_adwJoyHatAngles[4] = { 0, 9000, 18000, 27000 };
// Unreferenced image word following the four POV angles, not a fifth angle.
// GLOBAL: ROADRASH 0x00476cb0
int DAT_00476cb0 = 1;
