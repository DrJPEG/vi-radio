from capstone import Cs, CS_ARCH_X86, CS_MODE_64, CS_OP_IMM, CS_OP_MEM
from capstone.x86 import X86_REG_RIP

md = Cs(CS_ARCH_X86, CS_MODE_64)
md.detail = True

# NAMES_THUNK blob at 0xE888700
b = bytes.fromhex('554889e541e93bec73f3909090909090')
base = 0xE888700

for ins in md.disasm(b, base):
    print(f'{ins.address:#x}: {ins.mnemonic} {ins.op_str} size={ins.size} bytes={ins.bytes.hex()}')
    for i, op in enumerate(ins.operands):
        print(f'  op[{i}]: type={op.type}', end='')
        if op.type == CS_OP_IMM:
            print(f', imm={op.imm:#x}, imm_size={ins.imm_size}, imm_offset={ins.imm_offset}')
            if ins.imm_size == 4:
                raw_disp = int.from_bytes(ins.bytes[-4:], "little", signed=True)
                print(f'    raw_disp={raw_disp:#x} ({raw_disp})')
                tgt = ins.address + ins.size + raw_disp
                print(f'    computed target = {ins.address:#x} + {ins.size} + {raw_disp:#x} = {tgt:#x}')
        elif op.type == CS_OP_MEM:
            print(f', base={op.mem.base}, disp={op.mem.disp:#x}, disp_offset={ins.disp_offset}')
