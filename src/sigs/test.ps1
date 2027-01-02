# SPDX-License-Identifier: GPL-3.0-or-later
# Build and run the host-side R0 signature layer tests.
#   pwsh -File src/sigs/test.ps1
# Exit code 0 = all tests pass.
$ErrorActionPreference = 'Stop'

$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$src  = Split-Path -Parent $here
$out  = Join-Path (Split-Path -Parent $src) '_sigwork'
New-Item -ItemType Directory -Force -Path $out | Out-Null

$clang = (Get-Command clang -ErrorAction SilentlyContinue).Source
if (-not $clang) { $clang = 'C:\Program Files\LLVM\bin\clang.exe' }
if (-not (Test-Path $clang)) { throw 'clang not found (install LLVM or add it to PATH)' }

$py = 'C:\Python312\python.exe'
if (-not (Test-Path $py)) { $py = 'python' }

Write-Host '== validate + embed the canonical table'
& $py (Join-Path $here 'mk_sig_h.py') (Join-Path $here 'PPSA38500-01.002.001.txt') `
      (Join-Path $out 'sig_table_test.h')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host '== build host tools'
& $clang -std=c11 -Wall -Wextra -O2 -o (Join-Path $out 'sig_scan.exe') `
         (Join-Path $src 'sig_scan.c') (Join-Path $src 'sig_values.c')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& $clang -std=c11 -Wall -Wextra -O2 -o (Join-Path $out 'test_sig_values.exe') `
         (Join-Path $here 'test_sig_values.c') (Join-Path $src 'sig_values.c')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& $clang -std=c11 -Wall -Wextra -O2 -o (Join-Path $out 'test_text_store.exe') `
         (Join-Path $here 'test_text_store.c') (Join-Path $src 'text_store.c') `
         (Join-Path $src 'ver_tables.c')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host '== sig_scan selftest'
& (Join-Path $out 'sig_scan.exe') --selftest
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host '== sig_values unit tests'
& (Join-Path $out 'test_sig_values.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host '== text_store unit tests'
& (Join-Path $out 'test_text_store.exe')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host 'ALL R0 HOST TESTS PASS'
