#ifndef RR95_COMPAT_FIXED_MATH_H
#define RR95_COMPAT_FIXED_MATH_H

#include <stdint.h>

#if defined(__GNUC__) && (defined(__i386__) || defined(__x86_64__))
#define RR95_FIXED_IDIV 1
#endif

static inline int32_t rr_shifted_product(int32_t a, int32_t b, unsigned shift)
{
    uint64_t product = (uint64_t)((int64_t)a * (int64_t)b);
    return (int32_t)(uint32_t)(product >> shift);
}

#if !defined(RR95_FIXED_IDIV) || defined(RR95_FIXED_PORTABLE)
#if defined(_WIN32)
#include <windows.h>
#else
#include <signal.h>
#endif

/* The fault IDIV raises for a zero divisor or a quotient outside int32. Like the instruction,
 * it never returns into the division. */
static inline void rr_fixed_divide_fault(int overflow)
{
#if defined(_WIN32)
    for (;;) {
        RaiseException(overflow ? EXCEPTION_INT_OVERFLOW : EXCEPTION_INT_DIVIDE_BY_ZERO, EXCEPTION_NONCONTINUABLE,
                       0, NULL);
    }
#else
    (void)overflow;
    for (;;) raise(SIGFPE);
#endif
}

/* IDIV in C for other CPUs: the quotient truncates toward zero, and a zero divisor or a
 * quotient outside int32 faults. */
static inline int32_t rr_shifted_divide_portable(int32_t value, int32_t divisor, unsigned shift)
{
    int64_t dividend = (int64_t)value * (INT64_C(1) << shift);
    int64_t quotient;
    if (!divisor) rr_fixed_divide_fault(0);
    if (divisor == -1) {
        if (dividend == INT64_MIN) rr_fixed_divide_fault(1);
        quotient = -dividend;
    } else {
        quotient = dividend / divisor;
    }
    if (quotient < INT32_MIN || quotient > INT32_MAX) rr_fixed_divide_fault(1);
    return (int32_t)quotient;
}
#endif

/* IDIV traps on zero and on quotients outside int32, as the original does. */
#if defined(RR95_FIXED_IDIV)
static inline int32_t rr_shifted_divide(int32_t value, int32_t divisor, unsigned shift)
{
    uint64_t dividend = (uint64_t)((int64_t)value * (INT64_C(1) << shift));
    uint32_t high = (uint32_t)(dividend >> 32);
    uint32_t low = (uint32_t)dividend;
    int32_t quotient;
    __asm__ volatile ("idivl %2" : "=a" (quotient), "+d" (high)
                      : "rm" (divisor), "0" (low) : "cc");
    return quotient;
}
#else
static inline int32_t rr_shifted_divide(int32_t value, int32_t divisor, unsigned shift)
{
    return rr_shifted_divide_portable(value, divisor, shift);
}
#endif

static inline int MulHigh(int value, int scale)
{
    return rr_shifted_product(value, scale, 32);
}

static inline int MulShift8(int value, int scale)
{
    return rr_shifted_product(value, scale, 8);
}

static inline int FixedMul(int a, int b)
{
    return rr_shifted_product(a, b, 16);
}

static inline int DivShift8(int value, int divisor)
{
    return rr_shifted_divide(value, divisor, 8);
}

static inline int FixedDiv(int a, int b)
{
    return rr_shifted_divide(a, b, 16);
}

#endif
