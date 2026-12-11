#!/bin/bash
# BUILD MACHINE NOTE: gcc/cc1 is unusable on this box (STATUS_ENTRYPOINT_NOT_FOUND), so the cave is
# built with clang --target=x86_64-unknown-linux-gnu + ld.lld + llvm-objcopy (toolchain on PATH:
# C:\Users\Carson\.local\share\retcomm\toolchains\cmake-clang-v1\latest\bin). Same source as upstream,
# different codegen: our cave is 937 B vs upstream's 918 B (both fit the 1024 B slot) -- do not chase 918.
# Exact commands used:
#   clang --target=x86_64-unknown-linux-gnu -Os -ffreestanding -fpie -fvisibility=hidden -mno-red-zone -fno-asynchronous-unwind-tables -fno-stack-protector -fno-builtin -fno-math-errno -fno-jump-tables -fno-tree-vectorize -mno-avx -fcf-protection=none -c ri.c -o ri.o
#   ld.lld -T link.ld -o ri.elf ri.o
#   llvm-objcopy -O binary -j .text ri.elf ri.bin
# ri.c -> ri.bin (radio inject code that runs in the game, own memory block 0xE802800; station bitmap 0xE802C00) -> ../ri_cave.h
set -e
cd "$(dirname "$0")"
gcc -Os -ffreestanding -fpie -fvisibility=hidden -mno-red-zone -fno-asynchronous-unwind-tables -fno-stack-protector -fno-builtin -fno-math-errno -fno-jump-tables -fno-tree-vectorize -mno-avx -fcf-protection=none -c ri.c -o ri.o
ld -T link.ld -o ri.elf ri.o
objcopy -O binary -j .text ri.elf ri.bin
python3 -c "b=open('ri.bin','rb').read(); open('../ri_cave.h','w').write('/* radio inject cave v2 (radioinject/ri.c, build.sh): %d B at RVA 0xE802800 (own memory block); station bitmap 0xE802C00 */\n#define RI_CAVE_LEN %d\nstatic const char RI_CAVE_HEX[] = \"%s\";\n' % (len(b), len(b), b.hex()))"
