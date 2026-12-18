/* icon_tail.S - self-contained entry thunk for icon_hook
 * 
 * This file provides:
 * 1. icon_hook (in .text.0entry) - the blob entry point at offset 0.
 *    The game site at 0x1F6B340 is patched with a JMP to 0x8F6AE70 (this blob base).
 *    On entry: [rsp] = game caller's return address R; rsp % 16 == 8 (SysV ABI).
 *    The thunk saves all 6 arg registers (RDI,RSI,RDX,RCX,R8,R9), aligns stack to 16,
 *    calls icon_body (C function in .text.0hook), restores args, replays the original
 *    8-byte prologue (push rbp; mov rbp,rsp; push r15; push r14), then JMPs to 0x1F6B348.
 *    This is a genuine tail transfer: no stray return address on stack.
 *
 * Alignment rationale:
 *   - Thunk entry: rsp%16 == 8 (caller's return addr on stack)
 *   - 6 pushes (r9,r8,rcx,rdx,rsi,rdi): rsp%16 == 8 (6*8=48, 48%16=0, 8+0=8)
 *   - sub $8, %rsp: rsp%16 == 0 (aligned for call)
 *   - call icon_body: pushes return addr, callee entry rsp%16 == 8 (SysV ok)
 *   - On return: add $8, %rsp restores rsp%16 == 8 with R on top
 *   - 6 pops restore original arg regs
 *   - push rbp; mov rbp,rsp; push r15; push r14: 4 pushes = 32 bytes, rsp%16 == 0
 *     This matches the original prologue end-state at 0x1F6B348.
 */

.section .text.0entry,"ax",@progbits
.hidden icon_hook
.global icon_hook
.type icon_hook,@function

icon_hook:                      /* blob offset 0; site jmps here; [rsp]=game caller ret addr; rsp%16==8 */
    push %r9
    push %r8
    push %rcx
    push %rdx
    push %rsi
    push %rdi
    sub  $8, %rsp               /* align rsp%16==0 before the call */
    call icon_body
    add  $8, %rsp
    pop  %rdi
    pop  %rsi
    pop  %rdx
    pop  %rcx
    pop  %r8
    pop  %r9
    push %rbp                   /* replay the original 8-byte prologue */
    mov  %rsp, %rbp
    push %r15
    push %r14
    jmp  0x1F6B348              /* resume the game fn (mk_textfix.py fixes this rel32) */

.size icon_hook, . - icon_hook
