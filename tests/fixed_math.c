#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#define RR95_FIXED_PORTABLE 1
#include "../src/compat/fixed_math.h"

#define REQUIRE(condition) do { \
    if (!(condition)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); exit(1); } \
} while (0)

#if defined(__i386__) || defined(__x86_64__)
#define HAVE_X86_REFERENCE 1
int RefMulHigh(int, int);
int RefMulShift8(int, int);
int RefFixedMul(int, int);
int RefDivShift8(int, int);
int RefFixedDiv(int, int);
#endif

/* IDIV results worked out by hand: the shifted dividend divided toward zero, never floored. */
typedef struct DivideCase {
    int32_t value, divisor;
    unsigned shift;
    int32_t quotient;
} DivideCase;

static const DivideCase divide_cases[] = {
    {1, 3, 16, 21845},           {-1, 3, 16, -21845},         {1, -3, 16, -21845},
    {-1, -3, 16, 21845},         {-7, 3, 8, -597},            {7, -3, 8, -597},
    {-7, -3, 8, 597},            {-7, 2, 8, -896},            {3, -2, 8, -384},
    {1, INT32_MIN, 16, 0},       {-1, INT32_MAX, 16, 0},      {-1, 65537, 16, 0},
    {32767, 1, 16, 2147418112},  {-32768, 1, 16, INT32_MIN},  {8388607, 1, 8, 2147483392},
    {-8388608, 1, 8, INT32_MIN}, {INT32_MIN, 256, 8, INT32_MIN}, {INT32_MAX, 256, 8, INT32_MAX},
    {INT32_MIN, INT32_MIN, 16, 65536}, {INT32_MAX, INT32_MIN, 16, -65535},
    {INT32_MIN, INT32_MAX, 16, -65536}, {-65536, 65536, 16, -65536}, {0, -1, 16, 0},
    {-8388607, -1, 8, 2147483392}, {32767, -1, 16, -2147418112},
};

/* Inputs IDIV refuses: a zero divisor, or a quotient outside int32. */
typedef struct FaultCase {
    const char *name;
    int32_t value, divisor;
    unsigned shift;
} FaultCase;

static const FaultCase fault_cases[] = {
    {"div8-zero", 1, 0, 8},          {"div16-zero", 1, 0, 16},      {"div16-zero-zero", 0, 0, 16},
    {"div8-overflow", INT32_MIN, -1, 8}, {"div16-overflow", INT32_MAX, 1, 16},
    {"div16-limit", 32768, 1, 16},   {"div16-negative-limit", -32769, 1, 16},
    {"div8-negated-minimum", INT32_MIN, -256, 8}, {"div16-negated-minimum", -32768, -1, 16},
};

static int32_t divide(unsigned shift, int32_t value, int32_t divisor)
{
    return shift == 8 ? DivShift8(value, divisor) : FixedDiv(value, divisor);
}

static void check_pair(int32_t a, int32_t b)
{
    unsigned shift;
#if HAVE_X86_REFERENCE
    REQUIRE(MulHigh(a, b) == RefMulHigh(a, b));
    REQUIRE(MulShift8(a, b) == RefMulShift8(a, b));
    REQUIRE(FixedMul(a, b) == RefFixedMul(a, b));
#endif
    REQUIRE(MulHigh(a, b) == (int32_t)(uint32_t)((uint64_t)((int64_t)a * b) >> 32));
    if (!b) return;
    for (shift = 8; shift <= 16; shift += 8) {
        int64_t quotient = ((int64_t)a * (INT64_C(1) << shift)) / b;
        if (quotient >= INT32_MIN && quotient <= INT32_MAX) {
            int actual = divide(shift, a, b);
#if HAVE_X86_REFERENCE
            int reference = shift == 8 ? RefDivShift8(a, b) : RefFixedDiv(a, b);
            REQUIRE(actual == reference);
#endif
            REQUIRE(actual == quotient);
            REQUIRE(rr_shifted_divide_portable(a, b, shift) == actual);
        }
    }
}

static void check_divide_cases(void)
{
    for (size_t i = 0; i < sizeof divide_cases / sizeof divide_cases[0]; ++i) {
        const DivideCase *c = &divide_cases[i];
        REQUIRE(divide(c->shift, c->value, c->divisor) == c->quotient);
        REQUIRE(rr_shifted_divide_portable(c->value, c->divisor, c->shift) == c->quotient);
#if HAVE_X86_REFERENCE
        REQUIRE((c->shift == 8 ? RefDivShift8(c->value, c->divisor) : RefFixedDiv(c->value, c->divisor)) ==
                c->quotient);
#endif
    }
}

static uint32_t random_word(uint32_t *state)
{
    *state ^= *state << 13;
    *state ^= *state >> 17;
    *state ^= *state << 5;
    return *state;
}

static int run_fault(const char *name);

#ifndef _WIN32
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

/* Both x86 integer faults arrive as SIGFPE here; report them under the divide code. */
static DWORD fault_status(const char *operation)
{
    fflush(NULL);
    pid_t child = fork();
    REQUIRE(child >= 0);
    if (!child) _exit(run_fault(operation));
    int status;
    REQUIRE(waitpid(child, &status, 0) == child);
    if (WIFSIGNALED(status) && WTERMSIG(status) == SIGFPE) return EXCEPTION_INT_DIVIDE_BY_ZERO;
    return WIFEXITED(status) ? (DWORD)WEXITSTATUS(status) : (DWORD)-1;
}
#else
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
#endif

/* "reference-", "production-" or "portable-", then a fault case's name. Returns only if the
 * division did not fault. */
static int run_fault(const char *name)
{
    static const char *const kinds[] = {"reference-", "production-", "portable-"};
    int kind = -1;
    for (int i = 0; i < 3; ++i) {
        if (!strncmp(name, kinds[i], strlen(kinds[i]))) kind = i;
    }
    if (kind < 0) return 2;
    const char *operation = name + strlen(kinds[kind]);
    for (size_t i = 0; i < sizeof fault_cases / sizeof fault_cases[0]; ++i) {
        const FaultCase *c = &fault_cases[i];
        if (strcmp(operation, c->name)) continue;
        volatile int result;
        if (kind == 0) {
#if HAVE_X86_REFERENCE
            result = c->shift == 8 ? RefDivShift8(c->value, c->divisor) : RefFixedDiv(c->value, c->divisor);
#else
            return 2;
#endif
        } else if (kind == 1) {
            result = divide(c->shift, c->value, c->divisor);
        } else {
            result = rr_shifted_divide_portable(c->value, c->divisor, c->shift);
        }
        (void)result;
        return 3;
    }
    return 2;
}

int main(int argc, char **argv)
{
    static const int32_t edges[] = {
        INT32_MIN, INT32_MIN + 1, -65537, -65536, -257, -256, -1,
        0, 1, 255, 256, 65535, 65536, INT32_MAX - 1, INT32_MAX
    };
    uint32_t state = UINT32_C(0x27182818);
    unsigned i, j;
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    if (argc == 3 && strcmp(argv[1], "--fault") == 0) return run_fault(argv[2]);
    REQUIRE(argc == 1);
    check_divide_cases();
    for (i = 0; i < sizeof(edges) / sizeof(edges[0]); ++i) {
        for (j = 0; j < sizeof(edges) / sizeof(edges[0]); ++j) check_pair(edges[i], edges[j]);
    }
    for (i = 0; i < 100000; ++i) {
        int32_t a = (int32_t)random_word(&state);
        int32_t b = (int32_t)random_word(&state);
        check_pair(a, b);
    }
    for (i = 0; i < sizeof(fault_cases) / sizeof(fault_cases[0]); ++i) {
        char name[64];
        DWORD production, portable;
        snprintf(name, sizeof(name), "production-%s", fault_cases[i].name);
        production = fault_status(name);
        snprintf(name, sizeof(name), "portable-%s", fault_cases[i].name);
        portable = fault_status(name);
        REQUIRE(production == EXCEPTION_INT_DIVIDE_BY_ZERO || production == EXCEPTION_INT_OVERFLOW);
        REQUIRE(portable == production);
#if HAVE_X86_REFERENCE
        snprintf(name, sizeof(name), "reference-%s", fault_cases[i].name);
        REQUIRE(fault_status(name) == production);
#endif
    }
#if HAVE_X86_REFERENCE
    puts("Fixed-point arithmetic, the portable division and division faults match the original x86 instructions.");
#else
    puts("Fixed-point arithmetic, division and division faults match the worked IDIV results.");
#endif
    return 0;
}
