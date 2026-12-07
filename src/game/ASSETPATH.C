#include <windows.h>
#include <stdio.h>
#include <io.h>

extern char g_szAssetPathFormat[];
extern char g_szAssetPath[MAX_PATH];
extern char g_szGamePath[256]; // common/GAMECONFIGCOMMON.C, followed by the dim palette and the text input buffer
extern int g_nNetworkTrafficEnabled;

// BuildAssetPath @ 0x00443380 -- __fastcall(ECX = directory, EDX = name), RET 4.
// The shared buffer first tries the configured root, then the relative path.
// FUNCTION: ROADRASH 0x00443380
char *__fastcall BuildAssetPath(const char *pszDirectory, const char *pszName,
                               const char *pszExtension)
{
    if (pszName) {
        // STRING: ROADRASH 0x0046e14c
        sprintf(g_szAssetPath, "%s/%s%s%s", g_szGamePath, pszDirectory, pszName, pszExtension);
        if (!access(g_szAssetPath, 0)) {
            return g_szAssetPath;
        }
        sprintf(g_szAssetPath, g_szAssetPathFormat, pszDirectory, pszName, pszExtension);
        return !access(g_szAssetPath, 0) ? g_szAssetPath : 0;
    }
    return 0;
}

// Asset-path fallback format @ 0x0046e144, used only by BuildAssetPath above.
// GLOBAL: ROADRASH 0x0046e144
char g_szAssetPathFormat[] = "%s%s%s";
