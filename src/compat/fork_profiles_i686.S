/* ReconcileForkProfiles, retained instruction-for-instruction from rr95decomp.
 * Only assembler syntax, local labels, layout constants and symbol spelling differ.
 * ECX = segment, EDX ignored. The two REP MOVSD copies intentionally overlap forward.
 */
#include "fork_profiles_constants.h"
.intel_syntax noprefix
.text
.p2align 4
.globl "@ReconcileForkProfiles@8"
.def "@ReconcileForkProfiles@8"; .scl 2; .type 32; .endef
"@ReconcileForkProfiles@8":
    sub esp, 0x60
    movsx eax, byte ptr [ecx+RR_SEG_DEPTH]
    mov [esp+0x0c], ecx
    push ebx
    push esi
    mov edx, [ecx+RR_SEG_RIGHT_TILE]
    mov [esp+0x1c], eax
    push edi
    mov [esp+0x0c], edx
    push ebp
    mov ebp, [ecx+RR_SEG_LEFT_TILE]
    mov ecx, [esp+0x24]
    test ecx, ecx
    nop
    mov al, [ebp+RR_TILE_SHAPE]
    jle .Lreconcile
    cmp al, RR_FORK_HILL_SHAPE
    je .Lclear_inner
    cmp ecx, 2
    jle .Lcheck_shape
.Lclear_inner:
    xor eax, eax
    mov edx, [esp+0x10]
    mov [ebp+RR_TILE_LEFT_HEIGHT], eax
    mov [edx+RR_TILE_RIGHT_HEIGHT], eax
.Lcheck_shape:
    mov al, [ebp+RR_TILE_SHAPE]
    cmp al, RR_FORK_HILL_SHAPE
    jne .Lpick_fork
    mov ecx, [esp+0x10]
    lea edx, [ebp+RR_TILE_LEFT_PROFILE_Y]
    add ecx, RR_TILE_RIGHT_PROFILE_Y
    mov eax, 3
.Lclear_loop:
    mov dword ptr [edx], 0
    add ecx, 0x10
    add edx, 0x10
    dec eax
    mov dword ptr [ecx-0x10], 0
    jne .Lclear_loop
.Lpick_fork:
    mov eax, [esp+0x1c]
    mov eax, [eax+RR_SEG_EVENT]
    cmp eax, RR_FORK_MERGE_SPAN
    je .Lmerge_fork
    cmp eax, RR_FORK_BEFORE_MERGE
    je .Lmerge_fork
    mov eax, [ebp+RR_TILE_NODE]
    mov eax, [eax+RR_NODE_PREVIOUS]
    jmp .Lfork_picked
.Lmerge_fork:
    mov eax, [ebp+RR_TILE_NODE]
    mov eax, [eax+RR_NODE_NEXT]
.Lfork_picked:
    mov eax, [eax+RR_NODE_SNAPSHOT]
    mov edx, [esp+0x24]
    mov ecx, [eax+RR_SNAPSHOT_CLEAR_TILE]
    mov eax, ecx
    sub eax, edx
    shl eax, 0x10
    cdq
    idiv ecx
    mov ecx, eax
    test ecx, ecx
    jge .Lscale_clamped
    xor ecx, ecx
.Lscale_clamped:
    mov eax, [esp+0x1c]
    mov edx, [esp+0x10]
    mov ebx, [ebp+RR_TILE_LEFT_WIDTH]
    nop
    mov edx, [edx+RR_TILE_RIGHT_WIDTH]
    mov eax, [eax+RR_SEG_GAP]
    add edx, ebx
    cmp edx, eax
    jle .Lscale_widths
    cdq
    sub eax, edx
    mov edx, [esp+0x10]
    sar eax, 1
    cmp ecx, 0x8000
    mov [edx+RR_TILE_RIGHT_WIDTH], eax
    mov [ebp+RR_TILE_LEFT_WIDTH], eax
    jge .Lscale_widths
    mov ecx, 0x8000
.Lscale_widths:
    mov eax, [ebp+RR_TILE_LEFT_WIDTH]
    mov edx, [esp+0x10]
    imul eax, ecx
    sar eax, 0x10
    mov [ebp+RR_TILE_LEFT_WIDTH], eax
    mov eax, [edx+RR_TILE_RIGHT_WIDTH]
    imul eax, ecx
    sar eax, 0x10
    mov [edx+RR_TILE_RIGHT_WIDTH], eax
    mov eax, [ebp+RR_TILE_LEFT_ROAD]
    add eax, [ebp+RR_TILE_LEFT_WIDTH]
    mov [ebp+RR_TILE_LEFT_OUTER], eax
    mov eax, [edx+RR_TILE_RIGHT_ROAD]
    mov ebx, [edx+RR_TILE_RIGHT_WIDTH]
    pop ebp
    sub eax, ebx
    pop edi
    pop esi
    mov [edx+RR_TILE_RIGHT_OUTER], eax
    pop ebx
    add esp, 0x60
    ret
.Lreconcile:
    cmp al, RR_FORK_HILL_SHAPE
    jne .Ldone
    mov eax, [ebp+RR_TILE_LEFT_OUTER]
    xor ecx, ecx
    mov edx, [esp+0x10]
    mov ebx, [esp+0x1c]
    mov [esp+0x50], eax
    mov [esp+0x54], ecx
    mov eax, [edx+RR_TILE_RIGHT_OUTER]
    mov edx, [ebx+RR_SEG_GAP]
    mov esi, [esp+0x10]
    mov [esp+0x30], eax
    add eax, edx
    add esi, RR_TILE_RIGHT_PROFILE
    add ebp, RR_TILE_LEFT_PROFILE
    mov [esp+0x34], ecx
    mov [esp+0x20], edx
    mov [esp+0x30], eax
    mov edx, ebp
.Lcopy_in:
    mov eax, [edx]
    mov edi, [edx+4]
    mov [esp+ecx+0x58], eax
    lea ebx, [esp+ecx+0x58]
    add esi, 0x10
    add ecx, 8
    add edx, 0x10
    mov [ebx+4], edi
    lea edi, [esp+ecx+0x30]
    mov eax, [esi-0x10]
    mov ebx, [esi-0x0c]
    mov [edi], eax
    mov eax, [esp+0x20]
    mov [edi+4], ebx
    mov ebx, [edi]
    add ebx, eax
    cmp ecx, 0x18
    mov [edi], ebx
    jl .Lcopy_in
    mov edi, 1
    xor bl, bl
    lea esi, [esp+0x58]
    lea edx, [esp+0x38]
    mov [esp+0x14], edi
    mov [esp+0x18], edi
.Lsearch:
    test bl, bl
    jne .Ltest_found
    mov eax, [edx]
    mov ecx, [esi]
    cmp ecx, eax
    jge .Lsearch_test
    lea ecx, [esp+0x68]
    cmp esi, ecx
    jae .Lsearch_compare
    add esi, 8
    mov ecx, [esp+0x14]
    inc ecx
    mov [esp+0x14], ecx
.Lsearch_compare:
    cmp [esi], eax
.Lsearch_test:
    setge bl
    test bl, bl
    jne .Lsearch_next
    lea eax, [esp+0x48]
    cmp edx, eax
    jae .Lsearch_next
    add edx, 8
    mov eax, [esp+0x18]
    inc eax
    mov [esp+0x18], eax
.Lsearch_next:
    inc edi
    cmp edi, 3
    jle .Lsearch
    test bl, bl
    jne .Linterpolate
    mov ecx, [esp+0x14]
    mov edx, [esp+0x18]
    mov eax, [esp+ecx*8+0x50]
    mov ebx, [esp+edx*8+0x30]
    cmp ebx, eax
    setle bl
.Ltest_found:
    test bl, bl
    je .Lnot_found
.Linterpolate:
    mov ecx, [esp+0x18]
    mov edx, [esp+0x14]
    lea eax, [esp+ecx*8+0x30]
    lea esi, [esp+edx*8+0x50]
    mov edx, [esp+0x18]
    mov [esp+0x20], eax
    lea eax, [esp+0x28]
    mov ecx, [esp+0x20]
    push eax
    push ecx
    lea eax, [esp+edx*8+0x30]
    mov ecx, [esp+0x1c]
    push eax
    mov edx, esi
    lea ecx, [esp+ecx*8+0x54]
    call "@InterpolateTrackPoint@20"
    test al, al
    jne .Linterpolated
    mov eax, [esp+0x20]
    mov ecx, [esi]
    mov eax, [eax]
    add eax, ecx
    mov ecx, [esp+0x14]
    cdq
    sub eax, edx
    mov edi, [esp+ecx*8+0x54]
    sar eax, 1
    mov edx, [esp+0x18]
    mov [esp+0x28], eax
    mov eax, [esp+edx*8+0x34]
    add eax, edi
    cdq
    sub eax, edx
    sar eax, 1
    mov [esp+0x2c], eax
.Linterpolated:
    mov eax, [esp+0x24]
    test eax, eax
    jne .Lshift_left
    mov dword ptr [esp+0x2c], 0
.Lshift_left:
    mov eax, [esp+0x14]
    cmp eax, 4
    jge .Lshift_right
    mov eax, 4
    mov ecx, [esp+0x14]
    sub eax, ecx
    mov edi, [esp+0x28]
    mov edx, [esp+0x2c]
    mov [esi], edi
    lea ecx, [eax*2-2]
    lea edi, [esi+8]
    mov [esi+4], edx
    rep movsd
.Lshift_right:
    mov eax, [esp+0x18]
    cmp eax, 4
    jge .Lshifted
    mov eax, 4
    mov ecx, [esp+0x18]
    sub eax, ecx
    mov edi, [esp+0x28]
    mov edx, [esp+0x2c]
    mov esi, [esp+0x20]
    lea ecx, [eax*2-2]
    nop
    mov [esi], edi
    lea edi, [esi+8]
    mov [esi+4], edx
    rep movsd
.Lshifted:
    test bl, bl
    jne .Lstore_indices
.Lnot_found:
    mov eax, 4
    mov [esp+0x14], eax
    mov [esp+0x18], eax
.Lstore_indices:
    mov eax, [esp+0x1c]
    mov cl, [esp+0x14]
    mov dl, [esp+0x18]
    mov [eax+RR_SEG_RIGHT_INDEX], dl
    mov [eax+RR_SEG_LEFT_INDEX], cl
    xor ecx, ecx
    mov edx, [esp+0x10]
    add edx, RR_TILE_RIGHT_PROFILE
.Lcopy_out:
    mov esi, [esp+ecx+0x58]
    mov ebx, [esp+ecx+0x5c]
    lea eax, [esp+ecx+0x58]
    mov [ebp], esi
    lea eax, [esp+ecx+0x38]
    mov [ebp+4], ebx
    add ecx, 8
    add edx, 0x10
    mov esi, [eax]
    mov ebx, [eax+4]
    mov eax, [esp+0x1c]
    add ebp, 0x10
    mov [edx-0x10], esi
    mov [edx-0x0c], ebx
    mov ebx, [eax+RR_SEG_GAP]
    mov esi, [edx-0x10]
    sub esi, ebx
    cmp ecx, 0x18
    mov [edx-0x10], esi
    jl .Lcopy_out
.Ldone:
    pop ebp
    pop edi
    pop esi
    pop ebx
    add esp, 0x60
    ret
