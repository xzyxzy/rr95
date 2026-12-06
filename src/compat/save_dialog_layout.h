#ifndef RR95_SAVE_DIALOG_LAYOUT_H
#define RR95_SAVE_DIALOG_LAYOUT_H

#include <stddef.h>
#include <windows.h>
#include <commdlg.h>

/* Retain the version 4 prefix of the native SDK record. */
enum { RR95_SAVE_DIALOG_PREFIX_BYTES = sizeof(void *) == 8 ? 0x88 : 0x4c };
_Static_assert(OPENFILENAME_SIZE_VERSION_400 == RR95_SAVE_DIALOG_PREFIX_BYTES,
               "save dialogs require the version 4 OPENFILENAME prefix");
_Static_assert(offsetof(OPENFILENAME, lpTemplateName) == (sizeof(void *) == 8 ? 0x80 : 0x48),
               "save dialog template field offset");

#endif
