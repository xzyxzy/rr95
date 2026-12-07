#include "TEXTURE.H"

// The span bodies are inline assembly from one template per family, specialized by
// texture-width shift. Setup loads EBP with the texture base, so later stack parameters
// are read through ESP: with EBP, EBX, ESI and EDI pushed, [esp+18h] is dwStepU and
// [esp+1Ch] is dwStepV. The functions are naked, so the template writes the frame,
// the register saves and the RET 12 itself.
// Registers: ECX = pixels left, EDI = destination, EBP = texture, AL/EAX = texels.
// Linear spans keep EDX = row-folded U and EBX = dU; warped spans keep EDX = V, EBX = U.

#define LINEAR_TEXEL \
    __asm mov esi, edx \
    __asm shr esi, 16 \
    __asm add edx, ebx \
    __asm inc edi \
    __asm dec ecx \
    __asm mov al, [ebp+esi]

#define WARPED_TEXEL(shift) \
    __asm mov esi, edx \
    __asm add edx, [esp+1Ch] \
    __asm and esi, 0FFFF0000h \
    __asm shl esi, shift \
    __asm dec ecx \
    __asm add esi, ebx \
    __asm add ebx, [esp+18h] \
    __asm shr esi, 16 \
    __asm inc edi \
    __asm mov al, [ebp+esi]

#define PACKED_TEXEL(texel) \
    texel \
    __asm ror eax, 8

#define OPAQUE_TEXEL(texel) \
    texel \
    __asm mov [edi-1], al

#define TRANSPARENT_TEXEL(texel, next) \
    texel \
    __asm test al, al \
    __asm je next \
    __asm mov [edi-1], al

#define SPAN_SETUP(shift) \
    __asm push ebp \
    __asm mov ebp, esp \
    __asm push ebx \
    __asm push esi \
    __asm push edi \
    __asm mov eax, [ebp+10h] \
    __asm test eax, eax \
    __asm jne Warped \
    __asm and edx, 0FFFF0000h \
    __asm mov ebx, [ebp+0Ch] \
    __asm shl edx, shift \
    __asm mov edi, g_pTexelSpanDest \
    __asm add edx, [ebp+8] \
    __asm mov ebp, g_pTextureLineSource

#define WARPED_SETUP \
    __asm Warped: \
    __asm mov ebx, [ebp+8] \
    __asm mov edi, g_pTexelSpanDest \
    __asm mov ebp, g_pTextureLineSource

// Destination alignment runs three, two or one pixels for EDI & 3 = 1, 2 or 3. The tail
// runs three for a count of 3, two for 2, and one for 1 or any negative count.
#define OPAQUE_RUN(texel, p) \
    __asm cmp ecx, 4 \
    __asm jl p##Tail \
    __asm mov eax, edi \
    __asm and eax, 3 \
    __asm je p##Test \
    __asm cmp eax, 2 \
    __asm je p##Align2 \
    __asm jg p##Align1 \
    OPAQUE_TEXEL(texel) \
    __asm p##Align2: \
    OPAQUE_TEXEL(texel) \
    __asm p##Align1: \
    OPAQUE_TEXEL(texel) \
    __asm cmp ecx, 4 \
    __asm jl p##Tail \
    __asm p##Loop: \
    PACKED_TEXEL(texel) \
    PACKED_TEXEL(texel) \
    PACKED_TEXEL(texel) \
    PACKED_TEXEL(texel) \
    __asm mov [edi-4], eax \
    __asm p##Test: \
    __asm cmp ecx, 4 \
    __asm jge p##Loop \
    __asm p##Tail: \
    __asm test ecx, ecx \
    __asm je Done \
    __asm cmp ecx, 2 \
    __asm je p##Tail2 \
    __asm jl p##Tail1 \
    OPAQUE_TEXEL(texel) \
    __asm p##Tail2: \
    OPAQUE_TEXEL(texel) \
    __asm p##Tail1: \
    OPAQUE_TEXEL(texel)

// Four packed texels store as one dword when all are nonzero, are skipped when all are
// zero, and otherwise store byte by byte.
#define TRANSPARENT_RUN(texel, p) \
    __asm cmp ecx, 4 \
    __asm jl p##Tail \
    __asm mov eax, edi \
    __asm and eax, 3 \
    __asm je p##Test \
    __asm cmp eax, 2 \
    __asm je p##Align2 \
    __asm jg p##Align1 \
    TRANSPARENT_TEXEL(texel, p##Align2) \
    __asm p##Align2: \
    TRANSPARENT_TEXEL(texel, p##Align1) \
    __asm p##Align1: \
    TRANSPARENT_TEXEL(texel, p##Aligned) \
    __asm p##Aligned: \
    __asm cmp ecx, 4 \
    __asm jl p##Tail \
    __asm jmp p##Loop \
    __asm p##Test: \
    __asm cmp ecx, 4 \
    __asm jge p##Loop \
    __asm jmp p##Tail \
    __asm p##Loop: \
    PACKED_TEXEL(texel) \
    PACKED_TEXEL(texel) \
    PACKED_TEXEL(texel) \
    PACKED_TEXEL(texel) \
    __asm test eax, eax \
    __asm je p##Test \
    __asm mov esi, eax \
    __asm test al, al \
    __asm je p##Mixed \
    __asm test ah, ah \
    __asm je p##Mixed \
    __asm shr eax, 16 \
    __asm test al, al \
    __asm je p##Mixed \
    __asm test ah, ah \
    __asm je p##Mixed \
    __asm mov [edi-4], esi \
    __asm jmp p##Test \
    __asm p##Mixed: \
    __asm mov eax, esi \
    __asm test al, al \
    __asm je p##Mixed1 \
    __asm mov [edi-4], al \
    __asm p##Mixed1: \
    __asm test ah, ah \
    __asm je p##Mixed2 \
    __asm mov [edi-3], ah \
    __asm p##Mixed2: \
    __asm shr eax, 16 \
    __asm test al, al \
    __asm je p##Mixed3 \
    __asm mov [edi-2], al \
    __asm p##Mixed3: \
    __asm test ah, ah \
    __asm je p##Mixed4 \
    __asm mov [edi-1], ah \
    __asm p##Mixed4: \
    __asm jmp p##Test \
    __asm p##Tail: \
    __asm test ecx, ecx \
    __asm je Done \
    __asm cmp ecx, 2 \
    __asm je p##Tail2 \
    __asm jl p##Tail1 \
    TRANSPARENT_TEXEL(texel, p##Tail2) \
    __asm p##Tail2: \
    TRANSPARENT_TEXEL(texel, p##Tail1) \
    __asm p##Tail1: \
    TRANSPARENT_TEXEL(texel, p##Ended) \
    __asm p##Ended:

#define OPAQUE_SPAN(shift) \
    SPAN_SETUP(shift) \
    OPAQUE_RUN(LINEAR_TEXEL, Linear) \
    __asm jmp Done \
    WARPED_SETUP \
    OPAQUE_RUN(WARPED_TEXEL(shift), Warped) \
    __asm Done: \
    __asm pop edi \
    __asm pop esi \
    __asm pop ebx \
    __asm pop ebp \
    __asm ret 12

#define TRANSPARENT_SPAN(shift) \
    SPAN_SETUP(shift) \
    TRANSPARENT_RUN(LINEAR_TEXEL, Linear) \
    __asm jmp Done \
    WARPED_SETUP \
    TRANSPARENT_RUN(WARPED_TEXEL(shift), Warped) \
    __asm Done: \
    __asm pop edi \
    __asm pop esi \
    __asm pop ebx \
    __asm pop ebp \
    __asm ret 12

// All spans use __fastcall(ECX = count, EDX = V), stack = U, dU, dV; RET 12.
// BlitOpaqueTextureSpanPitch1 @ 0x00418910 -- width 1, opaque.
// FUNCTION: ROADRASH 0x00418910
__declspec(naked) void __fastcall BlitOpaqueTextureSpanPitch1(int nCount, DWORD dwV, DWORD dwU, DWORD dwStepU, DWORD dwStepV)
{
    OPAQUE_SPAN(0)
}

// BlitOpaqueTextureSpanPitch2 @ 0x00418bb0 -- width 2, opaque; same span ABI.
// FUNCTION: ROADRASH 0x00418bb0
__declspec(naked) void __fastcall BlitOpaqueTextureSpanPitch2(int nCount, DWORD dwV, DWORD dwU, DWORD dwStepU, DWORD dwStepV)
{
    OPAQUE_SPAN(1)
}

// BlitOpaqueTextureSpanPitch4 @ 0x00418e50 -- width 4, opaque; same span ABI.
// FUNCTION: ROADRASH 0x00418e50
__declspec(naked) void __fastcall BlitOpaqueTextureSpanPitch4(int nCount, DWORD dwV, DWORD dwU, DWORD dwStepU, DWORD dwStepV)
{
    OPAQUE_SPAN(2)
}

// BlitOpaqueTextureSpanPitch8 @ 0x004190f0 -- width 8, opaque; same span ABI.
// FUNCTION: ROADRASH 0x004190f0
__declspec(naked) void __fastcall BlitOpaqueTextureSpanPitch8(int nCount, DWORD dwV, DWORD dwU, DWORD dwStepU, DWORD dwStepV)
{
    OPAQUE_SPAN(3)
}

// BlitOpaqueTextureSpanPitch16 @ 0x00419390 -- width 16, opaque; same span ABI.
// FUNCTION: ROADRASH 0x00419390
__declspec(naked) void __fastcall BlitOpaqueTextureSpanPitch16(int nCount, DWORD dwV, DWORD dwU, DWORD dwStepU, DWORD dwStepV)
{
    OPAQUE_SPAN(4)
}

// BlitOpaqueTextureSpanPitch32 @ 0x00419630 -- width 32, opaque; same span ABI.
// FUNCTION: ROADRASH 0x00419630
__declspec(naked) void __fastcall BlitOpaqueTextureSpanPitch32(int nCount, DWORD dwV, DWORD dwU, DWORD dwStepU, DWORD dwStepV)
{
    OPAQUE_SPAN(5)
}

// BlitOpaqueTextureSpanPitch64 @ 0x004198d0 -- width 64, opaque; same span ABI.
// FUNCTION: ROADRASH 0x004198d0
__declspec(naked) void __fastcall BlitOpaqueTextureSpanPitch64(int nCount, DWORD dwV, DWORD dwU, DWORD dwStepU, DWORD dwStepV)
{
    OPAQUE_SPAN(6)
}

// BlitOpaqueTextureSpanPitch128 @ 0x00419b70 -- width 128, opaque; same span ABI.
// FUNCTION: ROADRASH 0x00419b70
__declspec(naked) void __fastcall BlitOpaqueTextureSpanPitch128(int nCount, DWORD dwV, DWORD dwU, DWORD dwStepU, DWORD dwStepV)
{
    OPAQUE_SPAN(7)
}

// BlitOpaqueTextureSpanPitch256 @ 0x00419e10 -- width 256, opaque; same span ABI.
// FUNCTION: ROADRASH 0x00419e10
__declspec(naked) void __fastcall BlitOpaqueTextureSpanPitch256(int nCount, DWORD dwV, DWORD dwU, DWORD dwStepU, DWORD dwStepV)
{
    OPAQUE_SPAN(8)
}

// BlitTransparentTextureSpanPitch1 @ 0x0041a0b0 -- width 1, zero-transparent; same span ABI.
// FUNCTION: ROADRASH 0x0041a0b0
__declspec(naked) void __fastcall BlitTransparentTextureSpanPitch1(int nCount, DWORD dwV, DWORD dwU, DWORD dwStepU, DWORD dwStepV)
{
    TRANSPARENT_SPAN(0)
}

// BlitTransparentTextureSpanPitch2 @ 0x0041a420 -- width 2, zero-transparent; same span ABI.
// FUNCTION: ROADRASH 0x0041a420
__declspec(naked) void __fastcall BlitTransparentTextureSpanPitch2(int nCount, DWORD dwV, DWORD dwU, DWORD dwStepU, DWORD dwStepV)
{
    TRANSPARENT_SPAN(1)
}

// BlitTransparentTextureSpanPitch4 @ 0x0041a780 -- width 4, zero-transparent; same span ABI.
// FUNCTION: ROADRASH 0x0041a780
__declspec(naked) void __fastcall BlitTransparentTextureSpanPitch4(int nCount, DWORD dwV, DWORD dwU, DWORD dwStepU, DWORD dwStepV)
{
    TRANSPARENT_SPAN(2)
}

// BlitTransparentTextureSpanPitch8 @ 0x0041aaf0 -- width 8, zero-transparent; same span ABI.
// FUNCTION: ROADRASH 0x0041aaf0
__declspec(naked) void __fastcall BlitTransparentTextureSpanPitch8(int nCount, DWORD dwV, DWORD dwU, DWORD dwStepU, DWORD dwStepV)
{
    TRANSPARENT_SPAN(3)
}

// BlitTransparentTextureSpanPitch16 @ 0x0041ae60 -- width 16, zero-transparent; same span ABI.
// FUNCTION: ROADRASH 0x0041ae60
__declspec(naked) void __fastcall BlitTransparentTextureSpanPitch16(int nCount, DWORD dwV, DWORD dwU, DWORD dwStepU, DWORD dwStepV)
{
    TRANSPARENT_SPAN(4)
}

// BlitTransparentTextureSpanPitch32 @ 0x0041b1d0 -- width 32, zero-transparent; same span ABI.
// FUNCTION: ROADRASH 0x0041b1d0
__declspec(naked) void __fastcall BlitTransparentTextureSpanPitch32(int nCount, DWORD dwV, DWORD dwU, DWORD dwStepU, DWORD dwStepV)
{
    TRANSPARENT_SPAN(5)
}

// BlitTransparentTextureSpanPitch64 @ 0x0041b540 -- width 64, zero-transparent; same span ABI.
// FUNCTION: ROADRASH 0x0041b540
__declspec(naked) void __fastcall BlitTransparentTextureSpanPitch64(int nCount, DWORD dwV, DWORD dwU, DWORD dwStepU, DWORD dwStepV)
{
    TRANSPARENT_SPAN(6)
}

// BlitTransparentTextureSpanPitch128 @ 0x0041b8b0 -- width 128, zero-transparent; same span ABI.
// FUNCTION: ROADRASH 0x0041b8b0
__declspec(naked) void __fastcall BlitTransparentTextureSpanPitch128(int nCount, DWORD dwV, DWORD dwU, DWORD dwStepU, DWORD dwStepV)
{
    TRANSPARENT_SPAN(7)
}

// BlitTransparentTextureSpanPitch256 @ 0x0041bc20 -- width 256, zero-transparent; same span ABI.
// FUNCTION: ROADRASH 0x0041bc20
__declspec(naked) void __fastcall BlitTransparentTextureSpanPitch256(int nCount, DWORD dwV, DWORD dwU, DWORD dwStepU, DWORD dwStepV)
{
    TRANSPARENT_SPAN(8)
}
