#ifndef INPUT_H
#define INPUT_H

#include "MENU.H"
#include <mmsystem.h>

enum {
    CONTROL_BINDING_COUNT = 11,
    CONTROL_LABEL_COUNT = 9,
    CONTROL_CONFIG_COUNT = 22,
    CONTROL_BINDING_FIRST = 160,
    CONTROL_ESCAPE = 0x1b
};

#pragma pack(push, 1)
typedef struct ControlBinding {
    BYTE bJoystick; // 0x00
    BYTE bKey; // 0x01
} ControlBinding;
#pragma pack(pop)
STATIC_ASSERT(sizeof(ControlBinding) == 2, ControlBindingSize);

extern BYTE g_aControlBindings[40];
extern MenuControl g_inputControls[CONTROL_CONFIG_COUNT];
extern char g_aszControlLabels[CONTROL_LABEL_COUNT][64];
extern MenuControl *g_pRebindingItem;
extern JOYCAPS g_JoystickCaps;
extern BYTE g_abJoystickPresent[2];
extern char **g_pLocaleStrings;

void __fastcall RebindControls(MenuControl *pControl);
void EnableControlRebind(void);
void SaveControlSettings(void);
void __fastcall CaptureControlInput(ControlBinding *pBinding);
void __fastcall WaitForControlInput(ControlBinding *pBinding);
void __fastcall ClearControlBinding(ControlBinding *pBinding);
void __fastcall FormatControlBindingLabel(ControlBinding *pBinding);
void ResetInputState(void);
int ScanKeyboardInput(void);
int PollJoystickAxis(void);
int PollJoystickButtons(void);
void __fastcall RefreshDialogFocus(HWND hWnd);

#endif
