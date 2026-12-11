; Origin: upstream v1.9.5 runs/radiomulti/blank2/blank2.asm (read-only _Sources copy; this file adds only this header).
; Regenerate with: nasm -f bin -o D:\OpenCode\cache\temp\blank2.bin "D:\OpenCode\_Projects\GTA Radio\_Work\vi-radio\src\asm\blank2.asm"
; Result: 37 bytes = RI_BLANK_CODE in src\vipatch.c
; "no song line" cave v2 (own block 0xE802400): the game's current-track getter 0x1B482B0 answers NULL (no track) for
; Custom (station ptr at own RI_BLANK_ST 0xE8041B8) AND, while the live label hop runs, for the hop station (own 0xE802438,
; 0 = none). Everything else chains to the notrack cave 0xE802170 (Custom radio group). All 19 callers handle NULL.
BITS 64
%define CAVE 0xE802400
ORG CAVE
    mov rax, [rel $$ + (0xE8041B8 - CAVE)]
    cmp rdi, rax
    je .none
    mov rax, [rel $$ + (0xE802438 - CAVE)]
    test rax, rax
    jz .chain
    cmp rdi, rax
    jne .chain
.none:
    xor eax, eax
    ret
.chain:
    jmp 0xE802170
