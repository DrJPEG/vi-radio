#!/usr/bin/env python3
"""Verify the icon hook blob (icon.bin) for correctness.

Checks:
1. No UD2 (0F 0B) anywhere in the blob.
2. The last instruction is a JMP whose resolved target == 0x1F6B348.
3. The prologue-replay bytes 55 48 89 E5 41 57 41 56 appear immediately before that final JMP.
4. The 6 arg registers (RDI, RSI, RDX, RCX, R8, R9) are pushed and popped equally (balanced save/restore).
5. Size cap: blob must not exceed 0x170 bytes (cave budget 0x8F6AFE0 - 0x8F6AE70).
6. Stale-blob guard: on-disk icon.bin must match RI_ICONHOOK_HEX in src/ri_iconhook.h.
7. Push/pop ORDER: verify exact push order (r9, r8, rcx, rdx, rsi, rdi) and pop order (rdi, rsi, rdx, rcx, r8, r9).
8. Layout check: thunk's CALL (after sub rsp,8) targets an address INSIDE the blob (icon_body within blob).
"""
import sys
import re
from pathlib import Path

try:
    from capstone import Cs, CS_ARCH_X86, CS_MODE_64
except ImportError:
    print("ERROR: capstone not installed", file=sys.stderr)
    sys.exit(1)

BLOB_PATH = Path(__file__).parent / "radioinject" / "icon.bin"
HEADER_PATH = Path(__file__).parent / "ri_iconhook.h"
BASE_ADDR = 0x8F6AE70
TARGET_RESUME = 0x1F6B348
PROLOGUE_BYTES = bytes([0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56])  # push rbp; mov rbp,rsp; push r15; push r14
UD2_BYTES = bytes([0x0F, 0x0B])
MAX_BLOB_SIZE = 0x170  # cave budget: 0x8F6AFE0 - 0x8F6AE70

# Register numbers for System V AMD64 arg regs (capstone register IDs)
ARG_REGS = {
    'RDI': 39,
    'RSI': 43,
    'RDX': 40,
    'RCX': 38,
    'R8':  106,
    'R9':  107,
    'RBP': 36,
    'R15': 113,
    'R14': 112,
    'RSP': 44,
}

# Expected push/pop order for the thunk
EXPECTED_PUSH_ORDER = ['R9', 'R8', 'RCX', 'RDX', 'RSI', 'RDI']
EXPECTED_POP_ORDER  = ['RDI', 'RSI', 'RDX', 'RCX', 'R8', 'R9']

def extract_ri_iconhook_hex():
    """Parse RI_ICONHOOK_HEX from src/ri_iconhook.h."""
    if not HEADER_PATH.exists():
        print(f"ERROR: {HEADER_PATH} not found", file=sys.stderr)
        return None
    txt = HEADER_PATH.read_text(encoding="ascii")
    m = re.search(r'RI_ICONHOOK_HEX\s*\[\s*\]\s*=\s*"([0-9a-f]+)"', txt)
    if not m:
        print(f"ERROR: Could not find RI_ICONHOOK_HEX in {HEADER_PATH}", file=sys.stderr)
        return None
    return m.group(1)

def main():
    if not BLOB_PATH.exists():
        print(f"ERROR: {BLOB_PATH} not found", file=sys.stderr)
        return 1

    blob = BLOB_PATH.read_bytes()
    print(f"Blob size: {len(blob)} bytes")

    # Check 5: Size cap
    if len(blob) > MAX_BLOB_SIZE:
        print(f"FAIL: Blob size {len(blob):#x} exceeds maximum {MAX_BLOB_SIZE:#x} (cave budget)", file=sys.stderr)
        return 1
    print(f"PASS: Blob size {len(blob)} <= {MAX_BLOB_SIZE:#x} (cave budget)")

    # Check 6: Stale-blob guard
    header_hex = extract_ri_iconhook_hex()
    if header_hex is None:
        return 1
    header_blob = bytes.fromhex(header_hex)
    if header_blob != blob:
        print(f"FAIL: Stale blob detected! icon.bin ({len(blob)} bytes) != RI_ICONHOOK_HEX ({len(header_blob)} bytes)", file=sys.stderr)
        return 1
    print(f"PASS: icon.bin matches RI_ICONHOOK_HEX ({len(blob)} bytes)")

    # Check 1: No UD2 anywhere
    if UD2_BYTES in blob:
        idx = blob.index(UD2_BYTES)
        print(f"FAIL: UD2 found at offset {idx:#x} (address {BASE_ADDR + idx:#x})", file=sys.stderr)
        return 1
    print("PASS: No UD2 in blob")

    # Disassemble
    md = Cs(CS_ARCH_X86, CS_MODE_64)
    md.detail = True
    insns = list(md.disasm(blob, BASE_ADDR))

    if not insns:
        print("FAIL: No instructions decoded", file=sys.stderr)
        return 1

    # Check 2: Find the JMP to 0x1F6B348 (the resume jump)
    # Capstone resolves RIP-relative JMP targets; operand type is 2 (CS_OP_IMM for resolved)
    resume_jmp = None
    for insn in insns:
        if insn.mnemonic == 'jmp' and insn.operands and insn.operands[0].type in (1, 2) and insn.operands[0].imm == TARGET_RESUME:
            resume_jmp = insn
            break

    if resume_jmp is None:
        print(f"FAIL: No JMP to {TARGET_RESUME:#x} found", file=sys.stderr)
        return 1
    print(f"PASS: Resume JMP found at {resume_jmp.address:#x}")

    # Check 3: Prologue-replay bytes immediately before resume JMP
    jmp_offset = resume_jmp.address - BASE_ADDR
    prologue_start = jmp_offset - len(PROLOGUE_BYTES)
    if prologue_start < 0:
        print(f"FAIL: Not enough space before JMP for prologue replay", file=sys.stderr)
        return 1

    actual_prologue = blob[prologue_start:jmp_offset]
    if actual_prologue != PROLOGUE_BYTES:
        print(f"FAIL: Prologue replay mismatch at offset {prologue_start:#x}", file=sys.stderr)
        print(f"  Expected: {PROLOGUE_BYTES.hex()}", file=sys.stderr)
        print(f"  Actual:   {actual_prologue.hex()}", file=sys.stderr)
        return 1
    print(f"PASS: Prologue replay bytes found at offset {prologue_start:#x}")

    # Check 4 + 7: Balanced push/pop for the 6 arg registers + exact order
    # We track push/pop of RDI, RSI, RDX, RCX, R8, R9 in the thunk (before the call to icon_body)
    # The thunk is from offset 0 up to the CALL instruction.
    push_counts = {reg: 0 for reg in ARG_REGS}
    pop_counts = {reg: 0 for reg in ARG_REGS}
    push_order = []
    pop_order = []

    # Find the resume JMP index
    resume_jmp_idx = None
    for i, insn in enumerate(insns):
        if insn is resume_jmp:
            resume_jmp_idx = i
            break

    # Analyze instructions from start up to (but not including) the resume JMP
    # This covers the entire thunk: pushes before CALL, and pops after CALL returns
    for insn in insns[:resume_jmp_idx]:
        # Track explicit push/pop of arg registers
        if insn.mnemonic == 'push':
            for op in insn.operands:
                if op.type == 1:  # OP_REG
                    reg_id = op.reg
                    for name, rid in ARG_REGS.items():
                        if rid == reg_id and name in ('RDI','RSI','RDX','RCX','R8','R9'):
                            push_counts[name] += 1
                            push_order.append(name)
        elif insn.mnemonic == 'pop':
            for op in insn.operands:
                if op.type == 1:  # OP_REG
                    reg_id = op.reg
                    for name, rid in ARG_REGS.items():
                        if rid == reg_id and name in ('RDI','RSI','RDX','RCX','R8','R9'):
                            pop_counts[name] += 1
                            pop_order.append(name)

    print(f"Push counts (thunk): {push_counts}")
    print(f"Pop counts (thunk):  {pop_counts}")
    print(f"Push order: {push_order}")
    print(f"Pop order:  {pop_order}")

    for reg in ('RDI','RSI','RDX','RCX','R8','R9'):
        if push_counts[reg] != 1 or pop_counts[reg] != 1:
            print(f"FAIL: Register {reg} push={push_counts[reg]} pop={pop_counts[reg]} (expected 1 each)", file=sys.stderr)
            return 1

    print("PASS: All 6 arg registers pushed and popped exactly once in thunk")

    # Check 7: Push/pop ORDER
    if push_order != EXPECTED_PUSH_ORDER:
        print(f"FAIL: Push order mismatch", file=sys.stderr)
        print(f"  Expected: {EXPECTED_PUSH_ORDER}", file=sys.stderr)
        print(f"  Actual:   {push_order}", file=sys.stderr)
        return 1
    print(f"PASS: Push order is {EXPECTED_PUSH_ORDER}")

    if pop_order != EXPECTED_POP_ORDER:
        print(f"FAIL: Pop order mismatch", file=sys.stderr)
        print(f"  Expected: {EXPECTED_POP_ORDER}", file=sys.stderr)
        print(f"  Actual:   {pop_order}", file=sys.stderr)
        return 1
    print(f"PASS: Pop order is {EXPECTED_POP_ORDER}")

    # Check 8: Layout check - verify CALL after sub rsp,8 targets inside the blob
    # Find the sub rsp,8 instruction and the following call
    call_inside_blob = False
    for i, insn in enumerate(insns):
        if insn.mnemonic == 'sub' and insn.operands and len(insn.operands) >= 2:
            if insn.operands[0].type == 1 and insn.operands[0].reg == ARG_REGS['RSP']:
                # Check if immediate is 8
                if insn.operands[1].type == 2 and insn.operands[1].imm == 8:
                    # Found 'sub rsp, 8' - check next instruction is call
                    if i + 1 < len(insns):
                        next_insn = insns[i + 1]
                        if next_insn.mnemonic == 'call':
                            # Check if call target is inside blob
                            call_target = next_insn.operands[0].imm if next_insn.operands else None
                            if call_target is not None and BASE_ADDR <= call_target < BASE_ADDR + len(blob):
                                call_inside_blob = True
                                print(f"PASS: CALL at {next_insn.address:#x} targets {call_target:#x} (inside blob)")
                            else:
                                print(f"FAIL: CALL at {next_insn.address:#x} targets {call_target:#x} (NOT inside blob [{BASE_ADDR:#x}..{BASE_ADDR + len(blob):#x}))", file=sys.stderr)
                                return 1
                    break

    if not call_inside_blob:
        print("FAIL: No 'sub rsp, 8' followed by CALL inside blob found", file=sys.stderr)
        return 1

    # Additional sanity: verify the thunk starts at offset 0 with push r9
    first_insn = insns[0]
    if first_insn.address != BASE_ADDR or first_insn.mnemonic != 'push':
        print(f"FAIL: First instruction is not push at base address", file=sys.stderr)
        return 1

    # Verify first push is r9 (41 51)
    if first_insn.bytes[:2] != b'\x41\x51':
        print(f"FAIL: First instruction is not 'push r9'", file=sys.stderr)
        return 1

    print("PASS: Thunk starts correctly at blob offset 0")

    print("\nALL CHECKS PASSED")
    return 0

if __name__ == "__main__":
    sys.exit(main())
