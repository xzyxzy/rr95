#include "folder_picker.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

static bool quiet;
static void (*log_line)(void *context, const char *line);
static void *log_context;

static void note(const char *format, const char *detail)
{
    char line[1024];
    snprintf(line, sizeof line, format, detail);
    if (log_line) {
        log_line(log_context, line);
    } else {
        fprintf(stderr, "rr95: %s\n", line);
    }
}

static bool convert(UINT from, UINT to, const char *text, char *out, int size)
{
    WCHAR wide[2048];
    if (!MultiByteToWideChar(from, MB_ERR_INVALID_CHARS, text, -1, wide, (int)(sizeof wide / sizeof wide[0]))) {
        return false;
    }
    BOOL lossy = FALSE;
    int written = WideCharToMultiByte(to, to == CP_UTF8 ? 0 : WC_NO_BEST_FIT_CHARS, wide, -1, out, size, NULL,
                                      to == CP_UTF8 ? NULL : &lossy);
    return written > 0 && !lossy;
}

void rr95_folder_picker_tell(bool log_dialogs, const char *message)
{
    if (log_dialogs) {
        note("message box \"RR95\": %s", message);
        return;
    }
    char text[2048];
    if (!convert(CP_ACP, CP_UTF8, message, text, (int)sizeof text)) {
        snprintf(text, sizeof text, "%s", message);
    }
    if (!SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "RR95", text, NULL)) {
        note("message box failed: %s", SDL_GetError());
    }
}

static void tell(void *context, const char *message)
{
    (void)context;
    rr95_folder_picker_tell(quiet, message);
}

typedef struct Pick {
    SDL_AtomicInt done;
    RRPickResult result;
    char path[1024];
} Pick;

static void SDLCALL picked(void *userdata, const char *const *files, int filter)
{
    (void)filter;
    Pick *pick = userdata;
    if (!files) {
        pick->result = RR_PICK_FAILED;
        snprintf(pick->path, sizeof pick->path, "%s", SDL_GetError());
    } else if (!files[0]) {
        pick->result = RR_PICK_CANCELED;
    } else if (strlen(files[0]) < sizeof pick->path) {
        pick->result = RR_PICK_CHOSEN;
        strcpy(pick->path, files[0]);
    } else {
        pick->result = RR_PICK_FAILED;
        snprintf(pick->path, sizeof pick->path, "the chosen path is too long");
    }
    SDL_SetAtomicInt(&pick->done, 1);
}

static RRPickResult pick_folder(void *context, char *out, size_t size)
{
    (void)context;
    if (quiet) {
        note("folder picker not shown%s", " (--log-dialogs)");
        return RR_PICK_FAILED;
    }
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        note("folder picker: SDL_Init failed: %s", SDL_GetError());
        return RR_PICK_FAILED;
    }
    static Pick pick;
    memset(&pick, 0, sizeof pick);
    SDL_ShowOpenFolderDialog(picked, &pick, NULL, NULL, false);
    while (!SDL_GetAtomicInt(&pick.done)) {
        SDL_PumpEvents();
        SDL_Delay(10);
    }
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    if (pick.result == RR_PICK_FAILED) {
        note("folder picker failed: %s", pick.path);
        return RR_PICK_FAILED;
    }
    if (pick.result == RR_PICK_CHOSEN && !convert(CP_UTF8, CP_ACP, pick.path, out, (int)size)) {
        note("folder picker: %s cannot be opened by the game (its name does not fit the system code page)",
             pick.path);
        return RR_PICK_FAILED;
    }
    return pick.result;
}

void rr95_folder_picker_attach(RRFolderSystem *system, bool log_dialogs)
{
    quiet = log_dialogs;
    log_line = system->log;
    log_context = system->context;
    system->tell = tell;
    system->pick_folder = pick_folder;
}
