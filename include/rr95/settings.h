#ifndef RR95_SETTINGS_H
#define RR95_SETTINGS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "rr95/status.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RRSettings RRSettings;
typedef struct RRSettingsKey RRSettingsKey;

typedef enum RRSettingType {
    RR_SETTING_BINARY = 0,
    RR_SETTING_STRING,
    RR_SETTING_UINT32
} RRSettingType;

/*
 * The bootstrap chooses rr95.ini outside the original game data root.
 * This is one portable file-backed service, not a runtime-selectable backend.
 * Opaque handles permit alternate link-time implementations without a vtable.
 * A missing file starts an empty store; the adapter seeds existing game defaults.
 * Key/value names are case-insensitive, matching the legacy settings vocabulary.
 * Values retain exact byte lengths: strings include their NUL and uint32 values
 * have four little-endian bytes. Binary BYTE flags remain exactly one byte.
 * Query with data == NULL reports required length. Insufficient capacity returns
 * RR_ERROR_BUFFER_SIZE and required length without writing the destination.
 * Flush atomically persists the store. Failed close leaves it open for retry.
 * Operations on one store are synchronized; no native registry access is used.
 * The file is written for people: the game's known values appear as named
 * settings, everything else in exact-byte form. Flush rewrites the file in
 * place, keeping comments and order, and upgrades the older all-raw layout.
 * Unreadable or out-of-range named settings are skipped or clamped and
 * reported through the warning list; raw lines stay strict.
 */
RRStatus rr_settings_open(const char *file_path_utf8, RRSettings **out);
RRStatus rr_settings_open_reporting(const char *file_path_utf8, RRSettings **out, char *error,
                                    size_t error_bytes);
RRStatus rr_settings_close(RRSettings *);
/* Frees the store without writing it, for a read-only look at the file. */
void rr_settings_discard(RRSettings *);
const char *rr_settings_last_error(const RRSettings *);
size_t rr_settings_warning_count(const RRSettings *);
const char *rr_settings_warning(const RRSettings *, size_t index);
RRStatus rr_settings_open_key(RRSettings *, const char *path, bool create,
                              RRSettingsKey **out);
void rr_settings_close_key(RRSettingsKey *);
RRStatus rr_settings_get(RRSettingsKey *, const char *name, RRSettingType *type,
                         void *data, size_t *bytes);
RRStatus rr_settings_set(RRSettingsKey *, const char *name, RRSettingType type,
                         const void *data, size_t bytes);
RRStatus rr_settings_delete_value(RRSettingsKey *, const char *name);
RRStatus rr_settings_delete_key(RRSettings *, const char *path);
RRStatus rr_settings_enum_key(RRSettingsKey *, size_t index,
                              char *name, size_t *name_bytes);
RRStatus rr_settings_enum_value(RRSettingsKey *, size_t index,
                                char *name, size_t *name_bytes, RRSettingType *type,
                                void *data, size_t *data_bytes);
RRStatus rr_settings_flush(RRSettings *);
/* Save and switch to a new file without replacing an existing destination. */
RRStatus rr_settings_save_as_new(RRSettings *, const char *path);
/* Writes bytes to path through <path>.tmp and an atomic replace, the way flush writes the store. */
RRStatus rr_settings_write_file(const char *path, const void *data, size_t bytes, char *error, size_t error_bytes);

#ifdef __cplusplus
}
#endif

#endif
