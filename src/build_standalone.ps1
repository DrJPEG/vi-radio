$env:PS5_PAYLOAD_SDK = 'D:\OpenCode\cache\opencode\ps5-payload-sdk'
$env:PATH = 'C:\Users\Carson\.local\share\retcomm\toolchains\cmake-clang-v1\latest\bin;C:\Program Files\LLVM\bin;' + $env:PATH

$rootDir = 'D:\OpenCode\_Projects\GTA Radio\_Work\vi-radio'
$src = Join-Path $rootDir 'src\vipatch.c'
$obj = Join-Path $rootDir 'vi-radio.o'
$out = Join-Path $rootDir 'vi-radio.elf'

$srcDir = Join-Path $rootDir 'src'

# Ensure we run from the project root so relative paths like 'src/patches.h' work
Set-Location $rootDir
$src2 = Join-Path $srcDir 'sig_values.c'
$obj2 = 'D:\OpenCode\_Projects\GTA Radio\_Work\vi-radio\vi-radio-sigvalues.o'
$src3 = Join-Path $srcDir 'text_store.c'
$obj3 = 'D:\OpenCode\_Projects\GTA Radio\_Work\vi-radio\vi-radio-textstore.o'
$src4 = Join-Path $srcDir 'block_mapper.c'
$obj4 = 'D:\OpenCode\_Projects\GTA Radio\_Work\vi-radio\vi-radio-blockmapper.o'
$src5 = Join-Path $srcDir 'common.c'
$obj5 = 'D:\OpenCode\_Projects\GTA Radio\_Work\vi-radio\vi-radio-common.o'
$src6 = Join-Path $srcDir 'own_bootstrap.c'
$obj6 = 'D:\OpenCode\_Projects\GTA Radio\_Work\vi-radio\vi-radio-bootstrap.o'

$py = 'C:\Python312\python.exe'
if (-not (Test-Path $py)) { $py = 'python' }

# Generate bootstrap header
& $py (Join-Path $srcDir 'mk_bootstrap_h.py')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Regenerate textfix.h from ri_iconhook.h (icon hook blob + relocation table)
& $py (Join-Path $srcDir 'mk_textfix.py')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Verify icon hook blob (no UD2, correct tail jump, balanced arg reg save/restore, prologue replay)
& $py (Join-Path $srcDir 'verify_iconhook.py')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Rebuild the embedded signature table from the canonical .txt
& $py (Join-Path $srcDir 'sigs\mk_sig_h.py') `
      (Join-Path $srcDir 'sigs\PPSA38500-01.002.001.txt') `
      (Join-Path $srcDir 'sig_table.h')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Verify jump targets in patches.h (catches M3.2 stale site jumps)
& $py (Join-Path $srcDir 'verify_jumps.py')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Verify cave reservations (check_caves.py)
& $py (Join-Path $srcDir 'check_caves.py')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Whole-payload own-block reference check: vipatch.c arrays, generated headers
# (ri_cave.h / iconpick2.h / ri_iconhook.h / textfix.h), asm, radioinject *.ld,
# bootstrap and any literal old-block address (catches the RI_BLANK_JMP class).
& $py (Join-Path $srcDir 'verify_payload_refs.py')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Compile
clang -target x86_64-sie-ps5 `
  -isysroot $env:PS5_PAYLOAD_SDK `
  -isystem "$env:PS5_PAYLOAD_SDK\target\include" `
  -fno-stack-protector -fno-plt -femulated-tls `
  -fvisibility-nodllstorageclass=default -O2 `
  -c -o $obj $src

if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

clang -target x86_64-sie-ps5 `
  -isysroot $env:PS5_PAYLOAD_SDK `
  -isystem "$env:PS5_PAYLOAD_SDK\target\include" `
  -fno-stack-protector -fno-plt -femulated-tls `
  -fvisibility-nodllstorageclass=default -O2 `
  -c -o $obj2 $src2

if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

clang -target x86_64-sie-ps5 `
  -isysroot $env:PS5_PAYLOAD_SDK `
  -isystem "$env:PS5_PAYLOAD_SDK\target\include" `
  -fno-stack-protector -fno-plt -femulated-tls `
  -fvisibility-nodllstorageclass=default -O2 `
  -c -o $obj3 $src3

if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

clang -target x86_64-sie-ps5 `
  -isysroot $env:PS5_PAYLOAD_SDK `
  -isystem "$env:PS5_PAYLOAD_SDK\target\include" `
  -fno-stack-protector -fno-plt -femulated-tls `
  -fvisibility-nodllstorageclass=default -O2 `
  -c -o $obj4 $src4

if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

clang -target x86_64-sie-ps5 `
  -isysroot $env:PS5_PAYLOAD_SDK `
  -isystem "$env:PS5_PAYLOAD_SDK\target\include" `
  -fno-stack-protector -fno-plt -femulated-tls `
  -fvisibility-nodllstorageclass=default -O2 `
  -c -o $obj5 $src5

if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

clang -target x86_64-sie-ps5 `
  -isysroot $env:PS5_PAYLOAD_SDK `
  -isystem "$env:PS5_PAYLOAD_SDK\target\include" `
  -fno-stack-protector -fno-plt -femulated-tls `
  -fvisibility-nodllstorageclass=default -O2 `
  -c -o $obj6 $src6

if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Link
ld.lld.exe -m elf_x86_64_fbsd --sysroot="$env:PS5_PAYLOAD_SDK" `
  -pie --eh-frame-hdr --hash-style=sysv --build-id=uuid `
  --unresolved-symbols=report-all -z now -z start-stop-visibility=hidden `
  -z rodynamic -z common-page-size=0x4000 -z max-page-size=0x4000 `
  --default-script main.script -o $out `
  -L "$env:PS5_PAYLOAD_SDK\target\lib" `
  -l:crt1.o -l:crti.o -l:crtbegin.o $obj $obj2 $obj3 $obj4 $obj5 $obj6 `
  -lc -lkernel_web -lSceLibcInternal -lSceNet `
  -lc_stub_weak -lkernel_stub_weak -l:crtend.o -l:crtn.o

if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if (Get-Command file -ErrorAction SilentlyContinue) { file $out }

# Build-integrity guard: generated headers must match the source hook blob and
# vi-radio.elf must embed the current icon hook (not a stale textfix.h blob).
& $py (Join-Path $srcDir 'verify_generated.py') $out
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
