param([string]$GameVersion = '01.002.001')
$env:PS5_PAYLOAD_SDK = 'D:\OpenCode\cache\opencode\ps5-payload-sdk'
$env:PATH = 'C:\Users\Carson\.local\share\retcomm\toolchains\cmake-clang-v1\latest\bin;C:\Program Files\LLVM\bin;' + $env:PATH

$rootDir = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path   # repo root; works from any checkout/worktree
$gamever = @{
  '01.002.001' = @{ AUDG='0xE7BB860'; OUTG='0xDD42B98'; GENF='0x6049F0' }
  '01.003.001' = @{ AUDG='0xE6D7F80'; OUTG='0xDC5F198'; GENF='0x5CC5E0' }
}
if (-not $gamever.ContainsKey($GameVersion)) {
    Write-Error "Unknown GameVersion '$GameVersion' (known: $($gamever.Keys -join ', '))"
    exit 1
}
$gameverDir = Join-Path $rootDir ("src\game\" + $GameVersion)
$src = Join-Path $rootDir 'src\viradio.c'
$obj = Join-Path $rootDir 'vi-radio.o'

# Read VI_RADIO_VERSION from version.h
$versionH = Join-Path $rootDir 'src\version.h'
$versionContent = Get-Content $versionH -Raw
if ($versionContent -match '#define\s+VI_RADIO_VERSION\s+"([^"]+)"') {
    $viRadioVersion = $matches[1]
} else {
    Write-Error "Failed to parse VI_RADIO_VERSION from $versionH"
    exit 1
}
if ($GameVersion -eq '01.002.001') {
    $out = Join-Path $rootDir "vi-radio-v$viRadioVersion.elf"
} else {
    $out = Join-Path $rootDir "vi-radio-v$viRadioVersion-$GameVersion.elf"
}

$srcDir = Join-Path $rootDir 'src'

# Ensure we run from the project root so relative paths like 'src/patches.h' work
Set-Location $rootDir
$src2 = Join-Path $srcDir 'sig_values.c'
$obj2 = Join-Path $rootDir 'vi-radio-sigvalues.o'
$src3 = Join-Path $srcDir 'text_store.c'
$obj3 = Join-Path $rootDir 'vi-radio-textstore.o'
$src4 = Join-Path $srcDir 'block_mapper.c'
$obj4 = Join-Path $rootDir 'vi-radio-blockmapper.o'
$src5 = Join-Path $srcDir 'common.c'
$obj5 = Join-Path $rootDir 'vi-radio-common.o'
$src6 = Join-Path $srcDir 'own_bootstrap.c'
$obj6 = Join-Path $rootDir 'vi-radio-bootstrap.o'
$src7 = Join-Path $srcDir 'version_id.c'
$obj7 = Join-Path $rootDir 'vi-radio-versionid.o'

$py = 'C:\Python312\python.exe'
if (-not (Test-Path $py)) { $py = 'python' }

# Generate bootstrap header
& $py (Join-Path $srcDir 'mk_bootstrap_h.py')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Build cover worker cave (P3-B step 5.2a) - generates cover_worker_cave.h
$cwSrc = Join-Path $srcDir 'radioinject\cover_worker.c'
$cwObj = Join-Path $rootDir 'cover_worker.o'
$cwElf = Join-Path $rootDir 'cover_worker.elf'
$cwBin = Join-Path $rootDir 'cover_worker.bin'
$cwLd = Join-Path $srcDir 'radioinject\cover_worker.ld'
$cwHdr = Join-Path $srcDir 'cover_worker_cave.h'

clang --target=x86_64-unknown-linux-gnu -Os -ffreestanding -fpie -fvisibility=hidden -mno-red-zone -fno-asynchronous-unwind-tables -fno-stack-protector -fno-builtin -fno-math-errno -fno-jump-tables -fno-tree-vectorize -mno-avx -fcf-protection=none -c $cwSrc -o $cwObj
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

ld.lld -T $cwLd -o $cwElf $cwObj
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

llvm-objcopy -O binary -j .text $cwElf $cwBin
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$cwBytes = [System.IO.File]::ReadAllBytes($cwBin)
$cwHex = ($cwBytes | ForEach-Object { '{0:x2}' -f $_ }) -join ''
$cwLen = $cwBytes.Length
"/* cover worker cave (radioinject/cover_worker.c): $cwLen B at RVA 0xE880038 (own memory block, code after 40B control block at 0xE880010) */`n#define CW_CAVE_LEN $cwLen`nstatic const char CW_CAVE_HEX[] = `"$cwHex`";`n" | Out-File -Encoding ascii $cwHdr
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Write-Host "Cover worker cave: $cwLen bytes (code at 0xE880038)"

# Build inject cave (radioinject/ri.c) - generates ri_cave.h
# Uses the same clang/ld.lld/llvm-objcopy toolchain as the cover worker step.
$riSrc = Join-Path $srcDir 'radioinject\ri.c'
$riObj = Join-Path $rootDir 'ri.o'
$riElf = Join-Path $rootDir 'ri.elf'
$riBin = Join-Path $rootDir 'ri.bin'
$riLd = Join-Path $srcDir 'radioinject\link.ld'
$riHdr = Join-Path $srcDir 'ri_cave.h'
$riGen = Join-Path $srcDir 'radioinject\gen_ri_cave.py'

clang --target=x86_64-unknown-linux-gnu -Os -ffreestanding -fpie -fvisibility=hidden -mno-red-zone -fno-asynchronous-unwind-tables -fno-stack-protector -fno-builtin -fno-math-errno -fno-jump-tables -fno-tree-vectorize -mno-avx -fcf-protection=none -c $riSrc -o $riObj
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

ld.lld -T $riLd --defsym "AUDG=$($gamever[$GameVersion].AUDG)" --defsym "OUTG=$($gamever[$GameVersion].OUTG)" --defsym "GENF=$($gamever[$GameVersion].GENF)" -o $riElf $riObj
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

llvm-objcopy -O binary -j .text $riElf $riBin
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& $py $riGen $riBin $riHdr
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$riBytes = [System.IO.File]::ReadAllBytes($riBin)
$riLen = $riBytes.Length
Write-Host "Inject cave: $riLen bytes (at RVA 0xE882800)"

# Rebuild the embedded signature table from the canonical .txt
& $py (Join-Path $srcDir 'sigs\mk_sig_h.py') `
      (Join-Path $srcDir ("sigs\PPSA38500-" + $GameVersion + ".txt")) `
      (Join-Path $srcDir 'sig_table.h')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Generate the version's RI_STAY cave header (ri_stay_code.h) before compiling viradio.c
& $py (Join-Path $srcDir 'asm\gen_ri_stay.py') $GameVersion
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Generate per-version gCRG patch bytes + iconpick v2 cave from bindings.h
# (writes src/game/<ver>/crg_bytes.h and src/game/<ver>/iconpick2.h; nasm-free)
& $py (Join-Path $srcDir 'gen_crg_bytes.py') $GameVersion
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Regenerate the embedded player ELF header from the freshly built player
$plElf = Join-Path $srcDir 'radio\vi-radio-pl.elf'
if (-not (Test-Path $plElf)) {
    Write-Error "Player ELF not found: $plElf - run src\radio\player\build_player.ps1 first"
    exit 1
}
& $py (Join-Path $srcDir 'gen_vi_radio_elf_h.py') `
      $plElf `
      'vi_radio_elf' `
      (Join-Path $srcDir 'vi_radio_elf.h')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$plHdrSize = (Get-Item (Join-Path $srcDir 'vi_radio_elf.h')).Length
Write-Host "Player ELF header: vi_radio_elf.h ($plHdrSize bytes)"

# Verify jump targets in patches.h (catches M3.2 stale site jumps)
& $py (Join-Path $srcDir 'verify_jumps.py') --game-version $GameVersion
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Verify cave reservations (check_caves.py)
& $py (Join-Path $srcDir 'check_caves.py')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Whole-payload own-block reference check: viradio.c arrays, generated headers
# (ri_cave.h / iconpick2.h / cover_worker_cave.h), asm, radioinject *.ld,
# bootstrap and any literal old-block address (catches the RI_BLANK_JMP class).
& $py (Join-Path $srcDir 'verify_payload_refs.py') --game-version $GameVersion
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Compile
clang -target x86_64-sie-ps5 `
  -isysroot $env:PS5_PAYLOAD_SDK `
  -isystem "$env:PS5_PAYLOAD_SDK\target\include" `
  -fno-stack-protector -fno-plt -femulated-tls `
  -fvisibility-nodllstorageclass=default -O2 `
  -I src `
  -I $gameverDir `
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
  -I $gameverDir `
  -c -o $obj3 $src3

if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

clang -target x86_64-sie-ps5 `
  -isysroot $env:PS5_PAYLOAD_SDK `
  -isystem "$env:PS5_PAYLOAD_SDK\target\include" `
  -fno-stack-protector -fno-plt -femulated-tls `
  -fvisibility-nodllstorageclass=default -O2 `
  -I $gameverDir `
  -I src `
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

clang -target x86_64-sie-ps5 `
  -isysroot $env:PS5_PAYLOAD_SDK `
  -isystem "$env:PS5_PAYLOAD_SDK\target\include" `
  -fno-stack-protector -fno-plt -femulated-tls `
  -fvisibility-nodllstorageclass=default -O2 `
  -c -o $obj7 $src7

if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Link
ld.lld.exe -m elf_x86_64_fbsd --sysroot="$env:PS5_PAYLOAD_SDK" `
  -pie --eh-frame-hdr --hash-style=sysv --build-id=uuid `
  --unresolved-symbols=report-all -z now -z start-stop-visibility=hidden `
  -z rodynamic -z common-page-size=0x4000 -z max-page-size=0x4000 `
  --default-script main.script -o $out `
  -L "$env:PS5_PAYLOAD_SDK\target\lib" `
  -l:crt1.o -l:crti.o -l:crtbegin.o $obj $obj2 $obj3 $obj4 $obj5 $obj6 $obj7 `
  -lc -lkernel_web -lSceLibcInternal -lSceNet `
  -lc_stub_weak -lkernel_stub_weak -l:crtend.o -l:crtn.o

if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if (Get-Command file -ErrorAction SilentlyContinue) { file $out }

# Build-integrity guard: generated headers must match the source hook blob and
# the payload must embed the current icon hook (not a stale textfix.h blob).
& $py (Join-Path $srcDir 'verify_generated.py') $out
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Freshness guard: generated cave headers must not be older than their sources
& $py (Join-Path $srcDir 'verify_ri_cave.py')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "Payload: $(Split-Path $out -Leaf)"
