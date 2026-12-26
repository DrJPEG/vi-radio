# build_all.ps1 - single entry point for the whole build.
#
#   1. player ELF        : src\radio\player\build_player.ps1  -> src\radio\vi-radio-pl.elf
#   2. outer payload     : src\build_standalone.ps1           -> vi-radio-v<ver>.elf
#                          (regenerates src\vi_radio_elf.h from the player ELF
#                           and runs the generated-header verifiers)
#   3. artifact hashes   : SHA256 + size of the built artifacts
#
# Usage (from anywhere; paths resolve from $PSScriptRoot, no hardcoded drives):
#   powershell -NoProfile -ExecutionPolicy Bypass -File build_all.ps1
#   powershell -NoProfile -ExecutionPolicy Bypass -File build_all.ps1 -GameVersion 01.003.001
#
# Each phase runs as its own PowerShell process so a child script's `exit`
# cannot kill this runner and cwd/env state stays isolated per phase.

param([string]$GameVersion = '01.002.001')

$ErrorActionPreference = 'Stop'

$root = $PSScriptRoot
if (-not $root) { $root = (Get-Location).Path }

$playerScript   = Join-Path $root 'src\radio\player\build_player.ps1'
$standaloneScript = Join-Path $root 'src\build_standalone.ps1'
$playerElf      = Join-Path $root 'src\radio\vi-radio-pl.elf'
$radioElfHeader = Join-Path $root 'src\vi_radio_elf.h'

# Use the same PowerShell host that is running this script (pwsh or powershell).
$psExe = (Get-Process -Id $PID).Path
if (-not $psExe) { $psExe = 'powershell.exe' }

function Write-Section {
    param([string]$Title)
    Write-Host ''
    Write-Host ('=' * 72)
    Write-Host ('  ' + $Title)
    Write-Host ('=' * 72)
}

# Run one build phase in a child PowerShell process; abort with its exit code
# on failure. Working directory is forced to the project root.
function Invoke-Phase {
    param([string]$Name, [string]$Script, [string[]]$ExtraArgs = @())

    Write-Section $Name
    if (-not (Test-Path $Script)) {
        Write-Host "[FAIL] Script not found: $Script"
        exit 1
    }

    Push-Location $root
    try {
        & $psExe -NoProfile -ExecutionPolicy Bypass -File $Script @ExtraArgs
        $code = $LASTEXITCODE
    }
    finally {
        Pop-Location
    }

    if ($code -ne 0) {
        Write-Host ''
        Write-Host "[FAIL] $Name failed with exit code $code"
        exit $code
    }
    Write-Host ''
    Write-Host "[OK] $Name"
}

function Show-Hash {
    param([string]$Label, [string]$Path)

    if (-not (Test-Path $Path)) {
        Write-Host "  [MISSING] $Label"
        Write-Host "            $Path"
        return $false
    }
    $item = Get-Item $Path
    $hash = (Get-FileHash -Algorithm SHA256 -Path $Path).Hash
    Write-Host "  $Label"
    Write-Host "    path   : $($item.FullName)"
    Write-Host "    size   : $($item.Length) bytes"
    Write-Host "    sha256 : $hash"
    return $true
}

# ---- Step 1: player ELF -----------------------------------------------------
Invoke-Phase 'Step 1/3: build player ELF (src\radio\vi-radio-pl.elf)' $playerScript

# ---- Step 2: outer payload (regenerates vi_radio_elf.h + verifiers) ---------
Invoke-Phase 'Step 2/3: build outer payload (regenerates vi_radio_elf.h)' $standaloneScript -ExtraArgs @('-GameVersion', $GameVersion)

# ---- Step 3: artifact hashes ------------------------------------------------
Write-Section 'Step 3/3: artifact hashes (SHA256)'

# Outer payload built by step 2 for the selected game version (vi-radio-v<ver>.elf
# for 01.002.001, vi-radio-v<ver>-<GameVersion>.elf for other versions).
$viRadioVersion = $null
$versionH = Join-Path $root 'src\version.h'
if (Test-Path $versionH) {
    $vc = Get-Content $versionH -Raw
    if ($vc -match '#define\s+VI_RADIO_VERSION\s+"([^"]+)"') { $viRadioVersion = $matches[1] }
}
$outerElfPath = $null
if ($viRadioVersion) {
    if ($GameVersion -eq '01.002.001') {
        $outerName = "vi-radio-v$viRadioVersion.elf"
    } else {
        $outerName = "vi-radio-v$viRadioVersion-$GameVersion.elf"
    }
    $outerCand = Join-Path $root $outerName
    if (Test-Path $outerCand) { $outerElfPath = $outerCand }
}
if (-not $outerElfPath) {
    $outerElf = Get-ChildItem -Path $root -Filter 'vi-radio-v*.elf' -File |
        Sort-Object LastWriteTime -Descending |
        Select-Object -First 1
    if ($outerElf) { $outerElfPath = $outerElf.FullName }
}

$ok = $true
$ok = (Show-Hash 'player ELF (embedded into the outer payload)' $playerElf) -and $ok
$ok = (Show-Hash 'generated header (src\vi_radio_elf.h)' $radioElfHeader) -and $ok
if ($outerElfPath) {
    $ok = (Show-Hash 'outer payload (vi-radio-v*.elf)' $outerElfPath) -and $ok
} else {
    Write-Host '  [MISSING] outer payload: no vi-radio-v*.elf found in project root'
    $ok = $false
}

if (-not $ok) {
    Write-Host ''
    Write-Host '[FAIL] One or more artifacts are missing.'
    exit 1
}

Write-Host ''
Write-Host 'NOTE: the build is NOT byte-reproducible (linker build-id is a random'
Write-Host '      UUID and timestamps may vary). Deploy and compare using the hash'
Write-Host '      of the artifact you actually built, not a hash from another run.'

Write-Host ''
Write-Host '[OK] Build complete.'
exit 0
