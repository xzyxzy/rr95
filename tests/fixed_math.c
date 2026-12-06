#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "../src/compat/fixed_math.h"

#define REQUIRE(condition) do { \
    if (!(condition)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); exit(1); } \
} while (0)

int RefMulHigh(int, int);
int RefMulShift8(int, int);
int RefFixedMul(int, int);
int RefDivShift8(int, int);
int RefFixedDiv(int, int);

static void check_pair(int32_t a, int32_t b)
{
    unsigned shift;
    REQUIRE(MulHigh(a, b) == RefMulHigh(a, b));
    REQUIRE(MulShift8(a, b) == RefMulShift8(a, b));
    REQUIRE(FixedMul(a, b) == RefFixedMul(a, b));
    if (!b) return;
    for (shift = 8; shift <= 16; shift += 8) {
        int64_t quotient = ((int64_t)a * (INT64_C(1) << shift)) / b;
        if (quotient >= INT32_MIN && quotient <= INT32_MAX) {
            int actual = shift == 8 ? DivShift8(a, b) : FixedDiv(a, b);
            int reference = shift == 8 ? RefDivShift8(a, b) : RefFixedDiv(a, b);
            REQUIRE(actual == reference);
            REQUIRE(actual == quotient);
        }
    }
}

static uint32_t random_word(uint32_t *state)
{
    *state ^= *state << 13;
    *state ^= *state >> 17;
    *state ^= *state << 5;
    return *state;
}

static DWORD fault_status(const char *operation)
{
    char executable[MAX_PATH], command[MAX_PATH + 80];
    STARTUPINFOA startup = {0};
    PROCESS_INFORMATION process;
    DWORD result;
    DWORD length = GetModuleFileNameA(NULL, executable, sizeof(executable));
    REQUIRE(length > 0 && length < sizeof(executable));
    REQUIRE(snprintf(command, sizeof(command), "\"%s\" --fault %s", executable, operation) > 0);
    startup.cb = sizeof(startup);
    REQUIRE(CreateProcessA(NULL, command, NULL, NULL, FALSE, CREATE_NO_WINDOW,
                           NULL, NULL, &startup, &process));
    if (WaitForSingleObject(process.hProcess, 10000) != WAIT_OBJECT_0) {
        TerminateProcess(process.hProcess, 1);
        REQUIRE(0 && "fault child timed out");
    }
    REQUIRE(GetExitCodeProcess(process.hProcess, &result));
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return result;
}

static int run_fault(const char *name)
{
    bool reference = strncmp(name, "reference-", 10) == 0;
    const char *operation = name + (reference ? 10 : 11);
    volatile int result;
    if (strcmp(operation, "div8-zero") == 0) {
        result = reference ? RefDivShift8(1, 0) : DivShift8(1, 0);
    } else if (strcmp(operation, "div16-zero") == 0) {
        result = reference ? RefFixedDiv(1, 0) : FixedDiv(1, 0);
    } else if (strcmp(operation, "div8-overflow") == 0) {
        result = reference ? RefDivShift8(INT32_MIN, -1) : DivShift8(INT32_MIN, -1);
    } else if (strcmp(operation, "div16-overflow") == 0) {
        result = reference ? RefFixedDiv(INT32_MAX, 1) : FixedDiv(INT32_MAX, 1);
    } else {
        return 2;
    }
    (void)result;
    return 3;
}

int main(int argc, char **argv)
{
    static const int32_t edges[] = {
        INT32_MIN, INT32_MIN + 1, -65537, -65536, -257, -256, -1,
        0, 1, 255, 256, 65535, 65536, INT32_MAX - 1, INT32_MAX
    };
    static const char *faults[] = {"div8-zero", "div16-zero", "div8-overflow", "div16-overflow"};
    uint32_t state = UINT32_C(0x27182818);
    unsigned i, j;
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    if (argc == 3 && strcmp(argv[1], "--fault") == 0) return run_fault(argv[2]);
    REQUIRE(argc == 1);
    for (i = 0; i < sizeof(edges) / sizeof(edges[0]); ++i) {
        for (j = 0; j < sizeof(edges) / sizeof(edges[0]); ++j) check_pair(edges[i], edges[j]);
    }
    for (i = 0; i < 100000; ++i) {
        int32_t a = (int32_t)random_word(&state);
        int32_t b = (int32_t)random_word(&state);
        check_pair(a, b);
    }
    for (i = 0; i < sizeof(faults) / sizeof(faults[0]); ++i) {
        char name[64];
        DWORD original, replacement;
        snprintf(name, sizeof(name), "reference-%s", faults[i]);
        original = fault_status(name);
        snprintf(name, sizeof(name), "production-%s", faults[i]);
        replacement = fault_status(name);
        REQUIRE(original == EXCEPTION_INT_DIVIDE_BY_ZERO || original == EXCEPTION_INT_OVERFLOW);
        REQUIRE(replacement == original);
    }
    puts("Fixed-point arithmetic and division faults match the original x86 instructions.");
    return 0;
}
