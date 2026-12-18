target = 0x1F6B345
source = 0xE888705  # jmp opcode address
rel32 = (target - (source + 5)) & 0xFFFFFFFF
print(f'rel32 = {rel32:#x} = {rel32}')
print(f'bytes = {rel32.to_bytes(4, "little").hex()}')

# Verify
check = (source + 5 + rel32) & 0xFFFFFFFFFFFFFFFF
print(f'verify target = {check:#x}')

# Also compute for the thunk base + 10
thunk_end = 0xE888700 + 10  # 0xE88870A
rel32_v2 = (target - thunk_end) & 0xFFFFFFFF
print(f'rel32 from thunk_end = {rel32_v2:#x}')
print(f'bytes = {rel32_v2.to_bytes(4, "little").hex()}')
check2 = (thunk_end + rel32_v2) & 0xFFFFFFFFFFFFFFFF
print(f'verify target = {check2:#x}')
