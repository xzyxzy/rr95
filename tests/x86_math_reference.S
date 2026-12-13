/* Original 32-bit arithmetic instructions, with Windows x86/x64 argument setup. */
.intel_syntax noprefix
.text

.macro math_function name
#if defined(__x86_64__) && defined(_WIN32)
.globl \name
.def \name; .scl 2; .type 32; .endef
\name:
#elif defined(__x86_64__)
.globl \name
.type \name, @function
\name:
    mov ecx, edi
    mov edx, esi
#else
.globl _\name
.def _\name; .scl 2; .type 32; .endef
_\name:
#endif
.endm

.macro product name, shift
    math_function \name
#if defined(__x86_64__)
    mov eax, ecx
    imul edx
#else
    mov eax, [esp+4]
    imul dword ptr [esp+8]
#endif
.if \shift == 32
    mov eax, edx
.else
    shrd eax, edx, \shift
.endif
    ret
.endm
product RefMulHigh, 32
product RefMulShift8, 8
product RefFixedMul, 16

.macro divide name, shift
    math_function \name
#if defined(__x86_64__)
    mov r8d, edx
    mov eax, ecx
#else
    mov eax, [esp+4]
#endif
    cdq
    shld edx, eax, \shift
    shl eax, \shift
#if defined(__x86_64__)
    idiv r8d
#else
    idiv dword ptr [esp+8]
#endif
    ret
.endm
divide RefDivShift8, 8
divide RefFixedDiv, 16

#if defined(__ELF__)
.section .note.GNU-stack,"",@progbits
#endif
