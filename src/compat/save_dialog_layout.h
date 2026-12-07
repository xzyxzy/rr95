#ifndef RR95_SAVE_DIALOG_LAYOUT_H
#define RR95_SAVE_DIALOG_LAYOUT_H

#include <stddef.h>
#include <windows.h>
#include <commdlg.h>

/* Retain the Win95 API prefix, not the modern SDK's optional trailing fields. */
_Static_assert(OPENFILENAME_SIZE_VERSION_400 == 0x4c,
               "save dialogs require the Win95 OPENFILENAME prefix");
_Static_assert(offsetof(OPENFILENAME, lpTemplateName) == 0x48,
               "save dialog fields must retain their original offsets");

#endif
