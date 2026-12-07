#include "rr95/settings.h"
#include "../common/byte_order.h"
#include "settings_schema.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <io.h>
#include <sys/stat.h>
#include <windows.h>
typedef CRITICAL_SECTION SettingsLock;
#define LOCK_INIT(l) InitializeCriticalSection(l)
#define LOCK_FREE(l) DeleteCriticalSection(l)
#define LOCK(l) EnterCriticalSection(l)
#define UNLOCK(l) LeaveCriticalSection(l)
#else
#include <pthread.h>
#include <unistd.h>
typedef pthread_mutex_t SettingsLock;
#define LOCK_INIT(l) pthread_mutex_init(l, NULL)
#define LOCK_FREE(l) pthread_mutex_destroy(l)
#define LOCK(l) pthread_mutex_lock(l)
#define UNLOCK(l) pthread_mutex_unlock(l)
#endif

#define NONE ((size_t)-1)
#define NOTE_COLUMN 26
#define MAX_WARNINGS 32

typedef struct Value {
    char *name;
    RRSettingType type;
    unsigned char *data;
    size_t bytes;
    bool emitted;
} Value;

typedef struct Key {
    char *path;
    Value *values;
    size_t value_count;
    size_t value_capacity;
    unsigned generation;
    size_t region;
} Key;

typedef enum LineKind { LINE_TEXT, LINE_HEADER, LINE_FIELD, LINE_RAW } LineKind;

typedef struct Line {
    char *text;
    LineKind kind;
    size_t region;
    size_t field;
    size_t value_start;
    size_t value_end;
    bool clean;
    unsigned char *parsed;
    size_t parsed_bytes;
    char *name;
} Line;

typedef enum RegionKind { REGION_TOP, REGION_SECTION, REGION_KEY, REGION_OTHER } RegionKind;

typedef struct Region {
    RegionKind kind;
    size_t section;
    char *path;
    size_t header;
    size_t last;
    size_t notes_end;
} Region;

struct RRSettings {
    SettingsLock lock;
    char *file_path;
    Key *keys;
    size_t key_count;
    size_t key_capacity;
    unsigned generation;
    Line *lines;
    size_t line_count;
    size_t line_capacity;
    Region *regions;
    size_t region_count;
    size_t region_capacity;
    bool crlf;
    bool bom;
    char *warnings[MAX_WARNINGS];
    size_t warning_count;
    char error[256];
};

struct RRSettingsKey {
    RRSettings *store;
    char *path;
};

typedef struct Text {
    char *data;
    size_t length;
    size_t capacity;
    bool failed;
} Text;

static char *duplicate(const char *text, size_t length)
{
    char *copy = malloc(length + 1);
    if (copy) {
        memcpy(copy, text, length);
        copy[length] = 0;
    }
    return copy;
}

static int compare_names(const char *a, const char *b)
{
    for (;; ++a, ++b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb || !ca) {
            return ca - cb;
        }
    }
}

static RRStatus fail(RRSettings *store, RRStatus status, const char *message)
{
    snprintf(store->error, sizeof store->error, "%s", message);
    return status;
}

static void warn(RRSettings *store, const char *format, ...)
{
    if (store->warning_count == MAX_WARNINGS) {
        return;
    }
    char message[256];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(message, sizeof message, format, arguments);
    va_end(arguments);
    char *copy = duplicate(message, strlen(message));
    if (copy) {
        store->warnings[store->warning_count++] = copy;
    }
}

static bool valid_path(const char *path)
{
    size_t length = strlen(path);
    if (!length || path[0] == '\\' || path[length - 1] == '\\' || strstr(path, "\\\\")) {
        return false;
    }
    for (; *path; ++path) {
        if (*path == '[' || *path == ']' || *path == '\n' || *path == '\r') {
            return false;
        }
    }
    return true;
}

static Key *find_key(RRSettings *store, const char *path)
{
    for (size_t i = 0; i < store->key_count; ++i) {
        if (!compare_names(store->keys[i].path, path)) {
            return &store->keys[i];
        }
    }
    return NULL;
}

static Key *add_key(RRSettings *store, const char *path)
{
    if (store->key_count == store->key_capacity) {
        size_t capacity = store->key_capacity ? store->key_capacity * 2 : 16;
        Key *keys = realloc(store->keys, capacity * sizeof *keys);
        if (!keys) {
            return NULL;
        }
        store->keys = keys;
        store->key_capacity = capacity;
    }
    Key *key = &store->keys[store->key_count];
    memset(key, 0, sizeof *key);
    key->path = duplicate(path, strlen(path));
    if (!key->path) {
        return NULL;
    }
    key->generation = ++store->generation;
    ++store->key_count;
    return key;
}

static Key *ensure_key(RRSettings *store, const char *path)
{
    Key *key = find_key(store, path);
    if (key) {
        return key;
    }
    const char *slash = strrchr(path, '\\');
    if (slash) {
        char *parent = duplicate(path, (size_t)(slash - path));
        if (!parent) {
            return NULL;
        }
        Key *ancestor = ensure_key(store, parent);
        free(parent);
        if (!ancestor) {
            return NULL;
        }
    }
    return add_key(store, path);
}

static Value *find_value(Key *key, const char *name)
{
    for (size_t i = 0; i < key->value_count; ++i) {
        if (!compare_names(key->values[i].name, name)) {
            return &key->values[i];
        }
    }
    return NULL;
}

static RRStatus store_value(Key *key, const char *name, RRSettingType type,
                            const void *data, size_t bytes)
{
    unsigned char *copy = malloc(bytes ? bytes : 1);
    if (!copy) {
        return RR_ERROR_MEMORY;
    }
    if (bytes) {
        memcpy(copy, data, bytes);
    }
    Value *value = find_value(key, name);
    if (!value) {
        if (key->value_count == key->value_capacity) {
            size_t capacity = key->value_capacity ? key->value_capacity * 2 : 8;
            Value *values = realloc(key->values, capacity * sizeof *values);
            if (!values) {
                free(copy);
                return RR_ERROR_MEMORY;
            }
            key->values = values;
            key->value_capacity = capacity;
        }
        value = &key->values[key->value_count];
        memset(value, 0, sizeof *value);
        value->name = duplicate(name, strlen(name));
        if (!value->name) {
            free(copy);
            return RR_ERROR_MEMORY;
        }
        ++key->value_count;
    } else {
        free(value->data);
    }
    value->type = type;
    value->data = copy;
    value->bytes = bytes;
    return RR_OK;
}

static void free_key(Key *key)
{
    for (size_t i = 0; i < key->value_count; ++i) {
        free(key->values[i].name);
        free(key->values[i].data);
    }
    free(key->values);
    free(key->path);
}

static bool type_valid(RRSettingType type, const void *data, size_t bytes)
{
    switch (type) {
    case RR_SETTING_BINARY:
        return true;
    case RR_SETTING_STRING:
        return bytes > 0 && memchr(data, 0, bytes) == (const char *)data + bytes - 1;
    case RR_SETTING_UINT32:
        return bytes == 4;
    }
    return false;
}

static int hex_digit(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    c = tolower(c);
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static bool parse_quoted(const char **cursor, unsigned char **out, size_t *length)
{
    const char *p = *cursor;
    if (*p != '"') {
        return false;
    }
    ++p;
    size_t capacity = strlen(p) + 1;
    unsigned char *buffer = malloc(capacity);
    size_t used = 0;
    if (!buffer) {
        return false;
    }
    while (*p && *p != '"') {
        int c = (unsigned char)*p++;
        if (c == '\\') {
            if (*p == '\\' || *p == '"') {
                c = (unsigned char)*p++;
            } else if (*p == 'x' && hex_digit(p[1]) >= 0 && hex_digit(p[2]) >= 0) {
                c = hex_digit(p[1]) * 16 + hex_digit(p[2]);
                p += 3;
            } else {
                free(buffer);
                return false;
            }
        }
        buffer[used++] = (unsigned char)c;
    }
    if (*p != '"') {
        free(buffer);
        return false;
    }
    *cursor = p + 1;
    *out = buffer;
    *length = used;
    return true;
}

static bool parse_hex(const char *cursor, const char *end, unsigned char **out, size_t *length)
{
    unsigned char *data = malloc((size_t)(end - cursor) / 2 + 1);
    size_t bytes = 0;
    if (!data) {
        return false;
    }
    while (cursor < end) {
        if (*cursor == ' ' || *cursor == '\t') {
            ++cursor;
            continue;
        }
        int high = hex_digit((unsigned char)cursor[0]);
        int low = high < 0 || cursor + 1 >= end ? -1 : hex_digit((unsigned char)cursor[1]);
        if (low < 0) {
            free(data);
            return false;
        }
        data[bytes++] = (unsigned char)(high * 16 + low);
        cursor += 2;
    }
    *out = data;
    *length = bytes;
    return true;
}

static void text_append(Text *text, const char *data, size_t length)
{
    if (text->failed) {
        return;
    }
    if (text->length + length + 1 > text->capacity) {
        size_t capacity = text->capacity ? text->capacity : 1024;
        while (text->length + length + 1 > capacity) {
            capacity *= 2;
        }
        char *grown = realloc(text->data, capacity);
        if (!grown) {
            text->failed = true;
            return;
        }
        text->data = grown;
        text->capacity = capacity;
    }
    memcpy(text->data + text->length, data, length);
    text->length += length;
    text->data[text->length] = 0;
}

static void text_puts(Text *text, const char *data)
{
    text_append(text, data, strlen(data));
}

static void text_char(Text *text, char c)
{
    text_append(text, &c, 1);
}

static void text_hex(Text *text, const unsigned char *data, size_t bytes)
{
    char digits[4];
    for (size_t i = 0; i < bytes; ++i) {
        snprintf(digits, sizeof digits, i ? " %02x" : "%02x", data[i]);
        text_puts(text, digits);
    }
}

static void text_quoted(Text *text, const unsigned char *data, size_t length)
{
    char escape[5];
    text_char(text, '"');
    for (size_t i = 0; i < length; ++i) {
        unsigned char c = data[i];
        if (c == '\\' || c == '"') {
            text_char(text, '\\');
            text_char(text, (char)c);
        } else if (c >= 0x20 && c < 0x7f) {
            text_char(text, (char)c);
        } else {
            snprintf(escape, sizeof escape, "\\x%02x", c);
            text_puts(text, escape);
        }
    }
    text_char(text, '"');
}

static bool is_blank(int c)
{
    return c == ' ' || c == '\t';
}

static bool bare_safe(const unsigned char *data, size_t length)
{
    if (!length) {
        return true;
    }
    if (is_blank(data[0]) || is_blank(data[length - 1]) || data[0] == '"' || data[0] == ';' ||
        data[0] == '#') {
        return false;
    }
    for (size_t i = 0; i < length; ++i) {
        if (data[i] < 0x20 || data[i] >= 0x7f) {
            return false;
        }
        if ((data[i] == ';' || data[i] == '#') && is_blank(data[i - 1])) {
            return false;
        }
    }
    return true;
}

static bool representable(const RRSchemaField *field, const Value *value, uint32_t *number)
{
    switch (field->kind) {
    case RR_FIELD_FLAG:
        if (value->type != RR_SETTING_BINARY || value->bytes != 1 || value->data[0] > 1) {
            return false;
        }
        *number = value->data[0];
        return true;
    case RR_FIELD_CHOICE:
    case RR_FIELD_SWITCH:
    case RR_FIELD_NUMBER:
        if (field->bytes == 1) {
            if (value->type != RR_SETTING_BINARY || value->bytes != 1) {
                return false;
            }
            *number = value->data[0];
        } else {
            if ((value->type != RR_SETTING_UINT32 && value->type != RR_SETTING_BINARY) || value->bytes != 4) {
                return false;
            }
            *number = rr_le32(value->data);
        }
        if (field->min < 0) return (int32_t)*number >= field->min && (int32_t)*number <= field->max;
        return *number >= (uint32_t)field->min && *number <= (uint32_t)field->max;
    case RR_FIELD_TEXT:
        return value->type == RR_SETTING_STRING && type_valid(value->type, value->data, value->bytes) &&
               (!field->bytes || value->bytes <= field->bytes);
    case RR_FIELD_HEX:
        return value->type == RR_SETTING_BINARY;
    }
    return false;
}

static RRSettingType field_type(const RRSchemaField *field)
{
    switch (field->kind) {
    case RR_FIELD_TEXT:
        return RR_SETTING_STRING;
    case RR_FIELD_CHOICE:
    case RR_FIELD_SWITCH:
    case RR_FIELD_NUMBER:
        return field->bytes == 4 ? RR_SETTING_UINT32 : RR_SETTING_BINARY;
    default:
        return RR_SETTING_BINARY;
    }
}

static void render_field(Text *text, const RRSchemaField *field, const Value *value, uint32_t number)
{
    char digits[16];
    switch (field->kind) {
    case RR_FIELD_FLAG:
        text_puts(text, number ? "true" : "false");
        break;
    case RR_FIELD_CHOICE:
    case RR_FIELD_SWITCH:
        text_puts(text, field->words[number]);
        break;
    case RR_FIELD_NUMBER:
        if (field->min < 0) snprintf(digits, sizeof digits, "%d", (int)(int32_t)number);
        else snprintf(digits, sizeof digits, "%u", (unsigned)number);
        text_puts(text, digits);
        break;
    case RR_FIELD_TEXT:
        if (bare_safe(value->data, value->bytes - 1)) {
            text_append(text, (const char *)value->data, value->bytes - 1);
        } else {
            text_quoted(text, value->data, value->bytes - 1);
        }
        break;
    case RR_FIELD_HEX:
        text_hex(text, value->data, value->bytes);
        break;
    }
}

static bool equal_words(const unsigned char *text, size_t length, const char *word)
{
    size_t word_length = strlen(word);
    if (length != word_length) {
        return false;
    }
    for (size_t i = 0; i < length; ++i) {
        if (tolower(text[i]) != tolower((unsigned char)word[i])) {
            return false;
        }
    }
    return true;
}

static bool parse_integer(const unsigned char *text, size_t length, long long *out)
{
    char buffer[32];
    if (!length || length >= sizeof buffer) {
        return false;
    }
    memcpy(buffer, text, length);
    buffer[length] = 0;
    char *end = NULL;
    errno = 0;
    long long number = strtoll(buffer, &end, 10);
    if (end == buffer || *end) {
        return false;
    }
    if (errno == ERANGE) {
        number = number < 0 ? LLONG_MIN : LLONG_MAX;
    }
    *out = number;
    return true;
}

typedef enum Conversion { CONVERT_BAD, CONVERT_CLEAN, CONVERT_ADJUSTED } Conversion;

static void describe_choices(const RRSchemaField *field, char *out, size_t size)
{
    size_t used = 0;
    out[0] = 0;
    for (int i = field->min; i <= field->max && used < size; ++i) {
        int written = snprintf(out + used, size - used, "%s%s", i == field->min ? "" : ", ", field->words[i]);
        if (written < 0) {
            break;
        }
        used += (size_t)written;
    }
}

static Conversion convert_field(RRSettings *store, unsigned number, const RRSchemaField *field,
                                const unsigned char *text, size_t length,
                                unsigned char **out, size_t *bytes)
{
    static const char *const yes[] = {"true", "yes", "on", "1"};
    static const char *const no[] = {"false", "no", "off", "0"};
    char choices[96];
    long long value = 0;
    Conversion result = CONVERT_CLEAN;
    *out = NULL;
    *bytes = 0;
    switch (field->kind) {
    case RR_FIELD_FLAG: {
        int flag = -1;
        for (size_t i = 0; i < 4 && flag < 0; ++i) {
            if (equal_words(text, length, yes[i])) flag = 1;
            else if (equal_words(text, length, no[i])) flag = 0;
        }
        if (flag < 0) {
            warn(store, "line %u: %s needs true or false, so the value was ignored", number, field->key);
            return CONVERT_BAD;
        }
        value = flag;
        break;
    }
    case RR_FIELD_CHOICE:
    case RR_FIELD_SWITCH:
    case RR_FIELD_NUMBER: {
        bool matched = false;
        if (field->words) {
            for (int i = field->min; i <= field->max && !matched; ++i) {
                if (equal_words(text, length, field->words[i])) {
                    value = i;
                    matched = true;
                }
            }
        }
        for (size_t i = 0; field->kind == RR_FIELD_SWITCH && i < 4 && !matched; ++i) {
            if (equal_words(text, length, yes[i]) || equal_words(text, length, no[i])) {
                value = equal_words(text, length, yes[i]);
                matched = true;
            }
        }
        if (!matched && !parse_integer(text, length, &value)) {
            if (field->words) {
                describe_choices(field, choices, sizeof choices);
                warn(store, "line %u: %s needs one of %s, so the value was ignored", number, field->key, choices);
            } else {
                warn(store, "line %u: %s needs a number from %d to %d, so the value was ignored", number,
                     field->key, field->min, field->max);
            }
            return CONVERT_BAD;
        }
        if (value < field->min || value > field->max) {
            long long clamped = value < field->min ? field->min : field->max;
            warn(store, "line %u: %s %lld is outside %d to %d, using %lld", number, field->key, value,
                 field->min, field->max, clamped);
            value = clamped;
            result = CONVERT_ADJUSTED;
        }
        break;
    }
    case RR_FIELD_TEXT: {
        if (memchr(text, 0, length)) {
            warn(store, "line %u: %s cannot hold a \\x00 byte, so the value was ignored", number, field->key);
            return CONVERT_BAD;
        }
        size_t keep = length;
        if (field->bytes && keep + 1 > field->bytes) {
            keep = field->bytes - 1;
            warn(store, "line %u: %s is longer than %u characters and was cut short", number, field->key,
                 field->bytes - 1);
            result = CONVERT_ADJUSTED;
        }
        *out = malloc(keep + 1);
        if (!*out) {
            return CONVERT_BAD;
        }
        memcpy(*out, text, keep);
        (*out)[keep] = 0;
        *bytes = keep + 1;
        return result;
    }
    case RR_FIELD_HEX: {
        if (!parse_hex((const char *)text, (const char *)text + length, out, bytes)) {
            warn(store, "line %u: %s needs pairs of hex digits, so the value was ignored", number, field->key);
            return CONVERT_BAD;
        }
        return CONVERT_CLEAN;
    }
    }
    *out = malloc(4);
    if (!*out) {
        return CONVERT_BAD;
    }
    uint32_t stored = (uint32_t)value;
    for (unsigned i = 0; i < 4; ++i) {
        (*out)[i] = (unsigned char)(stored >> (8 * i));
    }
    *bytes = field->kind == RR_FIELD_FLAG ? 1 : field->bytes;
    return result;
}

static const RRSchemaField *field_by_key(const char *key, size_t length, size_t section, size_t *index)
{
    size_t first = NONE;
    for (size_t i = 0; i < rr_schema_field_count; ++i) {
        if (equal_words((const unsigned char *)key, length, rr_schema_fields[i].key)) {
            if (first == NONE) first = i;
            if (rr_schema_fields[i].section == section) {
                *index = i;
                return &rr_schema_fields[i];
            }
        }
    }
    /* Keep accepting existing unique keys in other known sections. */
    if (first == NONE) return NULL;
    *index = first;
    return &rr_schema_fields[first];
}

static const RRSchemaField *field_by_value(const char *name)
{
    for (size_t i = 0; i < rr_schema_field_count; ++i) {
        if (!compare_names(rr_schema_fields[i].value, name)) {
            return &rr_schema_fields[i];
        }
    }
    return NULL;
}

static Line *add_line(RRSettings *store, const char *text, LineKind kind)
{
    if (store->line_count == store->line_capacity) {
        size_t capacity = store->line_capacity ? store->line_capacity * 2 : 64;
        Line *lines = realloc(store->lines, capacity * sizeof *lines);
        if (!lines) {
            return NULL;
        }
        store->lines = lines;
        store->line_capacity = capacity;
    }
    Line *line = &store->lines[store->line_count];
    memset(line, 0, sizeof *line);
    line->text = duplicate(text, strlen(text));
    if (!line->text) {
        return NULL;
    }
    line->kind = kind;
    line->region = store->region_count - 1;
    line->field = NONE;
    ++store->line_count;
    return line;
}

static Region *add_region(RRSettings *store, RegionKind kind, size_t section, const char *path)
{
    if (store->region_count == store->region_capacity) {
        size_t capacity = store->region_capacity ? store->region_capacity * 2 : 16;
        Region *regions = realloc(store->regions, capacity * sizeof *regions);
        if (!regions) {
            return NULL;
        }
        store->regions = regions;
        store->region_capacity = capacity;
    }
    Region *region = &store->regions[store->region_count];
    memset(region, 0, sizeof *region);
    region->kind = kind;
    region->section = section;
    region->header = store->line_count;
    region->last = NONE;
    region->notes_end = store->line_count;
    if (path) {
        region->path = duplicate(path, strlen(path));
        if (!region->path) {
            return NULL;
        }
    }
    ++store->region_count;
    return region;
}

static void free_document(RRSettings *store)
{
    for (size_t i = 0; i < store->line_count; ++i) {
        free(store->lines[i].text);
        free(store->lines[i].parsed);
        free(store->lines[i].name);
    }
    free(store->lines);
    store->lines = NULL;
    store->line_count = store->line_capacity = 0;
    for (size_t i = 0; i < store->region_count; ++i) {
        free(store->regions[i].path);
    }
    free(store->regions);
    store->regions = NULL;
    store->region_count = store->region_capacity = 0;
}

static RRStatus begin_document(RRSettings *store)
{
    free_document(store);
    if (!add_region(store, REGION_TOP, NONE, NULL)) {
        return fail(store, RR_ERROR_MEMORY, "out of memory");
    }
    store->regions[0].header = NONE;
    store->regions[0].notes_end = NONE;
    return RR_OK;
}

static RRStatus parse_raw(RRSettings *store, const char *cursor, unsigned number, char **name_out,
                          RRSettingType *type_out, unsigned char **data_out, size_t *bytes_out)
{
    char message[128];
    unsigned char *name = NULL;
    size_t name_length = 0;
    if (!parse_quoted(&cursor, &name, &name_length) || *cursor != '=' || memchr(name, 0, name_length)) {
        free(name);
        snprintf(message, sizeof message, "line %u: malformed value name", number);
        return fail(store, RR_ERROR_CORRUPT_DATA, message);
    }
    ++cursor;
    char *name_text = duplicate((const char *)name, name_length);
    free(name);
    if (!name_text) {
        return fail(store, RR_ERROR_MEMORY, "out of memory");
    }
    bool ok;
    unsigned char *data = NULL;
    size_t bytes = 0;
    RRSettingType type = RR_SETTING_BINARY;
    if (!strncmp(cursor, "string:", 7)) {
        cursor += 7;
        type = RR_SETTING_STRING;
        ok = parse_quoted(&cursor, &data, &bytes) && !*cursor;
    } else if (!strncmp(cursor, "uint32:", 7) || !strncmp(cursor, "binary:", 7)) {
        type = cursor[0] == 'u' ? RR_SETTING_UINT32 : RR_SETTING_BINARY;
        cursor += 7;
        ok = parse_hex(cursor, cursor + strlen(cursor), &data, &bytes);
    } else {
        ok = false;
    }
    if (ok && !type_valid(type, data, bytes)) {
        ok = false;
    }
    if (!ok) {
        free(data);
        free(name_text);
        snprintf(message, sizeof message, "line %u: malformed value data", number);
        return fail(store, RR_ERROR_CORRUPT_DATA, message);
    }
    *name_out = name_text;
    *type_out = type;
    *data_out = data;
    *bytes_out = bytes;
    return RR_OK;
}

static size_t bare_end(const char *text, size_t start)
{
    size_t end = start;
    while (text[end] && !((text[end] == ';' || text[end] == '#') && (end == start || is_blank(text[end - 1])))) {
        ++end;
    }
    while (end > start && is_blank(text[end - 1])) {
        --end;
    }
    return end;
}

static bool extract_value(const char *text, size_t start, size_t *value_start, size_t *value_end,
                          unsigned char **out, size_t *length)
{
    size_t p = start;
    while (is_blank(text[p])) {
        ++p;
    }
    *value_start = p;
    *out = NULL;
    if (text[p] == '"') {
        const char *cursor = text + p;
        if (parse_quoted(&cursor, out, length)) {
            size_t after = (size_t)(cursor - text);
            size_t rest = after;
            while (is_blank(text[rest])) {
                ++rest;
            }
            if (!text[rest] || text[rest] == ';' || text[rest] == '#') {
                *value_end = after;
                return true;
            }
            free(*out);
            *out = NULL;
        }
        *value_end = bare_end(text, p);
        return false;
    }
    *value_end = bare_end(text, p);
    *out = (unsigned char *)duplicate(text + p, *value_end - p);
    *length = *value_end - p;
    return *out != NULL;
}

static void note_comment(RRSettings *store, size_t index)
{
    Region *region = &store->regions[store->lines[index].region];
    if (region->kind != REGION_TOP && region->last == NONE && region->notes_end + 1 == index) {
        region->notes_end = index;
    }
}

static RRStatus parse_header(RRSettings *store, const char *line, const char *start, unsigned number)
{
    char message[128];
    const char *close = strrchr(start, ']');
    const char *tail = close ? close + 1 : NULL;
    while (tail && is_blank(*tail)) {
        ++tail;
    }
    if (!close || (*tail && *tail != ';' && *tail != '#')) {
        warn(store, "line %u: a section header needs a closing ], so the line was ignored", number);
        return add_line(store, line, LINE_TEXT) ? RR_OK : fail(store, RR_ERROR_MEMORY, "out of memory");
    }
    const char *title = start + 1;
    const char *title_end = close;
    while (title < title_end && is_blank(*title)) ++title;
    while (title_end > title && is_blank(title_end[-1])) --title_end;
    size_t length = (size_t)(title_end - title);
    char *name = duplicate(title, length);
    if (!name) {
        return fail(store, RR_ERROR_MEMORY, "out of memory");
    }
    Region *region = NULL;
    if (length >= 5 && !strncmp(name, "HKEY_", 5)) {
        if (!valid_path(name)) {
            free(name);
            snprintf(message, sizeof message, "line %u: invalid key path", number);
            return fail(store, RR_ERROR_CORRUPT_DATA, message);
        }
        if (!ensure_key(store, name)) {
            free(name);
            return fail(store, RR_ERROR_MEMORY, "out of memory");
        }
        region = add_region(store, REGION_KEY, NONE, name);
    } else {
        size_t section = NONE;
        for (size_t i = 0; i < rr_schema_section_count; ++i) {
            if (!compare_names(rr_schema_sections[i].title, name)) {
                section = i;
            }
        }
        if (section == NONE) {
            warn(store, "line %u: rr95 does not know the section [%s], so its lines are kept but not read",
                 number, name);
        }
        region = add_region(store, section == NONE ? REGION_OTHER : REGION_SECTION, section, NULL);
    }
    free(name);
    if (!region || !add_line(store, line, LINE_HEADER)) {
        return fail(store, RR_ERROR_MEMORY, "out of memory");
    }
    return RR_OK;
}

static RRStatus parse_entry(RRSettings *store, const char *line, const char *start, unsigned number)
{
    Region *region = &store->regions[store->region_count - 1];
    if (region->kind == REGION_KEY) {
        char message[128];
        snprintf(message, sizeof message, "line %u: malformed value name", number);
        return fail(store, RR_ERROR_CORRUPT_DATA, message);
    }
    const char *equals = strchr(start, '=');
    size_t key_end = equals ? (size_t)(equals - line) : 0;
    if (region->kind == REGION_TOP || region->kind == REGION_OTHER || !key_end) {
        if (region->kind == REGION_TOP) {
            warn(store, "line %u: a setting outside any section was ignored", number);
        } else if (region->kind == REGION_SECTION) {
            warn(store, "line %u: expected name = value, so the line was ignored", number);
        }
        return add_line(store, line, LINE_TEXT) ? RR_OK : fail(store, RR_ERROR_MEMORY, "out of memory");
    }
    size_t key_start = (size_t)(start - line);
    size_t trimmed = key_end;
    while (trimmed > key_start && is_blank(line[trimmed - 1])) {
        --trimmed;
    }
    size_t index = NONE;
    const RRSchemaField *field = field_by_key(line + key_start, trimmed - key_start, region->section, &index);
    if (!field) {
        if (region->section != RR_SCHEMA_FEATURES) {
            warn(store, "line %u: rr95 does not know the setting %.*s, so it was ignored", number,
                 (int)(trimmed - key_start), line + key_start);
        }
        return add_line(store, line, LINE_TEXT) ? RR_OK : fail(store, RR_ERROR_MEMORY, "out of memory");
    }
    size_t value_start = 0, value_end = 0, length = 0;
    unsigned char *raw = NULL;
    bool extracted = extract_value(line, key_end + 1, &value_start, &value_end, &raw, &length);
    Line *entry = add_line(store, line, LINE_FIELD);
    if (!entry) {
        free(raw);
        return fail(store, RR_ERROR_MEMORY, "out of memory");
    }
    entry->field = index;
    entry->value_start = value_start;
    entry->value_end = value_end;
    region->last = store->line_count - 1;
    if (!extracted) {
        free(raw);
        warn(store, "line %u: the quoted value of %s is not closed properly, so it was ignored", number, field->key);
        return RR_OK;
    }
    unsigned char *data = NULL;
    size_t bytes = 0;
    Conversion conversion = convert_field(store, number, field, raw, length, &data, &bytes);
    free(raw);
    if (conversion == CONVERT_BAD) {
        free(data);
        return RR_OK;
    }
    Key *key = ensure_key(store, RR_SCHEMA_KEY);
    RRStatus status = key ? store_value(key, field->value, field_type(field), data, bytes) : RR_ERROR_MEMORY;
    if (status != RR_OK) {
        free(data);
        return fail(store, status, "out of memory");
    }
    entry = &store->lines[store->line_count - 1];
    entry->clean = conversion == CONVERT_CLEAN;
    if (entry->clean) {
        entry->parsed = data;
        entry->parsed_bytes = bytes;
    } else {
        free(data);
    }
    return RR_OK;
}

static RRStatus parse_document_line(RRSettings *store, char *line, unsigned number)
{
    size_t length = strlen(line);
    if (length && line[length - 1] == '\n') {
        line[--length] = 0;
        if (length && line[length - 1] == '\r') {
            line[--length] = 0;
            if (number == 1) {
                store->crlf = true;
            }
        }
    }
    if (number == 1 && !strncmp(line, "\xef\xbb\xbf", 3)) {
        store->bom = true;
        memmove(line, line + 3, length - 2);
    }
    const char *start = line;
    while (is_blank(*start)) {
        ++start;
    }
    if (!*start || *start == ';' || *start == '#') {
        if (!add_line(store, rr_schema_updated_note(line), LINE_TEXT)) {
            return fail(store, RR_ERROR_MEMORY, "out of memory");
        }
        if (*start) {
            note_comment(store, store->line_count - 1);
        }
        return RR_OK;
    }
    if (*start == '[') {
        return parse_header(store, line, start, number);
    }
    Region *region = &store->regions[store->region_count - 1];
    if (*start == '"') {
        bool raw = region->kind == REGION_KEY ||
                   (region->kind == REGION_SECTION && region->section == RR_SCHEMA_SAVED);
        if (!raw) {
            if (region->kind != REGION_OTHER) {
                warn(store, "line %u: a saved value belongs under [%s], so it was ignored", number,
                     rr_schema_sections[RR_SCHEMA_SAVED].title);
            }
            return add_line(store, line, LINE_TEXT) ? RR_OK : fail(store, RR_ERROR_MEMORY, "out of memory");
        }
        char *name = NULL;
        RRSettingType type;
        unsigned char *data = NULL;
        size_t bytes = 0;
        RRStatus status = parse_raw(store, start, number, &name, &type, &data, &bytes);
        if (status != RR_OK) {
            return status;
        }
        Key *key = ensure_key(store, region->kind == REGION_KEY ? region->path : RR_SCHEMA_KEY);
        status = key ? store_value(key, name, type, data, bytes) : RR_ERROR_MEMORY;
        free(data);
        Line *entry = status == RR_OK ? add_line(store, line, LINE_RAW) : NULL;
        if (!entry) {
            free(name);
            return fail(store, RR_ERROR_MEMORY, "out of memory");
        }
        entry->name = name;
        store->regions[store->region_count - 1].last = store->line_count - 1;
        return RR_OK;
    }
    return parse_entry(store, line, start, number);
}

static bool document_is_friendly(const RRSettings *store)
{
    for (size_t i = 0; i < store->region_count; ++i) {
        if (store->regions[i].kind == REGION_SECTION) {
            return true;
        }
    }
    return false;
}

static RRStatus load_template(RRSettings *store)
{
    RRStatus status = begin_document(store);
    Text text = {0};
    for (size_t i = 0; rr_schema_header[i]; ++i) {
        text_puts(&text, rr_schema_header[i]);
        text_char(&text, '\n');
    }
    for (size_t i = 0; i < rr_schema_section_count; ++i) {
        text_puts(&text, "\n[");
        text_puts(&text, rr_schema_sections[i].title);
        text_puts(&text, "]\n");
        if (rr_schema_sections[i].note) {
            text_puts(&text, rr_schema_sections[i].note);
            text_char(&text, '\n');
        }
    }
    if (text.failed) {
        free(text.data);
        return fail(store, RR_ERROR_MEMORY, "out of memory");
    }
    unsigned number = 0;
    for (char *line = text.data; status == RR_OK && line && *line;) {
        char *newline = strchr(line, '\n');
        char saved = newline[1];
        newline[1] = 0;
        status = parse_document_line(store, line, ++number);
        newline[1] = saved;
        line = newline + 1;
    }
    free(text.data);
    store->crlf = false;
    store->bom = false;
    return status;
}

static void free_contents(RRSettings *store)
{
    for (size_t i = 0; i < store->key_count; ++i) {
        free_key(&store->keys[i]);
    }
    free(store->keys);
    store->keys = NULL;
    store->key_count = store->key_capacity = 0;
    free_document(store);
    for (size_t i = 0; i < store->warning_count; ++i) {
        free(store->warnings[i]);
    }
    store->warning_count = 0;
}

static void destroy(RRSettings *store)
{
    free_contents(store);
    LOCK_FREE(&store->lock);
    free(store->file_path);
    free(store);
}

static RRStatus open_failed(RRSettings *store, RRStatus status, char *error, size_t error_bytes)
{
    if (error && error_bytes) {
        const char *text = store && store->error[0] ? store->error
                           : status == RR_ERROR_MEMORY ? "out of memory"
                           : status == RR_ERROR_ARGUMENT ? "no settings file was named" : "cannot read the file";
        snprintf(error, error_bytes, "%s", text);
    }
    if (store) {
        destroy(store);
    }
    return status;
}

RRStatus rr_settings_open(const char *file_path_utf8, RRSettings **out)
{
    return rr_settings_open_reporting(file_path_utf8, out, NULL, 0);
}

RRStatus rr_settings_open_reporting(const char *file_path_utf8, RRSettings **out, char *error,
                                    size_t error_bytes)
{
    if (error && error_bytes) {
        error[0] = 0;
    }
    if (out) {
        *out = NULL;
    }
    if (!file_path_utf8 || !*file_path_utf8 || !out) {
        return open_failed(NULL, RR_ERROR_ARGUMENT, error, error_bytes);
    }
    RRSettings *store = calloc(1, sizeof *store);
    if (!store) {
        return open_failed(NULL, RR_ERROR_MEMORY, error, error_bytes);
    }
    store->file_path = duplicate(file_path_utf8, strlen(file_path_utf8));
    if (!store->file_path) {
        free(store);
        return open_failed(NULL, RR_ERROR_MEMORY, error, error_bytes);
    }
    LOCK_INIT(&store->lock);
    FILE *file = fopen(file_path_utf8, "rb");
    if (!file) {
        if (errno != ENOENT) {
            snprintf(store->error, sizeof store->error, "cannot read %s: %s", file_path_utf8,
                     strerror(errno));
            return open_failed(store, RR_ERROR_IO, error, error_bytes);
        }
        if (load_template(store) != RR_OK) {
            return open_failed(store, RR_ERROR_MEMORY, error, error_bytes);
        }
        *out = store;
        return RR_OK;
    }
    char line[8192];
    unsigned number = 0;
    RRStatus status = begin_document(store);
    while (status == RR_OK && fgets(line, sizeof line, file)) {
        ++number;
        if (!strchr(line, '\n') && !feof(file)) {
            snprintf(store->error, sizeof store->error, "line %u: longer than %u characters", number,
                     (unsigned)sizeof line - 2);
            status = RR_ERROR_CORRUPT_DATA;
            break;
        }
        status = parse_document_line(store, line, number);
    }
    if (status == RR_OK && ferror(file)) {
        snprintf(store->error, sizeof store->error, "cannot read %s", file_path_utf8);
        status = RR_ERROR_IO;
    }
    fclose(file);
    if (status == RR_OK && !document_is_friendly(store)) {
        bool crlf = store->crlf;
        status = load_template(store);
        store->crlf = crlf;
    }
    if (status != RR_OK) {
        return open_failed(store, status, error, error_bytes);
    }
    *out = store;
    return RR_OK;
}

typedef struct Writer {
    RRSettings *store;
    Text text;
    const char *eol;
    bool blank;
    bool any;
} Writer;

static void emit(Writer *writer, const char *line)
{
    text_puts(&writer->text, line);
    text_puts(&writer->text, writer->eol);
    const char *p = line;
    while (is_blank(*p)) {
        ++p;
    }
    writer->blank = !*p;
    writer->any = true;
}

static void emit_separator(Writer *writer)
{
    if (writer->any && !writer->blank) {
        emit(writer, "");
    }
}

static void emit_raw(Writer *writer, Value *value)
{
    Text line = {0};
    text_quoted(&line, (const unsigned char *)value->name, strlen(value->name));
    if (value->type == RR_SETTING_STRING) {
        text_puts(&line, "=string:");
        text_quoted(&line, value->data, value->bytes);
    } else {
        text_puts(&line, value->type == RR_SETTING_UINT32 ? "=uint32:" : "=binary:");
        text_hex(&line, value->data, value->bytes);
    }
    if (line.failed) {
        writer->text.failed = true;
    } else {
        emit(writer, line.data);
    }
    free(line.data);
    value->emitted = true;
}

static void emit_new_field(Writer *writer, const RRSchemaField *field, Value *value, uint32_t number)
{
    Text line = {0};
    text_puts(&line, field->key);
    text_puts(&line, " =");
    size_t before = line.length;
    text_char(&line, ' ');
    render_field(&line, field, value, number);
    if (line.length == before + 1) {
        line.data[--line.length] = 0;
    }
    if (field->note) {
        do {
            text_char(&line, ' ');
        } while (line.length < NOTE_COLUMN);
        text_puts(&line, "; ");
        text_puts(&line, field->note);
    }
    if (line.failed) {
        writer->text.failed = true;
    } else {
        emit(writer, line.data);
    }
    free(line.data);
    value->emitted = true;
}

static bool friendly_value(const Key *key, const Value *value)
{
    uint32_t number;
    const RRSchemaField *field = compare_names(key->path, RR_SCHEMA_KEY) ? NULL : field_by_value(value->name);
    return field && representable(field, value, &number);
}

static void emit_pending_key(Writer *writer, Key *key)
{
    for (size_t i = 0; i < key->value_count; ++i) {
        if (!key->values[i].emitted && !friendly_value(key, &key->values[i])) {
            emit_raw(writer, &key->values[i]);
        }
    }
}

static void emit_pending_section(Writer *writer, size_t section)
{
    Key *game = find_key(writer->store, RR_SCHEMA_KEY);
    if (!game) {
        return;
    }
    for (size_t i = 0; i < rr_schema_field_count; ++i) {
        const RRSchemaField *field = &rr_schema_fields[i];
        Value *value = find_value(game, field->value);
        uint32_t number = 0;
        if (field->section == section && value && !value->emitted && representable(field, value, &number)) {
            emit_new_field(writer, field, value, number);
        }
    }
    if (section == RR_SCHEMA_SAVED) {
        emit_pending_key(writer, game);
    }
}

static void emit_section_block(Writer *writer, size_t section, bool before_existing)
{
    char header[128];
    emit_separator(writer);
    snprintf(header, sizeof header, "[%s]", rr_schema_sections[section].title);
    emit(writer, header);
    if (rr_schema_sections[section].note) {
        emit(writer, rr_schema_sections[section].note);
    }
    emit_pending_section(writer, section);
    if (before_existing) {
        emit(writer, "");
    }
}

static bool is_descendant(const char *path, const char *ancestor);

static bool has_children(RRSettings *store, const Key *key)
{
    for (size_t i = 0; i < store->key_count; ++i) {
        if (is_descendant(store->keys[i].path, key->path)) {
            return true;
        }
    }
    return false;
}

static Value *line_value(RRSettings *store, const Line *line, const RRSchemaField **field_out, uint32_t *number)
{
    Region *region = &store->regions[line->region];
    *field_out = NULL;
    if (line->kind == LINE_FIELD) {
        const RRSchemaField *field = &rr_schema_fields[line->field];
        Key *game = find_key(store, RR_SCHEMA_KEY);
        Value *value = game ? find_value(game, field->value) : NULL;
        *field_out = field;
        return value && representable(field, value, number) ? value : NULL;
    }
    if (line->kind == LINE_RAW) {
        Key *key = find_key(store, region->kind == REGION_KEY ? region->path : RR_SCHEMA_KEY);
        Value *value = key ? find_value(key, line->name) : NULL;
        return value && !friendly_value(key, value) ? value : NULL;
    }
    return NULL;
}

static void emit_line(Writer *writer, const Line *line)
{
    const RRSchemaField *field = NULL;
    uint32_t number = 0;
    Value *value = line_value(writer->store, line, &field, &number);
    if (line->kind == LINE_FIELD) {
        if (!value) {
            Key *game = find_key(writer->store, RR_SCHEMA_KEY);
            if (!game || !find_value(game, field->value)) {
                emit(writer, line->text);
            }
            return;
        }
        value->emitted = true;
        if (line->clean && line->parsed_bytes == value->bytes && !memcmp(line->parsed, value->data, value->bytes)) {
            emit(writer, line->text);
            return;
        }
        Text rebuilt = {0};
        text_append(&rebuilt, line->text, line->value_start);
        render_field(&rebuilt, field, value, number);
        const char *rest = line->text + line->value_end;
        size_t spaces = strspn(rest, " ");
        if (rest[spaces] && rest[spaces] != '	') {
            size_t old_width = line->value_end - line->value_start;
            size_t new_width = rebuilt.length - line->value_start;
            size_t keep = spaces + old_width > new_width ? spaces + old_width - new_width : 0;
            for (keep = keep ? keep : 1; keep; --keep) {
                text_char(&rebuilt, ' ');
            }
            rest += spaces;
        }
        text_puts(&rebuilt, rest);
        if (rebuilt.failed) {
            writer->text.failed = true;
        } else {
            emit(writer, rebuilt.data);
        }
        free(rebuilt.data);
        return;
    }
    if (line->kind == LINE_RAW) {
        if (value) {
            emit_raw(writer, value);
        }
        return;
    }
    emit(writer, line->text);
}

static void reset_marks(RRSettings *store)
{
    for (size_t i = 0; i < store->key_count; ++i) {
        store->keys[i].region = NONE;
        for (size_t j = 0; j < store->keys[i].value_count; ++j) {
            store->keys[i].values[j].emitted = false;
        }
    }
}

static void mark_covered(RRSettings *store, size_t *section_region)
{
    for (size_t s = 0; s < rr_schema_section_count; ++s) {
        section_region[s] = NONE;
    }
    for (size_t i = 0; i < store->region_count; ++i) {
        Region *region = &store->regions[i];
        if (region->kind == REGION_SECTION && section_region[region->section] == NONE) {
            section_region[region->section] = i;
        } else if (region->kind == REGION_KEY) {
            Key *key = find_key(store, region->path);
            if (key && key->region == NONE) {
                key->region = i;
            }
        }
    }
    for (size_t i = 0; i < store->line_count; ++i) {
        const RRSchemaField *field;
        uint32_t number;
        Value *value = line_value(store, &store->lines[i], &field, &number);
        if (value) {
            value->emitted = true;
        }
    }
}

static void emit_key_header(Writer *writer, const Key *key)
{
    Text header = {0};
    text_char(&header, '[');
    text_puts(&header, key->path);
    text_char(&header, ']');
    emit_separator(writer);
    if (header.failed) {
        writer->text.failed = true;
    } else {
        emit(writer, header.data);
    }
    free(header.data);
}

static void build_document(RRSettings *store, Writer *writer)
{
    size_t section_region[RR_SCHEMA_SAVED + 1];
    reset_marks(store);
    mark_covered(store, section_region);
    size_t anchor = NONE, saved_anchor = NONE;
    for (size_t i = 0; i < store->region_count; ++i) {
        const Region *region = &store->regions[i];
        bool saved = region->kind == REGION_SECTION && region->section == RR_SCHEMA_SAVED;
        if (anchor == NONE && (saved || region->kind == REGION_KEY)) anchor = i;
        if (saved_anchor == NONE && region->kind == REGION_KEY) saved_anchor = i;
    }
    if (store->bom) {
        text_puts(&writer->text, "\xef\xbb\xbf");
    }
    bool dropped = false;
    for (size_t i = 0; i < store->line_count; ++i) {
        const Line *line = &store->lines[i];
        const Region *region = &store->regions[line->region];
        if (line->kind == LINE_HEADER) {
            if (line->region == anchor) {
                for (size_t s = 0; s < RR_SCHEMA_SAVED; ++s) {
                    if (section_region[s] == NONE) {
                        emit_section_block(writer, s, true);
                    }
                }
            }
            if (line->region == saved_anchor && section_region[RR_SCHEMA_SAVED] == NONE) {
                emit_section_block(writer, RR_SCHEMA_SAVED, true);
            }
            dropped = region->kind == REGION_KEY && !find_key(store, region->path);
        }
        if (dropped) {
            continue;
        }
        emit_line(writer, line);
        size_t insert = region->last != NONE ? region->last : region->notes_end;
        if (i != insert) {
            continue;
        }
        if (region->kind == REGION_SECTION && section_region[region->section] == line->region) {
            emit_pending_section(writer, region->section);
        } else if (region->kind == REGION_KEY) {
            Key *key = find_key(store, region->path);
            if (key && key->region == line->region) {
                emit_pending_key(writer, key);
            }
        }
    }
    if (anchor == NONE) {
        for (size_t s = 0; s < RR_SCHEMA_SAVED; ++s) {
            if (section_region[s] == NONE) {
                emit_section_block(writer, s, false);
            }
        }
    }
    if (saved_anchor == NONE && section_region[RR_SCHEMA_SAVED] == NONE) {
        emit_section_block(writer, RR_SCHEMA_SAVED, false);
    }
    for (size_t i = 0; i < store->key_count; ++i) {
        Key *key = &store->keys[i];
        if (key->region != NONE) {
            continue;
        }
        bool game = !compare_names(key->path, RR_SCHEMA_KEY);
        bool children = has_children(store, key);
        if (game ? !key->value_count && !children : key->value_count || !children) {
            emit_key_header(writer, key);
            emit_pending_key(writer, key);
        }
    }
}

static FILE *open_settings_temp(const char *path, bool replace)
{
    if (replace) return fopen(path, "wb");
#ifdef _WIN32
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_BINARY, _S_IREAD | _S_IWRITE);
#else
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0666);
#endif
    if (fd < 0) return NULL;
    FILE *file = fdopen(fd, "wb");
    if (!file) {
        int error = errno;
        close(fd);
        remove(path);
        errno = error;
    }
    return file;
}

static RRStatus write_file_at(const char *path, const void *data, size_t bytes, bool replace,
                              char *error, size_t error_bytes)
{
    if (error && error_bytes) error[0] = 0;
    if (!path || !*path || (bytes && !data)) return RR_ERROR_ARGUMENT;
    size_t length = strlen(path);
    char *temporary = malloc(length + 5);
    if (!temporary) return RR_ERROR_MEMORY;
    memcpy(temporary, path, length);
    memcpy(temporary + length, ".tmp", 5);
    FILE *file = open_settings_temp(temporary, replace);
    if (!file) {
        if (error && error_bytes) snprintf(error, error_bytes, "cannot write %s: %s", temporary, strerror(errno));
        free(temporary);
        return RR_ERROR_IO;
    }
    bool ok = !bytes || fwrite(data, 1, bytes, file) == bytes;
    ok = fflush(file) == 0 && !ferror(file) && ok;
    ok = fclose(file) == 0 && ok;
    RRStatus failure = RR_ERROR_IO;
    if (ok) {
#ifdef _WIN32
        /* Antivirus and the search indexer can hold the file for a moment. */
        DWORD flags = MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0);
        ok = false;
        for (int attempt = 0; attempt < 10 && !ok; ++attempt) {
            if (attempt) Sleep(20);
            ok = MoveFileExA(temporary, path, flags) != 0;
            DWORD code = ok ? 0 : GetLastError();
            if (!replace && (code == ERROR_FILE_EXISTS || code == ERROR_ALREADY_EXISTS)) {
                failure = RR_ERROR_STATE;
                break;
            }
            if (!ok && code != ERROR_SHARING_VIOLATION && code != ERROR_ACCESS_DENIED &&
                code != ERROR_LOCK_VIOLATION) break;
        }
#else
        if (replace) ok = rename(temporary, path) == 0;
        else {
            ok = link(temporary, path) == 0;
            if (ok) remove(temporary);
            else if (errno == EEXIST) failure = RR_ERROR_STATE;
        }
#endif
    }
    if (!ok) {
        if (error && error_bytes) {
            const char *why = failure == RR_ERROR_STATE ? "already exists:" : replace ? "cannot replace" : "cannot create";
            snprintf(error, error_bytes, "%s %s", why, path);
        }
        remove(temporary);
        free(temporary);
        return failure;
    }
    free(temporary);
    return RR_OK;
}

RRStatus rr_settings_write_file(const char *path, const void *data, size_t bytes, char *error, size_t error_bytes)
{
    return write_file_at(path, data, bytes, true, error, error_bytes);
}

static RRStatus write_store(RRSettings *store, const char *path, bool replace)
{
    Writer writer = {store, {0}, store->crlf ? "\r\n" : "\n", false, false};
    build_document(store, &writer);
    if (writer.text.failed) {
        free(writer.text.data);
        return fail(store, RR_ERROR_MEMORY, "out of memory");
    }
    RRStatus status = write_file_at(path, writer.text.data, writer.text.length, replace, store->error,
                                    sizeof store->error);
    free(writer.text.data);
    return status == RR_ERROR_MEMORY ? fail(store, status, "out of memory") : status;
}

RRStatus rr_settings_flush(RRSettings *store)
{
    if (!store) {
        return RR_ERROR_ARGUMENT;
    }
    LOCK(&store->lock);
    RRStatus status = write_store(store, store->file_path, true);
    UNLOCK(&store->lock);
    return status;
}

RRStatus rr_settings_save_as_new(RRSettings *store, const char *path)
{
    if (!store || !path || !*path) return RR_ERROR_ARGUMENT;
    LOCK(&store->lock);
    char *saved_path = duplicate(path, strlen(path));
    RRStatus status = saved_path ? write_store(store, saved_path, false) : fail(store, RR_ERROR_MEMORY, "out of memory");
    if (status == RR_OK) {
        free(store->file_path);
        store->file_path = saved_path;
    } else {
        free(saved_path);
    }
    UNLOCK(&store->lock);
    return status;
}

RRStatus rr_settings_close(RRSettings *store)
{
    if (!store) {
        return RR_ERROR_ARGUMENT;
    }
    RRStatus status = rr_settings_flush(store);
    if (status != RR_OK) {
        return status;
    }
    destroy(store);
    return RR_OK;
}

void rr_settings_discard(RRSettings *store)
{
    if (store) {
        destroy(store);
    }
}

const char *rr_settings_last_error(const RRSettings *store)
{
    return store ? store->error : "no settings store";
}

size_t rr_settings_warning_count(const RRSettings *store)
{
    return store ? store->warning_count : 0;
}

const char *rr_settings_warning(const RRSettings *store, size_t index)
{
    return store && index < store->warning_count ? store->warnings[index] : NULL;
}

RRStatus rr_settings_open_key(RRSettings *store, const char *path, bool create,
                              RRSettingsKey **out)
{
    if (!store || !path || !out) {
        return RR_ERROR_ARGUMENT;
    }
    *out = NULL;
    if (!valid_path(path)) {
        return fail(store, RR_ERROR_ARGUMENT, "invalid key path");
    }
    LOCK(&store->lock);
    Key *key = create ? ensure_key(store, path) : find_key(store, path);
    RRStatus status = RR_OK;
    if (!key) {
        status = create ? fail(store, RR_ERROR_MEMORY, "out of memory")
                        : fail(store, RR_ERROR_NOT_FOUND, "key not found");
    } else {
        RRSettingsKey *handle = malloc(sizeof *handle);
        char *copy = duplicate(key->path, strlen(key->path));
        if (!handle || !copy) {
            free(handle);
            free(copy);
            status = fail(store, RR_ERROR_MEMORY, "out of memory");
        } else {
            handle->store = store;
            handle->path = copy;
            *out = handle;
        }
    }
    UNLOCK(&store->lock);
    return status;
}

void rr_settings_close_key(RRSettingsKey *handle)
{
    if (handle) {
        free(handle->path);
        free(handle);
    }
}

static RRStatus copy_out(const void *source, size_t bytes, void *data, size_t *capacity)
{
    if (!data) {
        *capacity = bytes;
        return RR_OK;
    }
    if (*capacity < bytes) {
        *capacity = bytes;
        return RR_ERROR_BUFFER_SIZE;
    }
    memcpy(data, source, bytes);
    *capacity = bytes;
    return RR_OK;
}

RRStatus rr_settings_get(RRSettingsKey *handle, const char *name, RRSettingType *type,
                         void *data, size_t *bytes)
{
    if (!handle || !name || !bytes) {
        return RR_ERROR_ARGUMENT;
    }
    RRSettings *store = handle->store;
    LOCK(&store->lock);
    RRStatus status;
    Key *key = find_key(store, handle->path);
    Value *value = key ? find_value(key, name) : NULL;
    if (!value) {
        status = fail(store, RR_ERROR_NOT_FOUND, key ? "value not found" : "key deleted");
    } else {
        if (type) {
            *type = value->type;
        }
        status = copy_out(value->data, value->bytes, data, bytes);
    }
    UNLOCK(&store->lock);
    return status;
}

RRStatus rr_settings_set(RRSettingsKey *handle, const char *name, RRSettingType type,
                         const void *data, size_t bytes)
{
    if (!handle || !name || (!data && bytes)) {
        return RR_ERROR_ARGUMENT;
    }
    RRSettings *store = handle->store;
    if (!type_valid(type, data, bytes)) {
        return fail(store, RR_ERROR_ARGUMENT, "value bytes do not match the setting type");
    }
    LOCK(&store->lock);
    RRStatus status;
    Key *key = find_key(store, handle->path);
    if (!key) {
        status = fail(store, RR_ERROR_NOT_FOUND, "key deleted");
    } else {
        status = store_value(key, name, type, data, bytes);
        if (status != RR_OK) {
            fail(store, status, "out of memory");
        }
    }
    UNLOCK(&store->lock);
    return status;
}

RRStatus rr_settings_delete_value(RRSettingsKey *handle, const char *name)
{
    if (!handle || !name) return RR_ERROR_ARGUMENT;
    RRSettings *store = handle->store;
    LOCK(&store->lock);
    Key *key = find_key(store, handle->path);
    Value *value = key ? find_value(key, name) : NULL;
    RRStatus status = value ? RR_OK : RR_ERROR_NOT_FOUND;
    if (value) {
        size_t index = (size_t)(value - key->values);
        free(value->name);
        free(value->data);
        memmove(value, value + 1, (key->value_count - index - 1) * sizeof *value);
        --key->value_count;
    }
    UNLOCK(&store->lock);
    return status;
}

static bool is_descendant(const char *path, const char *ancestor)
{
    size_t length = strlen(ancestor);
    if (strlen(path) <= length || path[length] != '\\') {
        return false;
    }
    for (size_t i = 0; i < length; ++i) {
        if (tolower((unsigned char)path[i]) != tolower((unsigned char)ancestor[i])) {
            return false;
        }
    }
    return true;
}

RRStatus rr_settings_delete_key(RRSettings *store, const char *path)
{
    if (!store || !path) {
        return RR_ERROR_ARGUMENT;
    }
    LOCK(&store->lock);
    RRStatus status = RR_OK;
    if (!find_key(store, path)) {
        status = fail(store, RR_ERROR_NOT_FOUND, "key not found");
    } else {
        size_t kept = 0;
        for (size_t i = 0; i < store->key_count; ++i) {
            Key *key = &store->keys[i];
            if (!compare_names(key->path, path) || is_descendant(key->path, path)) {
                free_key(key);
            } else {
                store->keys[kept++] = *key;
            }
        }
        store->key_count = kept;
    }
    UNLOCK(&store->lock);
    return status;
}

RRStatus rr_settings_enum_key(RRSettingsKey *handle, size_t index, char *name, size_t *name_bytes)
{
    if (!handle || !name_bytes) {
        return RR_ERROR_ARGUMENT;
    }
    RRSettings *store = handle->store;
    LOCK(&store->lock);
    RRStatus status = fail(store, RR_ERROR_NOT_FOUND, "no more keys");
    if (!find_key(store, handle->path)) {
        status = fail(store, RR_ERROR_NOT_FOUND, "key deleted");
    } else {
        size_t seen = 0;
        size_t prefix = strlen(handle->path);
        for (size_t i = 0; i < store->key_count; ++i) {
            const char *path = store->keys[i].path;
            if (is_descendant(path, handle->path) && !strchr(path + prefix + 1, '\\')) {
                if (seen++ == index) {
                    const char *child = path + prefix + 1;
                    status = copy_out(child, strlen(child) + 1, name, name_bytes);
                    break;
                }
            }
        }
    }
    UNLOCK(&store->lock);
    return status;
}

RRStatus rr_settings_enum_value(RRSettingsKey *handle, size_t index, char *name, size_t *name_bytes,
                                RRSettingType *type, void *data, size_t *data_bytes)
{
    if (!handle || !name_bytes) {
        return RR_ERROR_ARGUMENT;
    }
    RRSettings *store = handle->store;
    LOCK(&store->lock);
    RRStatus status;
    Key *key = find_key(store, handle->path);
    if (!key) {
        status = fail(store, RR_ERROR_NOT_FOUND, "key deleted");
    } else if (index >= key->value_count) {
        status = fail(store, RR_ERROR_NOT_FOUND, "no more values");
    } else {
        Value *value = &key->values[index];
        size_t name_capacity = *name_bytes;
        size_t data_capacity = data_bytes ? *data_bytes : 0;
        bool name_fits = !name || name_capacity >= strlen(value->name) + 1;
        bool data_fits = !data || data_capacity >= value->bytes;
        *name_bytes = strlen(value->name) + 1;
        if (data_bytes) {
            *data_bytes = value->bytes;
        }
        if (type) {
            *type = value->type;
        }
        if (!name_fits || !data_fits) {
            status = fail(store, RR_ERROR_BUFFER_SIZE, "buffer too small");
        } else {
            if (name) {
                memcpy(name, value->name, *name_bytes);
            }
            if (data && value->bytes) {
                memcpy(data, value->data, value->bytes);
            }
            status = RR_OK;
        }
    }
    UNLOCK(&store->lock);
    return status;
}
