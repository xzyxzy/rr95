#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

#include "../../src/audio/rrm.h"
#include "../../src/audio/mp3.h"

enum { PATH_CAPACITY = 2048 };
static unsigned converted, failed;

static bool join(WCHAR *out, const WCHAR *folder, const WCHAR *name)
{
    int n = swprintf(out, PATH_CAPACITY, L"%ls%ls%ls", folder,
                     *folder && folder[wcslen(folder) - 1] != L'\\' && folder[wcslen(folder) - 1] != L'/' ? L"\\" : L"", name);
    return n >= 0 && n < PATH_CAPACITY;
}

static bool create_folder(const WCHAR *folder)
{
    size_t bytes = wcslen(folder);
    if (!bytes || bytes >= PATH_CAPACITY) return false;
    WCHAR path[PATH_CAPACITY];
    wcscpy(path, folder);
    for (size_t i = 1; i <= bytes; ++i) {
        if (path[i] && path[i] != L'/' && path[i] != L'\\') continue;
        if (path[i - 1] == L':' || (i == 1 && path[0] == L'\\')) continue;
        WCHAR saved = path[i];
        path[i] = 0;
        bool ok = CreateDirectoryW(path, NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
        path[i] = saved;
        if (!ok) return false;
    }
    DWORD attributes = GetFileAttributesW(folder);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
}

static bool convert(const WCHAR *input, const WCHAR *folder)
{
    const WCHAR *base = input;
    for (const WCHAR *p = input; *p; ++p) if (*p == L'/' || *p == L'\\') base = p + 1;
    size_t length = wcslen(base);
    if (length < 5 || _wcsicmp(base + length - 4, L".mp3") || length >= PATH_CAPACITY - 4) return false;
    WCHAR name[PATH_CAPACITY], destination[PATH_CAPACITY], temporary[PATH_CAPACITY];
    wcscpy(name, base);
    wcscpy(name + length - 4, L".rrm");
    const char *problem = "path is too long";
    FILE *stream = NULL;
    uint8_t *input_bytes = NULL, *output = NULL;
    size_t output_bytes = 0;
    HANDLE file = INVALID_HANDLE_VALUE;
    bool own_temporary = false, success = false;
    char error[160];
    if (!join(destination, folder, name)) goto done;
    if (GetFileAttributesW(destination) != INVALID_FILE_ATTRIBUTES) { problem = "output already exists; not overwritten"; goto done; }
    stream = _wfopen(input, L"rb");
    if (!stream) { problem = "cannot read input"; goto done; }
    long bytes = fseek(stream, 0, SEEK_END) ? -1 : ftell(stream);
    if (bytes <= 0 || bytes > RR_RRM_MAX_BYTES || fseek(stream, 0, SEEK_SET)) { problem = "input size must be from 1 byte to 64 MiB"; goto done; }
    input_bytes = malloc((size_t)bytes);
    if (!input_bytes) { problem = "out of memory"; goto done; }
    if (fread(input_bytes, 1, (size_t)bytes, stream) != (size_t)bytes || fgetc(stream) != EOF) { problem = "input changed or could not be read"; goto done; }
    fclose(stream);
    stream = NULL;
    if (!rr_mp3_probe(input_bytes, (size_t)bytes, NULL)) { problem = "input is not a supported MP3"; goto done; }
    LARGE_INTEGER ticks;
    QueryPerformanceCounter(&ticks);
    uint64_t nonce = (uint64_t)ticks.QuadPart ^ GetTickCount64() << 32 ^ (uint64_t)GetCurrentProcessId() << 16;
    if (!rr_rrm_encode(input_bytes, (size_t)bytes, nonce, &output, &output_bytes, error, sizeof error)) { problem = error; goto done; }
    int n = swprintf(temporary, PATH_CAPACITY, L"%ls.tmp-%lu-%llu", destination,
                     (unsigned long)GetCurrentProcessId(), (unsigned long long)nonce);
    if (n < 0 || n >= PATH_CAPACITY) goto done;
    file = CreateFileW(temporary, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) { problem = "cannot create output"; goto done; }
    own_temporary = true;
    DWORD written = 0;
    if (!WriteFile(file, output, (DWORD)output_bytes, &written, NULL) || written != output_bytes || !FlushFileBuffers(file)) {
        problem = "could not finish writing output"; goto done;
    }
    CloseHandle(file);
    file = INVALID_HANDLE_VALUE;
    if (!MoveFileExW(temporary, destination, MOVEFILE_WRITE_THROUGH)) { problem = "cannot publish output; an existing file is never overwritten"; goto done; }
    own_temporary = false;
    wprintf(L"%ls -> %ls (%lu bytes)\n", base, name, (unsigned long)output_bytes);
    success = true;
done:
    if (stream) fclose(stream);
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    if (own_temporary) DeleteFileW(temporary);
    free(input_bytes);
    free(output);
    if (!success) fwprintf(stderr, L"%ls: %hs\n", base, problem);
    return success;
}

int wmain(int argc, WCHAR **argv)
{
    if (argc != 3) {
        fputs("RRM converter: wraps MP3s without re-encoding. Obfuscation, not encryption.\n"
              "Usage: rrm-convert <MP3 file or folder> <output folder>\n"
              "Originals are never modified. Existing RRM outputs are never overwritten.\n", stderr);
        return 2;
    }
    DWORD attributes = GetFileAttributesW(argv[1]);
    if (attributes == INVALID_FILE_ATTRIBUTES || !create_folder(argv[2])) {
        fputs("Input is missing or the output folder cannot be created.\n", stderr);
        return 1;
    }
    if (!(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        if (convert(argv[1], argv[2])) ++converted;
        else ++failed;
    } else {
        WCHAR pattern[PATH_CAPACITY], path[PATH_CAPACITY];
        WIN32_FIND_DATAW entry;
        if (!join(pattern, argv[1], L"*.mp3")) return 1;
        HANDLE search = FindFirstFileW(pattern, &entry);
        if (search != INVALID_HANDLE_VALUE) {
            do {
                if (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                if (join(path, argv[1], entry.cFileName) && convert(path, argv[2])) ++converted;
                else ++failed;
            } while (FindNextFileW(search, &entry));
            DWORD last = GetLastError();
            if (last != ERROR_NO_MORE_FILES) ++failed;
            FindClose(search);
        }
    }
    printf("Converted: %u. Failed: %u.\n", converted, failed);
    return failed || !converted ? 1 : 0;
}
