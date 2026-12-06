#ifndef RR95_SCREEN_IMAGES_NATIVE_H
#define RR95_SCREEN_IMAGES_NATIVE_H

#include <windows.h>

void InitializeScreenScratchBuffers(void);
void ShutdownSubsystems(void);
WORD *__fastcall LoadScreenImage(const char *name);
void __fastcall LoadImageFile(const char *path, const char *name, void *pixels);

#endif
