#ifndef RR95_POSIX_PRELUDE_H
#define RR95_POSIX_PRELUDE_H

#pragma GCC system_header

#if defined(__LP64__) && !defined(_WIN64)
#define _WIN64 1
#endif

#undef WIN32

/* Calling-convention keywords are built into Windows compilers, so headers use them unguarded. */
#define __stdcall
#define __cdecl
#define _cdecl
#define __fastcall
#define _fastcall
#define __thiscall
#define __pascal
#include "rr95_win32/crt.h"

#endif
