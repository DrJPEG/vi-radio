#!/bin/bash
# Build the cover worker cave (ri.c style)
# clang --target=x86_64-unknown-linux-gnu -Os -ffreestanding -fpie -fvisibility=hidden -mno-red-zone -fno-asynchronous-unwind-tables -fno-stack-protector -fno-builtin -fno-math-errno -fno-jump-tables -fno-tree-vectorize -mno-avx -fcf-protection=none -c cover_worker.c -o cover_worker.o
# ld.lld -T cover_worker.ld -o cover_worker.elf cover_worker.o
# llvm-objcopy -O binary -j .text cover_worker.elf cover_worker.bin
# cover_worker.c -> cover_worker.bin -> ../cover_worker_cave.h

set -e
cd "$(dirname "$0")"
clang --target=x86_64-unknown-linux-gnu -Os -ffreestanding -fpie -fvisibility=hidden -mno-red-zone -fno-asynchronous-unwind-tables -fno-stack-protector -fno-builtin -fno-math-errno -fno-jump-tables -fno-tree-vectorize -mno-avx -fcf-protection=none -c cover_worker.c -o cover_worker.o
ld.lld -T cover_worker.ld -o cover_worker.elf cover_worker.o
llvm-objcopy -O binary -j .text cover_worker.elf cover_worker.bin
python3 -c "b=open('cover_worker.bin','rb').read(); open('../cover_worker_cave.h','w').write('/* cover worker cave (radioinject/cover_worker.c): %d B at RVA 0xE880010 (own memory block) */\n#define CW_CAVE_LEN %d\nstatic const char CW_CAVE_HEX[] = \"%s\";\n' % (len(b), len(b), b.hex()))"
echo "Cover worker cave: $(wc -c < cover_worker.bin) bytes (code at 0xE880038)"
