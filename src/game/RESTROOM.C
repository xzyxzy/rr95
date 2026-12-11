#include "../compat/rider_colors_bridge.h"
#include "../compat/save_dialog_layout.h"
#include "../compat/upstream_declarations.h"
#include "../compat/achievements_bridge.h"
#include "MENU.H"
#include "SAVEGAME.H"

#include "RESTROOM.H"
#include "RESULT.H"
extern char g_szSaveFilePath[MAX_PATH];

// GLOBAL: ROADRASH 0x00473598
char *g_pRestroomEnableMasks[8] = {
    "YNNYYNYN", "YNNYYYYN", "YYYYYNYY", "YNYYYNYY",
    "YNNYYNYY", "YNNYYNYN", "NNNNYYYY", "NNNNYNYY"
};

// SetGameMode @ 0x00444fb0 -- __fastcall(ECX = mode); masks affect only the first eight controls.
// FUNCTION: ROADRASH 0x00444fb0
void __fastcall SetGameMode(int nMode)
{
    MenuControl *pControl = g_restroomControls;
    char *pszMask;

    switch (nMode) {
    case GAME_MODE_THRASH:
        pszMask = g_pRestroomEnableMasks[1];
        break;
    case GAME_MODE_BIG_GAME:
        if (!g_abLocalPlayer[PLAYER_CHARACTER]) {
            pszMask = g_pRestroomEnableMasks[4];
        } else if (g_szSaveFilePath[0]) {
            pszMask = g_pRestroomEnableMasks[2];
        } else {
            pszMask = g_pRestroomEnableMasks[3];
        }
        break;
    case GAME_MODE_NETWORK:
        if (g_bIsNetworkHost) {
            pszMask = g_pRestroomEnableMasks[6];
        } else if (g_bHasJoinedNetwork) {
            pszMask = g_pRestroomEnableMasks[7];
        } else {
            pszMask = g_pRestroomEnableMasks[5];
        }
        break;
    default:
        pszMask = g_pRestroomEnableMasks[0];
        break;
    }

    while (*pszMask) {
        switch (*pszMask++) {
        case 'N': pControl->bEnabled = 0; break;
        case 'Y': pControl->bEnabled = 1; break;
        }
        ++pControl;
    }
    rr95_achievements_mode(nMode); g_dwGameMode = nMode;
    RefreshDialogFocus(0);
}


// Keep this initialized block before the popup handlers for cl 10's register allocation.
// GLOBAL: ROADRASH 0x004735b8
BYTE g_bSaveDialogUsed = 0;


int __fastcall InitControlConfigDialog(MenuControl *pControl);

enum { RESTROOM_RETURN_HOME = 6 };

// Popup and Restroom image records, including callback relocations. The zero widths
// of the main list are filled by RecordDialogWidthForMode @ 0x004459f0.
// GLOBAL: ROADRASH 0x004735c0
MenuControl g_popupGameMode[4] = {
    {0, 0, 0, 316, 264, 260, 30, {0}, 0x8030, 0, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 1, 2, 316, 300, 260, 30, {1,1,3,2,2,3,0,0}, 0x10, 1, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 2, 4, 316, 336, 260, 30, {2,2,1,3,3,1,0,0}, 0x10, 1, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 3,13, 316, 372, 260, 30, {3,3,2,1,1,2,0,0}, 0x10, 1, {0}, (void *)PopupItemActivate, 0, 0x4850}
};
// GLOBAL: ROADRASH 0x004736a0
MenuControl g_popupPlayerLevel[6] = {
    {0, 0, 0, 316, 264, 260, 30, {0}, 0x8030, 0, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 1,91, 316, 300, 260, 30, {1,1,5,2,2,5,0,0}, 0x10, 1, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 2,92, 316, 336, 260, 30, {2,2,1,3,3,1,0,0}, 0x10, 1, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 3,93, 316, 372, 260, 30, {3,3,2,4,4,2,0,0}, 0x10, 1, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 4,94, 316, 408, 260, 30, {4,4,3,5,5,3,0,0}, 0x10, 1, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 5,95, 316, 444, 260, 30, {5,5,4,1,1,4,0,0}, 0x10, 1, {0}, (void *)PopupItemActivate, 0, 0x4850}
};
// GLOBAL: ROADRASH 0x004737f0
MenuControl g_popupPlayerName[2] = {
    {0, 0,  0, 316, 264, 260, 30, {0}, 0x8030, 0, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 0,184, 316, 282,   0, 28, {1,1,1,1,1,1,0,0}, 0x10, 1, {0}, (void *)WriteRiderRegistry, 0, 0x4850}
};
// GLOBAL: ROADRASH 0x00473860
MenuControl g_restroomControls[RESTROOM_CONTROL_COUNT] = {
    {0, 0,                     64, 0, 114, 0, 28, {0,0,12,1,1,12,0,0}, 0x000c, 1, {0}, (void *)RestroomLoadGame, 65, 0x4852},
    {0, 0,                     66, 0, 142, 0, 28, {1,1,0,2,2,0,0,0},   0x020c, 0, {0}, (void *)SaveCurrentGame, 67, 0x4852},
    {0, 0,                     68, 0, 170, 0, 28, {2,2,1,3,3,1,0,0},   0x000c, 0, {0}, (void *)SaveGameToFile, 69, 0x4852},
    {0, 0,                     70, 0, 198, 0, 28, {3,3,2,4,4,2,0,0},   0x000c, 1, {0}, (void *)RestroomOpenGameModePopup, 71, 0x4852},
    {0, MENU_SCREEN_GRAPHICS,  394, 0, 226, 0, 28, {4,4,3,5,5,3,0,0},   0x000c, 1, {0}, 0, 395, 0x4852},
    {0, 0,                     74, 0, 254, 0, 28, {5,5,4,6,6,4,0,0},   0x000c, 0, {0}, (void *)RestroomOpenPlayerLevelPopup, 75, 0x4852},
    {0, 0,                     76, 0, 282, 0, 28, {6,6,5,7,7,5,0,0},   0x000c, 1, {0}, (void *)RestroomOpenPlayerNamePopup, 77, 0x4852},
    {0, MENU_SCREEN_CHARACTERS, 78, 0, 310, 0, 28, {7,7,6,8,8,6,0,0},   0x000c, 0, {0}, (void *)ConfirmAndStartRace, 79, 0x4852},
    {0, MENU_SCREEN_JUKEBOX,    80, 0, 338, 0, 28, {8,8,7,9,9,7,0,0},   0x040c, 1, {0}, (void *)RestroomEnterJukebox, 81, 0x4852},
    {0, 0,                     82, 0, 366, 0, 28, {9,9,8,10,10,8,0,0},  0x000c, 1, {0}, (void *)RestroomOpenSoundMixDialog, 83, 0x4852},
    {0, MENU_SCREEN_INPUT,      84, 0, 394, 0, 28, {10,10,9,11,11,9,0,0},0x000c, 1, {0}, (void *)InitControlConfigDialog, 85, 0x4852},
    {0, 0,                     86, 0, 422, 0, 28, {11,11,10,12,12,10,0,0},0x800c,1,{0}, (void *)RestroomDone, 87, 0x4852},
    {0, RESTROOM_RETURN_HOME,    8, 0, 450, 0, 30, {12,12,11,0,0,11,0,0},0x000c,1,{0}, (void *)RestroomGoHome, 9, 0x4852}
};

#include "JUKEBOX.H"

// Jukebox popup and screen images. Zero-width screen rows are measured at creation.
// GLOBAL: ROADRASH 0x00473b38
MenuControl g_popupSongsHammerbox[3] = {
    {0, 0, 0, 316, 264, 260, 30, {0,0,0,0,0,0,0,0}, 0x8030, 0, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 225, 241, 316, 300, 260, 30, {1,1,2,2,2,2,0,0}, 0x10, 1, {0}, (void *)ApplyJukeboxSong, 0, 0x4850},
    {0, 225, 242, 316, 336, 260, 30, {2,2,1,1,1,1,0,0}, 0x10, 1, {0}, (void *)ApplyJukeboxSong, 0, 0x4850}
};
// GLOBAL: ROADRASH 0x00473be0
MenuControl g_popupSongsMonsterMagnet[2] = {
    {0, 0, 0, 316, 264, 260, 30, {0,0,0,0,0,0,0,0}, 0x8030, 0, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 226, 243, 316, 300, 260, 30, {1,1,1,1,1,1,0,0}, 0x10, 1, {0}, (void *)ApplyJukeboxSong, 0, 0x4850}
};
// GLOBAL: ROADRASH 0x00473c50
MenuControl g_popupSongsPaw[4] = {
    {0, 0, 0, 316, 264, 260, 30, {0,0,0,0,0,0,0,0}, 0x8030, 0, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 227, 244, 316, 300, 260, 30, {1,1,3,2,2,3,0,0}, 0x10, 1, {0}, (void *)ApplyJukeboxSong, 0, 0x4850},
    {0, 227, 245, 316, 336, 260, 30, {2,2,1,3,3,1,0,0}, 0x10, 1, {0}, (void *)ApplyJukeboxSong, 0, 0x4850},
    {0, 227, 246, 316, 372, 260, 30, {3,3,2,1,1,2,0,0}, 0x10, 1, {0}, (void *)ApplyJukeboxSong, 0, 0x4850}
};
// GLOBAL: ROADRASH 0x00473d30
MenuControl g_popupSongsSoundgarden[5] = {
    {0, 0, 0, 316, 264, 260, 30, {0,0,0,0,0,0,0,0}, 0x8030, 0, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 228, 247, 316, 300, 260, 30, {1,1,4,2,2,4,0,0}, 0x10, 1, {0}, (void *)ApplyJukeboxSong, 0, 0x4850},
    {0, 228, 248, 316, 336, 260, 30, {2,2,1,3,3,1,0,0}, 0x10, 1, {0}, (void *)ApplyJukeboxSong, 0, 0x4850},
    {0, 228, 249, 316, 372, 260, 30, {3,3,2,4,4,2,0,0}, 0x10, 1, {0}, (void *)ApplyJukeboxSong, 0, 0x4850},
    {0, 228, 250, 316, 408, 260, 30, {4,4,3,1,1,3,0,0}, 0x10, 1, {0}, (void *)ApplyJukeboxSong, 0, 0x4850}
};
// GLOBAL: ROADRASH 0x00473e48
MenuControl g_popupSongsSwervedriver[3] = {
    {0, 0, 0, 316, 264, 260, 30, {0,0,0,0,0,0,0,0}, 0x8030, 0, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 229, 251, 316, 300, 260, 30, {1,1,2,2,2,2,0,0}, 0x10, 1, {0}, (void *)ApplyJukeboxSong, 0, 0x4850},
    {0, 229, 252, 316, 336, 260, 30, {2,2,1,1,1,1,0,0}, 0x10, 1, {0}, (void *)ApplyJukeboxSong, 0, 0x4850}
};
// GLOBAL: ROADRASH 0x00473ef0
MenuControl g_popupSongsTherapy[3] = {
    {0, 0, 0, 316, 264, 260, 30, {0,0,0,0,0,0,0,0}, 0x8030, 0, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 230, 253, 316, 300, 260, 30, {1,1,2,2,2,2,0,0}, 0x10, 1, {0}, (void *)ApplyJukeboxSong, 0, 0x4850},
    {0, 230, 254, 316, 336, 260, 30, {2,2,1,1,1,1,0,0}, 0x10, 1, {0}, (void *)ApplyJukeboxSong, 0, 0x4850}
};
// GLOBAL: ROADRASH 0x00473f98
char *g_apszJukeboxClips[2] = {"Jessie", "Duel"};
// GLOBAL: ROADRASH 0x00473fa0
MenuControl g_popupVideos[3] = {
    {0, 0, 0, 316, 264, 260, 30, {0,0,0,0,0,0,0,0}, 0x8030, 0, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 0, 160, 316, 300, 260, 30, {1,1,2,2,2,2,0,0}, 0x10, 1, {0}, (void *)PlayJukeboxVideo, 0, 0x4850},
    {0, 1, 161, 316, 336, 260, 30, {2,2,1,1,1,1,0,0}, 0x10, 1, {0}, (void *)PlayJukeboxVideo, 0, 0x4850}
};
// GLOBAL: ROADRASH 0x00474048
MenuControl g_jukeboxControls[9] = {
    {0, 0, 225, 0, 134, 0, 42, {0,0,7,1,1,7,0,0}, 0xc, 1, {0}, (void *)SelectMusicGroup, 231, 0x4852},
    {0, 0, 226, 0, 176, 0, 42, {1,1,0,2,2,0,0,0}, 0xc, 1, {0}, (void *)SelectMusicGroup, 232, 0x4852},
    {0, 0, 227, 0, 218, 0, 42, {2,2,1,3,3,1,0,0}, 0xc, 1, {0}, (void *)SelectMusicGroup, 233, 0x4852},
    {0, 0, 228, 0, 260, 0, 42, {3,3,2,4,4,2,0,0}, 0xc, 1, {0}, (void *)SelectMusicGroup, 234, 0x4852},
    {0, 0, 229, 0, 302, 0, 42, {4,4,3,5,5,3,0,0}, 0xc, 1, {0}, (void *)SelectMusicGroup, 235, 0x4852},
    {0, 0, 230, 0, 344, 0, 42, {5,5,4,6,6,4,0,0}, 0xc, 1, {0}, (void *)SelectMusicGroup, 236, 0x4852},
    {0, 0, 431, 0, 386, 0, 42, {6,6,5,7,7,5,0,0}, 0xc, 1, {0}, (void *)OpenVideosPopup, 496, 0x4852},
    {0, MENU_SCREEN_RESTROOM, 86, 0, 428, 0, 52, {7,7,6,0,0,6,0,0}, 0x800c, 1, {0}, 0, 87, 0x4852},
    {0, 0, 0, 0, 114, 0, 20, {0,0,0,0,0,0,0,0}, 0, 0, {0}, 0, 0, 0}
};

#include "GRAPHICSUI.H"

// Original graphics popups and screen image; the disabled rows are intentional.
// GLOBAL: ROADRASH 0x00474240
MenuControl g_popupRaceResolution[4] = {
    {0, 0, 0, 316, 264, 260, 30, {0,0,0,0,0,0,0,0}, 0x8030, 0, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 1, 88, 316, 300, 260, 30, {1,1,3,2,2,3,0,0}, 0x10, 1, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 2, 385, 316, 336, 260, 30, {2,2,1,3,3,1,0,0}, 0x10, 1, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 3, 89, 316, 372, 260, 30, {3,3,2,1,1,2,0,0}, 0x10, 1, {0}, (void *)PopupItemActivate, 0, 0x4850}
};
// GLOBAL: ROADRASH 0x00474320
MenuControl g_popupBikerResolution[3] = {
    {0, 0, 0, 316, 264, 260, 30, {0,0,0,0,0,0,0,0}, 0x8030, 0, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 1, 400, 316, 300, 260, 30, {1,1,2,2,2,2,0,0}, 0x10, 1, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 2, 401, 316, 336, 260, 30, {2,2,1,1,1,1,0,0}, 0x10, 1, {0}, (void *)PopupItemActivate, 0, 0x4850}
};
// GLOBAL: ROADRASH 0x004743c8
MenuControl g_popupVideoMode[4] = {
    {0, 0, 0, 316, 264, 260, 30, {0,0,0,0,0,0,0,0}, 0x8030, 0, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 1, 433, 316, 300, 260, 30, {1,1,3,2,2,3,0,0}, 0x10, 1, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 2, 434, 316, 336, 260, 30, {2,2,1,3,3,1,0,0}, 0x10, 1, {0}, (void *)PopupItemActivate, 0, 0x4850},
    {0, 3, 435, 316, 372, 260, 30, {3,3,2,1,1,2,0,0}, 0x10, 1, {0}, (void *)PopupItemActivate, 0, 0x4850}
};
// GLOBAL: ROADRASH 0x004744a8
MenuControl g_graphicsControls[8] = {
    {0, 0, 72, 0, 134, 180, 48, {0,0,6,1,1,6,0,0}, 0xc, 1, {0}, (void *)OpenGraphicsResolutionPopup, 73, 0x4852},
    {0, 0, 396, 0, 182, 180, 48, {1,1,0,2,2,0,0,0}, 0xc, 1, {0}, (void *)OpenBikerResolutionPopup, 397, 0x4852},
    {0, 0, 0, 0, 230, 180, 48, {2,2,1,3,3,1,0,0}, 0, 0, {0}, 0, 0, 0},
    {0, 0, 431, 0, 278, 180, 48, {3,3,2,4,4,2,0,0}, 0xc, 1, {0}, (void *)OpenVideoModePopup, 432, 0x4852},
    {0, 0, 0, 0, 326, 180, 48, {4,4,3,5,5,3,0,0}, 0, 0, {0}, 0, 0, 0},
    {0, 0, 0, 0, 374, 180, 48, {5,5,4,6,6,4,0,0}, 0, 0, {0}, 0, 0, 0},
    {0, MENU_SCREEN_RESTROOM, 86, 0, 422, 180, 58, {6,6,5,0,0,5,0,0}, 0x800c, 1, {0}, 0, 87, 0x4852},
    {0, 0, 0, 0, 114, 180, 20, {0,0,0,0,0,0,0,0}, 0, 0, {0}, 0, 0, 0}
};

// GLOBAL: ROADRASH 0x00474668
int g_nRestroomControlCount = 13;
// GLOBAL: ROADRASH 0x0047466c
int g_nJukeboxControlCount = 9;

// GLOBAL: ROADRASH 0x00474670
int g_nGraphicsControlCount = 8;

// GLOBAL: ROADRASH 0x00474674
char g_szSaveFileExtension[] = "RRS";

// GLOBAL: ROADRASH 0x00474678
char g_szMusicVideoLabelFormat[] = "%s : \x93%s\x94";


void __fastcall ChangeGameMode(int nMode);
int __fastcall OnThrashModeSelected(MenuControl *pControl);
int __fastcall OnBigGameModeSelected(MenuControl *pControl);

// Retail places the mode-change helper between these two callbacks.
// Named callback prototypes preserve the helper's cmp operand order in cl 10.

// OnThrashModeSelected @ 0x00445070 -- __fastcall(ECX = selected menu control).
// The control's next-screen field is read after ChangeGameMode returns.
// FUNCTION: ROADRASH 0x00445070
int __fastcall OnThrashModeSelected(MenuControl *pControl)
{
    ChangeGameMode(GAME_MODE_THRASH);
    return pControl->nNextScreen;
}


#include "NETSESSION.H"
#include "RACESELECT.H"
void InitializeRacerSpecs(void);

// ChangeGameMode @ 0x00445090 -- __fastcall(ECX = mode).
// Only a mode change resets the character, level and raced-track mask before
// rebuilding opponent specs. SetGameMode also refreshes the live menu focus.
// FUNCTION: ROADRASH 0x00445090
void __fastcall ChangeGameMode(int nMode)
{
    if (g_dwGameMode != (DWORD)nMode) {
        g_abLocalPlayer[PLAYER_LEVEL] = 0;
        g_abLocalPlayer[PLAYER_COURSES_WON] = 0;
        g_abLocalPlayer[PLAYER_CHARACTER] = 0;
        g_bSelectedRacerIndex = 0;
        InitializeRacerSpecs();
    }
    SetGameMode(nMode);
}

// OnBigGameModeSelected @ 0x004450c0 -- __fastcall(ECX = selected menu control).
// FUNCTION: ROADRASH 0x004450c0
int __fastcall OnBigGameModeSelected(MenuControl *pControl)
{
    ChangeGameMode(GAME_MODE_BIG_GAME);
    return pControl->nNextScreen;
}


#include "PHONEBOOK.H"
#include "LOBBY.H"
extern BYTE g_bUnsavedChanges;
extern char g_szSaveFilePath[MAX_PATH], g_szGamePath[256];
void LoadUserSaveData(void);
DWORD __fastcall AdvanceLevelOrGetModeScreen(MenuControl *pControl);

enum { SAVE_RETURN_HOME = 6, SAVE_DIALOG_WIDTH = 640, SAVE_DIALOG_HEIGHT = 480 };

STATIC_ASSERT(OPENFILENAME_SIZE_VERSION_400 == RR95_SAVE_DIALOG_PREFIX_BYTES, SaveFileDialogSize);


// ConfirmSaveBeforeLeaving @ 0x004450e0 -- __cdecl, decision in AL; only a dirty named Big Game prompts.
// Choosing Yes proceeds even if the subsequent save dialog is canceled or writing fails.
// FUNCTION: ROADRASH 0x004450e0
char ConfirmSaveBeforeLeaving(void)
{
    char bContinue = 1;
    int nChoice;

    if (g_dwGameMode == GAME_MODE_BIG_GAME && g_bUnsavedChanges && g_abLocalPlayer[PLAYER_CHARACTER]) {
        PushDialogCursor();
        nChoice = MessageBox(g_dwMainWindow, g_pLocaleStrings[12], g_pLocaleStrings[8], MB_YESNOCANCEL | MB_ICONQUESTION);
        switch (nChoice) {
        case IDCANCEL: bContinue = 0; break;
        case IDYES: SaveCurrentGame(0); break;
        }
        PopDialogCursor();
    }
    return bContinue;
}

// RestroomLoadGame @ 0x00445150 -- __fastcall(ECX = unused menu control), returns zero.
// The load confirmation precedes file-dialog setup; cursor restoration follows the load.
// FUNCTION: ROADRASH 0x00445150
DWORD __fastcall RestroomLoadGame(MenuControl *pControl)
{
    if (ConfirmSaveBeforeLeaving()) {
        InitializeSaveFileDialog(OFN_FILEMUSTEXIST);
        PushDialogCursor();
        if (GetOpenFileName(&g_SaveFileDialog)) {
            g_bSaveDialogUsed = 1;
            LoadUserSaveData();
        }
        PopDialogCursor();
        SetCursor(LoadCursor(0, IDC_ARROW));
    }
    return 0;
}

// InitializeSaveFileDialog @ 0x004451a0 -- __fastcall(ECX = extra OPENFILENAME flags).
// The localized filter is mutated once: '=' and ':' become NUL separators.
// Only flags and the first-use initial directory are refreshed on later calls.
// FUNCTION: ROADRASH 0x004451a0
void __fastcall InitializeSaveFileDialog(DWORD dwFlags)
{
    if (!g_SaveFileDialog.lStructSize) {
        g_SaveFileDialog.lStructSize = OPENFILENAME_SIZE_VERSION_400;
        g_SaveFileDialog.hwndOwner = g_dwMainWindow;
        g_SaveFileDialog.hInstance = 0;
        g_SaveFileDialog.lpstrFilter = g_pLocaleStrings[SAVE_FILTER_TEXT];
        *strchr(g_SaveFileDialog.lpstrFilter, '=') = 0;
        *strchr(g_SaveFileDialog.lpstrFilter, ':') = 0;
        g_SaveFileDialog.lpstrCustomFilter = 0;
        g_SaveFileDialog.nMaxCustFilter = 0;
        g_SaveFileDialog.nFilterIndex = 0;
        g_SaveFileDialog.lpstrFile = g_szSaveFilePath;
        g_SaveFileDialog.nMaxFile = MAX_PATH - 1;
        g_SaveFileDialog.lpstrFileTitle = 0;
        g_SaveFileDialog.nMaxFileTitle = 0;
        g_SaveFileDialog.lpstrTitle = 0;
        g_SaveFileDialog.nFileOffset = 0;
        g_SaveFileDialog.nFileExtension = 0;
        g_SaveFileDialog.lpstrDefExt = g_szSaveFileExtension;
        g_SaveFileDialog.lCustData = 0;
        g_SaveFileDialog.lpfnHook = SaveFileDialogHookProc;
        g_SaveFileDialog.lpTemplateName = 0;
    }
    g_SaveFileDialog.lpstrInitialDir = g_bSaveDialogUsed ? 0 : g_szGamePath;
    g_SaveFileDialog.Flags = dwFlags | SAVE_DIALOG_FLAGS;
}

// SaveFileDialogHookProc @ 0x00445290 -- __stdcall(HWND, message, WPARAM, LPARAM), RET 16.
// OPENFILENAME hook: WM_WINDOWPOSCHANGING centers its parent in the fixed 640x480 area.
// The parent handle is also published for the root window's activation handling.
// FUNCTION: ROADRASH 0x00445290
#if defined(_WIN64)
UINT_PTR CALLBACK SaveFileDialogHookProc(HWND hWnd, UINT uMessage, WPARAM wParam, LPARAM lParam)
#else
UINT CALLBACK SaveFileDialogHookProc(HWND hWnd, UINT uMessage, WPARAM wParam, LPARAM lParam)
#endif
{
    RECT rect;
    HWND hParent;
    int nWidth, nHeight;

    if (uMessage == WM_WINDOWPOSCHANGING) {
        hParent = GetParent(hWnd);
        g_hActiveDialog = hParent;
        GetWindowRect(hParent, &rect);
        nWidth = rect.right - rect.left;
        nHeight = rect.bottom - rect.top;
        MoveWindow(hParent, (SAVE_DIALOG_WIDTH - nWidth) / 2, (SAVE_DIALOG_HEIGHT - nHeight) / 2, nWidth, nHeight, 0);
    }
    return 0;
}

// SaveGameToFile @ 0x00445310 -- __fastcall(ECX = unused menu control), returns zero.
// An accepted nonempty path sets the first-use latch and Big Game mode even if WriteFile fails.
// FUNCTION: ROADRASH 0x00445310
DWORD __fastcall SaveGameToFile(MenuControl *pControl)
{
    InitializeSaveFileDialog(OFN_OVERWRITEPROMPT);
    bool from_career = rr95_rider_colors_for_career(); PushDialogCursor();
    if (GetSaveFileName(&g_SaveFileDialog) && g_szSaveFilePath[0]) {
        g_bSaveDialogUsed = 1;
        rr95_rider_colors_save_as(from_career, SaveGameData);
        SetGameMode(GAME_MODE_BIG_GAME);
    }
    SetCursor(LoadCursor(0, IDC_ARROW));
    PopDialogCursor();
    return 0;
}

// SaveCurrentGame @ 0x00445370 -- __fastcall(ECX = menu control, forwarded only for Save As), returns zero.
// FUNCTION: ROADRASH 0x00445370
DWORD __fastcall SaveCurrentGame(MenuControl *pControl)
{
    if (g_szSaveFilePath[0]) SaveGameData();
    else SaveGameToFile(pControl);
    return 0;
}

// ConfirmAndStartRace @ 0x00445390 -- __fastcall(ECX = menu control), next-screen field in EAX.
// FUNCTION: ROADRASH 0x00445390
DWORD __fastcall ConfirmAndStartRace(MenuControl *pControl)
{
    if (ConfirmSaveBeforeLeaving()) {
        StagePendingScreen(MENU_SCREEN_CHARACTERS, MENU_SCREEN_RESTROOM);
        return pControl->nNextScreen;
    }
    return 0;
}

// RestroomDone @ 0x004453c0 -- __fastcall(ECX = menu control), resolved screen in EAX.
// The normal street destination is replaced by the Klub; staging always happens first.
// FUNCTION: ROADRASH 0x004453c0
DWORD __fastcall RestroomDone(MenuControl *pControl)
{
    DWORD dwScreen = AdvanceLevelOrGetModeScreen(pControl);
    StagePendingScreen(MENU_SCREEN_CHARACTERS, MENU_SCREEN_STREET);
    return dwScreen == MENU_SCREEN_STREET ? MENU_SCREEN_KLUB : dwScreen;
}

#include "RACEINIT.H"

// Initialized storage follows the racer-name IDs in RACERS.C's trailing data block.
extern BYTE g_abBikeTypeTable[RACER_SLOT_COUNT * LEVEL_COUNT];

// SelectPlayerLevel @ 0x004453f0 -- __fastcall(ECX = 1-based level); stores it, clears the courses won, re-derives the bike.
// FUNCTION: ROADRASH 0x004453f0
void __fastcall SelectPlayerLevel(int nLevel)
{
    g_abLocalPlayer[PLAYER_LEVEL] = nLevel - 1;
    g_abLocalPlayer[PLAYER_COURSES_WON] = 0;
    g_abLocalPlayer[PLAYER_BIKE] = g_abBikeTypeTable[g_bSelectedRacerIndex * LEVEL_COUNT + g_abLocalPlayer[PLAYER_LEVEL]];
    if (g_bIsNetworkHost) CreateRiderDataPacket(0, g_abLocalPlayer[PLAYER_CLIENT]);
}


extern int g_nDialogExtent;


#include "UIRENDER.H"
#include <stdio.h>
#include "MUSICMSG.H"

enum { FIRST_MUSIC_GROUP = 225, FIRST_MUSIC_TRACK = 241 };

extern UINT g_auMusicMessageIds[10];
extern DWORD g_dwMusicThreadId;
extern int g_nSelectedMusicGroup, g_dwCurrentSongIndex, g_dwVideoMode;
int __stdcall HandleMusicChangeMessage(int nMessage, WPARAM wGroup, LPARAM lTrack);
DWORD __fastcall PlayVideoClip(const char *pszVideo, int nVariants, DWORD dwFlags);
char *__fastcall GetScreenArtName(int nOldScreen, int nScreen, int nTextId);


#include "VIDEO.H"

extern BYTE g_bHiRes, g_bInset, g_bHiResBikers;
extern char g_szBikerFileExt[];
char *__fastcall BuildAssetPath(const char *pszDirectory, const char *pszName, const char *pszExtension);

// PopupItemActivate @ 0x00445440 -- __fastcall(ECX = popup control).
// A zero selection dismisses the popup without calling its current apply function.
// FUNCTION: ROADRASH 0x00445440
DWORD __fastcall PopupItemActivate(MenuControl *pControl)
{
    if (pControl->nNextScreen) g_pfnPopupApply(pControl->nNextScreen);
    ResetDialogFocus();
    return 0;
}

// RestroomOpenGameModePopup @ 0x00445460 -- __fastcall(ECX = unused control).
// The original calls ConfirmSaveBeforeLeaving but does not test its return value.
// FUNCTION: ROADRASH 0x00445460
DWORD __fastcall RestroomOpenGameModePopup(MenuControl *pControl)
{
    ConfirmSaveBeforeLeaving();
    g_pfnPopupApply = ChangeGameMode;
    ArrangeDialogControls(4, g_popupGameMode, g_dwGameMode);
    return 0;
}

// RestroomOpenPlayerLevelPopup @ 0x00445490 -- __fastcall(ECX = unused control).
// FUNCTION: ROADRASH 0x00445490
DWORD __fastcall RestroomOpenPlayerLevelPopup(MenuControl *pControl)
{
    g_pfnPopupApply = SelectPlayerLevel;
    ArrangeDialogControls(6, g_popupPlayerLevel, g_abLocalPlayer[PLAYER_LEVEL] + 1);
    return 0;
}

// WriteRiderRegistry @ 0x004454c0 -- __fastcall(ECX = name-edit control).
// Text input publishes the terminating key in dwDrawFlags; only Enter persists the name.
// Failed registry writes still publish network state and mark the game dirty.
// FUNCTION: ROADRASH 0x004454c0
DWORD __fastcall WriteRiderRegistry(MenuControl *pControl)
{
    HKEY hKey;

    if (pControl->dwDrawFlags == VK_RETURN) {
        if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &hKey)) {
            RegSetValueEx(hKey, "Name", 0, REG_SZ, g_abLocalPlayer + PLAYER_NAME, strlen((char *)g_abLocalPlayer + PLAYER_NAME) + 1);
            RegCloseKey(hKey);
        }
        if (g_bHasJoinedNetwork | g_bIsNetworkHost) CreateRiderDataPacket(0, g_abLocalPlayer[PLAYER_CLIENT]);
        g_bUnsavedChanges = 1;
    }
    ResetDialogFocus();
    return MENU_SCREEN_RESTROOM;
}

// RestroomOpenPlayerNamePopup @ 0x00445560 -- __fastcall(ECX = unused control).
// Width comes from the last text DrawDialogText measured, not the zero image field.
// FUNCTION: ROADRASH 0x00445560
DWORD __fastcall RestroomOpenPlayerNamePopup(MenuControl *pControl)
{
    g_popupPlayerName[1].nW = g_nDialogExtent;
    ArrangeDialogControls(2, g_popupPlayerName, 1);
    InitializeTextInput(g_popupPlayerName + 1, (char *)g_abLocalPlayer + PLAYER_NAME, 20);
    return 0;
}

// RestroomEnterJukebox @ 0x00445590 -- __fastcall(ECX = Restroom control).
// Videos are available only outside network play; the destination is read afterwards.
// FUNCTION: ROADRASH 0x00445590
DWORD __fastcall RestroomEnterJukebox(MenuControl *pControl)
{
    g_jukeboxControls[6].bEnabled = !(g_bHasJoinedNetwork | g_bIsNetworkHost);
    return pControl->nNextScreen;
}

// ApplyJukeboxSong @ 0x004455b0 -- __fastcall(ECX = song control).
// Group/track persistence precedes notification of the existing music worker.
// FUNCTION: ROADRASH 0x004455b0
DWORD __fastcall ApplyJukeboxSong(MenuControl *pControl)
{
    if (pControl->nNextScreen) {
        HandleMusicChangeMessage(g_auMusicMessageIds[MUSIC_MSG_NEW_SONG],
                         pControl->nNextScreen - FIRST_MUSIC_GROUP,
                         pControl->dwCtrlId - FIRST_MUSIC_TRACK);
        PostThreadMessage(g_dwMusicThreadId, g_auMusicMessageIds[MUSIC_MSG_NEW_SONG], 0, 0);
    }
    ResetDialogFocus();
    return 0;
}

// SelectMusicGroup @ 0x00445600 -- __fastcall(ECX = band control).
// Only ids 225..230 reach this callback. Row zero dismisses the popup;
// selecting the current band focuses its current song, otherwise row one.
// Declare the id cursor first, but initialize it inside the positive-row guard;
// VC4 then keeps the row in ESI and the 0x38-byte-stride cursor in EAX.
// FUNCTION: ROADRASH 0x00445600
DWORD __fastcall SelectMusicGroup(MenuControl *pControl)
{
#if !defined(_WIN64)
    DWORD *pSongId;
#endif
    MenuControl *pSongs;
    int nCount;
    int nFocus;
    int nRow;

    nFocus = 1;
    nRow = pControl->dwCtrlId;

    switch (nRow) {
    case FIRST_MUSIC_GROUP:     pSongs = g_popupSongsHammerbox; nCount = 3; break;
    case FIRST_MUSIC_GROUP + 1: pSongs = g_popupSongsMonsterMagnet; nCount = 2; break;
    case FIRST_MUSIC_GROUP + 2: pSongs = g_popupSongsPaw; nCount = 4; break;
    case FIRST_MUSIC_GROUP + 3: pSongs = g_popupSongsSoundgarden; nCount = 5; break;
    case FIRST_MUSIC_GROUP + 4: pSongs = g_popupSongsSwervedriver; nCount = 3; break;
    case FIRST_MUSIC_GROUP + 5: pSongs = g_popupSongsTherapy; nCount = 3; break;
    }
    if (nRow - g_nSelectedMusicGroup == FIRST_MUSIC_GROUP) {
        nRow = 1;
        if (nRow < nCount) {
#if !defined(_WIN64)
            pSongId = &pSongs[1].dwCtrlId;
#endif
            do {
                // MusicThreadProc @ 0x00403040 can change the track during this scan.
#if defined(_WIN64)
                if (pSongs[nRow].dwCtrlId - *(volatile int *)&g_dwCurrentSongIndex == FIRST_MUSIC_TRACK) nFocus = nRow;
#else
                if (*pSongId - *(volatile int *)&g_dwCurrentSongIndex == FIRST_MUSIC_TRACK) nFocus = nRow;
                pSongId += sizeof(MenuControl) / sizeof(DWORD);
#endif
                ++nRow;
            } while (nRow < nCount);
        }
    }
    ArrangeDialogControls(nCount, pSongs, nFocus);
    return 0;
}

// PlayJukeboxVideo @ 0x004456d0 -- __fastcall(ECX = video control).
// Temporarily overrides disabled video, then restores the Restroom backdrop
// and popup focus. The playback function owns music suspension/restart.
// FUNCTION: ROADRASH 0x004456d0
DWORD __fastcall PlayJukeboxVideo(MenuControl *pControl)
{
    int nVideoMode = g_dwVideoMode;
    void *pSurface;

    if (!g_dwVideoMode) g_dwVideoMode = 2;
    PlayVideoClip(g_apszJukeboxClips[pControl->nNextScreen], 0, 4);
    g_dwVideoMode = nVideoMode;
    pSurface = g_pBackBuffer;
    RestoreBackBuffer(GetScreenArtName(MENU_SCREEN_RESTROOM, MENU_SCREEN_RESTROOM, 0), pSurface);
    ResetDialogFocus();
    RefreshDialogMessage();
    return 0;
}

// OpenVideosPopup @ 0x00445730 -- __fastcall(ECX = unused control).
// The localized video labels reuse slots 160/161, including the image's quotes.
// FUNCTION: ROADRASH 0x00445730
DWORD __fastcall OpenVideosPopup(MenuControl *pControl)
{
    sprintf(g_szJessieVideoLabel, g_szMusicVideoLabelFormat, g_pLocaleStrings[227], g_pLocaleStrings[245]);
    sprintf(g_szDuelVideoLabel, g_szMusicVideoLabelFormat, g_pLocaleStrings[229], g_pLocaleStrings[252]);
    g_pLocaleStrings[160] = g_szJessieVideoLabel;
    g_pLocaleStrings[161] = g_szDuelVideoLabel;
    ArrangeDialogControls(3, g_popupVideos, 1);
    return 0;
}

// OpenGraphicsResolutionPopup @ 0x004457b0 -- __fastcall(ECX = unused control).
// FUNCTION: ROADRASH 0x004457b0
DWORD __fastcall OpenGraphicsResolutionPopup(MenuControl *pControl)
{
    int nFocus;

    g_pfnPopupApply = SetResolutionMode;
    if (g_bHiRes) nFocus = 3;
    else nFocus = g_bInset ? 2 : 1;
    ArrangeDialogControls(4, g_popupRaceResolution, nFocus);
    return 0;
}

// SetResolutionMode @ 0x004457f0 -- __fastcall(ECX = one-based mode).
// These are persistent next-race flags; no DirectDraw mode change occurs here.
// FUNCTION: ROADRASH 0x004457f0
void __fastcall SetResolutionMode(int nMode)
{
    HKEY hKey;

    switch (nMode) {
    case 1: g_bInset = 0; g_bHiRes = 0; break;
    case 2: g_bHiRes = 0; g_bInset = 1; break;
    case 3: g_bHiRes = 1; g_bInset = 0; break;
    }
    if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &hKey)) {
        RegSetValueEx(hKey, "HiRes", 0, REG_BINARY, &g_bHiRes, 1);
        RegSetValueEx(hKey, "Inset", 0, REG_BINARY, &g_bInset, 1);
        RegCloseKey(hKey);
    }
}

// OpenBikerResolutionPopup @ 0x004458a0 -- __fastcall(ECX = unused control).
// The callback of g_graphicsControls[1].
// HiBob.DAT availability controls both the enabled high-detail row and focus.
// FUNCTION: ROADRASH 0x004458a0
DWORD __fastcall OpenBikerResolutionPopup(MenuControl *pControl)
{
    g_pfnPopupApply = SetHiResBikers;
    g_popupBikerResolution[2].bEnabled = BuildAssetPath("Data/Bikers/", "HiBob", g_szBikerFileExt) != 0;
    if (g_popupBikerResolution[2].bEnabled) ArrangeDialogControls(3, g_popupBikerResolution, g_bHiResBikers + 1);
    else ArrangeDialogControls(3, g_popupBikerResolution, 1);
    return 0;
}

// SetHiResBikers @ 0x00445900 -- __fastcall(ECX = one-based mode, only CL consumed).
// The popup apply slot passes an int; the original decrements/stores its low byte.
// FUNCTION: ROADRASH 0x00445900
void __fastcall SetHiResBikers(int nMode)
{
    HKEY hKey;

    g_bHiResBikers = (BYTE)(nMode - 1);
    if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &hKey)) {
        RegSetValueEx(hKey, "HiResBikers", 0, REG_BINARY, &g_bHiResBikers, 1);
        RegCloseKey(hKey);
    }
}

// OpenVideoModePopup @ 0x00445960 -- __fastcall(ECX = unused control).
// The callback of g_graphicsControls[3].
// FUNCTION: ROADRASH 0x00445960
DWORD __fastcall OpenVideoModePopup(MenuControl *pControl)
{
    g_pfnPopupApply = SaveVideoMode;
    ArrangeDialogControls(4, g_popupVideoMode, g_dwVideoMode + 1);
    return 0;
}

// SaveVideoMode @ 0x00445990 -- __fastcall(ECX = one-based mode).
// VideoMode is a four-byte REG_BINARY value, unlike the three byte settings.
// FUNCTION: ROADRASH 0x00445990
void __fastcall SaveVideoMode(int nMode)
{
    HKEY hKey;

    g_dwVideoMode = nMode - 1;
    if (!RegOpenKeyEx(HKEY_LOCAL_MACHINE, "SOFTWARE\\Electronic Arts\\RoadRash 95", 0, KEY_ALL_ACCESS, &hKey)) {
        RegSetValueEx(hKey, "VideoMode", 0, REG_BINARY, (BYTE *)&g_dwVideoMode, 4);
        RegCloseKey(hKey);
    }
}



// RecordDialogWidthForMode @ 0x004459f0 -- __fastcall(ECX = screen, EDX = measured width).
// FUNCTION: ROADRASH 0x004459f0
void __fastcall RecordDialogWidthForMode(int nScreen, int nWidth)
{
    MenuControl *pControl;
    int nCount = 0;

    switch (nScreen) {
    case MENU_SCREEN_RESTROOM:
        nCount = g_nRestroomControlCount;
        pControl = g_restroomControls;
        if (nWidth < 230) nWidth = 230;
        break;
    case MENU_SCREEN_JUKEBOX:
        nCount = g_nJukeboxControlCount;
        pControl = g_jukeboxControls;
        if (nWidth < 160) nWidth = 160;
        break;
    }
    if (nWidth > 280) nWidth = 280;
    while (nCount) {
        if (!pControl->nW) pControl->nW = nWidth;
        ++pControl;
        --nCount;
    }
}
