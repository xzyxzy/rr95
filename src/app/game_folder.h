#ifndef RR95_GAME_FOLDER_H
#define RR95_GAME_FOLDER_H

#include <stdbool.h>
#include <stddef.h>

#include "rr95/settings.h"

#ifdef __cplusplus
extern "C" {
#endif

#define RR95_PATH_MAX 260
#define RR95_GOG_GAME_ID "2141922451"
#define RR95_STEAM_APP_ID "2448570"

typedef enum RRFolderSource {
    RR_FOLDER_NONE,
    RR_FOLDER_COMMAND_LINE,
    RR_FOLDER_SETTINGS,
    RR_FOLDER_EXE,
    RR_FOLDER_GOG,
    RR_FOLDER_STEAM,
    RR_FOLDER_DRIVE,
    RR_FOLDER_PICKED,
} RRFolderSource;

typedef enum RRRegistryRoot {
    RR_REGISTRY_MACHINE,
    RR_REGISTRY_USER,
} RRRegistryRoot;

typedef enum RRPickResult {
    RR_PICK_CHOSEN,
    RR_PICK_CANCELED,
    RR_PICK_FAILED,
} RRPickResult;

typedef struct RRFolderSystem {
    void *context;
    bool (*registry_string)(void *context, RRRegistryRoot root, const char *key, const char *value,
                            char *out, size_t size);
    const char *(*environment)(void *context, const char *name);
    size_t (*drive_roots)(void *context, char (*roots)[RR95_PATH_MAX], size_t max);
    void (*tell)(void *context, const char *message);
    RRPickResult (*pick_folder)(void *context, char *out, size_t size);
    void (*log)(void *context, const char *line);
    bool verbose;
} RRFolderSystem;

typedef struct RRFolderRequest {
    const char *command_line;
    const char *settings_value;
    const char *exe_folder;
} RRFolderRequest;

typedef struct RRFolderResult {
    RRFolderSource source;
    char folder[RR95_PATH_MAX];
    char how[RR95_PATH_MAX + 64];
    char problem[RR95_PATH_MAX + 96];
} RRFolderResult;

bool rr95_absolute_path(const char *path, char *out, size_t size);
bool rr95_path_inside(const char *path, const char *folder);
bool rr95_check_game_folder(const char *folder, char *problem, size_t size);
bool rr95_resolve_game_folder(const char *path, char *out, size_t size, char *problem, size_t problem_size);
size_t rr95_parse_steam_libraries(const char *vdf, char (*paths)[RR95_PATH_MAX], size_t max);
bool rr95_parse_steam_installdir(const char *acf, char *out, size_t size);
const char *rr95_folder_source_name(RRFolderSource source);

/* Returns false with result->problem set when no usable folder was found. */
bool rr95_find_game_folder(const RRFolderRequest *request, const RRFolderSystem *system, RRFolderResult *result);

bool rr95_read_saved_game_folder(const char *settings_path, char *out, size_t size);

typedef struct RRSettingsPaths {
    char primary[RR95_PATH_MAX];
    char fallback[RR95_PATH_MAX];
} RRSettingsPaths;

typedef struct RRStartupSettings {
    RRSettings *store;
    const char *path;
    bool write_failed;
    char error[RR95_PATH_MAX + 128];
} RRStartupSettings;

bool rr95_documents_folder(char out[RR95_PATH_MAX]);
/* Only automatic portable settings can try an alternate Documents path. */
bool rr95_choose_settings_paths(const char *exe_folder, const char *game_folder, const char *documents,
                                RRSettingsPaths *paths);
bool rr95_read_remembered_game_folder(const char *exe_folder, const char *documents, char *out, size_t size);
/* On success the caller owns store; path points to the primary or fallback argument. */
RRStatus rr95_prepare_startup_settings(const char *primary, const char *fallback, const char *game_folder,
                                      bool create_parent, RRStartupSettings *result);

/* Fills the registry, environment and drive lookups with the real ones. */
void rr95_folder_system_native(RRFolderSystem *system);

#ifdef __cplusplus
}
#endif

#endif
