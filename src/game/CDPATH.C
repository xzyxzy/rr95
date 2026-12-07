#include <windows.h>
#include <io.h>
#include <string.h>
#include "PHONEFMT.H"

extern char g_szTextDllPath[];
// A drive root whose letter FindGameCdRoot steps from A to Z.
// GLOBAL: ROADRASH 0x004755e8
char g_szDriveRootTemplate[4] = "A:/";
char *__fastcall LoadLocalizedString(int);

// FindGameCdRoot @ 0x004497c0 -- __cdecl; returns the X:/RoadRash root of the first CD-ROM drive holding the game.
// It looks for the text DLL on each CD-ROM drive, then cuts the path after the game folder.
// FUNCTION: ROADRASH 0x004497c0
char *FindGameCdRoot(void)
{
    char szDrive[4];
    char szMessage[256];
    BYTE bFoundDrive;

    memcpy(szDrive, g_szDriveRootTemplate, sizeof(szDrive));
    bFoundDrive = 0;
    szDrive[0] = 'A';
    do {
        if (GetDriveType(szDrive) == DRIVE_CDROM) {
            g_szTextDllPath[0] = szDrive[0];
            if (!access(g_szTextDllPath, 0)) {
                g_szTextDllPath[sizeof "x:/RoadRash" - 1] = 0;
                return g_szTextDllPath;
            }
            bFoundDrive = 1;
        }
    } while (++szDrive[0] <= 'Z');
    strcpy(szMessage, LoadLocalizedString(bFoundDrive ? 5 : 4));
    ShowErrorMessage(LoadLocalizedString(0), szMessage);
    return 0;
}
