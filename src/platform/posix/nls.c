#include "internal.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "system_alloc.h"

static const uint16_t cp1252_high[32] = {
    0x20ac, 0x0081, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160, 0x2039, 0x0152,
    0x008d, 0x017d, 0x008f, 0x0090, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x02dc, 0x2122,
    0x0161, 0x203a, 0x0153, 0x009d, 0x017e, 0x0178,
};

UINT WINAPI GetACP(void)
{
    return 1252;
}

UINT WINAPI GetOEMCP(void)
{
    return 437;
}

typedef struct LocaleName {
    LANGID id;
    const char *language;
    const char *country;
    const char *abbreviation;
    const char *english;
    bool metric;
} LocaleName;

static const LocaleName locale_names[] = {
    {0x0409, "en", "US", "ENU", "English", false},
    {0x0809, "en", "GB", "ENG", "English", true},
    {0x0c09, "en", "AU", "ENA", "English", true},
    {0x1009, "en", "CA", "ENC", "English", true},
    {0x1409, "en", "NZ", "ENZ", "English", true},
    {0x1809, "en", "IE", "ENI", "English", true},
    {0x040c, "fr", "FR", "FRA", "French", true},
    {0x080c, "fr", "BE", "FRB", "French", true},
    {0x0c0c, "fr", "CA", "FRC", "French", true},
    {0x100c, "fr", "CH", "FRS", "French", true},
    {0x0407, "de", "DE", "DEU", "German", true},
    {0x0807, "de", "CH", "DES", "German", true},
    {0x0c07, "de", "AT", "DEA", "German", true},
    {0x0410, "it", "IT", "ITA", "Italian", true},
    {0x0810, "it", "CH", "ITS", "Italian", true},
    {0x040a, "es", "ES", "ESP", "Spanish", true},
    {0x080a, "es", "MX", "ESM", "Spanish", true},
    {0x0c0a, "es", "ES", "ESN", "Spanish", true},
    {0x040b, "fi", "FI", "FIN", "Finnish", true},
    {0x041d, "sv", "SE", "SVE", "Swedish", true},
    {0x0413, "nl", "NL", "NLD", "Dutch", true},
    {0x0416, "pt", "BR", "PTB", "Portuguese", true},
    {0x0816, "pt", "PT", "PTG", "Portuguese", true},
    {0x0411, "ja", "JP", "JPN", "Japanese", true},
    {0x0406, "da", "DK", "DAN", "Danish", true},
    {0x0414, "nb", "NO", "NOR", "Norwegian", true},
    {0x0415, "pl", "PL", "PLK", "Polish", true},
    {0x0419, "ru", "RU", "RUS", "Russian", true},
    {0x0405, "cs", "CZ", "CSY", "Czech", true},
    {0x040e, "hu", "HU", "HUN", "Hungarian", true},
    {0x041d, "sv", "SE", "SVE", "Swedish", true},
    {0x0413, "nl", "NL", "NLD", "Dutch", true},
    {0x0408, "el", "GR", "ELL", "Greek", true},
    {0x041f, "tr", "TR", "TRK", "Turkish", true},
    {0x0412, "ko", "KR", "KOR", "Korean", true},
    {0x0804, "zh", "CN", "CHS", "Chinese", true},
    {0x0404, "zh", "TW", "CHT", "Chinese", true},
};

static const LocaleName *locale_by_id(LANGID id)
{
    for (size_t i = 0; i < sizeof locale_names / sizeof locale_names[0]; ++i) {
        if (locale_names[i].id == id) return &locale_names[i];
    }
    for (size_t i = 0; i < sizeof locale_names / sizeof locale_names[0]; ++i) {
        if (PRIMARYLANGID(locale_names[i].id) == PRIMARYLANGID(id)) return &locale_names[i];
    }
    return &locale_names[0];
}

static LANGID environment_language(void)
{
    static LANGID cached;
    if (cached) return cached;
    const char *value = getenv("RR95_LOCALE");
    if (!value || !*value) value = getenv("LC_ALL");
    if (!value || !*value) value = getenv("LC_MESSAGES");
    if (!value || !*value) value = getenv("LANG");
    cached = 0x0409;
    if (value && strlen(value) >= 2 && isalpha((unsigned char)value[0]) && isalpha((unsigned char)value[1])) {
        char language[3] = {(char)tolower((unsigned char)value[0]), (char)tolower((unsigned char)value[1]), 0};
        char country[3] = {0, 0, 0};
        if (value[2] == '_' && isalpha((unsigned char)value[3]) && isalpha((unsigned char)value[4])) {
            country[0] = (char)toupper((unsigned char)value[3]);
            country[1] = (char)toupper((unsigned char)value[4]);
        }
        const LocaleName *first = NULL;
        for (size_t i = 0; i < sizeof locale_names / sizeof locale_names[0]; ++i) {
            if (strcmp(locale_names[i].language, language)) continue;
            if (!first) first = &locale_names[i];
            if (country[0] && !strcmp(locale_names[i].country, country)) {
                first = &locale_names[i];
                break;
            }
        }
        if (first) cached = first->id;
    }
    return cached;
}

RR95_WEAK LCID WINAPI GetThreadLocale(void)
{
    return MAKELCID(environment_language(), SORT_DEFAULT);
}

BOOL WINAPI SetThreadLocale(LCID locale)
{
    (void)locale;
    return TRUE;
}

LCID WINAPI GetUserDefaultLCID(void)
{
    return GetThreadLocale();
}

LCID WINAPI GetSystemDefaultLCID(void)
{
    return GetThreadLocale();
}

LANGID WINAPI GetUserDefaultLangID(void)
{
    return environment_language();
}

LANGID WINAPI GetSystemDefaultLangID(void)
{
    return environment_language();
}

LANGID WINAPI GetUserDefaultUILanguage(void)
{
    return environment_language();
}

LANGID WINAPI GetSystemDefaultUILanguage(void)
{
    return environment_language();
}

static LANGID resolve_locale(LCID locale)
{
    LANGID id = LANGIDFROMLCID(locale);
    if (locale == LOCALE_USER_DEFAULT || locale == LOCALE_SYSTEM_DEFAULT || locale == LOCALE_NEUTRAL || !id ||
        id == LANG_USER_DEFAULT || id == LANG_SYSTEM_DEFAULT) {
        return environment_language();
    }
    return id;
}

static int copy_info(const char *value, LPSTR data, int size)
{
    int length = (int)strlen(value) + 1;
    if (!size) return length;
    if (!data || length > size) {
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return 0;
    }
    memcpy(data, value, (size_t)length);
    return length;
}

int WINAPI GetLocaleInfoA(LCID locale, LCTYPE type, LPSTR data, int size)
{
    const LocaleName *name = locale_by_id(resolve_locale(locale));
    char buffer[32];
    switch (type & 0xffff) {
    case LOCALE_ILANGUAGE:
        snprintf(buffer, sizeof buffer, "%04x", name->id);
        return copy_info(buffer, data, size);
    case LOCALE_SABBREVLANGNAME: return copy_info(name->abbreviation, data, size);
    case LOCALE_SENGLANGUAGE:
    case LOCALE_SLANGUAGE:
    case LOCALE_SNATIVELANGNAME: return copy_info(name->english, data, size);
    case LOCALE_SISO639LANGNAME: return copy_info(name->language, data, size);
    case LOCALE_SISO3166CTRYNAME: return copy_info(name->country, data, size);
    case LOCALE_IMEASURE: return copy_info(name->metric ? "0" : "1", data, size);
    case LOCALE_SDECIMAL: return copy_info(PRIMARYLANGID(name->id) == LANG_ENGLISH ? "." : ",", data, size);
    case LOCALE_STHOUSAND:
        return copy_info(PRIMARYLANGID(name->id) == LANG_ENGLISH ? "," : PRIMARYLANGID(name->id) == LANG_FRENCH ? " " : ".",
                         data, size);
    case LOCALE_SLIST: return copy_info(PRIMARYLANGID(name->id) == LANG_ENGLISH ? "," : ";", data, size);
    default:
        SetLastError(ERROR_INVALID_FLAGS);
        return 0;
    }
}

static int format_result(const char *text, LPSTR out, int size)
{
    int length = (int)strlen(text) + 1;
    if (!size) return length;
    if (!out || length > size) {
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return 0;
    }
    memcpy(out, text, (size_t)length);
    return length;
}

int WINAPI GetDateFormatA(LCID locale, DWORD flags, const SYSTEMTIME *date, LPCSTR format, LPSTR out, int size)
{
    (void)format;
    SYSTEMTIME now;
    if (!date) {
        GetLocalTime(&now);
        date = &now;
    }
    const LocaleName *name = locale_by_id(resolve_locale(locale));
    char text[64];
    if (name->id == 0x0409) {
        snprintf(text, sizeof text, "%u/%u/%04u", date->wMonth, date->wDay, date->wYear);
    } else if (PRIMARYLANGID(name->id) == LANG_GERMAN || PRIMARYLANGID(name->id) == LANG_FINNISH) {
        snprintf(text, sizeof text, "%02u.%02u.%04u", date->wDay, date->wMonth, date->wYear);
    } else {
        snprintf(text, sizeof text, "%02u/%02u/%04u", date->wDay, date->wMonth, date->wYear);
    }
    (void)flags;
    return format_result(text, out, size);
}

int WINAPI GetTimeFormatA(LCID locale, DWORD flags, const SYSTEMTIME *time, LPCSTR format, LPSTR out, int size)
{
    (void)format;
    SYSTEMTIME now;
    if (!time) {
        GetLocalTime(&now);
        time = &now;
    }
    const LocaleName *name = locale_by_id(resolve_locale(locale));
    char text[64];
    bool seconds = !(flags & TIME_NOSECONDS);
    if (name->id == 0x0409 && !(flags & TIME_FORCE24HOURFORMAT)) {
        unsigned hour = time->wHour % 12 ? time->wHour % 12 : 12;
        if (seconds) {
            snprintf(text, sizeof text, "%u:%02u:%02u %s", hour, time->wMinute, time->wSecond,
                     time->wHour < 12 ? "AM" : "PM");
        } else {
            snprintf(text, sizeof text, "%u:%02u %s", hour, time->wMinute, time->wHour < 12 ? "AM" : "PM");
        }
    } else if (seconds) {
        snprintf(text, sizeof text, "%02u:%02u:%02u", time->wHour, time->wMinute, time->wSecond);
    } else {
        snprintf(text, sizeof text, "%02u:%02u", time->wHour, time->wMinute);
    }
    return format_result(text, out, size);
}

static int decode_utf8(const unsigned char *p, int available, uint32_t *code)
{
    if (p[0] < 0x80) {
        *code = p[0];
        return 1;
    }
    int extra = (p[0] & 0xe0) == 0xc0 ? 1 : (p[0] & 0xf0) == 0xe0 ? 2 : (p[0] & 0xf8) == 0xf0 ? 3 : -1;
    if (extra < 0 || extra >= available) return -1;
    uint32_t value = p[0] & (extra == 1 ? 0x1f : extra == 2 ? 0x0f : 0x07);
    for (int i = 1; i <= extra; ++i) {
        if ((p[i] & 0xc0) != 0x80) return -1;
        value = (value << 6) | (p[i] & 0x3f);
    }
    static const uint32_t minimum[4] = {0, 0x80, 0x800, 0x10000};
    if (value < minimum[extra] || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) return -1;
    *code = value;
    return extra + 1;
}

int WINAPI MultiByteToWideChar(UINT code_page, DWORD flags, LPCSTR source, int source_bytes, LPWSTR out,
                               int out_chars)
{
    if (!source || out_chars < 0 || (out_chars && !out)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    int length = source_bytes < 0 ? (int)strlen(source) + 1 : source_bytes;
    const unsigned char *p = (const unsigned char *)source;
    int written = 0;
    for (int i = 0; i < length;) {
        uint32_t code;
        int used;
        if (code_page == CP_UTF8) {
            used = decode_utf8(p + i, length - i, &code);
            if (used < 0) {
                if (flags & MB_ERR_INVALID_CHARS) {
                    SetLastError(ERROR_NO_UNICODE_TRANSLATION);
                    return 0;
                }
                code = 0xfffd;
                used = 1;
            }
        } else {
            code = p[i] >= 0x80 && p[i] < 0xa0 ? cp1252_high[p[i] - 0x80] : p[i];
            used = 1;
        }
        int units = code >= 0x10000 ? 2 : 1;
        if (out_chars) {
            if (written + units > out_chars) {
                SetLastError(ERROR_INSUFFICIENT_BUFFER);
                return 0;
            }
            if (units == 2) {
                out[written] = (WCHAR)(0xd800 + ((code - 0x10000) >> 10));
                out[written + 1] = (WCHAR)(0xdc00 + ((code - 0x10000) & 0x3ff));
            } else {
                out[written] = (WCHAR)code;
            }
        }
        written += units;
        i += used;
    }
    return written;
}

int WINAPI WideCharToMultiByte(UINT code_page, DWORD flags, LPCWSTR source, int source_chars, LPSTR out,
                               int out_bytes, LPCSTR default_char, LPBOOL used_default)
{
    (void)flags;
    if (!source || out_bytes < 0 || (out_bytes && !out)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    int length = source_chars;
    if (length < 0) {
        length = 0;
        while (source[length]) ++length;
        ++length;
    }
    if (used_default) *used_default = FALSE;
    char fallback = default_char && *default_char ? *default_char : '?';
    int written = 0;
    for (int i = 0; i < length; ++i) {
        uint32_t code = source[i];
        if (code >= 0xd800 && code <= 0xdbff && i + 1 < length && source[i + 1] >= 0xdc00 && source[i + 1] <= 0xdfff) {
            code = 0x10000 + ((code - 0xd800) << 10) + (source[i + 1] - 0xdc00u);
            ++i;
        }
        char bytes[4];
        int count;
        if (code_page == CP_UTF8) {
            if (code >= 0xd800 && code <= 0xdfff) code = 0xfffd;
            if (code < 0x80) {
                bytes[0] = (char)code;
                count = 1;
            } else if (code < 0x800) {
                bytes[0] = (char)(0xc0 | (code >> 6));
                bytes[1] = (char)(0x80 | (code & 0x3f));
                count = 2;
            } else if (code < 0x10000) {
                bytes[0] = (char)(0xe0 | (code >> 12));
                bytes[1] = (char)(0x80 | ((code >> 6) & 0x3f));
                bytes[2] = (char)(0x80 | (code & 0x3f));
                count = 3;
            } else {
                bytes[0] = (char)(0xf0 | (code >> 18));
                bytes[1] = (char)(0x80 | ((code >> 12) & 0x3f));
                bytes[2] = (char)(0x80 | ((code >> 6) & 0x3f));
                bytes[3] = (char)(0x80 | (code & 0x3f));
                count = 4;
            }
        } else {
            int byte = -1;
            if (code < 0x80 || (code >= 0xa0 && code < 0x100)) byte = (int)code;
            for (int k = 0; byte < 0 && k < 32; ++k) {
                if (cp1252_high[k] == code) byte = 0x80 + k;
            }
            if (byte < 0) {
                byte = (unsigned char)fallback;
                if (used_default) *used_default = TRUE;
            }
            bytes[0] = (char)byte;
            count = 1;
        }
        if (out_bytes) {
            if (written + count > out_bytes) {
                SetLastError(ERROR_INSUFFICIENT_BUFFER);
                return 0;
            }
            memcpy(out + written, bytes, (size_t)count);
        }
        written += count;
    }
    return written;
}

int rr95_wide_to_acp(const WCHAR *wide, int count, char *out, int size)
{
    return WideCharToMultiByte(CP_ACP, 0, wide, count, out, size, NULL, NULL);
}

int rr95_acp_to_wide(const char *text, int count, WCHAR *out, int size)
{
    return MultiByteToWideChar(CP_ACP, 0, text, count, out, size);
}

int WINAPI lstrlenA(LPCSTR text)
{
    return text ? (int)strlen(text) : 0;
}

int WINAPI lstrlenW(LPCWSTR text)
{
    int length = 0;
    while (text && text[length]) ++length;
    return length;
}

LPSTR WINAPI lstrcpyA(LPSTR destination, LPCSTR source)
{
    return strcpy(destination, source);
}

LPSTR WINAPI lstrcpynA(LPSTR destination, LPCSTR source, int size)
{
    if (size <= 0) return destination;
    int i = 0;
    for (; i < size - 1 && source[i]; ++i) destination[i] = source[i];
    destination[i] = 0;
    return destination;
}

LPSTR WINAPI lstrcatA(LPSTR destination, LPCSTR source)
{
    return strcat(destination, source);
}

int WINAPI lstrcmpA(LPCSTR a, LPCSTR b)
{
    int result = strcmp(a ? a : "", b ? b : "");
    return result < 0 ? -1 : result > 0;
}

int WINAPI lstrcmpiA(LPCSTR a, LPCSTR b)
{
    int result = strcasecmp(a ? a : "", b ? b : "");
    return result < 0 ? -1 : result > 0;
}

static int upper_1252(int c)
{
    if (c >= 'a' && c <= 'z') return c - 32;
    if ((c >= 0xe0 && c <= 0xfe && c != 0xf7)) return c - 32;
    if (c == 0x9a || c == 0x9c || c == 0x9e) return c - 16;
    if (c == 0xff) return 0x9f;
    return c;
}

static int lower_1252(int c)
{
    if (c >= 'A' && c <= 'Z') return c + 32;
    if ((c >= 0xc0 && c <= 0xde && c != 0xd7)) return c + 32;
    if (c == 0x8a || c == 0x8c || c == 0x8e) return c + 16;
    if (c == 0x9f) return 0xff;
    return c;
}

LPSTR WINAPI CharUpperA(LPSTR text)
{
    if ((uintptr_t)text < 0x10000) return (LPSTR)(uintptr_t)upper_1252((int)(uintptr_t)text & 0xff);
    for (unsigned char *p = (unsigned char *)text; *p; ++p) *p = (unsigned char)upper_1252(*p);
    return text;
}

LPSTR WINAPI CharLowerA(LPSTR text)
{
    if ((uintptr_t)text < 0x10000) return (LPSTR)(uintptr_t)lower_1252((int)(uintptr_t)text & 0xff);
    for (unsigned char *p = (unsigned char *)text; *p; ++p) *p = (unsigned char)lower_1252(*p);
    return text;
}

DWORD WINAPI CharUpperBuffA(LPSTR text, DWORD length)
{
    for (DWORD i = 0; i < length; ++i) text[i] = (char)upper_1252((unsigned char)text[i]);
    return length;
}

LPSTR WINAPI CharNextA(LPCSTR text)
{
    return (LPSTR)(*text ? text + 1 : text);
}

LPSTR WINAPI CharPrevA(LPCSTR start, LPCSTR current)
{
    return (LPSTR)(current > start ? current - 1 : start);
}

BOOL WINAPI IsCharAlphaA(CHAR ch)
{
    int c = (unsigned char)ch;
    return isalpha(c) || (c >= 0xc0 && c != 0xd7 && c != 0xf7) || c == 0x8a || c == 0x8c || c == 0x8e ||
           c == 0x9a || c == 0x9c || c == 0x9e || c == 0x9f;
}

BOOL WINAPI IsCharAlphaNumericA(CHAR ch)
{
    return IsCharAlphaA(ch) || isdigit((unsigned char)ch);
}

BOOL WINAPI IsCharUpperA(CHAR ch)
{
    int c = (unsigned char)ch;
    return IsCharAlphaA(ch) && lower_1252(c) != c;
}

BOOL WINAPI IsCharLowerA(CHAR ch)
{
    int c = (unsigned char)ch;
    return IsCharAlphaA(ch) && upper_1252(c) != c;
}

BOOL WINAPI IsDBCSLeadByte(BYTE ch)
{
    (void)ch;
    return FALSE;
}

int WINAPI CompareStringA(LCID locale, DWORD flags, LPCSTR a, int a_length, LPCSTR b, int b_length)
{
    (void)locale;
    size_t left = a_length < 0 ? strlen(a) : (size_t)a_length;
    size_t right = b_length < 0 ? strlen(b) : (size_t)b_length;
    size_t count = left < right ? left : right;
    int result = 0;
    for (size_t i = 0; i < count && !result; ++i) {
        int x = (unsigned char)a[i], y = (unsigned char)b[i];
        if (flags & NORM_IGNORECASE) {
            x = lower_1252(x);
            y = lower_1252(y);
        }
        result = x - y;
    }
    if (!result) result = left < right ? -1 : left > right;
    return result < 0 ? CSTR_LESS_THAN : result > 0 ? CSTR_GREATER_THAN : CSTR_EQUAL;
}
