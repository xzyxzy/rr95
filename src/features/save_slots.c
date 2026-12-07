#include "save_slots.h"
#include "../common/byte_order.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    OFFSET_CHECKSUM = 0, OFFSET_MAGIC = 4, OFFSET_PLAYER = 8, OFFSET_RIDER = 40,
    PLAYER_CHARACTER = 1, PLAYER_LEVEL = 2, PLAYER_COURSES_WON = 3, PLAYER_BIKE = 4,
    PLAYER_CASH = 8, PLAYER_NAME = 12
};

static void write32(uint8_t *bytes, uint32_t value)
{
    for (int i = 0; i < 4; ++i) bytes[i] = (uint8_t)(value >> (8 * i));
}

uint32_t rr95_save_checksum(const uint8_t *bytes, size_t length)
{
    int32_t alternating = 0;
    uint32_t weighted = 0, sum = 0;
    while (length) {
        sum += *bytes;
        weighted += (uint32_t)*bytes * (uint32_t)length;
        if (length & 1) alternating += *bytes;
        else alternating -= *bytes;
        ++bytes;
        --length;
    }
    return (((uint32_t)alternating << 16) | (sum & 0xffff)) ^ weighted;
}

RRSaveStatus rr95_save_parse(const uint8_t *bytes, size_t size, RRSaveInfo *out)
{
    if (out) memset(out, 0, sizeof *out);
    if (!bytes || size < RR95_SAVE_BYTES) return RR95_SAVE_SHORT;
    if (rr_le32(bytes + OFFSET_MAGIC) != RR95_SAVE_MAGIC) return RR95_SAVE_NOT_A_SAVE;
    if (rr95_save_checksum(bytes + OFFSET_MAGIC, RR95_SAVE_BYTES - OFFSET_MAGIC) != rr_le32(bytes + OFFSET_CHECKSUM))
        return RR95_SAVE_BAD_CHECKSUM;
    if (out) {
        const uint8_t *player = bytes + OFFSET_PLAYER;
        out->character = player[PLAYER_CHARACTER];
        out->level = player[PLAYER_LEVEL];
        out->courses_won = player[PLAYER_COURSES_WON];
        out->bike = player[PLAYER_BIKE];
        out->cash = rr_le32(player + PLAYER_CASH);
        memcpy(out->name, player + PLAYER_NAME, RR95_SAVE_NAME_BYTES - 1);
        out->name[RR95_SAVE_NAME_BYTES - 1] = 0;
    }
    return RR95_SAVE_OK;
}

void rr95_save_image(const uint8_t player[32], const uint32_t rider[30], uint8_t out[RR95_SAVE_BYTES])
{
    memset(out, 0, RR95_SAVE_BYTES);
    memcpy(out + OFFSET_PLAYER, player, 32);
    for (int i = 0; i < 30; ++i) write32(out + OFFSET_RIDER + 4 * i, rider[i]);
    write32(out + OFFSET_MAGIC, RR95_SAVE_MAGIC);
    write32(out + OFFSET_CHECKSUM, rr95_save_checksum(out + OFFSET_MAGIC, RR95_SAVE_BYTES - OFFSET_MAGIC));
}

int rr95_save_qualified(uint8_t courses_won)
{
    int count = 0;
    for (int i = 0; i < RR95_SAVE_COURSES; ++i) count += (courses_won >> i) & 1;
    return count;
}

bool rr95_save_folder_for(const char *settings_path, char *out, size_t capacity)
{
    if (!settings_path || !*settings_path || !out || !capacity) return false;
    char folder[RR95_SAVE_PATH];
    if (snprintf(folder, sizeof folder, "%s", settings_path) >= (int)sizeof folder) return false;
    char *slash = strrchr(folder, '\\'), *other = strrchr(folder, '/');
    if (other > slash) slash = other;
    if (!slash) return false;
    *slash = 0;
    return snprintf(out, capacity, "%s\\saves", folder) < (int)capacity;
}

static uint64_t file_time(const FILETIME *time)
{
    return (uint64_t)time->dwHighDateTime << 32 | time->dwLowDateTime;
}

bool rr95_save_read(const char *path, RRSaveSlot *slot)
{
    memset(slot, 0, sizeof *slot);
    if (snprintf(slot->path, sizeof slot->path, "%s", path) >= (int)sizeof slot->path) return false;
    const char *name = strrchr(path, '\\'), *other = strrchr(path, '/');
    if (other > name) name = other;
    snprintf(slot->file, sizeof slot->file, "%s", name ? name + 1 : path);
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &data) || (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
        return false;
    slot->modified = file_time(&data.ftLastWriteTime);
    slot->writable = !(data.dwFileAttributes & FILE_ATTRIBUTE_READONLY);
    uint8_t bytes[RR95_SAVE_BYTES];
    DWORD read = 0;
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return false;
    BOOL ok = ReadFile(file, bytes, sizeof bytes, &read, NULL);
    CloseHandle(file);
    if (!ok) return false;
    slot->status = rr95_save_parse(bytes, read, &slot->info);
    return true;
}

static int newer_first(const void *a, const void *b)
{
    const RRSaveSlot *x = a, *y = b;
    if (x->modified != y->modified) return x->modified > y->modified ? -1 : 1;
    return _stricmp(x->file, y->file);
}

void rr95_save_sort(RRSaveSlot *slots, int count)
{
    if (slots && count > 1) qsort(slots, (size_t)count, sizeof *slots, newer_first);
}

int rr95_save_list(const RRSaveFolder *folders, int folder_count, RRSaveSlot *slots, int capacity)
{
    if (!folders || !slots || capacity <= 0) return 0;
    int count = 0, oldest = 0;
    for (int f = 0; f < folder_count; ++f) {
        if (!folders[f].path || !*folders[f].path) continue;
        char pattern[RR95_SAVE_PATH + 8];
        snprintf(pattern, sizeof pattern, "%s\\*.rrs", folders[f].path);
        WIN32_FIND_DATAA found;
        HANDLE search = FindFirstFileA(pattern, &found);
        if (search == INVALID_HANDLE_VALUE) continue;
        do {
            if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            const char *dot = strrchr(found.cFileName, '.');
            if (!dot || _stricmp(dot, ".rrs")) continue;
            char path[RR95_SAVE_PATH + 8];
            if (snprintf(path, sizeof path, "%s\\%s", folders[f].path, found.cFileName) >= RR95_SAVE_PATH) continue;
            bool duplicate = false;
            for (int i = 0; i < count && !duplicate; ++i) duplicate = rr95_save_same_file(slots[i].path, path);
            RRSaveSlot slot;
            if (duplicate || !rr95_save_read(path, &slot)) continue;
            slot.writable = slot.writable && folders[f].writable;
            if (count < capacity) {
                slots[count] = slot;
                if (!count || newer_first(&slot, &slots[oldest]) > 0) oldest = count;
                ++count;
            } else if (newer_first(&slot, &slots[oldest]) < 0) {
                /* Keep looking in every folder after the bounded list fills. */
                slots[oldest] = slot;
                oldest = 0;
                for (int i = 1; i < count; ++i)
                    if (newer_first(&slots[i], &slots[oldest]) > 0) oldest = i;
            }
        } while (FindNextFileA(search, &found));
        FindClose(search);
    }
    rr95_save_sort(slots, count);
    return count;
}

static bool exists(const char *path)
{
    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
}

bool rr95_save_new_path(const char *folder, int year, int month, int day, int hour, int minute, int second,
                        char *out, size_t capacity)
{
    if (!folder || !*folder || !out || !capacity) return false;
    for (int number = 1; number < 1000; ++number) {
        char suffix[16] = "";
        if (number > 1) snprintf(suffix, sizeof suffix, " (%d)", number);
        int length = snprintf(out, capacity, "%s\\Save %04d-%02d-%02d %02d.%02d.%02d%s.RRS", folder, year, month, day,
                              hour, minute, second, suffix);
        if (length < 0 || (size_t)length >= capacity) return false;
        if (!exists(out)) return true;
    }
    return false;
}

static bool backup_path(const char *path, char *out, size_t capacity)
{
    char folder[RR95_SAVE_PATH];
    if (snprintf(folder, sizeof folder, "%s", path) >= (int)sizeof folder) return false;
    char *slash = strrchr(folder, '\\');
    if (!slash) return false;
    *slash = 0;
    char backups[RR95_SAVE_PATH];
    if (snprintf(backups, sizeof backups, "%s\\backup", folder) >= (int)sizeof backups) return false;
    if (!CreateDirectoryA(backups, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
    return snprintf(out, capacity, "%s\\%s", backups, slash + 1) < (int)capacity;
}

bool rr95_save_livery_path(const char *save, char *out, size_t capacity)
{
    if (!save || !*save || !out || !capacity) return false;
    const char *slash = strrchr(save, '\\'), *other = strrchr(save, '/');
    if (other && (!slash || other > slash)) slash = other;
    const char *dot = strrchr(slash ? slash + 1 : save, '.');
    size_t stem = dot && !_stricmp(dot, ".rrs") ? (size_t)(dot - save) : strlen(save);
    return snprintf(out, capacity, "%.*s%s", (int)stem, save, RR95_SAVE_LIVERY_EXTENSION) < (int)capacity;
}

static bool make_writable(const char *path);

static bool carry_livery(const char *from, const char *to, bool move, bool clear_missing)
{
    char source[RR95_SAVE_PATH], target[RR95_SAVE_PATH];
    if (!rr95_save_livery_path(from, source, sizeof source) || !rr95_save_livery_path(to, target, sizeof target))
        return false;
    if (!exists(source)) return !clear_missing || !exists(target) || DeleteFileA(target);
    bool carried = move ? MoveFileExA(source, target, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)
                        : CopyFileA(source, target, FALSE);
    return carried && (move || make_writable(target));
}

bool rr95_save_backup(const char *path)
{
    char target[RR95_SAVE_PATH];
    if (!path || !exists(path)) return true;
    return backup_path(path, target, sizeof target) && CopyFileA(path, target, FALSE) &&
           carry_livery(path, target, false, true);
}

bool rr95_save_delete(const char *path)
{
    char target[RR95_SAVE_PATH];
    if (!path || !exists(path)) return false;
    if (!backup_path(path, target, sizeof target) ||
        !MoveFileExA(path, target, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED))
        return false;
    if (carry_livery(path, target, true, true)) return true;
    MoveFileExA(target, path, MOVEFILE_COPY_ALLOWED);
    return false;
}

static bool same_contents(const char *a, const char *b)
{
    uint8_t x[4096], y[4096];
    HANDLE fa = CreateFileA(a, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (fa == INVALID_HANDLE_VALUE) return false;
    HANDLE fb = CreateFileA(b, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    LARGE_INTEGER size_a, size_b;
    bool same = fb != INVALID_HANDLE_VALUE && GetFileSizeEx(fa, &size_a) && GetFileSizeEx(fb, &size_b) &&
                size_a.QuadPart == size_b.QuadPart;
    while (same) {
        DWORD nx = 0, ny = 0;
        same = ReadFile(fa, x, sizeof x, &nx, NULL) && ReadFile(fb, y, sizeof y, &ny, NULL) &&
               nx == ny && !memcmp(x, y, nx);
        if (!nx) break;
    }
    if (fb != INVALID_HANDLE_VALUE) CloseHandle(fb);
    CloseHandle(fa);
    return same;
}

static bool same_livery(const char *from, const char *to, bool allow_missing_target)
{
    char source[RR95_SAVE_PATH], target[RR95_SAVE_PATH];
    if (!rr95_save_livery_path(from, source, sizeof source) || !rr95_save_livery_path(to, target, sizeof target))
        return false;
    if (!exists(target)) return allow_missing_target || !exists(source);
    return exists(source) && same_contents(source, target);
}

bool rr95_save_is_copy(const RRSaveSlot *source, const RRSaveSlot *copy)
{
    return source && copy && !source->writable && copy->writable && source->status == RR95_SAVE_OK &&
           copy->status == RR95_SAVE_OK && !_stricmp(source->file, copy->file) &&
           same_contents(source->path, copy->path) && same_livery(source->path, copy->path, false);
}

static bool make_writable(const char *path)
{
    DWORD attributes = GetFileAttributesA(path);
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY)) return false;
    if (!(attributes & FILE_ATTRIBUTE_READONLY)) return true;
    attributes &= ~FILE_ATTRIBUTE_READONLY;
    return SetFileAttributesA(path, attributes ? attributes : FILE_ATTRIBUTE_NORMAL) != 0;
}

bool rr95_save_import(const char *path, const char *folder, char *out, size_t capacity)
{
    if (!path || !folder || !*folder || !out || !capacity || !exists(path)) return false;
    if (!CreateDirectoryA(folder, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
    const char *name = strrchr(path, '\\'), *other = strrchr(path, '/');
    if (other > name) name = other;
    name = name ? name + 1 : path;
    char stem[RR95_SAVE_PATH];
    snprintf(stem, sizeof stem, "%s", name);
    char *dot = strrchr(stem, '.');
    if (dot) *dot = 0;
    for (int number = 1; number < 1000; ++number) {
        char suffix[16] = "";
        if (number > 1) snprintf(suffix, sizeof suffix, " (%d)", number);
        int length = snprintf(out, capacity, "%s\\%s%s.RRS", folder, stem, suffix);
        if (length < 0 || (size_t)length >= capacity) return false;
        if (exists(out)) {
            if (rr95_save_same_file(path, out)) return false;
            if (same_contents(path, out) && same_livery(path, out, true))
                return make_writable(out) && carry_livery(path, out, false, false);
            continue;
        }
        return CopyFileA(path, out, TRUE) && make_writable(out) && carry_livery(path, out, false, false);
    }
    return false;
}

bool rr95_save_same_file(const char *a, const char *b)
{
    if (!a || !b || !*a || !*b) return false;
    char x[MAX_PATH], y[MAX_PATH];
    DWORD lx = GetFullPathNameA(a, sizeof x, x, NULL), ly = GetFullPathNameA(b, sizeof y, y, NULL);
    if (!lx || lx >= sizeof x || !ly || ly >= sizeof y) return !_stricmp(a, b);
    for (char *p = x; *p; ++p) if (*p == '/') *p = '\\';
    for (char *p = y; *p; ++p) if (*p == '/') *p = '\\';
    return !_stricmp(x, y);
}

static bool dated_name(const char *name)
{
    int year, month, day, hour, minute, second, number, used = 0;
    if (sscanf(name, "Save %4d-%2d-%2d %2d.%2d.%2d%n", &year, &month, &day, &hour, &minute, &second, &used) != 6 ||
        !used)
        return false;
    name += used;
    if (!*name) return true;
    used = 0;
    return sscanf(name, " (%d)%n", &number, &used) == 1 && used && !name[used];
}

static bool fits(const char *text, int max_width, RRSaveTextWidth width, void *context)
{
    return !width || max_width <= 0 || width(text, context) <= max_width;
}

bool rr95_save_footer_text(const char *path, const char *date, int max_width, RRSaveTextWidth width, void *context,
                           char *out, size_t capacity)
{
    if (!out || !capacity) return false;
    *out = 0;
    if (!path || !*path) return false;
    const char *name = strrchr(path, '\\'), *other = strrchr(path, '/');
    if (other > name) name = other;
    name = name ? name + 1 : path;
    char stem[RR95_SAVE_PATH], shown[RR95_SAVE_PATH + 4];
    snprintf(stem, sizeof stem, "%s", name);
    size_t length = strlen(stem);
    if (length >= 4 && !_stricmp(stem + length - 4, ".RRS")) stem[length -= 4] = 0;
    if (!length) return false;
    snprintf(shown, sizeof shown, "%s", stem);
    while (!fits(shown, max_width, width, context) && length > 1) {
        --length;
        while (length > 1 && stem[length - 1] == ' ') --length;
        snprintf(shown, sizeof shown, "%.*s...", (int)length, stem);
    }
    char dated[sizeof shown + 104];
    snprintf(dated, sizeof dated, "%s  %s", shown, date ? date : "");
    if (date && *date && !dated_name(stem) && fits(dated, max_width, width, context))
        snprintf(out, capacity, "%s", dated);
    else
        snprintf(out, capacity, "%s", shown);
    return true;
}

int rr95_save_grid_move(int index, int count, int columns, int dx, int dy)
{
    if (count <= 0) return 0;
    if (columns < 1) columns = 1;
    if (index < 0) index = 0;
    if (index >= count) index = count - 1;
    if (dx) index = ((index + dx) % count + count) % count;
    if (dy < 0 && index >= columns) index -= columns;
    if (dy > 0) {
        int last_row = (count - 1) / columns;
        if (index / columns < last_row) index = index + columns < count ? index + columns : count - 1;
    }
    return index;
}

int rr95_save_grid_scroll(int index, int columns, int visible_rows, int scroll, int count)
{
    if (columns < 1) columns = 1;
    if (visible_rows < 1) visible_rows = 1;
    int rows = count > 0 ? (count + columns - 1) / columns : 0;
    int row = index > 0 ? index / columns : 0;
    if (row < scroll) scroll = row;
    if (row >= scroll + visible_rows) scroll = row - visible_rows + 1;
    int last = rows - visible_rows;
    if (scroll > last) scroll = last;
    if (scroll < 0) scroll = 0;
    return scroll;
}
