$env:PS5_PAYLOAD_SDK = 'D:/OpenCode/cache/opencode/ps5-payload-sdk'
$env:PATH = 'C:/Users/Carson/.local/share/retcomm/toolchains/cmake-clang-v1/latest/bin;C:/Program Files/LLVM/bin;' + $env:PATH

$root = (Resolve-Path (Join-Path $PSScriptRoot '../../..')).Path   # repo root; works from any checkout/worktree
$src = Join-Path $root 'src'
$player = Join-Path $src 'radio/player'
$svc = Join-Path $src 'radio/svc'
$out = Join-Path $root 'src/radio/vi-radio-pl.elf'
$objVi = Join-Path $player 'vi_radio.o'
$objDec = Join-Path $player 'decoders.o'
$objInj = Join-Path $svc 'vr_inject.o'
$objStub = Join-Path $svc 'onion_stub.o'
$vrSvcElf = '-DVR_SVC_ELF=\"vi_radio_svc.elf\"'

# Compile
clang -target x86_64-sie-ps5 `
  -isysroot $env:PS5_PAYLOAD_SDK `
  -isystem "$env:PS5_PAYLOAD_SDK\target\include" `
  -fno-stack-protector -fno-plt -femulated-tls `
  -fvisibility-nodllstorageclass=default -O2 `
  -I"$src\radio" `
  -c -o $objVi "$player\vi_radio.c"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

clang -target x86_64-sie-ps5 `
  -isysroot $env:PS5_PAYLOAD_SDK `
  -isystem "$env:PS5_PAYLOAD_SDK\target\include" `
  -fno-stack-protector -fno-plt -femulated-tls `
  -fvisibility-nodllstorageclass=default -O2 `
  -c -o $objDec "$player\decoders.c"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Push-Location $svc
clang -target x86_64-sie-ps5 `
  -isysroot $env:PS5_PAYLOAD_SDK `
  -isystem "$env:PS5_PAYLOAD_SDK\target\include" `
  -fno-stack-protector -fno-plt -femulated-tls `
  -fvisibility-nodllstorageclass=default -O2 `
  -I"$src\radio" `
  $vrSvcElf `
  -c -o $objInj 'vr_inject.c'
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Pop-Location

clang -target x86_64-sie-ps5 `
  -isysroot $env:PS5_PAYLOAD_SDK `
  -isystem "$env:PS5_PAYLOAD_SDK\target\include" `
  -fno-stack-protector -fno-plt -femulated-tls `
  -fvisibility-nodllstorageclass=default -O2 `
  -I"$src\radio" `
  -c -o $objStub "$svc\onion_stub.c"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Link
ld.lld.exe -m elf_x86_64_fbsd --sysroot="$env:PS5_PAYLOAD_SDK" `
  -pie --eh-frame-hdr --hash-style=sysv --build-id=uuid `
  -z now -z start-stop-visibility=hidden `
  -z rodynamic -z common-page-size=0x4000 -z max-page-size=0x4000 `
  --default-script "$env:PS5_PAYLOAD_SDK\target\lib\main.script" -o $out `
  -L "$env:PS5_PAYLOAD_SDK\target\lib" `
  -l:crt1.o -l:crti.o -l:crtbegin.o $objVi $objDec $objInj $objStub `
  -lc -lkernel_web -lSceLibcInternal -lSceNet `
  -lc_stub_weak -lkernel_stub_weak -l:crtend.o -l:crtn.o

if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if (Get-Command file -ErrorAction SilentlyContinue) { file $out }
