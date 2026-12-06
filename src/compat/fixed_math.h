#ifndef RR95_COMPAT_FIXED_MATH_H
#define RR95_COMPAT_FIXED_MATH_H

#include <stdint.h>

#if !defined(__GNUC__) || (!defined(__i386__) && !defined(__x86_64__))
#error The retained 32-bit IDIV behavior requires a GNU x86 or x64 compiler
#endif

static inline int32_t rr_shifted_product(int32_t a, int32_t b, unsigned shift)
{
    uint64_t product = (uint64_t)((int64_t)a * (int64_t)b);
    return (int32_t)(uint32_t)(product >> shift);
}

/* IDIV traps on zero and on quotients outside int32, as the original does. */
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
