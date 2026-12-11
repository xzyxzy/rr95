#ifndef SAVEGAME_H
#define SAVEGAME_H

#include "MENU.H"
#include <commdlg.h>
#include "RACERSPEC.H"

// A save keeps SAVE_RIDER_WORDS from each of the RACER_SPEC_COUNT spec records.
enum {
    SAVE_IMAGE_WORDS = 40,
    SAVE_STATE_BYTES = 32,
    SAVE_RIDER_WORDS = 3,
    SAVE_FILTER_TEXT = 366,
    SAVE_WRITE_ERROR_TEXT = 367,
    SAVE_DIALOG_FLAGS = 0x8082c
};

extern DWORD g_aSaveFileImage[SAVE_IMAGE_WORDS];
extern OPENFILENAME g_SaveFileDialog;
extern BYTE g_bSaveDialogUsed;

void SaveGameData(void);
char ConfirmSaveBeforeLeaving(void);
DWORD __fastcall RestroomLoadGame(MenuControl *pControl);
void __fastcall InitializeSaveFileDialog(DWORD dwFlags);
#if defined(_WIN64)
UINT_PTR CALLBACK SaveFileDialogHookProc(HWND hWnd, UINT uMessage, WPARAM wParam, LPARAM lParam);
#else
UINT CALLBACK SaveFileDialogHookProc(HWND hWnd, UINT uMessage, WPARAM wParam, LPARAM lParam);
#endif
DWORD __fastcall SaveGameToFile(MenuControl *pControl);
DWORD __fastcall SaveCurrentGame(MenuControl *pControl);
DWORD __fastcall RestroomGoHome(MenuControl *pControl);
DWORD __fastcall ConfirmAndStartRace(MenuControl *pControl);
DWORD __fastcall RestroomDone(MenuControl *pControl);

#endif
