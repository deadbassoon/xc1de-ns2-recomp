<#
.SYNOPSIS
  Tier 1: builds the runtime unit tests (third_party/fefw-recomp/runtime, build\release there) and runs ctest against the
  known-failure list tools/ci/known-unit-failures.txt (issue 0040). Exit 1 on a failing group that is not listed, or a listed
  group that passes. Also run by `check.ps1 -RunUnitTests`.
  The build is configured without the lifted-code tests (-DNXRT_BUILD_LIFT_TESTS=OFF) and with the ASTC transcoder on, as in 0040.
  Some groups open a window and use the GPU (hidden); it is not the game. ctest runs at -j4 at most.
.EXAMPLE
  powershell -File tools\ci\unit-tests.ps1 [-NoBuild] [-Jobs 4]
#>
param([switch]$NoBuild, [int]$Jobs = 4)
$ErrorActionPreference = 'Stop'
if ($Jobs -gt 4) { $Jobs = 4 }
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$rt = Join-Path $root 'third_party\fefw-recomp\runtime'
$bd = Join-Path $rt 'build\release'
if (-not $NoBuild) {
    & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $rt 'scripts\build.ps1') -CMakeArgs '-DNXRT_BUILD_LIFT_TESTS=OFF -DNXRT_ASTC2BC7=ON' | Select-Object -Last 3 | ForEach-Object { Write-Host $_ }
    if ($LASTEXITCODE -ne 0) { Write-Host 'unit-tests: build failed'; exit 1 }
}
$known = @{}
foreach ($l in Get-Content -LiteralPath (Join-Path $PSScriptRoot 'known-unit-failures.txt')) {
    $t = $l.Trim()
    if ($t -and -not $t.StartsWith('#')) { $known[($t -split '\|')[0]] = $true }
}
# ctest.exe is not on PATH in a plain shell: env.cmd puts CMake there; use the usual place when needed
$ct = (Get-Command ctest -ErrorAction SilentlyContinue).Source
if (-not $ct) { $ct = 'C:\Program Files\CMake\bin\ctest.exe' }
$ErrorActionPreference = 'Continue'
$out = & $ct --test-dir $bd -j $Jobs 2>&1
$ErrorActionPreference = 'Stop'
$failed = @{}
foreach ($l in $out) { if ("$l" -match 'Test\s+#\d+:\s+(\S+)\s+\.+\s*\*\*\*(Failed|Timeout|Exception)') { $failed[$Matches[1]] = $true } }
$out | Where-Object { "$_" -match 'tests passed' } | ForEach-Object { Write-Host $_ }
$bad = 0
foreach ($g in ($failed.Keys | Sort-Object)) { if (-not $known.ContainsKey($g)) { Write-Host "FAIL: $g fails and is not in known-unit-failures.txt"; $bad++ } }
foreach ($g in ($known.Keys | Sort-Object)) { if (-not $failed.ContainsKey($g)) { Write-Host "FAIL: $g is listed as a known failure but passes: delete its line"; $bad++ } }
if ($bad) { exit 1 }
Write-Host "unit-tests: ok ($($failed.Count) known environment/ownership failures: tools/ci/known-unit-failures.txt)"
