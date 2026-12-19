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

# Set up lifts and links from the install's source copy (app\xc1de\...), laid out by make-package.ps1 and otherwise never
# refreshed (issue 0072): a new hook site never reached a re-lift. Sync what Set up hashes: the site tables (only when their
# entry lines differ, so a comment edit does not force a re-lift of the module) and the exe stub sources (when bytes differ).
$relift = $false
$synced = New-Object System.Collections.Generic.List[string]
function Get-EntryLines([string]$path) {
    if (-not (Test-Path -LiteralPath $path)) { return @() }
    @(Get-Content -LiteralPath $path | ForEach-Object { $_.Trim() } | Where-Object { $_ -and -not $_.StartsWith('#') })
}
$appX = Join-Path $Install 'app\xc1de'
if (Test-Path -LiteralPath $appX) {
    foreach ($f in Get-ChildItem -LiteralPath (Join-Path $script:RepoRoot 'xc1de\sites') -Filter 'sites-*.txt') {
        $dst = Join-Path $appX ('sites\' + $f.Name)
        if ((Test-Path -LiteralPath $dst) -and ((Get-EntryLines $f.FullName) -join "`n") -eq ((Get-EntryLines $dst) -join "`n")) { continue }
        New-Item -ItemType Directory -Force -Path (Split-Path $dst) | Out-Null
        Copy-Item -LiteralPath $f.FullName -Destination $dst -Force
        $synced.Add("sites\$($f.Name)")
    }
    foreach ($n in 'xc1de_stub.cpp', 'xc1de_modules.h') {
        $src = Join-Path $script:RepoRoot "xc1de\src\$n"; $dst = Join-Path $appX "src\$n"
        if (-not (Test-Path -LiteralPath $src)) { continue }
        if ((Test-Path -LiteralPath $dst) -and (Get-FileHash $src).Hash -eq (Get-FileHash $dst).Hash) { continue }
        New-Item -ItemType Directory -Force -Path (Split-Path $dst) | Out-Null
        Copy-Item -LiteralPath $src -Destination $dst -Force
        $synced.Add("src\$n")
    }
}
if ($synced.Count) { Write-Host "install: synced lift/link inputs -> app\xc1de: $($synced -join ', ')" }

if (-not $SkipManifest) {
    $py = Join-Path $Install 'app\tools\python\python.exe'
    $engine = Join-Path $Install 'app\engine\xc1de_setup.py'
    $fwdApp = (Join-Path $Install 'app') -replace '\\', '/'
    $fwdInstall = $Install -replace '\\', '/'
    $out = & $py -I $engine --check-manifest --repo $fwdApp --install $fwdInstall --cpu 'x86_64+cx16+fma' --package 2>&1
    $out | Select-Object -Last 5 | ForEach-Object { Write-Host "  manifest: $_" }
    # A stale lift/link is expected after a site-table or stub change (Set up fixes it): only another failure stops the install (0112).
    $relift = [bool]((($out | Out-String) -replace '\s+', ' ') -match 'stale_steps\W+[^\]]*lift')
    if (-not $relift -and -not ($out -match '"?ok"?\s*:\s*true')) { throw 'install: the manifest check did not report ok: true (see above)' }
    if ($relift) { Write-Host 'install: RE-LIFT NEEDED: the hook tables or exe stub changed; run Set up in the launcher (stale_steps above).' }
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
    "installed=$stamp",
    "synced=$($synced -join ',')",
    "relift_needed=$relift"
)
$lines | Set-Content -LiteralPath (Join-Path $Install 'INSTALLED.txt') -Encoding ascii
$hist = Join-Path $Install 'work\installs.log'
New-Item -ItemType Directory -Force -Path (Split-Path $hist) | Out-Null
Add-Content -LiteralPath $hist -Value ("{0} {1} {2}{3} {4}" -f $stamp, $info['branch'], $info['commit'], $(if ($info['dirty'] -eq 'True') { '-dirty' } else { '' }), $Build)
Write-Host ("install: INSTALLED.txt = {0} @ {1}{2}" -f $info['branch'], $info['commit'], $(if ($info['dirty'] -eq 'True') { ' (dirty)' } else { '' }))

$issue = Join-Path $PSScriptRoot 'issue.ps1'
if (Test-Path -LiteralPath $issue) { & $issue queue -Install $Install }
