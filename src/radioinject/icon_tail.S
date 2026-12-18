/* icon_tail.S - self-contained tail for icon_hook
 * Replays the 8-byte prologue of the original text-lookup site (0x1F6B340)
 * and jumps to site+8 (0x1F6B348).
 * This eliminates the NAMES_THUNK cross-blob dependency.
 *
 * Original site prologue: 55 48 89 E5 41 57 41 56
 *   push rbp
 *   mov rbp, rsp
 *   push r15
 *   push r14
 *
 * The jump to 0x1F6B348 uses a direct RIP-relative rel32 jump.
 * Displacement from TC padding (~0x8F6AE70) to 0x1F6B348 is ~ -0x6FFFB2D,
 * which fits in a signed 32-bit integer.
 *
 * Assembled with: clang -target x86_64-sie-ps5 -c icon_tail.S -o icon_tail.o
 */

.section .text.0hook,"ax",@progbits
.hidden icon_hook_tail
.global icon_hook_tail
.type icon_hook_tail,@function

icon_hook_tail:
    push %rbp
    mov %rsp, %rbp
    push %r15
    push %r14
    jmp 0x1F6B348

/* .size icon_hook_tail, . - icon_hook_tail -- can't use across sections */
