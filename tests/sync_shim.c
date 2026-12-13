#include <stdarg.h>
#include <stdio.h>

#include "../src/shim/shim.h"

static int failures;

#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                         \
        }                                                                       \
    } while (0)

void shim_log(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
}

void shim_trace(const char *format, ...)
{
    (void)format;
}

typedef HANDLE (WINAPI *NativeCreateEvent)(LPSECURITY_ATTRIBUTES, BOOL, BOOL, LPCSTR);
typedef HANDLE (WINAPI *NativeCreateSemaphore)(LPSECURITY_ATTRIBUTES, LONG, LONG, LPCSTR);

static NativeCreateEvent native_event;
static NativeCreateSemaphore native_semaphore;

static void name_for(char *out, size_t size, const char *game_name)
{
    snprintf(out, size, "%s rr95 sync test %lu", game_name, (unsigned long)GetCurrentProcessId());
}

static int signaled(HANDLE handle)
{
    return WaitForSingleObject(handle, 0) == WAIT_OBJECT_0;
}

static void check_event(const char *game_name)
{
    char name[128];
    name_for(name, sizeof name, game_name);
    HANDLE other_copy = native_event(NULL, FALSE, FALSE, name);
    CHECK(other_copy != NULL);

    SetLastError(0);
    HANDLE game = CreateEventA(NULL, FALSE, FALSE, name);
    CHECK(game != NULL);
    CHECK(GetLastError() != ERROR_ALREADY_EXISTS);

    CHECK(SetEvent(other_copy));
    CHECK(!signaled(game));
    CHECK(signaled(other_copy));

    CHECK(SetEvent(game));
    CHECK(!signaled(other_copy));
    CHECK(signaled(game));
    CHECK(!signaled(game));

    HANDLE second_game = CreateEventA(NULL, FALSE, FALSE, name);
    CHECK(second_game != NULL);
    CHECK(SetEvent(second_game));
    CHECK(!signaled(game));
    CHECK(signaled(second_game));

    HANDLE manual = CreateEventA(NULL, TRUE, TRUE, name);
    CHECK(manual != NULL);
    CHECK(signaled(manual));
    CHECK(signaled(manual));

    CloseHandle(manual);
    CloseHandle(second_game);
    CloseHandle(game);
    CloseHandle(other_copy);
}

static void check_semaphore(const char *game_name, LONG maximum)
{
    char name[128];
    name_for(name, sizeof name, game_name);
    HANDLE other_copy = native_semaphore(NULL, 0, maximum, name);
    CHECK(other_copy != NULL);

    SetLastError(0);
    HANDLE game = CreateSemaphoreA(NULL, 0, maximum, name);
    CHECK(game != NULL);
    CHECK(GetLastError() != ERROR_ALREADY_EXISTS);

    CHECK(ReleaseSemaphore(other_copy, 1, NULL));
    CHECK(!signaled(game));
    CHECK(signaled(other_copy));

    CHECK(ReleaseSemaphore(game, 1, NULL));
    CHECK(!signaled(other_copy));
    CHECK(signaled(game));
    CHECK(!signaled(game));

    LONG released = 0;
    while (released < maximum && ReleaseSemaphore(game, 1, NULL)) {
        ++released;
    }
    CHECK(released == maximum);
    CHECK(!ReleaseSemaphore(game, 1, NULL));
    while (released--) {
        CHECK(signaled(game));
    }
    CHECK(!signaled(game));

    CloseHandle(game);
    CloseHandle(other_copy);
}

int main(void)
{
    HMODULE kernel = GetModuleHandleA("kernel32.dll");
    native_event = (NativeCreateEvent)(void *)GetProcAddress(kernel, "CreateEventA");
    native_semaphore = (NativeCreateSemaphore)(void *)GetProcAddress(kernel, "CreateSemaphoreA");
    CHECK(native_event != NULL);
    CHECK(native_semaphore != NULL);
    if (!native_event || !native_semaphore) {
        return 1;
    }

    check_event("eFido");
    check_semaphore("Audio synchonization", 1);
    check_semaphore("RashFadeSemaphore", 42);

    HANDLE unnamed = CreateEventA(NULL, FALSE, TRUE, NULL);
    CHECK(unnamed != NULL);
    CHECK(signaled(unnamed));
    CloseHandle(unnamed);

    if (failures) {
        fprintf(stderr, "%d sync shim check(s) failed\n", failures);
        return 1;
    }
    puts("sync shim: ok");
    return 0;
}
