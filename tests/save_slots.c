#include "../src/features/save_slots.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static const uint8_t sample_player[32] = {0, 3, 2, 0x15, 12, 4, 0, 1, 0x31, 0xd4, 0, 0, 'T', 'e', 's', 't', 'e', 'r'};

static void sample(uint8_t image[RR95_SAVE_BYTES], uint8_t character, uint32_t cash)
{
    uint8_t player[32];
    uint32_t rider[30];
    memcpy(player, sample_player, sizeof player);
    player[1] = character;
    memcpy(player + 8, &cash, 4);
    for (int i = 0; i < 30; ++i) rider[i] = (uint32_t)(i * 7 + 1);
    rr95_save_image(player, rider, image);
}

static void test_format(void)
{
    uint8_t image[RR95_SAVE_BYTES];
    sample(image, 3, 54321);
    uint32_t stored;
    memcpy(&stored, image, 4);
    CHECK(stored == 0xf4cee32bu);
    CHECK(rr95_save_checksum(image + 4, RR95_SAVE_BYTES - 4) == 0xf4cee32bu);
    RRSaveInfo info;
    CHECK(rr95_save_parse(image, sizeof image, &info) == RR95_SAVE_OK);
    CHECK(info.character == 3);
    CHECK(info.level == 2);
    CHECK(info.courses_won == 0x15);
    CHECK(info.bike == 12);
    CHECK(info.cash == 54321);
    CHECK(!strcmp(info.name, "Tester"));
    CHECK(rr95_save_parse(image, RR95_SAVE_BYTES - 1, &info) == RR95_SAVE_SHORT);
    uint8_t copy[RR95_SAVE_BYTES];
    memcpy(copy, image, sizeof copy);
    copy[7] ^= 1;
    CHECK(rr95_save_parse(copy, sizeof copy, &info) == RR95_SAVE_NOT_A_SAVE);
    memcpy(copy, image, sizeof copy);
    copy[100] ^= 0x40;
    CHECK(rr95_save_parse(copy, sizeof copy, &info) == RR95_SAVE_BAD_CHECKSUM);
    uint8_t player[32];
    uint32_t rider[30] = {0};
    memcpy(player, sample_player, sizeof player);
    memset(player + 12, 'x', 20);
    rr95_save_image(player, rider, copy);
    CHECK(rr95_save_parse(copy, sizeof copy, &info) == RR95_SAVE_OK);
    CHECK(strlen(info.name) == RR95_SAVE_NAME_BYTES - 1);
    CHECK(rr95_save_qualified(0x15) == 3);
    CHECK(rr95_save_qualified(0x1f) == 5);
    CHECK(rr95_save_qualified(0xe0) == 0);
    CHECK(rr95_save_qualified(0) == 0);
}

static void test_paths(void)
{
    char out[RR95_SAVE_PATH];
    CHECK(rr95_save_folder_for("C:\\Games\\rr95\\rr95.ini", out, sizeof out) && !strcmp(out, "C:\\Games\\rr95\\saves"));
    CHECK(rr95_save_folder_for("C:/Games/rr95/rr95.ini", out, sizeof out) && !strcmp(out, "C:/Games/rr95\\saves"));
    CHECK(!rr95_save_folder_for("rr95.ini", out, sizeof out));
    CHECK(!rr95_save_folder_for(NULL, out, sizeof out));
    CHECK(!rr95_save_folder_for("C:\\a\\rr95.ini", out, 8));
    CHECK(rr95_save_same_file("C:\\A\\B.RRS", "c:/a/b.rrs"));
    CHECK(rr95_save_same_file("C:\\A\\.\\B.RRS", "C:\\A\\b.rrs"));
    CHECK(!rr95_save_same_file("C:\\A\\B.RRS", "C:\\A\\C.RRS"));
    CHECK(!rr95_save_same_file("", "C:\\A\\C.RRS"));
}

static int ten_per_char(const char *text, void *context)
{
    int widest = 0, line = 0;
    ++*(int *)context;
    for (; *text; ++text) {
        line = *text == '\n' ? 0 : line + 10;
        if (line > widest) widest = line;
    }
    return widest;
}

static bool one_line_within(const char *text, int max_width)
{
    int line = 0;
    for (; *text; ++text) {
        line = *text == '\n' ? 0 : line + 10;
        if (line > max_width) return false;
    }
    return true;
}

static void test_footer(void)
{
    char out[RR95_SAVE_PATH + 96];
    int calls = 0;
    const char *date = "11/29/2026  2:52 PM";
    CHECK(rr95_save_footer_text("C:\\Users\\Rider\\AppData\\Roaming\\rr95\\saves\\Save 2026-11-29 14.53.08.RRS", date,
                                280, ten_per_char, &calls, out, sizeof out));
    CHECK(!strcmp(out, "Save 2026-11-29 14.53.08"));
    CHECK(rr95_save_footer_text("C:\\Games\\saves\\Save 2026-11-29 14.53.08 (2).rrs", date, 280, ten_per_char, &calls,
                                out, sizeof out));
    CHECK(!strcmp(out, "Save 2026-11-29 14.53.08 (2)"));
    CHECK(rr95_save_footer_text("C:\\Program Files\\Road Rash\\Game.RRS", date, 280, ten_per_char, &calls, out,
                                sizeof out));
    CHECK(!strcmp(out, "Game  11/29/2026  2:52 PM"));
    CHECK(!strchr(out, '\\') && !strchr(out, '\n') && !strstr(out, "Program Files") && !strstr(out, ".RRS"));
    CHECK(rr95_save_footer_text("D:/rash/My Save.rrs", "", 280, ten_per_char, &calls, out, sizeof out));
    CHECK(!strcmp(out, "My Save"));
    CHECK(rr95_save_footer_text("Personal.RRS", NULL, 280, ten_per_char, &calls, out, sizeof out));
    CHECK(!strcmp(out, "Personal"));
    CHECK(rr95_save_footer_text("C:\\a\\Save 2026-11-29 14.53.08 copy.RRS", date, 300, ten_per_char, &calls, out,
                                sizeof out));
    CHECK(!strcmp(out, "Save 2026-11-29 14.53.08 copy"));
    CHECK(rr95_save_footer_text("C:\\a\\Save 2026-11-29 14.53.08 copy.RRS", date, 500, ten_per_char, &calls, out,
                                sizeof out));
    CHECK(!strcmp(out, "Save 2026-11-29 14.53.08 copy  11/29/2026  2:52 PM"));

    CHECK(rr95_save_footer_text("C:\\saves\\AVeryLongSaveNameWithNoSpacesAtAllThatRunsOn.RRS", date, 280, ten_per_char,
                                &calls, out, sizeof out));
    CHECK(!strcmp(out, "AVeryLongSaveNameWithNoSp..."));
    CHECK(one_line_within(out, 280));
    CHECK(rr95_save_footer_text("C:\\saves\\Twenty Five Chars Long X   And More.RRS", NULL, 280, ten_per_char, &calls,
                                out, sizeof out));
    CHECK(!strcmp(out, "Twenty Five Chars Long X..."));
    CHECK(rr95_save_footer_text("C:\\saves\\Game.RRS", "a date far too wide for the footer box", 280, ten_per_char,
                                &calls, out, sizeof out));
    CHECK(!strcmp(out, "Game"));
    for (int width = 40; width <= 640; width += 20) {
        CHECK(rr95_save_footer_text("C:\\x\\Save 2026-11-29 14.53.08 With A Long Tail Name.RRS", date, width,
                                    ten_per_char, &calls, out, sizeof out));
        CHECK(one_line_within(out, width));
        CHECK(out[0] == 'S');
    }
    calls = 0;
    CHECK(rr95_save_footer_text("C:\\x\\Game.RRS", date, 280, NULL, NULL, out, sizeof out));
    CHECK(!strcmp(out, "Game  11/29/2026  2:52 PM") && calls == 0);

    CHECK(!rr95_save_footer_text("", date, 280, ten_per_char, &calls, out, sizeof out) && !out[0]);
    CHECK(!rr95_save_footer_text(NULL, date, 280, ten_per_char, &calls, out, sizeof out) && !out[0]);
    CHECK(!rr95_save_footer_text("C:\\saves\\", date, 280, ten_per_char, &calls, out, sizeof out));
    CHECK(!rr95_save_footer_text("C:\\saves\\.RRS", date, 280, ten_per_char, &calls, out, sizeof out));
    CHECK(rr95_save_footer_text("C:\\x\\Game.RRS", date, 280, ten_per_char, &calls, out, 5) && !strcmp(out, "Game"));
    CHECK(!rr95_save_footer_text("C:\\x\\Game.RRS", date, 280, ten_per_char, &calls, out, 0));
}

static char *read_text(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    fseek(file, 0, SEEK_SET);
    char *text = size >= 0 ? malloc((size_t)size + 1) : NULL;
    if (text && fread(text, 1, (size_t)size, file) == (size_t)size) text[size] = 0;
    else free(text), text = NULL;
    fclose(file);
    return text;
}

static void test_footer_view(const char *views)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/MENUSCREENS.C", views);
    char *text = read_text(path);
    CHECK(text && strstr(text, "sprintf(g_szTrackDisplayBuf, g_pLocaleStrings[15], rr95_save_footer_name(g_szSaveFilePath));"));
    CHECK(text && !strstr(text, "g_pLocaleStrings[15], szSave)"));
    free(text);
}

static void test_grid(void)
{
    CHECK(rr95_save_grid_move(0, 7, 3, -1, 0) == 6);
    CHECK(rr95_save_grid_move(6, 7, 3, 1, 0) == 0);
    CHECK(rr95_save_grid_move(1, 7, 3, 0, 1) == 4);
    CHECK(rr95_save_grid_move(4, 7, 3, 0, 1) == 6);
    CHECK(rr95_save_grid_move(5, 7, 3, 0, 1) == 6);
    CHECK(rr95_save_grid_move(6, 7, 3, 0, 1) == 6);
    CHECK(rr95_save_grid_move(2, 7, 3, 0, -1) == 2);
    CHECK(rr95_save_grid_move(4, 7, 3, 0, -1) == 1);
    CHECK(rr95_save_grid_move(9, 7, 3, 0, 0) == 6);
    CHECK(rr95_save_grid_move(0, 0, 3, 1, 0) == 0);
    CHECK(rr95_save_grid_move(0, 1, 3, 1, 1) == 0);
    CHECK(rr95_save_grid_scroll(6, 3, 2, 0, 7) == 1);
    CHECK(rr95_save_grid_scroll(0, 3, 2, 1, 7) == 0);
    CHECK(rr95_save_grid_scroll(3, 3, 2, 1, 7) == 1);
    CHECK(rr95_save_grid_scroll(2, 3, 2, 5, 7) == 0);
    CHECK(rr95_save_grid_scroll(0, 3, 2, 3, 4) == 0);
    CHECK(rr95_save_grid_scroll(11, 4, 2, 0, 12) == 1);
}

static bool write_file(const char *path, const void *bytes, DWORD size, int age_days)
{
    HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(file, bytes, size, &written, NULL) && written == size;
    SYSTEMTIME system = {2026, 11, 0, 20, 12, 0, 0, 0};
    FILETIME time;
    SystemTimeToFileTime(&system, &time);
    ULARGE_INTEGER value = {{time.dwLowDateTime, time.dwHighDateTime}};
    value.QuadPart -= (ULONGLONG)age_days * 24 * 3600 * 10000000ull;
    time.dwLowDateTime = value.LowPart;
    time.dwHighDateTime = value.HighPart;
    ok = ok && SetFileTime(file, NULL, NULL, &time);
    CloseHandle(file);
    return ok;
}

static bool same_bytes(const char *path, const uint8_t *bytes, DWORD size)
{
    uint8_t read[RR95_SAVE_BYTES * 2];
    DWORD got = 0;
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return false;
    BOOL ok = ReadFile(file, read, sizeof read, &got, NULL);
    CloseHandle(file);
    return ok && got == size && !memcmp(read, bytes, size);
}

static void remove_tree(const char *folder)
{
    char pattern[MAX_PATH], path[MAX_PATH];
    WIN32_FIND_DATAA found;
    snprintf(pattern, sizeof pattern, "%s\\*", folder);
    HANDLE search = FindFirstFileA(pattern, &found);
    if (search != INVALID_HANDLE_VALUE) {
        do {
            if (!strcmp(found.cFileName, ".") || !strcmp(found.cFileName, "..")) continue;
            snprintf(path, sizeof path, "%s\\%s", folder, found.cFileName);
            if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) remove_tree(path);
            else DeleteFileA(path);
        } while (FindNextFileA(search, &found));
        FindClose(search);
    }
    RemoveDirectoryA(folder);
}

static void test_large_list(const char *root)
{
    enum { OWN_SAVES = RR95_SAVE_LIMIT + 24, GAME_SAVES = 4 };
    char saves[MAX_PATH], game[MAX_PATH], path[MAX_PATH], expected[64];
    snprintf(saves, sizeof saves, "%s\\many-saves", root);
    snprintf(game, sizeof game, "%s\\many-game", root);
    CHECK(CreateDirectoryA(saves, NULL));
    CHECK(CreateDirectoryA(game, NULL));
    uint8_t image[RR95_SAVE_BYTES];
    sample(image, 3, 54321);
    for (int i = 0; i < OWN_SAVES; ++i) {
        snprintf(path, sizeof path, "%s\\A%03d.RRS", saves, i);
        CHECK(write_file(path, image, sizeof image, OWN_SAVES + 32 - i));
    }
    for (int i = 0; i < GAME_SAVES; ++i) {
        snprintf(path, sizeof path, "%s\\Z%03d.RRS", game, i);
        CHECK(write_file(path, image, sizeof image, i));
    }
    RRSaveSlot slots[RR95_SAVE_LIMIT];
    RRSaveFolder folders[3] = {{saves, true}, {game, false}, {saves, true}};
    int count = rr95_save_list(folders, 3, slots, RR95_SAVE_LIMIT);
    CHECK(count == RR95_SAVE_LIMIT);
    bool newest = count == RR95_SAVE_LIMIT;
    for (int i = 0; i < count; ++i) {
        if (i < GAME_SAVES) snprintf(expected, sizeof expected, "Z%03d.RRS", i);
        else snprintf(expected, sizeof expected, "A%03d.RRS", OWN_SAVES - 1 - (i - GAME_SAVES));
        newest = newest && !strcmp(slots[i].file, expected) && slots[i].writable == (i >= GAME_SAVES);
    }
    CHECK(newest);
    CHECK(rr95_save_list(folders, 2, slots, 1) == 1 && !strcmp(slots[0].file, "Z000.RRS"));
    snprintf(path, sizeof path, "%s\\Z003.RRS", game);
    CHECK(write_file(path, image, sizeof image, 0));
    CHECK(rr95_save_list(folders, 2, slots, 2) == 2);
    CHECK(!strcmp(slots[0].file, "Z000.RRS") && !strcmp(slots[1].file, "Z003.RRS"));
    CHECK(rr95_save_list(folders, 2, slots, 0) == 0);
    CHECK(rr95_save_list(folders, 2, slots, -1) == 0);
    CHECK(rr95_save_list(folders, 2, NULL, 1) == 0);
    CHECK(rr95_save_list(NULL, 2, slots, 1) == 0);
}

static void test_copy_detection(const char *root)
{
    char saves[MAX_PATH], game[MAX_PATH], source_path[MAX_PATH], copy_path[MAX_PATH], imported[MAX_PATH];
    snprintf(saves, sizeof saves, "%s\\copy-saves", root);
    snprintf(game, sizeof game, "%s\\copy-game", root);
    CHECK(CreateDirectoryA(saves, NULL));
    CHECK(CreateDirectoryA(game, NULL));
    snprintf(source_path, sizeof source_path, "%s\\Career.RRS", game);
    snprintf(copy_path, sizeof copy_path, "%s\\Career.RRS", saves);
    uint8_t image[RR95_SAVE_BYTES];
    sample(image, 3, 54321);
    CHECK(write_file(source_path, image, sizeof image, 2));
    CHECK(write_file(copy_path, image, sizeof image, 1));
    RRSaveSlot source, copy;
    CHECK(rr95_save_read(source_path, &source));
    CHECK(rr95_save_read(copy_path, &copy));
    source.writable = false;
    CHECK(rr95_save_is_copy(&source, &copy));
    CHECK(!rr95_save_is_copy(NULL, &copy));
    CHECK(!rr95_save_is_copy(&source, NULL));
    source.writable = true;
    CHECK(!rr95_save_is_copy(&source, &copy));
    source.writable = false;
    copy.writable = false;
    CHECK(!rr95_save_is_copy(&source, &copy));
    copy.writable = true;
    copy.status = RR95_SAVE_BAD_CHECKSUM;
    CHECK(!rr95_save_is_copy(&source, &copy));
    copy.status = RR95_SAVE_OK;
    HANDLE busy = CreateFileA(copy_path, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    CHECK(busy != INVALID_HANDLE_VALUE);
    CHECK(!rr95_save_is_copy(&source, &copy));
    if (busy != INVALID_HANDLE_VALUE) CloseHandle(busy);
    CHECK(rr95_save_is_copy(&source, &copy));

    /* Only the career's grudge record changes; every field on the card stays equal. */
    image[40] ^= 0x40;
    uint32_t checksum = rr95_save_checksum(image + 4, sizeof image - 4);
    memcpy(image, &checksum, sizeof checksum);
    CHECK(write_file(copy_path, image, sizeof image, 0));
    CHECK(rr95_save_read(copy_path, &copy));
    CHECK(copy.status == RR95_SAVE_OK && !memcmp(&source.info, &copy.info, sizeof source.info));
    CHECK(!rr95_save_is_copy(&source, &copy));
    CHECK(rr95_save_import(source_path, saves, imported, sizeof imported));
    snprintf(copy_path, sizeof copy_path, "%s\\Career (2).RRS", saves);
    CHECK(!strcmp(imported, copy_path));

    /* Compare the entire file, including length and bytes beyond the first read block. */
    uint8_t extended[RR95_SAVE_BYTES + 4096 + 16];
    sample(extended, 3, 54321);
    memset(extended + RR95_SAVE_BYTES, 0x77, sizeof extended - RR95_SAVE_BYTES);
    snprintf(copy_path, sizeof copy_path, "%s\\Career.RRS", saves);
    CHECK(write_file(source_path, extended, sizeof extended, 2));
    CHECK(write_file(copy_path, extended, sizeof extended - 1, 1));
    CHECK(!rr95_save_is_copy(&source, &copy));
    CHECK(write_file(copy_path, extended, sizeof extended, 1));
    CHECK(rr95_save_is_copy(&source, &copy));
    extended[sizeof extended - 1] ^= 1;
    CHECK(write_file(copy_path, extended, sizeof extended, 1));
    CHECK(!rr95_save_is_copy(&source, &copy));
    CHECK(rr95_save_import(source_path, saves, imported, sizeof imported));
    snprintf(copy_path, sizeof copy_path, "%s\\Career (3).RRS", saves);
    CHECK(!strcmp(imported, copy_path));
    CHECK(rr95_save_import(source_path, saves, imported, sizeof imported) && !strcmp(imported, copy_path));
}

static void test_files(const char *root)
{
    char saves[MAX_PATH], game[MAX_PATH], path[MAX_PATH], backup[MAX_PATH];
    remove_tree(root);
    CreateDirectoryA(root, NULL);
    snprintf(saves, sizeof saves, "%s\\saves", root);
    snprintf(game, sizeof game, "%s\\game", root);
    CHECK(CreateDirectoryA(saves, NULL));
    CHECK(CreateDirectoryA(game, NULL));
    uint8_t a[RR95_SAVE_BYTES], b[RR95_SAVE_BYTES], c[RR95_SAVE_BYTES];
    sample(a, 1, 100);
    sample(b, 2, 200);
    sample(c, 8, 300);
    snprintf(path, sizeof path, "%s\\Old.RRS", saves);
    CHECK(write_file(path, a, sizeof a, 5));
    snprintf(path, sizeof path, "%s\\Newest.rrs", saves);
    CHECK(write_file(path, b, sizeof b, 1));
    snprintf(path, sizeof path, "%s\\Broken.RRS", saves);
    CHECK(write_file(path, "not a save", 10, 3));
    snprintf(path, sizeof path, "%s\\notes.txt", saves);
    CHECK(write_file(path, a, sizeof a, 0));
    snprintf(path, sizeof path, "%s\\Personal.RRS", game);
    CHECK(write_file(path, c, sizeof c, 2));

    RRSaveSlot slots[8];
    RRSaveFolder folders[3] = {{saves, true}, {game, false}, {saves, true}};
    int count = rr95_save_list(folders, 3, slots, 8);
    CHECK(count == 4);
    if (count == 4) {
        CHECK(!strcmp(slots[0].file, "Newest.rrs") && slots[0].info.character == 2 && slots[0].writable);
        CHECK(!strcmp(slots[1].file, "Personal.RRS") && !slots[1].writable && slots[1].info.cash == 300);
        CHECK(!strcmp(slots[2].file, "Broken.RRS") && slots[2].status == RR95_SAVE_SHORT && slots[2].writable);
        CHECK(!strcmp(slots[3].file, "Old.RRS") && slots[3].status == RR95_SAVE_OK && slots[3].info.cash == 100);
        CHECK(slots[0].modified > slots[1].modified && slots[1].modified > slots[2].modified);
    }
    CHECK(rr95_save_list(folders, 1, slots, 8) == 3);
    CHECK(rr95_save_list(folders, 2, slots, 2) == 2);
    CHECK(!strcmp(slots[0].file, "Newest.rrs") && !strcmp(slots[1].file, "Personal.RRS"));
    CHECK(!slots[1].writable);

    CHECK(rr95_save_new_path(saves, 2026, 11, 23, 14, 5, 9, path, sizeof path));
    char expected[MAX_PATH];
    snprintf(expected, sizeof expected, "%s\\Save 2026-11-23 14.05.09.RRS", saves);
    CHECK(!strcmp(path, expected));
    CHECK(write_file(path, a, sizeof a, 0));
    CHECK(rr95_save_new_path(saves, 2026, 11, 23, 14, 5, 9, path, sizeof path));
    snprintf(expected, sizeof expected, "%s\\Save 2026-11-23 14.05.09 (2).RRS", saves);
    CHECK(!strcmp(path, expected));
    CHECK(!rr95_save_new_path(saves, 2026, 11, 23, 14, 5, 9, path, 20));

    snprintf(path, sizeof path, "%s\\Old.RRS", saves);
    snprintf(backup, sizeof backup, "%s\\backup\\Old.RRS", saves);
    CHECK(rr95_save_backup(path));
    CHECK(same_bytes(backup, a, sizeof a));
    CHECK(write_file(path, b, sizeof b, 0));
    CHECK(rr95_save_backup(path));
    CHECK(same_bytes(backup, b, sizeof b));
    CHECK(same_bytes(path, b, sizeof b));
    snprintf(path, sizeof path, "%s\\Missing.RRS", saves);
    CHECK(rr95_save_backup(path));
    CHECK(!rr95_save_delete(path));

    char imported[MAX_PATH], again[MAX_PATH], other[MAX_PATH];
    snprintf(path, sizeof path, "%s\\Personal.RRS", game);
    CHECK(SetFileAttributesA(path, FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_ARCHIVE));
    snprintf(expected, sizeof expected, "%s\\Personal.RRS", saves);
    CHECK(rr95_save_import(path, saves, imported, sizeof imported) && !strcmp(imported, expected));
    CHECK(same_bytes(imported, c, sizeof c));
    CHECK(!(GetFileAttributesA(imported) & FILE_ATTRIBUTE_READONLY));
    CHECK(GetFileAttributesA(path) & FILE_ATTRIBUTE_READONLY);
    HANDLE writable = CreateFileA(imported, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    CHECK(writable != INVALID_HANDLE_VALUE);
    if (writable != INVALID_HANDLE_VALUE) CloseHandle(writable);
    CHECK(SetFileAttributesA(imported, FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_ARCHIVE));
    CHECK(rr95_save_import(path, saves, again, sizeof again) && !strcmp(again, expected));
    DWORD attributes = GetFileAttributesA(imported);
    CHECK(!(attributes & FILE_ATTRIBUTE_READONLY));
    CHECK((attributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_ARCHIVE)) ==
          (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_ARCHIVE));
    CHECK(GetFileAttributesA(path) & FILE_ATTRIBUTE_READONLY);
    CHECK(SetFileAttributesA(imported, FILE_ATTRIBUTE_NORMAL));
    CHECK(!rr95_save_import(path, game, again, sizeof again));
    CHECK(GetFileAttributesA(path) & FILE_ATTRIBUTE_READONLY);
    CHECK(same_bytes(path, c, sizeof c));
    CHECK(write_file(imported, a, sizeof a, 0));
    snprintf(expected, sizeof expected, "%s\\Personal (2).RRS", saves);
    CHECK(rr95_save_import(path, saves, other, sizeof other) && !strcmp(other, expected));
    CHECK(same_bytes(other, c, sizeof c));
    CHECK(same_bytes(path, c, sizeof c));
    CHECK(GetFileAttributesA(path) & FILE_ATTRIBUTE_READONLY);
    CHECK(SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL));
    CHECK(SetFileAttributesA(other, FILE_ATTRIBUTE_NORMAL));
    CHECK(DeleteFileA(imported) && DeleteFileA(other));
    snprintf(path, sizeof path, "%s\\Missing.RRS", game);
    CHECK(!rr95_save_import(path, saves, other, sizeof other));

    snprintf(path, sizeof path, "%s\\Newest.rrs", saves);
    snprintf(backup, sizeof backup, "%s\\backup\\Newest.rrs", saves);
    CHECK(rr95_save_delete(path));
    CHECK(GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES);
    CHECK(same_bytes(backup, b, sizeof b));
    CHECK(rr95_save_list(folders, 1, slots, 8) == 3);
    test_large_list(root);
    test_copy_detection(root);
    remove_tree(root);
}

int main(int argc, char **argv)
{
    test_format();
    test_paths();
    test_grid();
    test_footer();
    test_files(argc > 1 ? argv[1] : "save_slots_test");
    if (argc > 2) test_footer_view(argv[2]);
    else puts("save slots: no compiler views given, footer hook check skipped.");
    if (failures) fprintf(stderr, "%d save slot check(s) failed\n", failures);
    else puts("save slots: all checks passed");
    return failures ? 1 : 0;
}
