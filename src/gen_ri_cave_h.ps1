# Generate per-version ri_cave.h and sig_table.h headers for both game versions.
# Usage (from repo root): powershell.exe -NoProfile -ExecutionPolicy Bypass -File src\gen_ri_cave_h.ps1
# Mirrors the ri cave + sig table steps of build_standalone.ps1 (lines 3, 83-111),
# but writes outputs to src\game\<ver>\ instead of the tracked src\ headers,
# and keeps intermediate files in a temp dir outside the repo.
$ErrorActionPreference = 'Stop'

$env:PS5_PAYLOAD_SDK = 'D:\OpenCode\cache\opencode\ps5-payload-sdk'
$env:PATH = 'C:\Users\Carson\.local\share\retcomm\toolchains\cmake-clang-v1\latest\bin;C:\Program Files\LLVM\bin;' + $env:PATH

$rootDir = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$srcDir = Join-Path $rootDir 'src'

$gamever = [ordered]@{
  '01.002.001' = @{ AUDG='0xE7BB860'; OUTG='0xDD42B98'; GENF='0x6049F0' }
  '01.003.001' = @{ AUDG='0xE6D7F80'; OUTG='0xDC5F198'; GENF='0x5CC5E0' }
}

$py = 'C:\Python312\python.exe'
if (-not (Test-Path $py)) { $py = 'python' }

$riSrc  = Join-Path $srcDir 'radioinject\ri.c'
$riLd   = Join-Path $srcDir 'radioinject\link.ld'
$riGen  = Join-Path $srcDir 'radioinject\gen_ri_cave.py'
$sigGen = Join-Path $srcDir 'sigs\mk_sig_h.py'

$summary = @()

foreach ($v in $gamever.Keys) {
    $cfg = $gamever[$v]
    $outDir = Join-Path $srcDir ("game\" + $v)
    if (-not (Test-Path $outDir)) { New-Item -ItemType Directory -Path $outDir | Out-Null }

    $tmp = Join-Path $env:TEMP ("opencode\ri_cave_" + $v)
    if (Test-Path $tmp) { Remove-Item -Recurse -Force $tmp }
    New-Item -ItemType Directory -Path $tmp | Out-Null

    $riObj  = Join-Path $tmp 'ri.o'
    $riElf  = Join-Path $tmp 'ri.elf'
    $riBin  = Join-Path $tmp 'ri.bin'
    $riHdr  = Join-Path $outDir 'ri_cave.h'
    $sigHdr = Join-Path $outDir 'sig_table.h'

    Push-Location $rootDir
    try {
        clang --target=x86_64-unknown-linux-gnu -Os -ffreestanding -fpie -fvisibility=hidden -mno-red-zone -fno-asynchronous-unwind-tables -fno-stack-protector -fno-builtin -fno-math-errno -fno-jump-tables -fno-tree-vectorize -mno-avx -fcf-protection=none -c $riSrc -o $riObj
        if ($LASTEXITCODE -ne 0) { Write-Error "[$v] clang failed (exit $LASTEXITCODE)"; exit $LASTEXITCODE }

        ld.lld -T $riLd --defsym "AUDG=$($cfg.AUDG)" --defsym "OUTG=$($cfg.OUTG)" --defsym "GENF=$($cfg.GENF)" -o $riElf $riObj
        if ($LASTEXITCODE -ne 0) { Write-Error "[$v] ld.lld failed (exit $LASTEXITCODE)"; exit $LASTEXITCODE }

        llvm-objcopy -O binary -j .text $riElf $riBin
        if ($LASTEXITCODE -ne 0) { Write-Error "[$v] llvm-objcopy failed (exit $LASTEXITCODE)"; exit $LASTEXITCODE }

        & $py $riGen $riBin $riHdr
        if ($LASTEXITCODE -ne 0) { Write-Error "[$v] gen_ri_cave.py failed (exit $LASTEXITCODE)"; exit $LASTEXITCODE }

        & $py $sigGen (Join-Path $srcDir ("sigs\PPSA38500-" + $v + ".txt")) $sigHdr
        if ($LASTEXITCODE -ne 0) { Write-Error "[$v] mk_sig_h.py failed (exit $LASTEXITCODE)"; exit $LASTEXITCODE }
    }
    finally {
        Pop-Location
    }

    $caveLen = ([System.IO.File]::ReadAllBytes($riBin)).Length
    $summary += [pscustomobject]@{
        Version   = $v
        CaveBytes = $caveLen
        RiCaveH   = $riHdr
        SigTableH = $sigHdr
    }
}

Write-Host ''
Write-Host 'Generated headers:'
foreach ($s in $summary) {
    Write-Host ("  {0}: RI_CAVE_LEN={1} B" -f $s.Version, $s.CaveBytes)
    Write-Host ("    {0}" -f $s.RiCaveH)
    Write-Host ("    {0}" -f $s.SigTableH)
}
exit 0
