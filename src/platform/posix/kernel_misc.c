#include "internal.h"

#include <errno.h>
#include <sys/mman.h>

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <unistd.h>
#include "system_alloc.h"

RR95_WEAK DWORD WINAPI GetTickCount(void)
{
    return (DWORD)(rr95_monotonic_ns() / 1000000u);
}

ULONGLONG WINAPI GetTickCount64(void)
{
    return rr95_monotonic_ns() / 1000000u;
}

/* 10 MHz like current Windows, so the game's tick arithmetic sees the numbers it always has. */
BOOL WINAPI rr95_native_QueryPerformanceCounter(LARGE_INTEGER *count);
BOOL WINAPI rr95_native_QueryPerformanceCounter(LARGE_INTEGER *count)
{
    if (!count) return FALSE;
    count->QuadPart = (LONGLONG)(rr95_monotonic_ns() / 100u);
    return TRUE;
}

RR95_WEAK BOOL WINAPI QueryPerformanceCounter(LARGE_INTEGER *count)
{
    return rr95_native_QueryPerformanceCounter(count);
}

BOOL WINAPI QueryPerformanceFrequency(LARGE_INTEGER *frequency)
{
    if (!frequency) return FALSE;
    frequency->QuadPart = 10000000;
    return TRUE;
}

static void system_time_from(const struct tm *parts, long milliseconds, LPSYSTEMTIME out)
{
    out->wYear = (WORD)(parts->tm_year + 1900);
    out->wMonth = (WORD)(parts->tm_mon + 1);
    out->wDayOfWeek = (WORD)parts->tm_wday;
    out->wDay = (WORD)parts->tm_mday;
    out->wHour = (WORD)parts->tm_hour;
    out->wMinute = (WORD)parts->tm_min;
    out->wSecond = (WORD)(parts->tm_sec > 59 ? 59 : parts->tm_sec);
    out->wMilliseconds = (WORD)milliseconds;
}

void WINAPI GetLocalTime(LPSYSTEMTIME out)
{
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    struct tm parts;
    localtime_r(&now.tv_sec, &parts);
    system_time_from(&parts, now.tv_nsec / 1000000L, out);
}

void WINAPI GetSystemTime(LPSYSTEMTIME out)
{
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    struct tm parts;
    gmtime_r(&now.tv_sec, &parts);
    system_time_from(&parts, now.tv_nsec / 1000000L, out);
}

void WINAPI GetSystemTimeAsFileTime(LPFILETIME out)
{
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    rr95_filetime_from_unix(now.tv_sec, now.tv_nsec, out);
}

LONG WINAPI CompareFileTime(const FILETIME *a, const FILETIME *b)
{
    uint64_t left = ((uint64_t)a->dwHighDateTime << 32) | a->dwLowDateTime;
    uint64_t right = ((uint64_t)b->dwHighDateTime << 32) | b->dwLowDateTime;
    return left < right ? -1 : left > right ? 1 : 0;
}

static uint64_t ticks_of(const FILETIME *time)
{
    return ((uint64_t)time->dwHighDateTime << 32) | time->dwLowDateTime;
}

static void set_ticks(uint64_t ticks, LPFILETIME out)
{
    out->dwLowDateTime = (DWORD)ticks;
    out->dwHighDateTime = (DWORD)(ticks >> 32);
}

BOOL WINAPI FileTimeToSystemTime(const FILETIME *time, LPSYSTEMTIME out)
{
    if (!time || !out) return FALSE;
    uint64_t ticks = ticks_of(time);
    time_t seconds = (time_t)((int64_t)(ticks / 10000000u) - 11644473600LL);
    struct tm parts;
    if (!gmtime_r(&seconds, &parts)) return FALSE;
    system_time_from(&parts, (long)((ticks / 10000u) % 1000u), out);
    return TRUE;
}

BOOL WINAPI SystemTimeToFileTime(const SYSTEMTIME *system, LPFILETIME out)
{
    if (!system || !out) return FALSE;
    struct tm parts;
    memset(&parts, 0, sizeof parts);
    parts.tm_year = system->wYear - 1900;
    parts.tm_mon = system->wMonth - 1;
    parts.tm_mday = system->wDay;
    parts.tm_hour = system->wHour;
    parts.tm_min = system->wMinute;
    parts.tm_sec = system->wSecond;
    time_t seconds = timegm(&parts);
    uint64_t ticks = (uint64_t)((int64_t)seconds + 11644473600LL) * 10000000u + (uint64_t)system->wMilliseconds * 10000u;
    set_ticks(ticks, out);
    return TRUE;
}

static int64_t local_offset_seconds(time_t at)
{
    struct tm local;
    localtime_r(&at, &local);
    return (int64_t)local.tm_gmtoff;
}

BOOL WINAPI FileTimeToLocalFileTime(const FILETIME *utc, LPFILETIME local)
{
    if (!utc || !local) return FALSE;
    uint64_t ticks = ticks_of(utc);
    time_t seconds = (time_t)((int64_t)(ticks / 10000000u) - 11644473600LL);
    set_ticks((uint64_t)((int64_t)ticks + local_offset_seconds(seconds) * 10000000LL), local);
    return TRUE;
}

BOOL WINAPI LocalFileTimeToFileTime(const FILETIME *local, LPFILETIME utc)
{
    if (!utc || !local) return FALSE;
    uint64_t ticks = ticks_of(local);
    time_t seconds = (time_t)((int64_t)(ticks / 10000000u) - 11644473600LL);
    set_ticks((uint64_t)((int64_t)ticks - local_offset_seconds(seconds) * 10000000LL), utc);
    return TRUE;
}

/* 32 bytes, so blocks keep the 16-byte alignment Windows heaps give on x64. */
typedef struct MemoryHeader {
    uint32_t magic;
    uint32_t flags;
    size_t size;
    size_t mapped;
    size_t reserved;
} MemoryHeader;

#define MEMORY_MAGIC 0x524d454du
/* Windows heaps give blocks this large their own pages and return them when freed. */
#define LARGE_BLOCK (512u * 1024u)

static void *memory_alloc(size_t bytes, bool zero, uint32_t flags)
{
    size_t total = sizeof(MemoryHeader) + bytes;
    MemoryHeader *header;
    if (bytes >= LARGE_BLOCK) {
        void *pages = mmap(NULL, total, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        header = pages == MAP_FAILED ? NULL : pages;
        if (header) header->mapped = total;
    } else {
        header = zero ? calloc(1, total) : malloc(total);
        if (header) header->mapped = 0;
    }
    if (!header) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return NULL;
    }
    header->magic = MEMORY_MAGIC;
    header->flags = flags;
    header->size = bytes;
    return header + 1;
}

static MemoryHeader *memory_header(const void *memory)
{
    if (!memory) return NULL;
    MemoryHeader *header = (MemoryHeader *)memory - 1;
    return header->magic == MEMORY_MAGIC ? header : NULL;
}

static void *memory_realloc(void *memory, size_t bytes, bool zero)
{
    MemoryHeader *header = memory_header(memory);
    if (!header) return memory_alloc(bytes, zero, 0);
    size_t old = header->size;
    if (header->mapped || bytes >= LARGE_BLOCK) {
        void *moved = memory_alloc(bytes, zero, header->flags);
        if (!moved) return NULL;
        memcpy(moved, memory, old < bytes ? old : bytes);
        header->magic = 0;
        if (header->mapped) munmap(header, header->mapped);
        else free(header);
        return moved;
    }
    MemoryHeader *grown = realloc(header, sizeof *grown + bytes);
    if (!grown) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return NULL;
    }
    if (zero && bytes > old) memset((char *)(grown + 1) + old, 0, bytes - old);
    grown->size = bytes;
    return grown + 1;
}

static void memory_free(void *memory)
{
    MemoryHeader *header = memory_header(memory);
    if (header) {
        header->magic = 0;
        if (header->mapped) munmap(header, header->mapped);
        else free(header);
    }
}

HGLOBAL WINAPI GlobalAlloc(UINT flags, SIZE_T bytes)
{
    return memory_alloc(bytes, (flags & GMEM_ZEROINIT) != 0, flags);
}

HGLOBAL WINAPI GlobalReAlloc(HGLOBAL memory, SIZE_T bytes, UINT flags)
{
    return memory_realloc(memory, bytes, (flags & GMEM_ZEROINIT) != 0);
}

HGLOBAL WINAPI GlobalFree(HGLOBAL memory)
{
    memory_free(memory);
    return NULL;
}

LPVOID WINAPI GlobalLock(HGLOBAL memory)
{
    return memory;
}

BOOL WINAPI GlobalUnlock(HGLOBAL memory)
{
    (void)memory;
    SetLastError(NO_ERROR);
    return FALSE;
}

HGLOBAL WINAPI GlobalHandle(LPCVOID memory)
{
    return (HGLOBAL)memory;
}

SIZE_T WINAPI GlobalSize(HGLOBAL memory)
{
    MemoryHeader *header = memory_header(memory);
    return header ? header->size : 0;
}

UINT WINAPI GlobalFlags(HGLOBAL memory)
{
    (void)memory;
    return 0;
}

void WINAPI GlobalMemoryStatus(LPMEMORYSTATUS status)
{
    long pages = sysconf(_SC_PHYS_PAGES);
    long available = sysconf(_SC_AVPHYS_PAGES);
    long page = sysconf(_SC_PAGESIZE);
    memset(status, 0, sizeof *status);
    status->dwLength = sizeof *status;
    status->dwTotalPhys = (SIZE_T)pages * (SIZE_T)page;
    status->dwAvailPhys = (SIZE_T)available * (SIZE_T)page;
    status->dwTotalVirtual = (SIZE_T)1 << 47;
    status->dwAvailVirtual = (SIZE_T)1 << 46;
}

HLOCAL WINAPI LocalAlloc(UINT flags, SIZE_T bytes)
{
    return memory_alloc(bytes, (flags & LMEM_ZEROINIT) != 0, flags);
}

HLOCAL WINAPI LocalReAlloc(HLOCAL memory, SIZE_T bytes, UINT flags)
{
    return memory_realloc(memory, bytes, (flags & LMEM_ZEROINIT) != 0);
}

HLOCAL WINAPI LocalFree(HLOCAL memory)
{
    memory_free(memory);
    return NULL;
}

LPVOID WINAPI LocalLock(HLOCAL memory)
{
    return memory;
}

BOOL WINAPI LocalUnlock(HLOCAL memory)
{
    (void)memory;
    return FALSE;
}

SIZE_T WINAPI LocalSize(HLOCAL memory)
{
    MemoryHeader *header = memory_header(memory);
    return header ? header->size : 0;
}

static int process_heap;

HANDLE WINAPI GetProcessHeap(void)
{
    return &process_heap;
}

HANDLE WINAPI HeapCreate(DWORD options, SIZE_T initial, SIZE_T maximum)
{
    (void)options;
    (void)initial;
    (void)maximum;
    return &process_heap;
}

BOOL WINAPI HeapDestroy(HANDLE heap)
{
    (void)heap;
    return TRUE;
}

LPVOID WINAPI HeapAlloc(HANDLE heap, DWORD flags, SIZE_T bytes)
{
    (void)heap;
    return memory_alloc(bytes, (flags & HEAP_ZERO_MEMORY) != 0, 0);
}

LPVOID WINAPI HeapReAlloc(HANDLE heap, DWORD flags, LPVOID memory, SIZE_T bytes)
{
    (void)heap;
    return memory_realloc(memory, bytes, (flags & HEAP_ZERO_MEMORY) != 0);
}

BOOL WINAPI HeapFree(HANDLE heap, DWORD flags, LPVOID memory)
{
    (void)heap;
    (void)flags;
    memory_free(memory);
    return TRUE;
}

SIZE_T WINAPI HeapSize(HANDLE heap, DWORD flags, LPCVOID memory)
{
    (void)heap;
    (void)flags;
    MemoryHeader *header = memory_header(memory);
    return header ? header->size : (SIZE_T)-1;
}

/* The block table lives in its own pages, never the C heap, because heap replacements
 * (guarded allocators in tests, for one) are built on VirtualAlloc. */
typedef struct VirtualBlock {
    void *address;
    size_t length;
} VirtualBlock;

static VirtualBlock *virtual_blocks;
static size_t virtual_count, virtual_capacity;
static pthread_mutex_t virtual_mutex = PTHREAD_MUTEX_INITIALIZER;

static int protection_of(DWORD protect)
{
    switch (protect & 0xff) {
    case PAGE_NOACCESS: return PROT_NONE;
    case PAGE_READONLY: return PROT_READ;
    case PAGE_EXECUTE_READWRITE: return PROT_READ | PROT_WRITE | PROT_EXEC;
    default: return PROT_READ | PROT_WRITE;
    }
}

static bool remember_block(void *address, size_t length)
{
    pthread_mutex_lock(&virtual_mutex);
    if (virtual_count == virtual_capacity) {
        size_t capacity = virtual_capacity ? virtual_capacity * 2 : 4096;
        void *grown = mmap(NULL, capacity * sizeof(VirtualBlock), PROT_READ | PROT_WRITE,
                           MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (grown == MAP_FAILED) {
            pthread_mutex_unlock(&virtual_mutex);
            return false;
        }
        if (virtual_blocks) {
            memcpy(grown, virtual_blocks, virtual_count * sizeof(VirtualBlock));
            munmap(virtual_blocks, virtual_capacity * sizeof(VirtualBlock));
        }
        virtual_blocks = grown;
        virtual_capacity = capacity;
    }
    virtual_blocks[virtual_count++] = (VirtualBlock){address, length};
    pthread_mutex_unlock(&virtual_mutex);
    return true;
}

static size_t forget_block(void *address)
{
    size_t length = 0;
    pthread_mutex_lock(&virtual_mutex);
    for (size_t i = 0; i < virtual_count; ++i) {
        if (virtual_blocks[i].address == address) {
            length = virtual_blocks[i].length;
            virtual_blocks[i] = virtual_blocks[--virtual_count];
            break;
        }
    }
    pthread_mutex_unlock(&virtual_mutex);
    return length;
}

LPVOID WINAPI VirtualAlloc(LPVOID address, SIZE_T size, DWORD type, DWORD protect)
{
    if (!size) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }
    if (address && !(type & MEM_RESERVE)) {
        if (mprotect(address, size, protection_of(protect))) {
            rr95_set_errno_error(errno);
            return NULL;
        }
        return address;
    }
    void *block = mmap(address, size, protection_of(protect), MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (block == MAP_FAILED) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return NULL;
    }
    if (address && block != address) {
        munmap(block, size);
        SetLastError(ERROR_INVALID_ADDRESS);
        return NULL;
    }
    if (!remember_block(block, size)) {
        munmap(block, size);
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return NULL;
    }
    return block;
}

BOOL WINAPI VirtualFree(LPVOID address, SIZE_T size, DWORD type)
{
    if (!(type & MEM_RELEASE)) {
        if (madvise(address, size, MADV_DONTNEED) || mprotect(address, size, PROT_NONE)) {
            rr95_set_errno_error(errno);
            return FALSE;
        }
        return TRUE;
    }
    if (size) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    size_t length = forget_block(address);
    if (!length) {
        SetLastError(ERROR_INVALID_ADDRESS);
        return FALSE;
    }
    munmap(address, length);
    return TRUE;
}

BOOL WINAPI VirtualProtect(LPVOID address, SIZE_T size, DWORD protect, PDWORD old_protect)
{
    long page = sysconf(_SC_PAGESIZE);
    uintptr_t start = (uintptr_t)address & ~(uintptr_t)(page - 1);
    size_t length = (size_t)((uintptr_t)address + size - start);
    if (old_protect) *old_protect = PAGE_READWRITE;
    if (mprotect((void *)start, length, protection_of(protect))) {
        rr95_set_errno_error(errno);
        return FALSE;
    }
    return TRUE;
}

SIZE_T WINAPI VirtualQuery(LPCVOID address, PMEMORY_BASIC_INFORMATION info, SIZE_T length)
{
    if (!info || length < sizeof *info) return 0;
    long page = sysconf(_SC_PAGESIZE);
    memset(info, 0, sizeof *info);
    info->BaseAddress = (PVOID)((uintptr_t)address & ~(uintptr_t)(page - 1));
    info->AllocationBase = info->BaseAddress;
    info->RegionSize = (SIZE_T)page;
    unsigned char resident;
    if (mincore(info->BaseAddress, (size_t)page, &resident) && errno == ENOMEM) {
        info->State = MEM_FREE;
        info->Protect = PAGE_NOACCESS;
        info->AllocationBase = NULL;
        return sizeof *info;
    }
    info->State = MEM_COMMIT;
    info->Protect = PAGE_READWRITE;
    return sizeof *info;
}

BOOL WINAPI IsBadReadPtr(const void *pointer, UINT_PTR size)
{
    return !pointer && size;
}

BOOL WINAPI IsBadWritePtr(LPVOID pointer, UINT_PTR size)
{
    return !pointer && size;
}

static char command_line[8192];

LPSTR WINAPI GetCommandLineA(void)
{
    if (!command_line[0]) {
        FILE *file = fopen("/proc/self/cmdline", "rb");
        size_t used = 0;
        if (file) {
            char raw[8192];
            size_t got = fread(raw, 1, sizeof raw - 1, file);
            fclose(file);
            for (size_t start = 0; start < got;) {
                const char *argument = raw + start;
                size_t length = strnlen(argument, got - start);
                bool quote = !length || strpbrk(argument, " \t") != NULL;
                if (used && used + 1 < sizeof command_line) command_line[used++] = ' ';
                if (quote && used + 1 < sizeof command_line) command_line[used++] = '"';
                for (size_t i = 0; i < length && used + 1 < sizeof command_line; ++i) command_line[used++] = argument[i];
                if (quote && used + 1 < sizeof command_line) command_line[used++] = '"';
                start += length + 1;
            }
        }
        if (!used) {
            snprintf(command_line, sizeof command_line, "%s", "rr95");
        } else {
            command_line[used] = 0;
        }
    }
    return command_line;
}

DWORD WINAPI GetEnvironmentVariableA(LPCSTR name, LPSTR buffer, DWORD size)
{
    const char *value = name ? getenv(name) : NULL;
    if (!value) {
        SetLastError(ERROR_ENVVAR_NOT_FOUND);
        return 0;
    }
    size_t length = strlen(value);
    if (!buffer || length + 1 > size) return (DWORD)(length + 1);
    memcpy(buffer, value, length + 1);
    return (DWORD)length;
}

BOOL WINAPI SetEnvironmentVariableA(LPCSTR name, LPCSTR value)
{
    if (!name) return FALSE;
    return value ? setenv(name, value, 1) == 0 : unsetenv(name) == 0;
}

DWORD WINAPI ExpandEnvironmentStringsA(LPCSTR source, LPSTR destination, DWORD size)
{
    char result[8192];
    size_t used = 0;
    for (const char *p = source; *p && used + 1 < sizeof result;) {
        const char *end = *p == '%' ? strchr(p + 1, '%') : NULL;
        if (end && end > p + 1) {
            char name[256];
            size_t count = (size_t)(end - p - 1);
            if (count < sizeof name) {
                memcpy(name, p + 1, count);
                name[count] = 0;
                const char *value = getenv(name);
                if (value) {
                    for (; *value && used + 1 < sizeof result; ++value) result[used++] = *value;
                    p = end + 1;
                    continue;
                }
            }
        }
        result[used++] = *p++;
    }
    result[used] = 0;
    if (!destination || used + 1 > size) return (DWORD)(used + 1);
    memcpy(destination, result, used + 1);
    return (DWORD)(used + 1);
}

void WINAPI GetSystemInfo(LPSYSTEM_INFO info)
{
    memset(info, 0, sizeof *info);
    info->dwPageSize = (DWORD)sysconf(_SC_PAGESIZE);
    info->dwNumberOfProcessors = (DWORD)sysconf(_SC_NPROCESSORS_ONLN);
    info->dwAllocationGranularity = 65536;
    info->lpMinimumApplicationAddress = (LPVOID)(uintptr_t)0x10000;
    info->lpMaximumApplicationAddress = (LPVOID)(uintptr_t)0x7ffffffeffffu;
}

DWORD WINAPI GetVersion(void)
{
    return 0x23f00206;
}

BOOL WINAPI GetVersionExA(LPOSVERSIONINFOA info)
{
    if (!info) return FALSE;
    info->dwMajorVersion = 10;
    info->dwMinorVersion = 0;
    info->dwBuildNumber = 19045;
    info->dwPlatformId = VER_PLATFORM_WIN32_NT;
    info->szCSDVersion[0] = 0;
    return TRUE;
}

BOOL WINAPI GetComputerNameA(LPSTR buffer, LPDWORD size)
{
    char name[256];
    if (!buffer || !size || gethostname(name, sizeof name)) return FALSE;
    name[sizeof name - 1] = 0;
    size_t length = strlen(name);
    if (length + 1 > *size) {
        *size = (DWORD)(length + 1);
        SetLastError(ERROR_BUFFER_OVERFLOW);
        return FALSE;
    }
    memcpy(buffer, name, length + 1);
    *size = (DWORD)length;
    return TRUE;
}

void WINAPI GetStartupInfoA(LPSTARTUPINFOA info)
{
    memset(info, 0, sizeof *info);
    info->cb = sizeof *info;
}

BOOL WINAPI CreateProcessA(LPCSTR application, LPSTR command, LPSECURITY_ATTRIBUTES process_security,
                           LPSECURITY_ATTRIBUTES thread_security, BOOL inherit, DWORD flags, LPVOID environment,
                           LPCSTR directory, LPSTARTUPINFOA startup, LPPROCESS_INFORMATION info)
{
    (void)application;
    (void)command;
    (void)process_security;
    (void)thread_security;
    (void)inherit;
    (void)flags;
    (void)environment;
    (void)directory;
    (void)startup;
    (void)info;
    SetLastError(ERROR_NOT_SUPPORTED);
    return FALSE;
}

DECLSPEC_NORETURN void WINAPI ExitProcess(UINT code)
{
    exit((int)code);
}

BOOL WINAPI TerminateProcess(HANDLE process, UINT code)
{
    if (process == RR95_CURRENT_PROCESS) _exit((int)code);
    SetLastError(ERROR_ACCESS_DENIED);
    return FALSE;
}

UINT WINAPI SetErrorMode(UINT mode)
{
    static UINT current;
    UINT previous = current;
    current = mode;
    return previous;
}

void WINAPI OutputDebugStringA(LPCSTR text)
{
    if (getenv("RR95_DEBUG_OUTPUT") && text) fputs(text, stderr);
}

void WINAPI OutputDebugStringW(LPCWSTR text)
{
    (void)text;
}

BOOL WINAPI IsDebuggerPresent(void)
{
    return FALSE;
}

LPTOP_LEVEL_EXCEPTION_FILTER WINAPI SetUnhandledExceptionFilter(LPTOP_LEVEL_EXCEPTION_FILTER filter)
{
    static LPTOP_LEVEL_EXCEPTION_FILTER current;
    LPTOP_LEVEL_EXCEPTION_FILTER previous = current;
    current = filter;
    return previous;
}

DWORD WINAPI FormatMessageA(DWORD flags, LPCVOID source, DWORD id, DWORD language, LPSTR buffer, DWORD size,
                            va_list *args)
{
    (void)source;
    (void)language;
    (void)args;
    char text[256];
    snprintf(text, sizeof text, "Error %lu", (unsigned long)id);
    size_t length = strlen(text);
    if (flags & FORMAT_MESSAGE_ALLOCATE_BUFFER) {
        char *copy = LocalAlloc(LMEM_FIXED, length + 1);
        if (!copy) return 0;
        memcpy(copy, text, length + 1);
        *(char **)buffer = copy;
        return (DWORD)length;
    }
    if (!buffer || length + 1 > size) return 0;
    memcpy(buffer, text, length + 1);
    return (DWORD)length;
}
