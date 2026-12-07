#ifndef RR_ASSETFILE_H
#define RR_ASSETFILE_H

#include <windows.h>

// BuildAssetPath @ 0x00443380 -- __fastcall(ECX = directory, EDX = name), RET 4.
char *__fastcall BuildAssetPath(const char *pszDirectory, const char *pszName,
                               const char *pszExtension);

// File mapping @ 0x004159a0 and release @ 0x00415a20.
void *__fastcall OpenMappedFile(const char *pszPath, HANDLE *phFile, HANDLE *phMapping);
void __fastcall CloseMappedFile(const void *pView, HANDLE hFile, HANDLE hMapping);

#endif
