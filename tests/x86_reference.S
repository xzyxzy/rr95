/* Independent test oracle: the original arithmetic and TEXSPAN instruction templates. */
.intel_syntax noprefix
.text

.macro product name, shift
.globl _\name
.def _\name; .scl 2; .type 32; .endef
_\name:
    mov eax, [esp+4]
    imul dword ptr [esp+8]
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
.globl _\name
.def _\name; .scl 2; .type 32; .endef
_\name:
    mov eax, [esp+4]
    cdq
    shld edx, eax, \shift
    shl eax, \shift
    idiv dword ptr [esp+8]
    ret
.endm
divide RefDivShift8, 8
divide RefFixedDiv, 16

.macro texel shift, warped
.if \warped
    mov esi, edx
    add edx, [esp+0x1c]
    and esi, 0xffff0000
    shl esi, \shift
    dec ecx
    add esi, ebx
    add ebx, [esp+0x18]
    shr esi, 16
    inc edi
    mov al, [ebp+esi]
.else
    mov esi, edx
    shr esi, 16
    add edx, ebx
    inc edi
    dec ecx
    mov al, [ebp+esi]
.endif
.endm

.macro opaque_texel shift, warped
    texel \shift, \warped
    mov [edi-1], al
.endm

.macro transparent_texel shift, warped, next
    texel \shift, \warped
    test al, al
    je \next
    mov [edi-1], al
.endm

.macro packed_texel shift, warped
    texel \shift, \warped
    ror eax, 8
.endm

.macro opaque_run shift, warped, done
    cmp ecx, 4
    jl .Ltail_\@
    mov eax, edi
    and eax, 3
    je .Ltest_\@
    cmp eax, 2
    je .Lalign2_\@
    jg .Lalign1_\@
    opaque_texel \shift, \warped
.Lalign2_\@:
    opaque_texel \shift, \warped
.Lalign1_\@:
    opaque_texel \shift, \warped
    cmp ecx, 4
    jl .Ltail_\@
.Lloop_\@:
    packed_texel \shift, \warped
    packed_texel \shift, \warped
    packed_texel \shift, \warped
    packed_texel \shift, \warped
    mov [edi-4], eax
.Ltest_\@:
    cmp ecx, 4
    jge .Lloop_\@
.Ltail_\@:
    test ecx, ecx
    je \done
    cmp ecx, 2
    je .Ltail2_\@
    jl .Ltail1_\@
    opaque_texel \shift, \warped
.Ltail2_\@:
    opaque_texel \shift, \warped
.Ltail1_\@:
    opaque_texel \shift, \warped
.endm

.macro transparent_run shift, warped, done
    cmp ecx, 4
    jl .Ltail_\@
    mov eax, edi
    and eax, 3
    je .Ltest_\@
    cmp eax, 2
    je .Lalign2_\@
    jg .Lalign1_\@
    transparent_texel \shift, \warped, .Lalign2_\@
.Lalign2_\@:
    transparent_texel \shift, \warped, .Lalign1_\@
.Lalign1_\@:
    transparent_texel \shift, \warped, .Laligned_\@
.Laligned_\@:
    cmp ecx, 4
    jl .Ltail_\@
    jmp .Lloop_\@
.Ltest_\@:
    cmp ecx, 4
    jge .Lloop_\@
    jmp .Ltail_\@
.Lloop_\@:
    packed_texel \shift, \warped
    packed_texel \shift, \warped
    packed_texel \shift, \warped
    packed_texel \shift, \warped
    test eax, eax
    je .Ltest_\@
    mov esi, eax
    test al, al
    je .Lmixed_\@
    test ah, ah
    je .Lmixed_\@
    shr eax, 16
    test al, al
    je .Lmixed_\@
    test ah, ah
    je .Lmixed_\@
    mov [edi-4], esi
    jmp .Ltest_\@
.Lmixed_\@:
    mov eax, esi
    test al, al
    je .Lmixed1_\@
    mov [edi-4], al
.Lmixed1_\@:
    test ah, ah
    je .Lmixed2_\@
    mov [edi-3], ah
.Lmixed2_\@:
    shr eax, 16
    test al, al
    je .Lmixed3_\@
    mov [edi-2], al
.Lmixed3_\@:
    test ah, ah
    je .Ltest_\@
    mov [edi-1], ah
    jmp .Ltest_\@
.Ltail_\@:
    test ecx, ecx
    je \done
    cmp ecx, 2
    je .Ltail2_\@
    jl .Ltail1_\@
    transparent_texel \shift, \warped, .Ltail2_\@
.Ltail2_\@:
    transparent_texel \shift, \warped, .Ltail1_\@
.Ltail1_\@:
    transparent_texel \shift, \warped, .Lended_\@
.Lended_\@:
.endm

.macro span name, shift, transparent
.p2align 4
.globl "@\name\()@20"
.def "@\name\()@20"; .scl 2; .type 32; .endef
"@\name\()@20":
    push ebp
    mov ebp, esp
    push ebx
    push esi
    push edi
    mov eax, [ebp+0x10]
    test eax, eax
    jne .Lwarped_\@
    and edx, 0xffff0000
    mov ebx, [ebp+0x0c]
    shl edx, \shift
    mov edi, _g_pTexelSpanDest
    add edx, [ebp+8]
    mov ebp, _g_pTextureLineSource
.if \transparent
    transparent_run \shift, 0, .Ldone_\@
.else
    opaque_run \shift, 0, .Ldone_\@
.endif
    jmp .Ldone_\@
.Lwarped_\@:
    mov ebx, [ebp+8]
    mov edi, _g_pTexelSpanDest
    mov ebp, _g_pTextureLineSource
.if \transparent
    transparent_run \shift, 1, .Ldone_\@
.else
    opaque_run \shift, 1, .Ldone_\@
.endif
.Ldone_\@:
    pop edi
    pop esi
    pop ebx
    pop ebp
    ret 12
.endm

span RefOpaque1, 0, 0
span RefOpaque2, 1, 0
span RefOpaque4, 2, 0
span RefOpaque8, 3, 0
span RefOpaque16, 4, 0
span RefOpaque32, 5, 0
span RefOpaque64, 6, 0
span RefOpaque128, 7, 0
span RefOpaque256, 8, 0
span RefTransparent1, 0, 1
span RefTransparent2, 1, 1
span RefTransparent4, 2, 1
span RefTransparent8, 3, 1
span RefTransparent16, 4, 1
span RefTransparent32, 5, 1
span RefTransparent64, 6, 1
span RefTransparent128, 7, 1
span RefTransparent256, 8, 1

.globl _RefFillBuffer
.def _RefFillBuffer; .scl 2; .type 32; .endef
_RefFillBuffer:
    push ebx
    push edi
    mov ebx, [esp+12]
    mov al, [esp+16]
    mov edi, [esp+20]
    cmp ebx, 3
    jle .Lfill_tail
    mov ecx, edi
    neg ecx
    and ecx, 3
    je .Lfill_aligned
    sub ebx, ecx
    rep stosb
.Lfill_aligned:
    mov ah, al
    mov ecx, eax
    shl eax, 16
    mov ax, cx
    mov ecx, ebx
    and ebx, 3
    shr ecx, 2
    rep stosd
.Lfill_tail:
    mov ecx, ebx
    rep stosb
    pop edi
    pop ebx
    ret

/* Check ABI invariants and recover the stack before restoring our own caller. */
.macro abi_checks
    xor eax, eax
    cmp esp, [.Lexpected_sp]
    jne .Labi_bad_\@
    cmp ebx, 0x11223344
    jne .Labi_bad_\@
    cmp esi, 0x55667788
    jne .Labi_bad_\@
    cmp edi, 0x99aabbcc
    jne .Labi_bad_\@
    cmp ebp, 0xddeeff11
    je .Labi_return_\@
.Labi_bad_\@:
    mov eax, 1
.Labi_return_\@:
    mov esp, [.Lexpected_sp]
    pop edi
    pop esi
    pop ebx
    pop ebp
    ret
.endm

.globl _CheckSpanAbi
.def _CheckSpanAbi; .scl 2; .type 32; .endef
_CheckSpanAbi:
    push ebp
    mov ebp, esp
    push ebx
    push esi
    push edi
    mov [.Lexpected_sp], esp
    mov eax, [ebp+8]
    mov ecx, [ebp+12]
    mov edx, [ebp+16]
    push dword ptr [ebp+28]
    push dword ptr [ebp+24]
    push dword ptr [ebp+20]
    mov ebx, 0x11223344
    mov esi, 0x55667788
    mov edi, 0x99aabbcc
    mov ebp, 0xddeeff11
    call eax
    abi_checks

.globl _CheckForkAbi
.def _CheckForkAbi; .scl 2; .type 32; .endef
_CheckForkAbi:
    push ebp
    mov ebp, esp
    push ebx
    push esi
    push edi
    mov [.Lexpected_sp], esp
    mov ecx, [ebp+8]
    mov edx, [ebp+12]
    mov ebx, 0x11223344
    mov esi, 0x55667788
    mov edi, 0x99aabbcc
    mov ebp, 0xddeeff11
    call "@ReconcileForkProfiles@8"
    abi_checks

.data
.p2align 2
.Lexpected_sp:
    .long 0
