#ifndef RR95_FOLDER_PICKER_H
#define RR95_FOLDER_PICKER_H

#include <stdbool.h>

#include "game_folder.h"

void rr95_folder_picker_attach(RRFolderSystem *system, bool log_dialogs);
void rr95_folder_picker_tell(bool log_dialogs, const char *message);

#endif
