; This Source Code Form is subject to the terms of the Mozilla Public
; License, v. 2.0. If a copy of the MPL was not distributed with this
; file, You can obtain one at https://mozilla.org/MPL/2.0/.

; Groundwork: what the 14 changed instructions of groundwork_tools.cpp call. Each does the replaced instruction's work and leaves
; every other register as it was; the flags are not read behind the list loads (read in the machine code).
;
; The xmm registers are not saved: at the five gates none of xmm0-xmm5 holds a value (read in the machine code), and the
; functions around them call through pointers, so their own callers expect nothing either. The breaking function holds
; values in all sixteen ymm registers around its list, so gwInListSlow keeps every one.

EXTERN  gwView:QWORD           ; the list the running hammer function shall see, or 0
EXTERN  gwExcavators:DWORD     ; site -> list of excavators
EXTERN  gwHammer:DWORD         ; tool definition: 1 = a breaker
EXTERN  gwOne:QWORD            ; the list {items, count} of one stand-in
EXTERN  gwInList:PROC          ; uintptr_t (uintptr_t machine)
EXTERN  gwPin:PROC             ; int (uintptr_t coupler)
EXTERN  gwKind:PROC            ; int (uintptr_t row, uintptr_t item)

        .code

; mov <reg>, [<site>+gwExcavators], unless there is a list of ours. The compiler takes other registers from build to build, so
; there is one for each pair; groundwork_tools.cpp reads the pair out of the game's instruction. gwView is read once.
LISTLOAD MACRO name, reg, reg32, siteReg
        LOCAL own
name PROC
        mov     reg, gwView
        test    reg, reg
        jnz     own
        mov     reg32, gwExcavators
        mov     reg, [siteReg + reg]
own:    ret
name ENDP
        ENDM

; the same where the site's register takes the list
LISTSELF MACRO name, reg, tmp, tmp32
        LOCAL own
name PROC FRAME
        push    tmp
        .pushreg tmp
        .endprolog
        mov     tmp, gwView
        test    tmp, tmp
        jnz     own
        mov     tmp32, gwExcavators
        mov     tmp, [reg + tmp]
own:    mov     reg, tmp
        pop     tmp
        ret
name ENDP
        ENDM

LISTLOADS MACRO reg, reg32      ; one for each register that can hold the site (never rsp)
        FOR siteReg, <rax, rcx, rdx, rbx, rbp, rsi, rdi, r8, r9, r10, r11, r12, r13, r14, r15>
        IFDIFI  <reg>, <siteReg>
        LISTLOAD gwList_&reg&_&siteReg, reg, reg32, siteReg
        ELSEIFIDNI <reg>, <rax>
        LISTSELF gwList_&reg&_&siteReg, reg, rcx, ecx
        ELSE
        LISTSELF gwList_&reg&_&siteReg, reg, rax, eax
        ENDIF
        ENDM
        ENDM
LISTLOADS rax, eax
LISTLOADS rcx, ecx
LISTLOADS rdx, edx
LISTLOADS rbx, ebx
LISTLOADS rbp, ebp
LISTLOADS rsi, esi
LISTLOADS rdi, edi
LISTLOADS r8, r8d
LISTLOADS r9, r9d
LISTLOADS r10, r10d
LISTLOADS r11, r11d
LISTLOADS r12, r12d
LISTLOADS r13, r13d
LISTLOADS r14, r14d
LISTLOADS r15, r15d

LISTROW MACRO reg               ; in the order of the machine code's register numbers
        FOR siteReg, <rax, rcx, rdx, rbx>
        DQ      gwList_&reg&_&siteReg
        ENDM
        DQ      0               ; rsp
        FOR siteReg, <rbp, rsi, rdi, r8, r9, r10, r11, r12, r13, r14, r15>
        DQ      gwList_&reg&_&siteReg
        ENDM
        ENDM

        .const
PUBLIC  gwListStubs
gwListStubs LABEL QWORD        ; [register that takes the list][register that holds the site]
        FOR reg, <rax, rcx, rdx, rbx>
        LISTROW reg
        ENDM
        DQ      16 DUP (0)      ; rsp
        FOR reg, <rbp, rsi, rdi, r8, r9, r10, r11, r12, r13, r14, r15>
        LISTROW reg
        ENDM
        .code

SAVE_ALL MACRO                  ; keeps rsp 16-byte aligned for the call
        sub     rsp, 58h
        .allocstack 58h
        .endprolog
        mov     [rsp + 20h], rax
        mov     [rsp + 28h], rcx
        mov     [rsp + 30h], rdx
        mov     [rsp + 38h], r8
        mov     [rsp + 40h], r9
        mov     [rsp + 48h], r10
        mov     [rsp + 50h], r11
        ENDM
BACK_ALL MACRO                  ; changes no flag
        mov     rax, [rsp + 20h]
        mov     rcx, [rsp + 28h]
        mov     rdx, [rsp + 30h]
        mov     r8, [rsp + 38h]
        mov     r9, [rsp + 40h]
        mov     r10, [rsp + 48h]
        mov     r11, [rsp + 50h]
        lea     rsp, [rsp + 58h]
        ENDM

; ZF as "cmp byte ptr [defReg+gwHammer], 0" gives it, but "no breaker" when this coupler may carry one
BREAKERTEST MACRO name, defReg, couplerReg
        LOCAL done
name PROC FRAME
        SAVE_ALL
        mov     r11d, gwHammer
        cmp     byte ptr [defReg + r11], 0
        je      done
        mov     rcx, couplerReg
        call    gwPin
        cmp     eax, 1          ; 1: allowed
done:   BACK_ALL
        ret
name ENDP
        ENDM

BREAKERTEST gwTakeStub, rax, r13
BREAKERTEST gwNearStub, rax, rsi
BREAKERTEST gwWhyStub, rdx, r8

; movzx eax, byte ptr [rdx+gwHammer]; coupler r10
gwPinStub PROC FRAME
        SAVE_ALL
        mov     r11d, gwHammer
        movzx   eax, byte ptr [rdx + r11]
        test    al, al
        jz      done
        mov     rcx, r10
        call    gwPin
        xor     eax, 1
done:   mov     [rsp + 20h], rax
        BACK_ALL
        ret
gwPinStub ENDP

; movzx edi, byte ptr [rax+8]; xor edi, 1: may this kind of tool go on the machine. row rax, item r12
gwKindStub PROC FRAME
        SAVE_ALL
        movzx   edi, byte ptr [rax + 8]
        xor     edi, 1
        jnz     done
        mov     rcx, rax
        mov     rdx, r12
        call    gwKind
        mov     edi, eax
done:   BACK_ALL
        ret
gwKindStub ENDP

; mov rax, [<site>+gwExcavators] in the breaking function, which then looks for the machine r9 in that list. While a list of
; ours is shown and r9 has a stand-in: rax = a list of only that stand-in, and r9 = the stand-in, so the game finds it.
; gwInListSlow gives rax = that list, or 0 for the game's.
gwInListSlow PROC FRAME
        push    rbp
        .pushreg rbp
        mov     rbp, rsp
        .setframe rbp, 0
        .endprolog
        sub     rsp, 260h
        and     rsp, -20h
        mov     [rsp + 220h], rcx
        mov     [rsp + 228h], rdx
        mov     [rsp + 230h], r8
        mov     [rsp + 238h], r9
        mov     [rsp + 240h], r10
        mov     [rsp + 248h], r11
        vmovdqu ymmword ptr [rsp + 020h], ymm0
        vmovdqu ymmword ptr [rsp + 040h], ymm1
        vmovdqu ymmword ptr [rsp + 060h], ymm2
        vmovdqu ymmword ptr [rsp + 080h], ymm3
        vmovdqu ymmword ptr [rsp + 0A0h], ymm4
        vmovdqu ymmword ptr [rsp + 0C0h], ymm5
        vmovdqu ymmword ptr [rsp + 0E0h], ymm6
        vmovdqu ymmword ptr [rsp + 100h], ymm7
        vmovdqu ymmword ptr [rsp + 120h], ymm8
        vmovdqu ymmword ptr [rsp + 140h], ymm9
        vmovdqu ymmword ptr [rsp + 160h], ymm10
        vmovdqu ymmword ptr [rsp + 180h], ymm11
        vmovdqu ymmword ptr [rsp + 1A0h], ymm12
        vmovdqu ymmword ptr [rsp + 1C0h], ymm13
        vmovdqu ymmword ptr [rsp + 1E0h], ymm14
        vmovdqu ymmword ptr [rsp + 200h], ymm15
        mov     rcx, r9
        vzeroupper
        call    gwInList
        vmovdqu ymm0, ymmword ptr [rsp + 020h]
        vmovdqu ymm1, ymmword ptr [rsp + 040h]
        vmovdqu ymm2, ymmword ptr [rsp + 060h]
        vmovdqu ymm3, ymmword ptr [rsp + 080h]
        vmovdqu ymm4, ymmword ptr [rsp + 0A0h]
        vmovdqu ymm5, ymmword ptr [rsp + 0C0h]
        vmovdqu ymm6, ymmword ptr [rsp + 0E0h]
        vmovdqu ymm7, ymmword ptr [rsp + 100h]
        vmovdqu ymm8, ymmword ptr [rsp + 120h]
        vmovdqu ymm9, ymmword ptr [rsp + 140h]
        vmovdqu ymm10, ymmword ptr [rsp + 160h]
        vmovdqu ymm11, ymmword ptr [rsp + 180h]
        vmovdqu ymm12, ymmword ptr [rsp + 1A0h]
        vmovdqu ymm13, ymmword ptr [rsp + 1C0h]
        vmovdqu ymm14, ymmword ptr [rsp + 1E0h]
        vmovdqu ymm15, ymmword ptr [rsp + 200h]
        mov     rcx, [rsp + 220h]
        mov     rdx, [rsp + 228h]
        mov     r8, [rsp + 230h]
        mov     r9, [rsp + 238h]
        mov     r10, [rsp + 240h]
        mov     r11, [rsp + 248h]
        test    rax, rax
        jz      done
        mov     r9, rax
        lea     rax, gwOne
done:   mov     rsp, rbp
        pop     rbp
        ret
gwInListSlow ENDP

INLIST MACRO siteReg
        LOCAL own, theirs
gwInList_&siteReg PROC FRAME
        .endprolog
        cmp     gwView, 0
        jne     own
theirs: mov     eax, gwExcavators
        mov     rax, [siteReg + rax]
        ret
own:    call    gwInListSlow
        test    rax, rax
        jz      theirs
        ret
gwInList_&siteReg ENDP
        ENDM
        FOR siteReg, <rcx, rdx, rbx, rbp, rsi, rdi, r8, r10, r11, r12, r13, r14, r15>
        INLIST  siteReg
        ENDM

        .const
PUBLIC  gwInListStubs
gwInListStubs LABEL QWORD      ; [register that holds the site]; none for rax, rsp and the machine's r9
        DQ      0, gwInList_rcx, gwInList_rdx, gwInList_rbx, 0, gwInList_rbp, gwInList_rsi, gwInList_rdi
        DQ      gwInList_r8, 0, gwInList_r10, gwInList_r11, gwInList_r12, gwInList_r13, gwInList_r14, gwInList_r15
        .code

        END
