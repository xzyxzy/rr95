#include "shim.h"

#include <stdio.h>
#include <commdlg.h>
#include <mmsystem.h>

DWORD WINAPI AweManager(DWORD device, DWORD command, DWORD param, DWORD value)
{
    (void)device; (void)param; (void)value;
    static bool reported;
    if (!reported) {
        reported = true;
        shim_log("AweManager: no AWE32 card (command 0x%lx), so the game uses its General MIDI music", command);
    }
    return 1;
}

static BOOL WINAPI shim_GetOpenFileNameA(LPOPENFILENAMEA dialog)
{
    if (g_shim.file_dialog_hook) return g_shim.file_dialog_hook(dialog, false);
    shim_not_implemented("GetOpenFileNameA", "file dialogs");
    return FALSE;
}
SHIM_IMPORT(GetOpenFileNameA, 4);

static BOOL WINAPI shim_GetSaveFileNameA(LPOPENFILENAMEA dialog)
{
    if (g_shim.file_dialog_hook) return g_shim.file_dialog_hook(dialog, true);
    shim_not_implemented("GetSaveFileNameA", "file dialogs");
    return FALSE;
}
SHIM_IMPORT(GetSaveFileNameA, 4);
