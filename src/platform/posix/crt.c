#include "internal.h"

#include <ctype.h>
#include <errno.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int __argc;
char **__argv;

char *rr95_strupr(char *text)
{
    for (char *p = text; p && *p; ++p) *p = (char)toupper((unsigned char)*p);
    return text;
}

char *rr95_strlwr(char *text)
{
    for (char *p = text; p && *p; ++p) *p = (char)tolower((unsigned char)*p);
    return text;
}

static char *format_unsigned(unsigned long value, char *buffer, int radix, bool negative)
{
    char digits[72];
    int count = 0;
    if (radix < 2 || radix > 36) {
        buffer[0] = 0;
        return buffer;
    }
    do {
        int digit = (int)(value % (unsigned long)radix);
        digits[count++] = (char)(digit < 10 ? '0' + digit : 'a' + digit - 10);
        value /= (unsigned long)radix;
    } while (value);
    char *out = buffer;
    if (negative) *out++ = '-';
    while (count) *out++ = digits[--count];
    *out = 0;
    return buffer;
}

char *rr95_itoa(long value, char *buffer, int radix)
{
    if (radix == 10 && value < 0) return format_unsigned(0ul - (unsigned long)value, buffer, radix, true);
    return format_unsigned(radix == 10 ? (unsigned long)value : (unsigned long)(uint32_t)value, buffer, radix, false);
}

char *rr95_ultoa(unsigned long value, char *buffer, int radix)
{
    return format_unsigned(value, buffer, radix, false);
}

static void copy_part(char *out, size_t size, const char *start, size_t length)
{
    if (!out) return;
    if (length >= size) length = size - 1;
    memcpy(out, start, length);
    out[length] = 0;
}

void rr95_splitpath(const char *path, char *drive, char *dir, char *fname, char *ext)
{
    const char *p = path;
    if (p[0] && p[1] == ':') {
        copy_part(drive, _MAX_DRIVE, p, 2);
        p += 2;
    } else {
        copy_part(drive, _MAX_DRIVE, p, 0);
    }
    const char *slash = NULL;
    for (const char *q = p; *q; ++q) {
        if (*q == '\\' || *q == '/') slash = q;
    }
    const char *name = slash ? slash + 1 : p;
    copy_part(dir, _MAX_DIR, p, (size_t)(name - p));
    const char *dot = strrchr(name, '.');
    if (!dot) dot = name + strlen(name);
    copy_part(fname, _MAX_FNAME, name, (size_t)(dot - name));
    copy_part(ext, _MAX_EXT, dot, strlen(dot));
}

void rr95_makepath(char *path, const char *drive, const char *dir, const char *fname, const char *ext)
{
    path[0] = 0;
    if (drive && *drive) {
        strncat(path, drive, 2);
        if (path[strlen(path) - 1] != ':') strcat(path, ":");
    }
    if (dir && *dir) {
        strcat(path, dir);
        char last = dir[strlen(dir) - 1];
        if (last != '\\' && last != '/') strcat(path, "\\");
    }
    if (fname) strcat(path, fname);
    if (ext && *ext) {
        if (*ext != '.') strcat(path, ".");
        strcat(path, ext);
    }
}

char *rr95_fullpath(char *out, const char *path, size_t size)
{
    char buffer[MAX_PATH];
    DWORD length = GetFullPathNameA(path, sizeof buffer, buffer, NULL);
    if (!length || length >= sizeof buffer) return NULL;
    if (!out) return strdup(buffer);
    if (length >= size) return NULL;
    memcpy(out, buffer, length + 1);
    return out;
}

static __thread unsigned int random_state = 1;

int rr95_rand(void)
{
    random_state = random_state * 214013u + 2531011u;
    return (int)((random_state >> 16) & 0x7fff);
}

void rr95_srand(unsigned int seed)
{
    random_state = seed;
}

long rr95_filelength(int fd)
{
    struct stat info;
    return fstat(fd, &info) ? -1L : (long)info.st_size;
}

long long rr95_filelength64(int fd)
{
    struct stat info;
    return fstat(fd, &info) ? -1LL : (long long)info.st_size;
}

static void find_data_from(const WIN32_FIND_DATAA *found, struct _finddata_t *data)
{
    memset(data, 0, sizeof *data);
    data->attrib = found->dwFileAttributes == FILE_ATTRIBUTE_NORMAL ? 0 : found->dwFileAttributes;
    data->time_create = (time_t)rr95_unix_from_filetime(&found->ftCreationTime);
    data->time_access = (time_t)rr95_unix_from_filetime(&found->ftLastAccessTime);
    data->time_write = (time_t)rr95_unix_from_filetime(&found->ftLastWriteTime);
    data->size = found->nFileSizeLow;
    snprintf(data->name, sizeof data->name, "%s", found->cFileName);
}

intptr_t rr95_findfirst(const char *pattern, struct _finddata_t *data)
{
    WIN32_FIND_DATAA found;
    HANDLE handle = FindFirstFileA(pattern, &found);
    if (handle == INVALID_HANDLE_VALUE) {
        errno = ENOENT;
        return -1;
    }
    find_data_from(&found, data);
    return (intptr_t)handle;
}

int rr95_findnext(intptr_t handle, struct _finddata_t *data)
{
    WIN32_FIND_DATAA found;
    if (!FindNextFileA((HANDLE)handle, &found)) {
        errno = ENOENT;
        return -1;
    }
    find_data_from(&found, data);
    return 0;
}

int rr95_findclose(intptr_t handle)
{
    return FindClose((HANDLE)handle) ? 0 : -1;
}

typedef struct ThreadStart {
    _beginthreadex_proc_type start;
    void *argument;
} ThreadStart;

static DWORD WINAPI begin_thread(LPVOID parameter)
{
    ThreadStart start = *(ThreadStart *)parameter;
    free(parameter);
    return start.start(start.argument);
}

uintptr_t _beginthreadex(void *security, unsigned stack_size, _beginthreadex_proc_type start, void *argument,
                         unsigned flags, unsigned *thread_id)
{
    ThreadStart *copy = malloc(sizeof *copy);
    if (!copy) return 0;
    copy->start = start;
    copy->argument = argument;
    DWORD id = 0;
    HANDLE thread = CreateThread(security, stack_size, begin_thread, copy, flags, &id);
    if (!thread) {
        free(copy);
        return 0;
    }
    if (thread_id) *thread_id = id;
    return (uintptr_t)thread;
}

void _endthreadex(unsigned code)
{
    ExitThread(code);
}

typedef struct LegacyStart {
    _beginthread_proc_type start;
    void *argument;
} LegacyStart;

static DWORD WINAPI begin_legacy(LPVOID parameter)
{
    LegacyStart start = *(LegacyStart *)parameter;
    free(parameter);
    start.start(start.argument);
    return 0;
}

uintptr_t _beginthread(_beginthread_proc_type start, unsigned stack_size, void *argument)
{
    LegacyStart *copy = malloc(sizeof *copy);
    if (!copy) return (uintptr_t)-1;
    copy->start = start;
    copy->argument = argument;
    HANDLE thread = CreateThread(NULL, stack_size, begin_legacy, copy, 0, NULL);
    if (!thread) {
        free(copy);
        return (uintptr_t)-1;
    }
    CloseHandle(thread);
    return (uintptr_t)thread;
}

void _endthread(void)
{
    ExitThread(0);
}

int _getch(void)
{
    return getchar();
}

int _kbhit(void)
{
    return 0;
}
