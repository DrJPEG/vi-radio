#!/bin/bash
# icon.c + icon_tail.S -> icon.bin at 0x8F6AE70 (one-shot image + texture helper thread, RADIO-INJECT.md sec. 7)
# Generates ../ri_iconhook.h for mk_textfix.py
set -e
cd "$(dirname "$0")"
# Use clang targeting PS5 (x86_64-sie-ps5) like the main payload build
CLANG="clang"
$CLANG -target x86_64-sie-ps5 -Os -ffreestanding -fpie -fvisibility=hidden -mno-red-zone -fno-asynchronous-unwind-tables -fno-stack-protector \
    -fno-builtin -fno-math-errno -fno-jump-tables -fno-tree-vectorize -mno-avx -fcf-protection=none -c icon.c -o icon.o
$CLANG -target x86_64-sie-ps5 -Os -ffreestanding -fpie -fvisibility=hidden -mno-red-zone -fno-asynchronous-unwind-tables -fno-stack-protector \
    -fno-builtin -fno-math-errno -fno-jump-tables -fno-tree-vectorize -mno-avx -fcf-protection=none -c icon_tail.S -o icon_tail.o
ld.lld -T icon.ld -o icon.elf icon.o icon_tail.o
llvm-objcopy -O binary -j .text icon.elf icon.bin
python3 -c "
b=open('icon.bin','rb').read()
open('../ri_iconhook.h','w').write(
    '/* icon hook (runs/radioinject/icon.c, build_icon.sh): %d B at RVA 0x8F6AE70 (hook + texture helper thread) */\n'
    '#define RI_ICONHOOK_LEN %d\n'
    'static const char RI_ICONHOOK_HEX[] = \"%s\";\n' % (len(b), len(b), b.hex())
)
"
ls -l icon.bin
