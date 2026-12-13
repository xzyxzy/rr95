/* Bake Windows fonts for personal use. Road Rash supplies its own fonts at runtime. */
#include <windows.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fontbake_core.h"

typedef struct KeyList {
    GdiFontKey *keys;
    size_t count, capacity;
} KeyList;

static bool add_key(KeyList *list, const GdiFontKey *key)
{
    if (gdi_game_face(key->log.face)) return true;
    for (size_t i = 0; i < list->count; ++i)
        if (gdi_same_key(&list->keys[i], key)) return true;
    if (list->count == list->capacity) {
        size_t capacity = list->capacity ? list->capacity * 2 : 64;
        GdiFontKey *grown = realloc(list->keys, capacity * sizeof *grown);
        if (!grown) return false;
        list->keys = grown;
        list->capacity = capacity;
    }
    list->keys[list->count++] = *key;
    return true;
}

static GdiFontKey game_key(const char *face, int height, int weight, int charset, int pitch, int quality_class,
                           int num, int den)
{
    GdiFontKey key;
    memset(&key, 0, sizeof key);
    snprintf(key.log.face, sizeof key.log.face, "%s", face);
    key.log.height = height;
    key.log.weight = weight;
    key.log.char_set = (uint8_t)charset;
    key.log.out_precision = OUT_TT_PRECIS;
    key.log.pitch_and_family = (uint8_t)pitch;
    key.quality_class = (uint8_t)quality_class;
    key.scale_num = num;
    key.scale_den = den;
    return key;
}

static void standard_keys(KeyList *list)
{
    static const struct {
        const char *face;
        int height, weight, charset, pitch;
    } menu[] = {
        {"MS Sans Serif", 16, 400, 0, 0x24},
        {"New Courier Bold", 18, 700, 0, 5}, {"Arial", 15, 0, 0, 4}, {"Wingdings", 18, 400, 2, 4},
        {"Arial Narrow", 36, 700, 0, 4}, {"Arial Narrow", 30, 700, 0, 4},
    };
    for (size_t i = 0; i < sizeof menu / sizeof menu[0]; ++i) {
        GdiFontKey key = game_key(menu[i].face, menu[i].height, menu[i].weight, menu[i].charset, menu[i].pitch, GDI_MONO, 1, 1);
        add_key(list, &key);
    }
    /* Sharp splash text at 480, 720, 768, 800, 840, 900 and 1080 pixels tall. */
    static const int splash[] = {30, 36, 45, 54, 48, 58, 50, 60, 52, 53, 63, 56, 68, 67, 81};
    for (size_t i = 0; i < sizeof splash / sizeof splash[0]; ++i) {
        GdiFontKey key = game_key("Arial Narrow", splash[i], FW_BOLD, 0, 4, GDI_GRAY, 1, 1);
        add_key(list, &key);
    }
    static const struct {
        const char *face;
        int height, charset, pitch;
    } race[] = {
        {"Wingdings", 0x12, 2, 4}, {"Wingdings", 0x0c, 2, 4}, {"Arial", 0x0f, 0, 4}, {"New Courier", 0x0f, 0, 5},
        {"Small Fonts", 0x0a, 0, 4}, {"New Courier", 0x0d, 0, 5},
    };
    static const int scales[][2] = {{1, 1}, {9, 8}, {3, 2}, {9, 4}};
    for (size_t i = 0; i < sizeof race / sizeof race[0]; ++i)
        for (size_t s = 0; s < sizeof scales / sizeof scales[0]; ++s) {
            GdiFontKey key = game_key(race[i].face, race[i].height, FW_NORMAL, race[i].charset, race[i].pitch, GDI_MONO,
                                      scales[s][0], scales[s][1]);
            add_key(list, &key);
        }
}

static bool read_keys(KeyList *list, const char *path)
{
    FILE *in = fopen(path, "r");
    if (!in) return false;
    char line[512];
    while (fgets(line, sizeof line, in)) {
        line[strcspn(line, "\r\n")] = 0;
        const char *text = strstr(line, "fonts: ") ? strrchr(line, ':') : NULL;
        text = text ? text + 1 + (text[1] == ' ') : line;
        GdiFontKey key;
        if (text[0] && gdi_parse_key(text, &key)) add_key(list, &key);
    }
    fclose(in);
    return true;
}

static bool read_file(const char *path, uint8_t **data, size_t *size)
{
    FILE *in = fopen(path, "rb");
    if (!in) return false;
    fseek(in, 0, SEEK_END);
    long length = ftell(in);
    fseek(in, 0, SEEK_SET);
    *data = length > 0 ? malloc((size_t)length) : NULL;
    bool ok = *data && fread(*data, 1, (size_t)length, in) == (size_t)length;
    fclose(in);
    *size = ok ? (size_t)length : 0;
    return ok;
}

int main(int argc, char **argv)
{
    const char *out = NULL, *merge = NULL;
    int verify = 0;
    KeyList keys = {0};
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--out") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(argv[i], "--merge") && i + 1 < argc) merge = argv[++i];
        else if (!strcmp(argv[i], "--keys") && i + 1 < argc) {
            if (!read_keys(&keys, argv[++i])) fprintf(stderr, "cannot read %s\n", argv[i]);
        } else if (!strcmp(argv[i], "--standard")) standard_keys(&keys);
        else if (!strcmp(argv[i], "--verify") && i + 1 < argc) verify = atoi(argv[++i]);
        else {
            fputs("usage: rr95-fontbake --out <file> [--standard]\n"
                  "                     [--keys <rr95.log or key list>]... [--merge <old file>] [--verify <strings>]\n"
                  "The file holds glyphs of Windows fonts. It is for your own use only:\n"
                  "never share or redistribute it.\n",
                  stderr);
            return 2;
        }
    }
    if (!out) {
        fputs("--out is required\n", stderr);
        return 2;
    }
    BakeRecord *records = NULL;
    size_t count = 0;
    if (merge) {
        uint8_t *data = NULL;
        size_t size = 0;
        if (!read_file(merge, &data, &size) || !gdi_unpack_fonts(&data, &size) ||
            !fontbake_read(data, size, &records, &count)) {
            fprintf(stderr, "cannot read %s\n", merge);
            return 1;
        }
        free(data);
        /* Older files also contain the game's own fonts. */
        size_t kept = 0;
        for (size_t i = 0; i < count; ++i) {
            if (gdi_game_face(records[i].key.log.face)) free(records[i].data);
            else records[kept++] = records[i];
        }
        count = kept;
    }
    int failed = 0;
    for (size_t i = 0; i < keys.count; ++i) {
        bool present = false;
        for (size_t r = 0; r < count && !present; ++r) present = gdi_same_key(&records[r].key, &keys.keys[i]);
        if (present) continue;
        char line[256], error[256] = {0};
        gdi_format_key(&keys.keys[i], line, sizeof line);
        BakeRecord record;
        if (!fontbake_record(&keys.keys[i], &record, error, sizeof error)) {
            fprintf(stderr, "bake failed: %s: %s\n", line, error);
            ++failed;
            continue;
        }
        if (verify && !fontbake_verify(&record, verify, error, sizeof error)) {
            fprintf(stderr, "check failed: %s: %s\n", line, error);
            ++failed;
        }
        BakeRecord *grown = realloc(records, (count + 1) * sizeof *grown);
        if (!grown) return 1;
        records = grown;
        records[count++] = record;
        printf("baked %s (%zu bytes)\n", line, record.size);
    }
    uint8_t *file = NULL;
    size_t size = 0;
    if (!fontbake_write(records, count, &file, &size)) return 1;
    if (!fontbake_pack(&file, &size)) {
        fputs("Cannot compress font file (64 MiB limit).\n", stderr);
        return 1;
    }
    FILE *o = fopen(out, "wb");
    if (!o || fwrite(file, 1, size, o) != size) {
        fprintf(stderr, "cannot write %s\n", out);
        return 1;
    }
    fclose(o);
    printf("%zu fonts, %zu bytes in %s, %d failed\n", count, size, out, failed);
    fontbake_free(records, count);
    free(file);
    free(keys.keys);
    return failed ? 1 : 0;
}
