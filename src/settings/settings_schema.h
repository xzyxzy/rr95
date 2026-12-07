#ifndef RR95_SETTINGS_SCHEMA_H
#define RR95_SETTINGS_SCHEMA_H

#include <stddef.h>

#define RR_SCHEMA_KEY "HKEY_LOCAL_MACHINE\\SOFTWARE\\Electronic Arts\\RoadRash 95"

typedef enum RRFieldKind {
    RR_FIELD_FLAG = 0,
    RR_FIELD_CHOICE,
    RR_FIELD_NUMBER,
    RR_FIELD_TEXT,
    RR_FIELD_HEX,
    RR_FIELD_SWITCH
} RRFieldKind;

typedef struct RRSchemaSection {
    const char *title;
    const char *note;
} RRSchemaSection;

/* bytes is the number width (1 or 4), or for text the game's buffer size including the NUL. */
typedef struct RRSchemaField {
    size_t section;
    const char *key;
    const char *value;
    RRFieldKind kind;
    unsigned bytes;
    int min;
    int max;
    const char *const *words;
    const char *note;
} RRSchemaField;

enum { RR_SCHEMA_SOUND = 6, RR_SCHEMA_LANGUAGE = 7, RR_SCHEMA_FEATURES = 8, RR_SCHEMA_SAVED = 9 };

extern const char *const rr_schema_header[];
extern const RRSchemaSection rr_schema_sections[];
extern const size_t rr_schema_section_count;
extern const RRSchemaField rr_schema_fields[];
extern const size_t rr_schema_field_count;

const char *rr_schema_updated_note(const char *line);

#endif
