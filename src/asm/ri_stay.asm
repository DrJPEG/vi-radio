; VI-Radio station-stay cave (adapts Leonida Enhanced Edition asm/ri_stay.asm).
; Custom stays on the vehicle radio. Replaces slot 0x20 of the vehicle radio emitter's
; vtable (RVA 0xA350FC0, original 0x1715B40 "must this emitter leave its station?"), which
; the vehicle radio update 0xE422C0 asks every frame while it plays. For Custom's station
; (own RI_BLANK_ST 0xE8841B8, 0 = none) a "leave" (al!=0) becomes "stay" (al=0) and is
; counted at RI_STAY_CNT 0xE882538. Every other station gets the original answer.
; Regenerate with:
;   D:\OpenCode\cache\nasm\nasm-2.16.03\nasm.exe -f bin -o <tmp>\ri_stay.bin "D:\OpenCode\_Projects\GTA Radio\_Work\vi-radio\src\asm\ri_stay.asm"
; Result: 50 bytes = RI_STAY_CODE in src\vipatch.c
BITS 64
%define CAVE 0xE882500
%define BLANK_ST 0xE8841B8
%define CNT 0xE882538
ORG CAVE
    push rbp
    mov rbp, rsp
    push rbx
    push rax
    mov rbx, rsi
    call 0x1715B40
    test al, al
    jz .out
    mov rcx, [rel $$ + (BLANK_ST - CAVE)]
    test rcx, rcx
    jz .out
    cmp rbx, rcx
    jne .out
    inc dword [rel $$ + (CNT - CAVE)]
    xor eax, eax
.out:
    add rsp, 8
    pop rbx
    pop rbp
    ret
