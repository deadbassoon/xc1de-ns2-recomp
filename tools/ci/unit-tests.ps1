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
# ctest.exe is not on PATH in a plain shell: find it the way runtime\scripts\env.cmd finds CMake
$ct = (Get-Command ctest -ErrorAction SilentlyContinue).Source
if (-not $ct) {
    $dirs = @($env:NX_CMAKE_BIN)
    if ($env:NX_TOOLCHAIN) { $dirs += (Join-Path $env:NX_TOOLCHAIN 'cmakepy\cmake\data\bin') }
    $dirs += (Join-Path $rt '..\work\no-toolchain\cmakepy\cmake\data\bin'), 'C:\Program Files\CMake\bin'
    foreach ($d in $dirs) { if ($d -and (Test-Path -LiteralPath (Join-Path $d 'ctest.exe'))) { $ct = Join-Path $d 'ctest.exe'; break } }
}
if (-not $ct) { Write-Host 'unit-tests: FAIL: ctest.exe not found (put CMake on PATH or set NX_CMAKE_BIN)'; exit 1 }
if (-not (Test-Path -LiteralPath (Join-Path $bd 'CTestTestfile.cmake'))) { Write-Host "unit-tests: FAIL: no build in $bd (run without -NoBuild)"; exit 1 }
$lastFailed = Join-Path $bd 'Testing\Temporary\LastTestsFailed.log'
Remove-Item -LiteralPath $lastFailed -ErrorAction SilentlyContinue
$ErrorActionPreference = 'Continue'
$out = & $ct --test-dir $bd -j $Jobs 2>&1
$ctestExit = $LASTEXITCODE
$ErrorActionPreference = 'Stop'
$summary = @($out | Where-Object { "$_" -match 'tests passed' })
if (-not $summary) { Write-Host 'unit-tests: FAIL: ctest printed no "tests passed" line (did not run)'; $out | Select-Object -Last 8 | ForEach-Object { Write-Host $_ }; exit 1 }
$summary | ForEach-Object { Write-Host $_ }
# the failed groups come from ctest's own list (a crash or "Not Run" does not match a "***Failed" text pattern)
$failed = @{}
if (Test-Path -LiteralPath $lastFailed) {
    foreach ($l in Get-Content -LiteralPath $lastFailed) { if ($l -match '^\d+:(\S+)') { $failed[$Matches[1]] = $true } }
}
if ($ctestExit -ne 0 -and $failed.Count -eq 0) { Write-Host "unit-tests: FAIL: ctest exited $ctestExit but listed no failed group"; exit 1 }
$bad = 0
foreach ($g in ($failed.Keys | Sort-Object)) { if (-not $known.ContainsKey($g)) { Write-Host "FAIL: $g fails and is not in known-unit-failures.txt"; $bad++ } }
foreach ($g in ($known.Keys | Sort-Object)) { if (-not $failed.ContainsKey($g)) { Write-Host "FAIL: $g is listed as a known failure but passes: delete its line"; $bad++ } }
if ($bad) { exit 1 }
Write-Host "unit-tests: ok ($($failed.Count) known environment/ownership failures: tools/ci/known-unit-failures.txt)"
