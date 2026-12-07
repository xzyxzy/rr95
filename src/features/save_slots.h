#ifndef RR95_SAVE_SLOTS_H
#define RR95_SAVE_SLOTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RR95_SAVE_MAGIC 0xcafedeadu
#define RR95_SAVE_LIVERY_EXTENSION ".livery"

enum {
    RR95_SAVE_BYTES = 160,
    RR95_SAVE_COURSES = 5,
    RR95_SAVE_NAME_BYTES = 20,
    RR95_SAVE_PATH = 260,
    RR95_SAVE_LIMIT = 256
};

typedef enum RRSaveStatus {
    RR95_SAVE_OK,
    RR95_SAVE_SHORT,
    RR95_SAVE_NOT_A_SAVE,
    RR95_SAVE_BAD_CHECKSUM
} RRSaveStatus;

typedef struct RRSaveInfo {
    uint8_t character;
    uint8_t level;
    uint8_t courses_won;
    uint8_t bike;
    uint32_t cash;
    char name[RR95_SAVE_NAME_BYTES];
} RRSaveInfo;

typedef struct RRSaveSlot {
    char path[RR95_SAVE_PATH];
    char file[RR95_SAVE_PATH];
    uint64_t modified;
    bool writable;
    RRSaveStatus status;
    RRSaveInfo info;
} RRSaveSlot;

typedef struct RRSaveFolder {
    const char *path;
    bool writable;
} RRSaveFolder;

uint32_t rr95_save_checksum(const uint8_t *bytes, size_t length);
RRSaveStatus rr95_save_parse(const uint8_t *bytes, size_t size, RRSaveInfo *out);
void rr95_save_image(const uint8_t player[32], const uint32_t rider[30], uint8_t out[RR95_SAVE_BYTES]);
int rr95_save_qualified(uint8_t courses_won);
bool rr95_save_folder_for(const char *settings_path, char *out, size_t capacity);
bool rr95_save_read(const char *path, RRSaveSlot *slot);
int rr95_save_list(const RRSaveFolder *folders, int folder_count, RRSaveSlot *slots, int capacity);
void rr95_save_sort(RRSaveSlot *slots, int count);
bool rr95_save_new_path(const char *folder, int year, int month, int day, int hour, int minute, int second,
                        char *out, size_t capacity);
bool rr95_save_livery_path(const char *save, char *out, size_t capacity);
bool rr95_save_backup(const char *path);
bool rr95_save_delete(const char *path);
bool rr95_save_import(const char *path, const char *folder, char *out, size_t capacity);
bool rr95_save_is_copy(const RRSaveSlot *source, const RRSaveSlot *copy);
bool rr95_save_same_file(const char *a, const char *b);

typedef int (*RRSaveTextWidth)(const char *text, void *context);
bool rr95_save_footer_text(const char *path, const char *date, int max_width, RRSaveTextWidth width, void *context,
                           char *out, size_t capacity);

int rr95_save_grid_move(int index, int count, int columns, int dx, int dy);
int rr95_save_grid_scroll(int index, int columns, int visible_rows, int scroll, int count);

#endif
