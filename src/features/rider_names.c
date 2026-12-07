#include "rider_names.h"

#include <stdio.h>
#include <string.h>

static const struct {
    unsigned short code;
    unsigned char byte;
} cp1252_high[] = {
    {0x20ac, 0x80}, {0x201a, 0x82}, {0x0192, 0x83}, {0x201e, 0x84}, {0x2026, 0x85}, {0x2020, 0x86}, {0x2021, 0x87},
    {0x02c6, 0x88}, {0x2030, 0x89}, {0x0160, 0x8a}, {0x2039, 0x8b}, {0x0152, 0x8c}, {0x017d, 0x8e}, {0x2018, 0x91},
    {0x2019, 0x92}, {0x201c, 0x93}, {0x201d, 0x94}, {0x2022, 0x95}, {0x2013, 0x96}, {0x2014, 0x97}, {0x02dc, 0x98},
    {0x2122, 0x99}, {0x0161, 0x9a}, {0x203a, 0x9b}, {0x0153, 0x9c}, {0x017e, 0x9e}, {0x0178, 0x9f},
};

static int fold(unsigned char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 0xc0 && c <= 0xde && c != 0xd7) ? c + 0x20 : c;
}

bool rr_rider_names_same(const char *a, const char *b)
{
    if (!a || !b) return false;
    while (*a && fold((unsigned char)*a) == fold((unsigned char)*b)) ++a, ++b;
    return !*a && !*b;
}

static size_t utf8_sequence(const unsigned char *p, size_t n, unsigned long *code)
{
    unsigned long value;
    size_t need;
    if (p[0] < 0x80) {
        *code = p[0];
        return 1;
    }
    if (p[0] >= 0xc2 && p[0] <= 0xdf) need = 1, value = p[0] & 0x1f;
    else if (p[0] >= 0xe0 && p[0] <= 0xef) need = 2, value = p[0] & 0x0f;
    else if (p[0] >= 0xf0 && p[0] <= 0xf4) need = 3, value = p[0] & 0x07;
    else return 0;
    if (need >= n) return 0;
    for (size_t i = 1; i <= need; ++i) {
        if ((p[i] & 0xc0) != 0x80) return 0;
        value = value << 6 | (p[i] & 0x3f);
    }
    if ((need == 2 && value < 0x800) || (need == 3 && (value < 0x10000 || value > 0x10ffff)) ||
        (value >= 0xd800 && value <= 0xdfff))
        return 0;
    *code = value;
    return need + 1;
}

static bool utf8_text(const unsigned char *p, size_t n)
{
    unsigned long code;
    for (size_t i = 0, step; i < n; i += step)
        if (!(step = utf8_sequence(p + i, n - i, &code))) return false;
    return true;
}

static int cp1252(unsigned long code)
{
    if (code < 0x80 || (code >= 0xa0 && code <= 0xff)) return (int)code;
    for (size_t i = 0; i < sizeof cp1252_high / sizeof *cp1252_high; ++i)
        if (cp1252_high[i].code == code) return cp1252_high[i].byte;
    return code < 0xa0 ? -1 : '?';
}

static void keep(RRRiderNames *out, const char *name, const char *const *taken, int taken_count)
{
    for (int i = 0; i < taken_count; ++i)
        if (rr_rider_names_same(taken[i], name)) {
            ++out->repeats;
            return;
        }
    for (int i = 0; i < out->count; ++i)
        if (rr_rider_names_same(out->names[i], name)) {
            ++out->repeats;
            return;
        }
    strcpy(out->names[out->count++], name);
}

int rr_rider_names_parse(const char *text, size_t length, const char *const *taken, int taken_count, RRRiderNames *out)
{
    out->count = out->repeats = 0;
    if (!text) return 0;
    const unsigned char *p = (const unsigned char *)text;
    if (length >= 3 && p[0] == 0xef && p[1] == 0xbb && p[2] == 0xbf) p += 3, length -= 3;
    bool utf8 = utf8_text(p, length);
    char line[RR_RIDER_NAME_CHARS + 1];
    size_t used = 0;
    bool gap = false;
    for (size_t i = 0; i <= length && out->count < RR_RIDER_NAMES_MAX;) {
        if (i == length || p[i] == '\n' || p[i] == '\r') {
            while (used && line[used - 1] == ' ') --used;
            line[used] = 0;
            if (used) keep(out, line, taken, taken_count);
            used = 0;
            gap = false;
            ++i;
            continue;
        }
        unsigned long code = p[i];
        size_t step = utf8 ? utf8_sequence(p + i, length - i, &code) : 1;
        i += step ? step : 1;
        int c = utf8 ? cp1252(code) : (int)code;
        if (c == ' ' || c == '\t') {
            gap = used > 0;
            continue;
        }
        if (c < 0x20 || c == 0x7f) continue;
        if (gap && used < RR_RIDER_NAME_CHARS) line[used++] = ' ';
        gap = false;
        if (used < RR_RIDER_NAME_CHARS) line[used++] = (char)c;
    }
    return out->count;
}

int rr_rider_names_load(const char *path, const char *const *taken, int taken_count, RRRiderNames *out)
{
    static char text[RR_RIDER_NAMES_FILE_BYTES];
    out->count = out->repeats = 0;
    FILE *file = path ? fopen(path, "rb") : NULL;
    if (!file) return -1;
    size_t length = fread(text, 1, sizeof text, file);
    bool more = length == sizeof text && fgetc(file) != EOF;
    fclose(file);
    if (more)
        while (length && text[length - 1] != '\n' && text[length - 1] != '\r') --length;
    return rr_rider_names_parse(text, length, taken, taken_count, out);
}
