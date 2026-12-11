#include "../compat/gamepad_glyphs_bridge.h"
#include "../compat/display_menu_bridge.h"
#include "../compat/vibration_bridge.h"
#include "INPUT.H"
#include <stdio.h>
#include <string.h>
#include <process.h>

extern char g_szControlRegistryValue[9];
extern HWND g_dwMainWindow;
extern BYTE g_abControlByVk[256];
extern char g_szHotkeyPrefix[2];

// The initialized label image follows the handlers; retain this declaration order.
extern char g_szIntFormat[3];
extern char g_szArrowDown[2];
extern char g_szArrowUp[2];
extern char g_szArrowRight[2];
extern char g_szArrowLeft[2];
extern char g_szSpace[2];
extern char g_szBindingSeparator[3];
extern MenuControl *g_pRebindingItem;
extern JOYCAPS g_JoystickCaps;
extern BYTE g_bBindingAnyButtonPressed, g_bSkipJoystickButtonsUp;

// BeginControlRebind @ 0x0040e580 -- __fastcall(ECX = action row); focus its binding row thirteen records later.
// FUNCTION: ROADRASH 0x0040e580
int __fastcall BeginControlRebind(MenuControl *pControl)
{
    if (rr95_gamepad_glyphs_begin(pControl)) return 0; MenuControl *pRow = rr95_display_input_controls(); rr95_vibration_rebind(true);

    while (pRow < rr95_display_input_controls() + 12) {
        pRow->bEnabled = 0;
        ++pRow;
    }
    g_pRebindingItem = pControl + 13;
    g_pRebindingItem->bEnabled = 1;
    RefreshDialogFocus(g_pRebindingItem->hWnd);
    return 0;
}

// LoadControlSettings @ 0x0040e5c0 -- __fastcall(ECX = registry key).
// FUNCTION: ROADRASH 0x0040e5c0
LONG __fastcall LoadControlSettings(HKEY hKey)
{
    DWORD nBytes = 22;
    return RegQueryValueEx(hKey, g_szControlRegistryValue, 0, 0, g_aControlBindings, &nBytes);
}

#include <stdlib.h>

#include "KEYMAP.H"

// DetectKeyboardLayout @ 0x0040e5f0 -- __cdecl; copies 256 image bytes.
// Only the primary language chooses the table; strtol @ 0x004562e0 deliberately saturates signed overflow.
// FUNCTION: ROADRASH 0x0040e5f0
void DetectKeyboardLayout(void)
{
    char szLayout[12];
    BYTE *pMap;
    GetKeyboardLayoutName(szLayout);
    switch (strtol(szLayout, 0, 16) & 0x3ff) {
    default: pMap = g_aKeymapEnglish; break;
    case LANG_GERMAN: pMap = g_aKeymapGerman; break;
    case LANG_SPANISH: pMap = g_aKeymapSpanish; break;
    case LANG_FINNISH: pMap = g_aKeymapFinnish; break;
    case LANG_FRENCH: pMap = g_aKeymapFrench; break;
    case LANG_ITALIAN: pMap = g_aKeymapItalian; break;
    }
    memcpy(g_abControlByVk, pMap, sizeof(g_abControlByVk));
}

// RebindControls @ 0x0040e690 -- __fastcall(ECX = selected binding control).
// A switch, not an if on the range, is what puts the single capture first as retail does.
// FUNCTION: ROADRASH 0x0040e690
void __fastcall RebindControls(MenuControl *pControl)
{
    int nBinding = pControl->dwCtrlId - CONTROL_BINDING_FIRST;
    ControlBinding *pBinding = (ControlBinding *)g_aControlBindings + nBinding;

    switch (nBinding) {
    case 2:
    case 3:
        WaitForControlInput(pBinding);
        EnableControlRebind();
        SaveControlSettings();
        break;
    default:
        CaptureControlInput(pBinding);
        EnableControlRebind();
        SaveControlSettings();
        break;
    }
}

// EnableControlRebind @ 0x0040e6d0 -- __cdecl; the paired action row is 13 records before its binding row.
// FUNCTION: ROADRASH 0x0040e6d0
void EnableControlRebind(void)
{
    MenuControl *pControl = rr95_display_input_controls(); rr95_vibration_rebind(false);

    while (pControl < rr95_display_input_controls() + 12) {
        pControl->bEnabled = 1;
        ++pControl;
    }
    g_pRebindingItem->bEnabled = 0;
    RefreshDialogFocus(g_pRebindingItem[-13].hWnd);
}

// SaveControlSettings @ 0x0040e710 -- __cdecl; persist the eleven two-byte bindings.
// FUNCTION: ROADRASH 0x0040e710
void SaveControlSettings(void)
{
    HKEY hKey;

    if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &hKey)) {
        RegSetValueEx(hKey, g_szControlRegistryValue, 0, REG_BINARY, g_aControlBindings, CONTROL_BINDING_COUNT * sizeof(ControlBinding));
        RegCloseKey(hKey);
    }
}

// CaptureControlInput @ 0x0040e760 -- __fastcall(ECX = binding); keyboard wins over joystick input.
// FUNCTION: ROADRASH 0x0040e760
void __fastcall CaptureControlInput(ControlBinding *pBinding)
{
    int nInput = 0;

    ResetInputState();
    do {
        nInput = ScanKeyboardInput();
        if (nInput) {
            if (nInput == CONTROL_ESCAPE) return;
            pBinding->bKey = (BYTE)nInput;
            pBinding->bJoystick = 0;
        } else {
            nInput = PollJoystickAxis();
            if (!nInput) continue;
            pBinding->bJoystick = (BYTE)nInput;
            pBinding->bKey = 0;
        }
    } while (!nInput);
    ClearControlBinding(pBinding);
    FormatControlBindingLabel(pBinding);
}

// FormatControlBindingLabel @ 0x0040e7b0 -- __fastcall(ECX = binding); slots 9/10 append to labels 2/3.
// Retail's layout puts the branch with the larger body first in each half (a non-zero input,
// an axis code of 0x29 or above), and only Backspace breaks to the shared tail in the key switch.
// FUNCTION: ROADRASH 0x0040e7b0
void __fastcall FormatControlBindingLabel(ControlBinding *pBinding)
{
    int nBinding = ((BYTE *)pBinding - g_aControlBindings) >> 1;
    char *pszLabel;
    char *pszName;
    BYTE bCode;

    if (nBinding < CONTROL_LABEL_COUNT) {
        memcpy(g_aszControlLabels[nBinding], g_szHotkeyPrefix, sizeof(g_szHotkeyPrefix));
        pszLabel = g_aszControlLabels[nBinding];
    } else {
        if ((pBinding->bKey | pBinding->bJoystick) == 0) return;
        pszLabel = g_aszControlLabels[nBinding - 7];
        strcat(pszLabel, g_szBindingSeparator);
    }
    if (pBinding->bKey) {
        if (nBinding < CONTROL_LABEL_COUNT) {
            strcat(pszLabel, g_pLocaleStrings[280]);
            strcat(pszLabel, g_szSpace);
        }
        bCode = pBinding->bKey;
        switch (bCode) {
        case 8:
            pszName = g_pLocaleStrings[111];
            break;
        case 9:
            strcat(pszLabel, g_pLocaleStrings[26]);
            strcat(pszLabel, g_szSpace);
            return;
        default: {
            char szKey[2];
            szKey[0] = bCode;
            szKey[1] = 0;
            strcat(pszLabel, szKey);
            strcat(pszLabel, g_szSpace);
            return;
        }
        case 0x0d:
            strcat(pszLabel, g_pLocaleStrings[271]);
            strcat(pszLabel, g_szSpace);
            return;
        case 0x20:
            strcat(pszLabel, g_pLocaleStrings[127]);
            strcat(pszLabel, g_szSpace);
            return;
        case 0x80:
            strcat(pszLabel, g_pLocaleStrings[240]);
            strcat(pszLabel, g_szSpace);
            return;
        case 0x81:
            strcat(pszLabel, g_pLocaleStrings[265]);
            strcat(pszLabel, g_szSpace);
            return;
        case 0x82:
            strcat(pszLabel, g_pLocaleStrings[266]);
            strcat(pszLabel, g_szSpace);
            return;
        case 0x83:
            strcat(pszLabel, g_pLocaleStrings[268]);
            strcat(pszLabel, g_szSpace);
            return;
        case 0x84:
            strcat(pszLabel, g_pLocaleStrings[267]);
            strcat(pszLabel, g_szSpace);
            return;
        case 0x85:
            strcat(pszLabel, g_pLocaleStrings[269]);
            strcat(pszLabel, g_szSpace);
            return;
        case 0x86:
            strcat(pszLabel, g_pLocaleStrings[270]);
            strcat(pszLabel, g_szSpace);
            return;
        case 0x90:
            strcat(pszLabel, g_pLocaleStrings[286]);
            strcat(pszLabel, g_szSpace);
            return;
        case 0x91:
            strcat(pszLabel, g_pLocaleStrings[287]);
            strcat(pszLabel, g_szSpace);
            return;
        case 0x92:
            strcat(pszLabel, g_pLocaleStrings[285]);
            strcat(pszLabel, g_szSpace);
            return;
        case 0x93:
            strcat(pszLabel, g_szArrowLeft);
            strcat(pszLabel, g_szSpace);
            return;
        case 0x94:
            strcat(pszLabel, g_szArrowUp);
            strcat(pszLabel, g_szSpace);
            return;
        case 0x95:
            strcat(pszLabel, g_szArrowRight);
            strcat(pszLabel, g_szSpace);
            return;
        case 0x96:
            strcat(pszLabel, g_szArrowDown);
            strcat(pszLabel, g_szSpace);
            return;
        }
        strcat(pszLabel, pszName);
        strcat(pszLabel, g_szSpace);
        return;
    }
    bCode = pBinding->bJoystick;
    if (bCode >= 0x29) {
        switch (bCode) {
        case 0x29:
            pszName = g_pLocaleStrings[292];
            break;
        case 0x2a:
            pszName = g_pLocaleStrings[293];
            break;
        default:
            goto axis;
        }
        strcat(pszLabel, pszName);
        strcat(pszLabel, g_szSpace);
axis:
        strcat(pszLabel, g_pLocaleStrings[282]);
        strcat(pszLabel, g_szSpace);
        return;
    }
    if (bCode) {
        if (nBinding < CONTROL_LABEL_COUNT) {
            strcat(pszLabel, g_pLocaleStrings[281]);
            strcat(pszLabel, g_szSpace);
        }
        bCode = pBinding->bJoystick;
        if (bCode >= 0x21) {
            if (bCode < 0x25) {
                strcat(pszLabel, g_pLocaleStrings[283]);
                strcat(pszLabel, g_szSpace);
            }
            switch (pBinding->bJoystick) {
            case 0x21:
            case 0x25:
                strcat(pszLabel, g_szArrowUp);
                strcat(pszLabel, g_szSpace);
                return;
            case 0x22:
            case 0x26:
                strcat(pszLabel, g_szArrowRight);
                strcat(pszLabel, g_szSpace);
                return;
            case 0x23:
            case 0x27:
                strcat(pszLabel, g_szArrowDown);
                strcat(pszLabel, g_szSpace);
                return;
            case 0x24:
            case 0x28:
                strcat(pszLabel, g_szArrowLeft);
                strcat(pszLabel, g_szSpace);
                return;
            }
        } else {
            char szNumber[4];
            sprintf(szNumber, g_szIntFormat, bCode);
            strcat(pszLabel, g_pLocaleStrings[284]);
            strcat(pszLabel, g_szSpace);
            strcat(pszLabel, szNumber);
            strcat(pszLabel, g_szSpace);
        }
    } else {
        strcat(pszLabel, g_pLocaleStrings[384]);
        strcat(pszLabel, g_szSpace);
    }
}

// PollJoystickAxis @ 0x0040f6d0 -- __cdecl; buttons are polled separately even after a failed axis read.
// FUNCTION: ROADRASH 0x0040f6d0
int PollJoystickAxis(void)
{
    JOYINFOEX info;

    if (g_abJoystickPresent[0]) {
        info.dwSize = sizeof(info);
        info.dwFlags = JOY_RETURNX | JOY_RETURNY | JOY_RETURNZ | JOY_RETURNR | JOY_USEDEADZONE;
        if (!joyGetPosEx(0, &info)) {
            if (info.dwXpos < 15000) return 0x28;
            if (info.dwXpos > 45000) return 0x26;
            if (info.dwYpos < 15000) return 0x25;
            if (info.dwYpos > 45000) return 0x27;
            if (g_JoystickCaps.wCaps & JOYCAPS_HASR) {
                if (info.dwRpos < 15000) return 0x2a;
                if (info.dwRpos > 45000) return 0x29;
            }
        }
        return PollJoystickButtons();
    }
    return 0;
}

// PollJoystickButtons @ 0x0040f7a0 -- __cdecl; POV precedes buttons, and only single-button masks map to a binding.
// FUNCTION: ROADRASH 0x0040f7a0
int PollJoystickButtons(void)
{
    JOYINFOEX info;

    if (g_abJoystickPresent[0]) {
        info.dwSize = sizeof(info);
        info.dwFlags = JOY_RETURNPOV | JOY_RETURNBUTTONS;
        if (!joyGetPosEx(0, &info)) {
            if (g_JoystickCaps.wCaps & JOYCAPS_HASPOV) {
                switch (info.dwPOV) {
                case 0: return 0x21;
                case 9000: return 0x22;
                case 18000: return 0x23;
                case 27000: return 0x24;
                }
            }
            if (info.dwButtons) g_bSkipJoystickButtonsUp = 1;
            switch (info.dwButtons) {
            case 0x00000001: return 1;
            case 0x00000002: return 2;
            case 0x00000004: return 3;
            case 0x00000008: return 4;
            case 0x00000010: return 5;
            case 0x00000020: return 6;
            case 0x00000040: return 7;
            case 0x00000080: return 8;
            case 0x00000100: return 9;
            case 0x00000200: return 10;
            case 0x00000400: return 11;
            case 0x00000800: return 12;
            case 0x00001000: return 13;
            case 0x00002000: return 14;
            case 0x00004000: return 15;
            case 0x00008000: return 16;
            case 0x00010000: return 17;
            case 0x00020000: return 18;
            case 0x00040000: return 19;
            case 0x00080000: return 20;
            case 0x00100000: return 21;
            case 0x00200000: return 22;
            case 0x00400000: return 23;
            case 0x00800000: return 24;
            case 0x01000000: return 25;
            case 0x02000000: return 26;
            case 0x04000000: return 27;
            case 0x08000000: return 28;
            case 0x10000000: return 29;
            case 0x20000000: return 30;
            case 0x40000000: return 31;
            case 0x80000000: return 32;
            }
        }
    }
    return 0;
}

// ScanKeyboardInput @ 0x0040fb50 -- __cdecl; returns a zero-extended control byte in EAX, not only AL.
// FUNCTION: ROADRASH 0x0040fb50
int ScanKeyboardInput(void)
{
    MSG msg;
    BYTE abKeys[256];
    unsigned int nKey;

    while (PeekMessage(&msg, g_dwMainWindow, WM_KEYDOWN, WM_SYSKEYUP, PM_REMOVE)) {}
    memset(abKeys, 0, sizeof(abKeys));
    if (GetKeyboardState(abKeys)) {
        for (nKey = 0; nKey < (int)sizeof(abKeys); ++nKey) {
            if (abKeys[nKey] & 0x80) {
                g_bBindingAnyButtonPressed = 1;
                if (g_abControlByVk[nKey]) return g_abControlByVk[nKey];
            }
        }
    }
    return 0;
}

// ClearControlBinding @ 0x0040fbf0 -- __fastcall(ECX = binding); preserve the retail pointer jumps for paired slots.
// FUNCTION: ROADRASH 0x0040fbf0
void __fastcall ClearControlBinding(ControlBinding *pBinding)
{
    int nBinding;
    ControlBinding *pPrimary;
    ControlBinding *pOpposite;
    ControlBinding *pOther;

    pOther = (ControlBinding *)g_aControlBindings;
    nBinding = 0;
    do {
        if (pOther != pBinding && pBinding->bKey == pOther->bKey && pOther->bJoystick == pBinding->bJoystick) {
            if (nBinding == 9 || nBinding == 10) {
                pPrimary = pOther - 7;
                pOther->bKey = 0;
                pOther->bJoystick = 0;
                pOther = pPrimary;
            }
            pOther->bKey = 0;
            pOther->bJoystick = 0;
            FormatControlBindingLabel(pOther);
            if (nBinding == 2 || nBinding == 3) {
                pOpposite = pOther + 7;
                pOpposite->bKey = 0;
                pOpposite->bJoystick = 0;
                pOther = pOpposite;
            }
        }
        ++pOther;
        ++nBinding;
    } while (nBinding < CONTROL_BINDING_COUNT);
}

// ResetInputState @ 0x0040fc60 -- __cdecl; the retail body is a single RET.
// FUNCTION: ROADRASH 0x0040fc60
void ResetInputState(void)
{
}

// WaitForControlInput @ 0x0040fc70 -- __fastcall(ECX = binding); opposite input is stored seven slots later.
// FUNCTION: ROADRASH 0x0040fc70
void __fastcall WaitForControlInput(ControlBinding *pBinding)
{
    ControlBinding opposite;
    ControlBinding first;
    char bKeyboard;
    int nInput;
    ControlBinding *pOpposite;

    opposite.bJoystick = 0;
    opposite.bKey = 0;
    first.bJoystick = 0;
    first.bKey = 0;
    ResetInputState();
    do {
        nInput = ScanKeyboardInput();
        if (nInput) {
            if (nInput == CONTROL_ESCAPE) return;
            bKeyboard = 1;
            first.bKey = (BYTE)nInput;
        } else {
            nInput = PollJoystickAxis();
            if (!nInput) continue;
            bKeyboard = 0;
            first.bJoystick = (BYTE)nInput;
        }
    } while (!nInput);

    if (first.bKey == 0x93) {
        opposite.bKey = 0x95;
    } else if (first.bJoystick == 0x24) {
        opposite.bJoystick = 0x22;
    } else if (first.bJoystick == 0x28) {
        opposite.bJoystick = 0x26;
    } else if (first.bJoystick == 0x29) {
        opposite.bJoystick = 0x2a;
    } else {
        ResetInputState();
        do {
            if (bKeyboard) {
                nInput = ScanKeyboardInput();
                if (nInput == CONTROL_ESCAPE) return;
                if (!nInput) continue;
                if (first.bKey != nInput) opposite.bKey = (BYTE)nInput;
                else nInput = 0;
            } else {
                if (ScanKeyboardInput() == CONTROL_ESCAPE) return;
                nInput = PollJoystickAxis();
                if (!nInput) continue;
                if (first.bJoystick != nInput) opposite.bJoystick = (BYTE)nInput;
                else nInput = 0;
            }
        } while (!nInput);
    }

    pOpposite = pBinding + 7;
    *pBinding = first;
    *pOpposite = opposite;
    ClearControlBinding(pBinding);
    ClearControlBinding(pOpposite);
    FormatControlBindingLabel(pBinding);
    FormatControlBindingLabel(pOpposite);
}

// MENU_SCREEN_RESTROOM is MENUINPUT.H's; including that header moves ClearControlBinding.
enum { CONTROL_DEFAULT_KEYBOARD = 382, CONTROL_DEFAULT_JOYSTICK = 383, MENU_SCREEN_RESTROOM = 16 };

// The nine labels' place in g_pLocaleStrings, and that table's stride.
#define CONTROL_LABEL_FIRST_STRING 160
#define LOCALE_STRING_BYTES 4

// Keep these declarations here, not above KEYMAP.H: moving the keyboard
// declaration earlier reverses two loads in ClearControlBinding. The presets
// are defined below without changing this compiler-visible declaration context.
extern BYTE g_aKeyboardDefaultBindings[CONTROL_BINDING_COUNT * sizeof(ControlBinding)];
extern BYTE g_aJoystickDefaultBindings[CONTROL_BINDING_COUNT * sizeof(ControlBinding)];

// InitControlConfigDialog @ 0x0040fd90 -- __fastcall(ECX = the restroom's Controls row, a MenuControl).
// Formats all eleven bindings, points g_pLocaleStrings[160..168] at the nine labels, returns the row's nNextScreen.
// FUNCTION: ROADRASH 0x0040fd90
int __fastcall InitControlConfigDialog(MenuControl *pControl)
{
    int nOffset;
    ControlBinding *pBinding = (ControlBinding *)g_aControlBindings;
    char *pszLabel;

    joyGetDevCaps(0, &g_JoystickCaps, sizeof(g_JoystickCaps));
    pszLabel = g_aszControlLabels[0];
    nOffset = 0;
    do {
        FormatControlBindingLabel(pBinding);
        if (nOffset < CONTROL_LABEL_COUNT * LOCALE_STRING_BYTES) *(char **)((BYTE *)(g_pLocaleStrings + CONTROL_LABEL_FIRST_STRING) + nOffset) = pszLabel;
        ++pBinding;
        pszLabel += sizeof(g_aszControlLabels[0]);
        nOffset += LOCALE_STRING_BYTES;
    } while (nOffset < CONTROL_BINDING_COUNT * LOCALE_STRING_BYTES);
    return pControl->nNextScreen;
}

// ApplyControlDefaults @ 0x0040fdf0 -- __fastcall(ECX = preset row); unknown ids refresh and save without copying a preset.
// FUNCTION: ROADRASH 0x0040fdf0
int __fastcall ApplyControlDefaults(MenuControl *pControl)
{
    if (rr95_gamepad_glyphs_defaults(pControl)) return 0; ControlBinding *pBinding = (ControlBinding *)g_aControlBindings;
    int nRemaining;

    switch (pControl->dwCtrlId) {
    case CONTROL_DEFAULT_KEYBOARD:
        memcpy(g_aControlBindings, g_aKeyboardDefaultBindings, sizeof(g_aKeyboardDefaultBindings));
        break;
    case CONTROL_DEFAULT_JOYSTICK:
        memcpy(g_aControlBindings, g_aJoystickDefaultBindings, sizeof(g_aJoystickDefaultBindings));
        break;
    }
    nRemaining = CONTROL_BINDING_COUNT;
    do {
        FormatControlBindingLabel(pBinding++);
    } while (--nRemaining);
    RefreshDialogFocus(0);
    SaveControlSettings();
    return 0;
}

// Definitions follow the handlers to preserve their compiler-visible context.
// Native initialization order places this image at 0x00465ae0..0x00466671.
extern MenuControl g_inputControls[CONTROL_CONFIG_COUNT];

int __fastcall BeginControlRebind(MenuControl *pControl);
int __fastcall ApplyControlDefaults(MenuControl *pControl);

// BeginControlRebind @ 0x0040e580 -- __fastcall(ECX = action row) reaches its
// binding row thirteen records later. ApplyControlDefaults @ 0x0040fdf0 --
// __fastcall(ECX = preset row) copies eleven two-byte bindings. The 0x38-byte
// records retain every callback, sentinel, geometry field and enabled flag.
// GLOBAL: ROADRASH 0x00465ae0
MenuControl g_inputControls[CONTROL_CONFIG_COUNT] = {
    {0, 0, 256, 0, 120, 240, 30, {0,0,11,1,1,11,0,0}, 0, 1, {0}, (void *)BeginControlRebind, 0, 0},
    {0, 0, 257, 0, 150, 240, 30, {1,1,0,2,2,0,0,0}, 0, 1, {0}, (void *)BeginControlRebind, 0, 0},
    {0, 0, 258, 0, 180, 240, 30, {2,2,1,3,3,1,0,0}, 0, 1, {0}, (void *)BeginControlRebind, 0, 0},
    {0, 0, 259, 0, 210, 240, 30, {3,3,2,4,4,2,0,0}, 0, 1, {0}, (void *)BeginControlRebind, 0, 0},
    {0, 0, 260, 0, 240, 240, 30, {4,4,3,5,5,3,0,0}, 0, 1, {0}, (void *)BeginControlRebind, 0, 0},
    {0, 0, 261, 0, 270, 240, 30, {5,5,4,6,6,4,0,0}, 0, 1, {0}, (void *)BeginControlRebind, 0, 0},
    {0, 0, 262, 0, 300, 240, 30, {6,6,5,7,7,5,0,0}, 0, 1, {0}, (void *)BeginControlRebind, 0, 0},
    {0, 0, 263, 0, 330, 240, 30, {7,7,6,8,8,6,0,0}, 0, 1, {0}, (void *)BeginControlRebind, 0, 0},
    {0, 0, 264, 0, 360, 240, 30, {8,8,7,9,9,7,0,0}, 0, 1, {0}, (void *)BeginControlRebind, 0, 0},
    {0, 0, CONTROL_DEFAULT_KEYBOARD, 0, 390, 240, 30, {9,9,8,10,10,8,0,0}, 0, 1, {0}, (void *)ApplyControlDefaults, 0, 0},
    {0, 0, CONTROL_DEFAULT_JOYSTICK, 0, 420, 240, 30, {10,10,9,11,11,9,0,0}, 0, 1, {0}, (void *)ApplyControlDefaults, 0, 0},
    {0, MENU_SCREEN_RESTROOM, 86, 0, 450, 240, 30, {11,11,10,0,0,10,0,0}, 0x8000, 1, {0}, 0, 0, 0},
    {0, 0, 0, 0, 114, 240, 6, {0}, 0, 0, {0}, 0, 0, 0},
    {0, 0, 160, 260, 120, 360, 30, {0,0,0,0,0,0,0,0}, 0x10000, 0, {0}, 0, 0, 0},
    {0, 0, 161, 260, 150, 360, 30, {1,1,1,1,1,1,0,0}, 0x10000, 0, {0}, 0, 0, 0},
    {0, 0, 162, 260, 180, 360, 30, {2,2,2,2,2,2,0,0}, 0x10000, 0, {0}, 0, 0, 0},
    {0, 0, 163, 260, 210, 360, 30, {3,3,3,3,3,3,0,0}, 0x10000, 0, {0}, 0, 0, 0},
    {0, 0, 164, 260, 240, 360, 30, {4,4,4,4,4,4,0,0}, 0x10000, 0, {0}, 0, 0, 0},
    {0, 0, 165, 260, 270, 360, 30, {5,5,5,5,5,5,0,0}, 0x10000, 0, {0}, 0, 0, 0},
    {0, 0, 166, 260, 300, 360, 30, {6,6,6,6,6,6,0,0}, 0x10000, 0, {0}, 0, 0, 0},
    {0, 0, 167, 260, 330, 360, 30, {7,7,7,7,7,7,0,0}, 0x10000, 0, {0}, 0, 0, 0},
    {0, 0, 168, 260, 360, 360, 30, {8,8,8,8,8,8,0,0}, 0x10000, 0, {0}, 0, 0, 0}
};

// The following count, 40-byte binding image and two joystick-presence bytes
// occupy 0x00465fb0..0x00465fe1 before the unchanged English map. The binding
// scan can advance past its eleven logical slots; keep all forty image bytes.
// RashRootWndProc reads the count at 0x0042388c. CaptureJoystick @ 0x0041f430
// indexes the presence flags as bytes, independently of the binding image.
// GLOBAL: ROADRASH 0x00465fb0
int g_nInputControlCount = CONTROL_CONFIG_COUNT;
// GLOBAL: ROADRASH 0x00465fb8
BYTE g_aControlBindings[40] = {
    0, 0x94, 0, 0x96, 0, 0x93, 0, 0x84, 0, 0x6e, 0, 0x85,
    0, 0x0d, 0, 0x20, 0, 0x64, 0, 0x95, 0, 0x81,
    0, 0x94, 0, 0x96, 0, 0x93, 0, 0x95, 0x25, 0, 0x27, 0,
    0x28, 0, 0x26, 0, 0, 0
};
// GLOBAL: ROADRASH 0x00465fe0
BYTE g_abJoystickPresent[2] = {1, 1};

// DetectKeyboardLayout @ 0x0040e5f0 -- __cdecl copies exactly 256 bytes from
// one of the six maps. The independent zero words remain outside each map's
// 256 bytes rather than widening the arrays or introducing filler.
// GLOBAL: ROADRASH 0x00465fe8
BYTE g_aKeymapEnglish[256] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x09, 0x00, 0x00, 0x80, 0x0d, 0x00, 0x00,
    0x90, 0x91, 0x92, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1b, 0x00, 0x00, 0x00, 0x00,
    0x20, 0x81, 0x82, 0x83, 0x84, 0x93, 0x94, 0x95, 0x96, 0x00, 0x00, 0x00, 0x00, 0x85, 0x86, 0x00,
    0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x6b, 0x6c, 0x6d, 0x6e, 0x6f,
    0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x85, 0x83, 0x96, 0x82, 0x93, 0x80, 0x95, 0x84, 0x94, 0x81, 0x2a, 0x2b, 0x00, 0x2d, 0x86, 0x2f,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3b, 0x3d, 0x2c, 0x2d, 0x2e, 0x2f,
    0x60, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x5b, 0x5c, 0x5d, 0x27, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

// Unreferenced zero word ahead of the German map; it does not belong to the map,
// which keeps all 256 bytes and its eight-byte alignment.
// GLOBAL: ROADRASH 0x004660e8
int DAT_004660e8 = 0;

// GLOBAL: ROADRASH 0x004660f0
BYTE g_aKeymapGerman[256] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x09, 0x00, 0x00, 0x80, 0x0d, 0x00, 0x00,
    0x90, 0x91, 0x92, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1b, 0x00, 0x00, 0x00, 0x00,
    0x20, 0x81, 0x82, 0x83, 0x84, 0x93, 0x94, 0x95, 0x96, 0x00, 0x00, 0x00, 0x00, 0x85, 0x86, 0x00,
    0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x6b, 0x6c, 0x6d, 0x6e, 0x6f,
    0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x85, 0x83, 0x96, 0x82, 0x93, 0x80, 0x95, 0x84, 0x94, 0x81, 0x2a, 0x2b, 0x00, 0x2d, 0x86, 0xf7,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xfc, 0x2b, 0x2c, 0x2d, 0x2e, 0x23,
    0xf6, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xdf, 0x5e, 0xb4, 0xe4, 0x00,
    0x00, 0x00, 0x3c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

// Unreferenced zero word ahead of the French map; it is not part of the map,
// and native alignment keeps the map at +8. SAMPLEFIND.C holds the indexed-archive list pointer.
// GLOBAL: ROADRASH 0x004661f0
int DAT_004661f0 = 0;

// GLOBAL: ROADRASH 0x004661f8
BYTE g_aKeymapFrench[256] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x09, 0x00, 0x00, 0x80, 0x0d, 0x00, 0x00,
    0x90, 0x91, 0x92, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1b, 0x00, 0x00, 0x00, 0x00,
    0x20, 0x81, 0x82, 0x83, 0x84, 0x93, 0x94, 0x95, 0x96, 0x00, 0x00, 0x00, 0x00, 0x85, 0x86, 0x00,
    0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x6b, 0x6c, 0x6d, 0x6e, 0x6f,
    0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x85, 0x83, 0x96, 0x82, 0x93, 0x80, 0x95, 0x84, 0x94, 0x81, 0x2a, 0x2b, 0x00, 0x2d, 0x86, 0x2f,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x24, 0x3d, 0x2c, 0x2d, 0x3b, 0x3a,
    0x25, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x29, 0xb5, 0x5e, 0xb2, 0x21,
    0x00, 0x00, 0x3c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

// Unreferenced zero word ahead of the Italian map; it is not part of the map,
// and native alignment keeps the map at +8. NEARRIDER.C holds the back-buffer lock byte.
// GLOBAL: ROADRASH 0x004662f8
int DAT_004662f8 = 0;

// GLOBAL: ROADRASH 0x00466300
BYTE g_aKeymapItalian[256] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x09, 0x00, 0x00, 0x80, 0x0d, 0x00, 0x00,
    0x90, 0x91, 0x92, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1b, 0x00, 0x00, 0x00, 0x00,
    0x20, 0x81, 0x82, 0x83, 0x84, 0x93, 0x94, 0x95, 0x96, 0x00, 0x00, 0x00, 0x00, 0x85, 0x86, 0x00,
    0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x6b, 0x6c, 0x6d, 0x6e, 0x6f,
    0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x85, 0x83, 0x96, 0x82, 0x93, 0x80, 0x95, 0x84, 0x94, 0x81, 0x2a, 0x2b, 0x00, 0x2d, 0x86, 0x2f,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x5b, 0x5d, 0x2c, 0x2d, 0x2e, 0xf9,
    0x60, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xb4, 0x5c, 0xec, 0x23, 0x00,
    0x00, 0x00, 0x3c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

// Unreferenced zero word ahead of the Spanish map; it is not part of the map,
// and native alignment keeps the map at +8.
// GLOBAL: ROADRASH 0x00466400
int DAT_00466400 = 0;

// GLOBAL: ROADRASH 0x00466408
BYTE g_aKeymapSpanish[256] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x09, 0x00, 0x00, 0x80, 0x0d, 0x00, 0x00,
    0x90, 0x91, 0x92, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1b, 0x00, 0x00, 0x00, 0x00,
    0x20, 0x81, 0x82, 0x83, 0x84, 0x93, 0x94, 0x95, 0x96, 0x00, 0x00, 0x00, 0x00, 0x85, 0x86, 0x00,
    0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x6b, 0x6c, 0x6d, 0x6e, 0x6f,
    0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x85, 0x83, 0x96, 0x82, 0x93, 0x80, 0x95, 0x84, 0x94, 0x81, 0x2a, 0x2b, 0x00, 0x2d, 0x86, 0x2f,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x5b, 0x5d, 0x2c, 0x2d, 0x2e, 0x7d,
    0xf1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xb4, 0x5c, 0xa1, 0x7b, 0x00,
    0x00, 0x00, 0x3c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

// Unreferenced zero word ahead of the Finnish map; it is not part of the map,
// and native alignment keeps the map at +8. TAPISESSION.C owns the empty string,
// RENDERLIST.C the race-loop DWORD and MAF.C the native loader-thread id.
// GLOBAL: ROADRASH 0x00466508
int DAT_00466508 = 0;

// GLOBAL: ROADRASH 0x00466510
BYTE g_aKeymapFinnish[256] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x09, 0x00, 0x00, 0x80, 0x0d, 0x00, 0x00,
    0x90, 0x91, 0x92, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1b, 0x00, 0x00, 0x00, 0x00,
    0x20, 0x81, 0x82, 0x83, 0x84, 0x93, 0x94, 0x95, 0x96, 0x00, 0x00, 0x00, 0x00, 0x85, 0x86, 0x00,
    0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x6b, 0x6c, 0x6d, 0x6e, 0x6f,
    0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x85, 0x83, 0x96, 0x82, 0x93, 0x80, 0x95, 0x84, 0x94, 0x81, 0x2a, 0x2b, 0x00, 0x2d, 0x86, 0xf7,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x7e, 0x5c, 0x2c, 0x2d, 0x2e, 0x60,
    0xf6, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xb4, 0xa7, 0xe5, 0xe4, 0x00,
    0x00, 0x00, 0x3c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

// Unreferenced zero word after the final map; nothing reads it. Both presets
// follow at their retail addresses, outside the 256 bytes DetectKeyboardLayout
// copies. ApplyControlDefaults @ 0x0040fdf0 copies five DWORDs and a WORD from
// either one at 0x0040fe21 / 0x0040fe23.
// GLOBAL: ROADRASH 0x00466610
int DAT_00466610 = 0;
// GLOBAL: ROADRASH 0x00466618
BYTE g_aKeyboardDefaultBindings[CONTROL_BINDING_COUNT * sizeof(ControlBinding)] = {0,0x94,0,0x96,0,0x93,0,0x84,0,0x6e,0,0x85,0,0x0d,0,0x20,0,0x64,0,0x95,0,0x81};
// GLOBAL: ROADRASH 0x00466630
BYTE g_aJoystickDefaultBindings[CONTROL_BINDING_COUNT * sizeof(ControlBinding)] = {0x25,0,0x27,0,0x28,0,0,0x93,0,0x6e,1,0,2,0,0,0x20,0,0x94,0x26,0,0,0x95};

// Naming the shared registry literal retains its native position before the labels.
// GLOBAL: ROADRASH 0x00466648
char g_szControlRegistryValue[9] = "Controls";

// Keep the label arrays at retail's four-byte steps after the registry value.
// GLOBAL: ROADRASH 0x00466654
char g_szIntFormat[] = "%d";
// GLOBAL: ROADRASH 0x00466658
char g_szArrowDown[] = "\x04";
// GLOBAL: ROADRASH 0x0046665c
char g_szArrowUp[] = "\x03";
// GLOBAL: ROADRASH 0x00466660
char g_szArrowRight[] = "\x02";
// GLOBAL: ROADRASH 0x00466664
char g_szArrowLeft[] = "\x01";
// GLOBAL: ROADRASH 0x00466668
char g_szSpace[] = " ";
// GLOBAL: ROADRASH 0x0046666c
char g_szBindingSeparator[] = "/ ";
// FormatControlBindingLabel copies this WORD; DrawTextWithEffects tests its first byte at 0x004200fa.
// GLOBAL: ROADRASH 0x00466670
char g_szHotkeyPrefix[2] = { 26, 0 };
