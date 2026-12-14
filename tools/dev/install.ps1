<#
.SYNOPSIS
  Installs a built runtime DLL into the game install (F:\Games\XB): app\runtime\ and beside the exe, then the setup
  engine's manifest check, then INSTALLED.txt (what is installed) and the verify queue for the dev panel.

.EXAMPLE
  powershell -File tools\dev\install.ps1                      # this checkout's build\rt
  powershell -File tools\dev\install.ps1 -Build <dir>

.NOTES
  The user's step (or Claude's when the user asks): agents never install. Refuses while xc1de_boot.exe runs (the copy
  beside the exe is locked). Overwrites in place and keeps no backup: every installed DLL comes from a commit, so going
  back is installing an older build. Playable DLLs come from dev-based branches only (main lacks the 120 fps load guard).
#>
param(
    [string]$Build = '',
    [string]$Install = '',
    [switch]$SkipManifest,
    [switch]$AllowNonDev
)
. "$PSScriptRoot\common.ps1"

if (-not $Build) { $Build = Join-Path $script:RepoRoot 'build\rt' }
if (-not $Install) { $Install = $script:DefaultInstall }
$dll = Join-Path $Build 'xc1de_rt.dll'
$map = Join-Path $Build 'xc1de_rt.map'
if (-not (Test-Path -LiteralPath $dll)) { throw "no DLL at $dll (run tools\dev\build-dll.ps1)" }
if (Test-GameRunning) { throw 'xc1de_boot.exe is running: close the game first (the DLL beside the exe is locked).' }

$info = Get-BuildInfo $Build
$root = $info['root']
if ($root -and -not $AllowNonDev) {
    # dev must be an ancestor of what is installed, so nothing merged into dev is lost (the load guard, for one).
    git -C $root merge-base --is-ancestor dev HEAD 2>$null
    if ($LASTEXITCODE -ne 0) { throw "the build's branch ($($info['branch'])) does not contain dev; merge dev first or pass -AllowNonDev" }
}

$targets = @((Join-Path $Install 'app\runtime'), $Install)
foreach ($t in $targets) {
    Copy-Item -LiteralPath $dll -Destination (Join-Path $t 'xc1de_rt.dll') -Force
    if (Test-Path -LiteralPath $map) { Copy-Item -LiteralPath $map -Destination (Join-Path $t 'xc1de_rt.map') -Force }
}
Write-Host "install: xc1de_rt.dll -> $($targets -join ', ')"

if (-not $SkipManifest) {
    $py = Join-Path $Install 'app\tools\python\python.exe'
    $engine = Join-Path $Install 'app\engine\xc1de_setup.py'
    $fwdApp = (Join-Path $Install 'app') -replace '\\', '/'
    $fwdInstall = $Install -replace '\\', '/'
    $out = & $py -I $engine --check-manifest --repo $fwdApp --install $fwdInstall --cpu 'x86_64+cx16+fma' --package 2>&1
    $out | Select-Object -Last 5 | ForEach-Object { Write-Host "  manifest: $_" }
    if (-not ($out -match '"?ok"?\s*:\s*true')) { throw 'install: the manifest check did not report ok: true (see above)' }
}

# keys of the install's nxrt.ini the runtime no longer has (removed or renamed): warn only, the file is the user's
$known = Get-KnownKeys $script:RepoRoot
$iniPath = Join-Path $Install 'nxrt.ini'
if (Test-Path -LiteralPath $iniPath) {
    $stale = @(Get-IniKeys $iniPath | Where-Object { -not $known.Contains($_) })
    if ($stale.Count) { Write-Warning ("install: nxrt.ini has keys this build does not know (ignored; remove them by hand if unwanted): " + ($stale -join ', ')) }
}
$stamp = (Get-Date).ToString('s')
$lines = @(
    "branch=$($info['branch'])",
    "commit=$($info['commit'])",
    "dirty=$($info['dirty'])",
    "build=$Build",
    "built=$($info['built'])",
    "installed=$stamp"
)
$lines | Set-Content -LiteralPath (Join-Path $Install 'INSTALLED.txt') -Encoding ascii
$hist = Join-Path $Install 'work\installs.log'
New-Item -ItemType Directory -Force -Path (Split-Path $hist) | Out-Null
Add-Content -LiteralPath $hist -Value ("{0} {1} {2}{3} {4}" -f $stamp, $info['branch'], $info['commit'], $(if ($info['dirty'] -eq 'True') { '-dirty' } else { '' }), $Build)
Write-Host ("install: INSTALLED.txt = {0} @ {1}{2}" -f $info['branch'], $info['commit'], $(if ($info['dirty'] -eq 'True') { ' (dirty)' } else { '' }))

$issue = Join-Path $PSScriptRoot 'issue.ps1'
if (Test-Path -LiteralPath $issue) { & $issue queue -Install $Install }
