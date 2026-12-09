$env:PS5_PAYLOAD_SDK = 'C:\Users\Carson\AppData\Local\Temp\opencode\ps5-payload-sdk'
$env:PATH = 'C:\Users\Carson\.local\share\retcomm\toolchains\cmake-clang-v1\latest\bin;C:\Program Files\LLVM\bin;' + $env:PATH

$src = 'D:\OpenCode\_Projects\GTA Radio\_Work\vi-radio\src\vipatch.c'
$obj = 'D:\OpenCode\_Projects\GTA Radio\_Work\vi-radio\vi-radio.o'
$out = 'D:\OpenCode\_Projects\GTA Radio\_Work\vi-radio\vi-radio.elf'

# Compile
clang -target x86_64-sie-ps5 `
  -isysroot $env:PS5_PAYLOAD_SDK `
  -isystem "$env:PS5_PAYLOAD_SDK\target\include" `
  -fno-stack-protector -fno-plt -femulated-tls `
  -fvisibility-nodllstorageclass=default -O2 `
  -c -o $obj $src

if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Link
ld.lld.exe -m elf_x86_64_fbsd --sysroot="$env:PS5_PAYLOAD_SDK" `
  -pie --eh-frame-hdr --hash-style=sysv --build-id=uuid `
  --unresolved-symbols=report-all -z now -z start-stop-visibility=hidden `
  -z rodynamic -z common-page-size=0x4000 -z max-page-size=0x4000 `
  --default-script main.script -o $out `
  -L "$env:PS5_PAYLOAD_SDK\target\lib" `
  -l:crt1.o -l:crti.o -l:crtbegin.o $obj `
  -lc -lkernel_web -lSceLibcInternal -lSceNet `
  -lc_stub_weak -lkernel_stub_weak -l:crtend.o -l:crtn.o

if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

file $out