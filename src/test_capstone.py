from capstone import Cs, CS_ARCH_X86, CS_MODE_64, CS_OP_IMM
md = Cs(CS_ARCH_X86, CS_MODE_64)
md.detail = True
# NAMES_THUNK blob at 0xE888700
b = bytes.fromhex('554889e541e93bec73f3909090909090')
for ins in md.disasm(b, 0xE888700):
    print(f'{ins.address:#x}: {ins.mnemonic} {ins.op_str} size={ins.size}')
    for i, op in enumerate(ins.operands):
        print(f'  op[{i}]: type={op.type}, imm={op.imm:#x}, imm_size={ins.imm_size}, disp_offset={ins.disp_offset}, imm_offset={ins.imm_offset}')

# Also test ICON blob tail
icon_hex = "41554989cd41544989d45589f5534889fb4883ec188b050593910583f801755ab8020000008705f5929105ffc80f85c20000004531c94531c031c9be0100000048b88000000080000000488d542408bf010000004889442408e8326af7ff4885c07404f0ff4008488905ba929105c705ac92910501000000eb7b83f8037576b80400000087059692910583f80375664c8b05a2929105488b158b92910531c04889442408b8ffffffff4885d2742b488b057b9291054d85c0741a4885c07415488d7c240831c9488d154200000031f641ffd0eb05b8ffffffff8b154592910583fa03741183f80119c083e0fe83c00489052f9291054883c4184c89e94c89e289ee4889df5b5d415c415de981a2910550488b3519929105488b3d0a929105e8fd62f8ff4889051692910531c0c705ee919105030000005ac3"
b2 = bytes.fromhex(icon_hex)
print("\n--- ICON blob at 0x8F6AE70 ---")
for ins in md.disasm(b2, 0x8F6AE70):
    if ins.mnemonic in ('jmp', 'call') or ins.mnemonic.startswith('j'):
        print(f'{ins.address:#x}: {ins.mnemonic} {ins.op_str} size={ins.size}')
        for i, op in enumerate(ins.operands):
            print(f'  op[{i}]: type={op.type}, imm={op.imm:#x}, imm_size={ins.imm_size}')
