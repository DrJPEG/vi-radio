$env:PS5_PAYLOAD_SDK = 'D:\OpenCode\cache\opencode\ps5-payload-sdk'
$env:PATH = 'C:\Users\Carson\.local\share\retcomm\toolchains\cmake-clang-v1\latest\bin;C:\Program Files\LLVM\bin;' + $env:PATH

$rootDir = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path   # repo root; works from any checkout/worktree
$src = Join-Path $rootDir 'src\viradio.c'
$obj = Join-Path $rootDir 'vi-radio.o'

# Read VI_RADIO_VERSION from version.h.
# Single payload for both game versions: vi-radio-v<ver>.elf (01.002.001 + 01.003.001 tables in one ELF).
$versionH = Join-Path $rootDir 'src\version.h'
$versionContent = Get-Content $versionH -Raw
if ($versionContent -match '#define\s+VI_RADIO_VERSION\s+"([^"]+)"') {
    $viRadioVersion = $matches[1]
} else {
    Write-Error "Failed to parse VI_RADIO_VERSION from $versionH"
    exit 1
}
$out = Join-Path $rootDir "vi-radio-v$viRadioVersion.elf"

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
$src8 = Join-Path $srcDir 'ver_tables.c'
$obj8 = Join-Path $rootDir 'vi-radio-vertables.o'

$py = 'C:\Python312\python.exe'
if (-not (Test-Path $py)) { $py = 'python' }
# Child PowerShell host for the isolated generator phase (gen_ri_cave_h.ps1 sets its own SDK/PATH env).
$psExe = (Get-Process -Id $PID).Path
if (-not $psExe) { $psExe = 'powershell.exe' }

# Generate bootstrap header (own_bootstrap.h / own_bootstrap.c)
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

# Per-version RI cave + signature table for both game versions.
# gen_ri_cave_h.ps1 builds radioinject/ri.c per version (AUDG/OUTG/GENF defsyms)
# and writes src/game/<ver>/ri_cave.h + src/game/<ver>/sig_table.h.
# Runs as a child PowerShell process so its SDK/PATH env stays isolated from this phase.
& $psExe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $srcDir 'gen_ri_cave_h.ps1')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Per-version gCRG patch bytes + iconpick2 cave (src/game/<ver>/crg_bytes.h, iconpick2.h)
# and the RI_STAY cave code (src/game/<ver>/ri_stay_code.h), one pass per game version.
foreach ($v in @('01.002.001', '01.003.001')) {
    & $py (Join-Path $srcDir 'gen_crg_bytes.py') $v
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $py (Join-Path $srcDir 'asm\gen_ri_stay.py') $v
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

# Combined per-version binding table (src/bindings_common.h, src/ver_table.h, src/ver_tables.c)
# from src/game/<ver>/. Self-checks; must run after the per-version generators above.
& $py (Join-Path $srcDir 'gen_ver_tables.py')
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

# I.2c-4: run the 6 verifiers against the single dual-version payload ELF.
# Version-parameterised verifiers loop both game versions (single ELF contains both tables).
# Cave/jump/ref verifiers need only the generated tables (ready now); verify_generated
# needs the linked ELF and runs after the link below.
foreach ($v in @('01.002.001', '01.003.001')) {
    & $py (Join-Path $srcDir 'verify_jumps.py') --game-version $v
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $py (Join-Path $srcDir 'verify_payload_refs.py') --game-version $v
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}
& $py (Join-Path $srcDir 'check_caves.py')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $py (Join-Path $srcDir 'verify_ri_cave.py')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $py (Join-Path $srcDir 'verify_player_clock.py')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# ---- Host test: firmware gate (identify.h) + vid_identify route checks ----
$testSrc = Join-Path $srcDir 'vi_identify_test.c'
$testExe = Join-Path $rootDir 'vi_identify_test.exe'
clang -std=c11 -Wall -Wextra -O2 -o $testExe $testSrc $src7
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $testExe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Compile: 8 TUs, PS5 clang flags, -I src only (per-version data lives in src/game/<ver>/,
# pulled in through src/ver_table.h by the payload TUs).
function Compile-TU {
    param([string]$Src, [string]$Obj)

    clang -target x86_64-sie-ps5 `
      -isysroot $env:PS5_PAYLOAD_SDK `
      -isystem "$env:PS5_PAYLOAD_SDK\target\include" `
      -fno-stack-protector -fno-plt -femulated-tls `
      -fvisibility-nodllstorageclass=default -O2 `
      -I src `
      -c -o $Obj $Src
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

Compile-TU $src $obj
Compile-TU $src2 $obj2
Compile-TU $src3 $obj3
Compile-TU $src4 $obj4
Compile-TU $src5 $obj5
Compile-TU $src6 $obj6
Compile-TU $src7 $obj7
Compile-TU $src8 $obj8

# Link
ld.lld.exe -m elf_x86_64_fbsd --sysroot="$env:PS5_PAYLOAD_SDK" `
  -pie --eh-frame-hdr --hash-style=sysv --build-id=uuid `
  --unresolved-symbols=report-all -z now -z start-stop-visibility=hidden `
  -z rodynamic -z common-page-size=0x4000 -z max-page-size=0x4000 `
  --default-script main.script -o $out `
  -L "$env:PS5_PAYLOAD_SDK\target\lib" `
  -l:crt1.o -l:crti.o -l:crtbegin.o $obj $obj2 $obj3 $obj4 $obj5 $obj6 $obj7 $obj8 `
  -lc -lkernel_web -lSceLibcInternal -lSceNet `
  -lc_stub_weak -lkernel_stub_weak -l:crtend.o -l:crtn.o

if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if (Get-Command file -ErrorAction SilentlyContinue) { file $out }

# verify_generated.py needs the linked ELF (single ELF contains both game versions).
& $py (Join-Path $srcDir 'verify_generated.py') $out
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "Payload: $(Split-Path $out -Leaf)"
