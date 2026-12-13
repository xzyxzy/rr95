#include "internal.h"
#include "resources.h"

#include <mmsystem.h>

#include <SDL3/SDL.h>
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include "../../shim/shim_gdi.h"
#include "system_alloc.h"

extern const RR95ExeString rr95_exe_strings[] __attribute__((weak));
extern const size_t rr95_exe_string_count __attribute__((weak));

typedef enum ModuleKind { MODULE_EXE = 1, MODULE_SYSTEM, MODULE_DATA } ModuleKind;

struct RRModule {
    uint32_t magic;
    ModuleKind kind;
    char name[64];
    unsigned char *data;
    size_t size;
    size_t resource_root;
    size_t resource_size;
    size_t sections_offset;
    unsigned sections_count;
    struct FoundResource *found;
    struct RRModule *next;
};

/* One record per resource a module has handed out, kept until the module is freed. */
typedef struct FoundResource {
    const void *data;
    DWORD size;
    struct FoundResource *next;
} FoundResource;

static pthread_mutex_t found_mutex = PTHREAD_MUTEX_INITIALIZER;
static FoundResource *exe_found;

#define MODULE_MAGIC 0x4d4f4455u
#define SYSTEM_MODULE(name) {MODULE_MAGIC, MODULE_SYSTEM, name, NULL, 0, 0, 0, 0, 0, NULL, NULL}

static struct RRModule exe_module = {MODULE_MAGIC, MODULE_EXE, "rr95", NULL, 0, 0, 0, 0, 0, NULL, NULL};
static struct RRModule system_modules[] = {
    SYSTEM_MODULE("kernel32.dll"), SYSTEM_MODULE("user32.dll"), SYSTEM_MODULE("gdi32.dll"),
    SYSTEM_MODULE("winmm.dll"), SYSTEM_MODULE("advapi32.dll"), SYSTEM_MODULE("ntdll.dll"),
};

RRModule *rr95_module_from(HMODULE handle)
{
    if (!handle) return &exe_module;
    RRModule *module = (RRModule *)handle;
    return module->magic == MODULE_MAGIC ? module : NULL;
}

bool rr95_module_is_exe(HMODULE handle)
{
    RRModule *module = rr95_module_from(handle);
    return module && module->kind == MODULE_EXE;
}

static const char *base_name(const char *path)
{
    const char *base = path;
    for (const char *p = path; *p; ++p) {
        if (*p == '\\' || *p == '/') base = p + 1;
    }
    return base;
}

static RRModule *system_module(const char *name)
{
    const char *base = base_name(name);
    for (size_t i = 0; i < sizeof system_modules / sizeof system_modules[0]; ++i) {
        size_t length = strlen(system_modules[i].name) - 4;
        if (!strcasecmp(base, system_modules[i].name) ||
            (strlen(base) == length && !strncasecmp(base, system_modules[i].name, length))) {
            return &system_modules[i];
        }
    }
    return NULL;
}

RR95_WEAK HMODULE WINAPI GetModuleHandleA(LPCSTR name)
{
    if (!name) return (HMODULE)&exe_module;
    RRModule *module = system_module(name);
    if (module) return (HMODULE)module;
    SetLastError(ERROR_MOD_NOT_FOUND);
    return NULL;
}

HMODULE WINAPI GetModuleHandleW(LPCWSTR name)
{
    if (!name) return (HMODULE)&exe_module;
    char narrow[MAX_PATH];
    rr95_wide_to_acp(name, -1, narrow, sizeof narrow);
    return GetModuleHandleA(narrow);
}

static bool executable_native_path(char *out, size_t size)
{
    ssize_t length = readlink("/proc/self/exe", out, size - 1);
    if (length > 0) {
        out[length] = 0;
        return true;
    }
    const char *base = SDL_GetBasePath();
    if (!base) return false;
    snprintf(out, size, "%srr95", base);
    return true;
}

DWORD WINAPI GetModuleFileNameA(HMODULE handle, LPSTR buffer, DWORD size)
{
    RRModule *module = rr95_module_from(handle);
    if (!module || !buffer || !size) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return 0;
    }
    char native[4096];
    char text[4096];
    if (module->kind == MODULE_EXE) {
        if (!executable_native_path(native, sizeof native) || !rr95_windows_path(native, text, sizeof text)) {
            SetLastError(ERROR_PATH_NOT_FOUND);
            return 0;
        }
    } else {
        snprintf(text, sizeof text, "%s", module->name);
    }
    size_t length = strlen(text);
    if (length + 1 > size) {
        memcpy(buffer, text, size - 1);
        buffer[size - 1] = 0;
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return size;
    }
    memcpy(buffer, text, length + 1);
    return (DWORD)length;
}

static uint32_t read32(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint16_t read16(const unsigned char *p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

static bool rva_to_offset(const unsigned char *data, size_t size, size_t sections, unsigned count, uint32_t rva,
                          size_t *offset)
{
    for (unsigned i = 0; i < count; ++i) {
        size_t header = sections + (size_t)i * 40;
        if (header + 40 > size) return false;
        uint32_t virtual_size = read32(data + header + 8);
        uint32_t address = read32(data + header + 12);
        uint32_t raw_size = read32(data + header + 16);
        uint32_t raw = read32(data + header + 20);
        uint32_t span = virtual_size > raw_size ? virtual_size : raw_size;
        if (rva >= address && rva - address < span) {
            uint64_t position = (uint64_t)raw + (rva - address);
            if (rva - address >= raw_size || position >= size) return false;
            *offset = (size_t)position;
            return true;
        }
    }
    return false;
}

/* Finds .rsrc in a PE image. Every offset is checked against the file size: a damaged
 * language DLL must fail to load, never read past the buffer. */
static bool parse_pe_resources(RRModule *module)
{
    const unsigned char *data = module->data;
    size_t size = module->size;
    if (size < 0x40 || data[0] != 'M' || data[1] != 'Z') return false;
    uint32_t pe = read32(data + 0x3c);
    if (pe > size || size - pe < 24 || memcmp(data + pe, "PE\0\0", 4)) return false;
    unsigned sections_count = read16(data + pe + 6);
    unsigned optional_size = read16(data + pe + 20);
    size_t optional = pe + 24;
    if (optional_size > size - optional || optional_size < 2) return false;
    uint16_t magic = read16(data + optional);
    size_t directories, count_at;
    if (magic == 0x10b) {
        count_at = 92;
        directories = 96;
    } else if (magic == 0x20b) {
        count_at = 108;
        directories = 112;
    } else {
        return false;
    }
    if (count_at + 4 > optional_size) return false;
    uint32_t directory_count = read32(data + optional + count_at);
    if (directory_count < 3 || directories + 3 * 8 > optional_size) return false;
    uint32_t resource_rva = read32(data + optional + directories + 16);
    uint32_t resource_size = read32(data + optional + directories + 20);
    if (!resource_rva || !resource_size) return false;
    size_t sections = optional + optional_size;
    size_t root;
    if (!rva_to_offset(data, size, sections, sections_count, resource_rva, &root)) return false;
    module->resource_root = root;
    module->resource_size = resource_size < size - root ? resource_size : size - root;
    module->sections_offset = sections;
    module->sections_count = sections_count;
    return true;
}

static bool name_matches(const RRModule *module, uint32_t entry_name, const char *wanted)
{
    bool wanted_id = IS_INTRESOURCE(wanted) || wanted[0] == '#';
    unsigned id = IS_INTRESOURCE(wanted) ? (unsigned)(uintptr_t)wanted : (unsigned)strtoul(wanted + 1, NULL, 10);
    if (!(entry_name & 0x80000000u)) return wanted_id && (entry_name & 0xffff) == id;
    if (wanted_id) return false;
    size_t offset = entry_name & 0x7fffffffu;
    if (offset + 2 > module->resource_size) return false;
    const unsigned char *text = module->data + module->resource_root + offset;
    size_t length = read16(text);
    if (offset + 2 + length * 2 > module->resource_size || length != strlen(wanted)) return false;
    for (size_t i = 0; i < length; ++i) {
        unsigned c = read16(text + 2 + i * 2);
        unsigned w = (unsigned char)wanted[i];
        if ((c < 128 ? (unsigned)toupper((int)c) : c) != (unsigned)toupper((int)w)) return false;
    }
    return true;
}

static bool find_entry(const RRModule *module, size_t directory, const char *wanted, uint32_t *target)
{
    if (directory + 16 > module->resource_size) return false;
    const unsigned char *base = module->data + module->resource_root;
    unsigned count = (unsigned)read16(base + directory + 12) + read16(base + directory + 14);
    for (unsigned i = 0; i < count; ++i) {
        size_t entry = directory + 16 + (size_t)i * 8;
        if (entry + 8 > module->resource_size) return false;
        uint32_t name = read32(base + entry);
        if (!wanted || name_matches(module, name, wanted)) {
            *target = read32(base + entry + 4);
            return true;
        }
    }
    return false;
}

const void *rr95_module_find_resource(HMODULE handle, const char *type, const char *name, DWORD *size)
{
    RRModule *module = rr95_module_from(handle);
    if (!module || module->kind != MODULE_DATA || !module->resource_size) return NULL;
    uint32_t level;
    if (!find_entry(module, 0, type, &level) || !(level & 0x80000000u)) return NULL;
    if (!find_entry(module, level & 0x7fffffffu, name, &level) || !(level & 0x80000000u)) return NULL;
    if (!find_entry(module, level & 0x7fffffffu, NULL, &level) || (level & 0x80000000u)) return NULL;
    if ((size_t)level + 16 > module->resource_size) return NULL;
    const unsigned char *entry = module->data + module->resource_root + level;
    uint32_t data_rva = read32(entry);
    uint32_t data_size = read32(entry + 4);
    size_t offset;
    if (!rva_to_offset(module->data, module->size, module->sections_offset, module->sections_count, data_rva,
                       &offset) ||
        data_size > module->size - offset) {
        return NULL;
    }
    if (size) *size = data_size;
    return module->data + offset;
}

static RRModule *loaded_modules;
static pthread_mutex_t modules_mutex = PTHREAD_MUTEX_INITIALIZER;

static HMODULE load_data_module(const char *path)
{
    char native[4096];
    if (!rr95_native_path(path, native, sizeof native)) {
        SetLastError(ERROR_MOD_NOT_FOUND);
        return NULL;
    }
    FILE *file = fopen(native, "rb");
    if (!file) {
        SetLastError(ERROR_MOD_NOT_FOUND);
        return NULL;
    }
    RRModule *module = calloc(1, sizeof *module);
    if (!module) {
        fclose(file);
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return NULL;
    }
    fseek(file, 0, SEEK_END);
    long length = ftell(file);
    fseek(file, 0, SEEK_SET);
    if (length <= 0 || length > 64 * 1024 * 1024) {
        fclose(file);
        free(module);
        SetLastError(ERROR_BAD_FORMAT);
        return NULL;
    }
    module->data = malloc((size_t)length);
    module->size = (size_t)length;
    bool read_ok = module->data && fread(module->data, 1, (size_t)length, file) == (size_t)length;
    fclose(file);
    module->magic = MODULE_MAGIC;
    module->kind = MODULE_DATA;
    snprintf(module->name, sizeof module->name, "%s", base_name(path));
    if (!read_ok || !parse_pe_resources(module)) {
        free(module->data);
        free(module);
        SetLastError(ERROR_BAD_FORMAT);
        return NULL;
    }
    pthread_mutex_lock(&modules_mutex);
    module->next = loaded_modules;
    loaded_modules = module;
    pthread_mutex_unlock(&modules_mutex);
    return (HMODULE)module;
}

HMODULE WINAPI LoadLibraryExA(LPCSTR path, HANDLE file, DWORD flags)
{
    (void)file;
    if (!path) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }
    RRModule *system = system_module(path);
    if (system) return (HMODULE)system;
    if (!(flags & (LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE | LOAD_LIBRARY_AS_IMAGE_RESOURCE))) {
        SetLastError(ERROR_MOD_NOT_FOUND);
        return NULL;
    }
    return load_data_module(path);
}

HMODULE WINAPI LoadLibraryExW(LPCWSTR path, HANDLE file, DWORD flags)
{
    char narrow[MAX_PATH * 3];
    if (!path || !WideCharToMultiByte(CP_UTF8, 0, path, -1, narrow, sizeof narrow, NULL, NULL)) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }
    return LoadLibraryExA(narrow, file, flags);
}

RR95_WEAK HMODULE WINAPI LoadLibraryA(LPCSTR path)
{
    return LoadLibraryExA(path, NULL, 0);
}

BOOL WINAPI FreeLibrary(HMODULE handle)
{
    RRModule *module = rr95_module_from(handle);
    if (!module) {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    if (module->kind != MODULE_DATA) return TRUE;
    pthread_mutex_lock(&modules_mutex);
    for (RRModule **link = &loaded_modules; *link; link = &(*link)->next) {
        if (*link == module) {
            *link = module->next;
            break;
        }
    }
    pthread_mutex_unlock(&modules_mutex);
    module->magic = 0;
    while (module->found) {
        FoundResource *next = module->found->next;
        free(module->found);
        module->found = next;
    }
    free(module->data);
    free(module);
    return TRUE;
}

FARPROC WINAPI GetProcAddress(HMODULE handle, LPCSTR name)
{
    RRModule *module = rr95_module_from(handle);
    if (!module || !name || IS_INTRESOURCE(name)) {
        SetLastError(ERROR_PROC_NOT_FOUND);
        return NULL;
    }
    FARPROC proc = module->kind == MODULE_SYSTEM ? rr95_system_proc(module->name, name) : NULL;
    if (!proc) SetLastError(ERROR_PROC_NOT_FOUND);
    return proc;
}

HRSRC WINAPI FindResourceA(HMODULE module, LPCSTR name, LPCSTR type)
{
    DWORD size;
    const void *data = rr95_module_find_resource(module, type, name, &size);
    if (!data) {
        SetLastError(ERROR_RESOURCE_NAME_NOT_FOUND);
        return NULL;
    }
    RRModule *owner = rr95_module_from(module);
    pthread_mutex_lock(&found_mutex);
    FoundResource **list = owner && owner->kind == MODULE_DATA ? &owner->found : &exe_found;
    FoundResource *found = *list;
    while (found && found->data != data) found = found->next;
    if (!found && (found = malloc(sizeof *found))) {
        found->data = data;
        found->size = size;
        found->next = *list;
        *list = found;
    }
    pthread_mutex_unlock(&found_mutex);
    return (HRSRC)found;
}

HRSRC WINAPI FindResourceExA(HMODULE module, LPCSTR type, LPCSTR name, WORD language)
{
    (void)language;
    return FindResourceA(module, name, type);
}

HGLOBAL WINAPI LoadResource(HMODULE module, HRSRC resource)
{
    (void)module;
    return resource ? (HGLOBAL)((const FoundResource *)resource)->data : NULL;
}

LPVOID WINAPI LockResource(HGLOBAL data)
{
    return data;
}

DWORD WINAPI SizeofResource(HMODULE module, HRSRC resource)
{
    (void)module;
    return resource ? ((const FoundResource *)resource)->size : 0;
}

BOOL WINAPI FreeResource(HGLOBAL data)
{
    (void)data;
    return FALSE;
}

static const WCHAR *find_string(HINSTANCE instance, UINT id, int *length)
{
    if (rr95_module_is_exe(instance)) {
        if (!rr95_exe_strings) return NULL;
        for (size_t i = 0; i < rr95_exe_string_count; ++i) {
            if (rr95_exe_strings[i].id == id) {
                *length = (int)rr95_exe_strings[i].length;
                return (const WCHAR *)rr95_exe_strings[i].text;
            }
        }
        return NULL;
    }
    DWORD size;
    const unsigned char *block = rr95_module_find_resource(instance, RT_STRING, MAKEINTRESOURCEA((id >> 4) + 1), &size);
    if (!block) return NULL;
    size_t offset = 0;
    for (UINT index = 0; index < (id & 15); ++index) {
        if (offset + 2 > size) return NULL;
        offset += 2 + (size_t)read16(block + offset) * 2;
    }
    if (offset + 2 > size) return NULL;
    size_t count = read16(block + offset);
    if (offset + 2 + count * 2 > size) return NULL;
    *length = (int)count;
    return (const WCHAR *)(block + offset + 2);
}

int WINAPI LoadStringW(HINSTANCE instance, UINT id, LPWSTR buffer, int size)
{
    int length = 0;
    const WCHAR *text = find_string(instance, id, &length);
    if (!buffer) return 0;
    if (!size) {
        *(const WCHAR **)buffer = text;
        return text ? length : 0;
    }
    if (!text || !length) {
        buffer[0] = 0;
        SetLastError(ERROR_RESOURCE_NAME_NOT_FOUND);
        return 0;
    }
    int count = length < size - 1 ? length : size - 1;
    for (int i = 0; i < count; ++i) {
        const unsigned char *bytes = (const unsigned char *)(text + i);
        buffer[i] = (WCHAR)(bytes[0] | bytes[1] << 8);
    }
    buffer[count] = 0;
    return count;
}

int WINAPI LoadStringA(HINSTANCE instance, UINT id, LPSTR buffer, int size)
{
    int length = 0;
    const WCHAR *text = find_string(instance, id, &length);
    if (!buffer || size <= 0) return 0;
    if (!text || !length) {
        buffer[0] = 0;
        SetLastError(ERROR_RESOURCE_NAME_NOT_FOUND);
        return 0;
    }
    WCHAR *copy = malloc(((size_t)length + 1) * sizeof *copy);
    if (!copy) {
        buffer[0] = 0;
        return 0;
    }
    for (int i = 0; i < length; ++i) {
        const unsigned char *bytes = (const unsigned char *)(text + i);
        copy[i] = (WCHAR)(bytes[0] | bytes[1] << 8);
    }
    int written = WideCharToMultiByte(CP_ACP, 0, copy, length, buffer, size - 1, NULL, NULL);
    if (!written && length) {
        char *full = malloc((size_t)length * 4 + 1);
        int all = full ? WideCharToMultiByte(CP_ACP, 0, copy, length, full, length * 4, NULL, NULL) : 0;
        written = all < size - 1 ? all : size - 1;
        if (full) memcpy(buffer, full, (size_t)written);
        free(full);
    }
    free(copy);
    buffer[written] = 0;
    return written;
}

HANDLE WINAPI rr95_native_CreateFileA(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security,
                                      DWORD disposition, DWORD flags, HANDLE template_file);
BOOL WINAPI rr95_native_QueryPerformanceCounter(LARGE_INTEGER *count);
DWORD WINAPI rr95_native_WaitForSingleObject(HANDLE handle, DWORD milliseconds);
HANDLE WINAPI rr95_native_CreateEventA(LPSECURITY_ATTRIBUTES security, BOOL manual_reset, BOOL initial_state,
                                       LPCSTR name);
HANDLE WINAPI rr95_native_CreateSemaphoreA(LPSECURITY_ATTRIBUTES security, LONG initial_count, LONG maximum_count,
                                           LPCSTR name);

#define PROC(module, name, function) {module, name, (FARPROC)(void (*)(void))function}

FARPROC rr95_system_proc(const char *module, const char *name)
{
    static const struct {
        const char *module;
        const char *name;
        FARPROC proc;
    } procs[] = {
        PROC("kernel32.dll", "CreateFileA", rr95_native_CreateFileA),
        PROC("kernel32.dll", "QueryPerformanceCounter", rr95_native_QueryPerformanceCounter),
        PROC("kernel32.dll", "WaitForSingleObject", rr95_native_WaitForSingleObject),
        PROC("kernel32.dll", "CreateEventA", rr95_native_CreateEventA),
        PROC("kernel32.dll", "CreateSemaphoreA", rr95_native_CreateSemaphoreA),
        PROC("gdi32.dll", "TextOutA", rr95_gdi_TextOutA),
        PROC("user32.dll", "DrawTextA", rr95_gdi_DrawTextA),
        PROC("user32.dll", "DrawTextExA", rr95_gdi_DrawTextExA),
        PROC("winmm.dll", "midiOutOpen", midiOutOpen),
        PROC("winmm.dll", "midiOutShortMsg", midiOutShortMsg),
        PROC("winmm.dll", "midiOutClose", midiOutClose),
    };
    for (size_t i = 0; i < sizeof procs / sizeof procs[0]; ++i) {
        if (!strcasecmp(procs[i].module, module) && !strcmp(procs[i].name, name)) return procs[i].proc;
    }
    return NULL;
}
