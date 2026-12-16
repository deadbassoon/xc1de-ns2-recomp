<#
.SYNOPSIS
  Keeps F:\Games\XB\work\sandbox bounded (issue 0085): agent-run calls it before every run, under its lock.

.DESCRIPTION
  1. Age: a run folder older than -KeepDays goes; so does a whole sandbox whose newest run is older (with its traces, texture
     dumps and save copy: agent-run rebuilds a sandbox on its next run, fixtures live in work\fixtures).
  2. Space: while the drive has less than -MinFreeGB free, the oldest goes first: a whole sandbox with no run younger than -MinAgeHours,
     else single runs older than that (young ones are this session's evidence, or a waiting agent-run's fresh folder).
  -Except <topic> keeps that sandbox whole in both steps (the run about to start). Nothing outside work\sandbox is touched. A folder that holds a
  junction or symlink is skipped (a recursive delete could reach its target); deletion is rmdir /s /q, which does not follow them.
  Prints one line: what went and the free space after.

.EXAMPLE
  powershell -File tools\dev\sandbox-prune.ps1 -WhatIf
  powershell -File tools\dev\sandbox-prune.ps1 -KeepDays 1 -MinFreeGB 100
#>
param(
    [string]$Install = '',
    [double]$KeepDays = 3,
    [double]$MinFreeGB = 60,
    [double]$MinAgeHours = 6,
    [string]$Except = '',
    [switch]$WhatIf
)
. "$PSScriptRoot\common.ps1"
if (-not $Install) { $Install = $script:DefaultInstall }
$root = Join-Path $Install 'work\sandbox'
if (-not (Test-Path -LiteralPath $root)) { return }
if (Get-Process xc1de_boot -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith($root, 'OrdinalIgnoreCase') }) {
    Write-Host 'sandbox-prune: a sandbox game is running: nothing pruned'
    return
}

$drive = Get-PSDrive -Name ((Split-Path -Qualifier $root).TrimEnd(':'))
function Get-FreeGB { (Get-PSDrive -Name $drive.Name).Free / 1GB }
$free0 = Get-FreeGB
$now = Get-Date
$ageCut = $now.AddDays(-$KeepDays)
$youngCut = $now.AddHours(-$MinAgeHours)
$script:gone = @{ runs = 0; boxes = 0; skipped = @() }

function Remove-Tree([string]$Path, [string]$Kind) {
    if (Get-ChildItem -LiteralPath $Path -Recurse -Force -Attributes ReparsePoint -ErrorAction SilentlyContinue | Select-Object -First 1) {
        $script:gone.skipped += $Path
        return
    }
    if ($WhatIf) { Write-Host "sandbox-prune: would remove $Path"; $script:gone[$Kind]++; return }
    # common.ps1 sets ErrorActionPreference Stop: a stderr line of rmdir (a file in use) must not throw; Test-Path judges the result
    $eap = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try { cmd /c rmdir /s /q "`"$Path`"" 2>&1 | Out-Null } catch { } finally { $ErrorActionPreference = $eap }
    if (Test-Path -LiteralPath $Path) { $script:gone.skipped += $Path } else { $script:gone[$Kind]++ }
}
function Get-Runs([string]$Box) { @(Get-ChildItem -LiteralPath (Join-Path $Box 'runs') -Directory -ErrorAction SilentlyContinue) }

# ---- 1. age ----
foreach ($b in Get-ChildItem -LiteralPath $root -Directory) {
    if ($Except -and $b.Name -eq $Except) { continue }
    $runs = Get-Runs $b.FullName
    $newest = if ($runs.Count) { ($runs | Measure-Object LastWriteTime -Maximum).Maximum } else { $b.LastWriteTime }
    if ($newest -lt $ageCut) { Remove-Tree $b.FullName 'boxes'; continue }
    foreach ($r in $runs | Where-Object { $_.LastWriteTime -lt $ageCut }) { Remove-Tree $r.FullName 'runs' }
}

# ---- 2. space: oldest first, never anything young and never -Except; a sandbox with no young run goes whole (its dumps and traces
#      live beside the runs), in a sandbox still in use its old runs go one by one ----
if ((Get-FreeGB) -lt $MinFreeGB) {
    $cand = @()
    foreach ($b in Get-ChildItem -LiteralPath $root -Directory) {
        if ($Except -and $b.Name -eq $Except) { continue }
        $runs = Get-Runs $b.FullName
        $newest = if ($runs.Count) { ($runs | Measure-Object LastWriteTime -Maximum).Maximum } else { $b.LastWriteTime }
        if ($newest -lt $youngCut) { $cand += [pscustomobject]@{ Path = $b.FullName; Kind = 'boxes'; T = $newest } }
        else { foreach ($r in $runs | Where-Object { $_.LastWriteTime -lt $youngCut }) { $cand += [pscustomobject]@{ Path = $r.FullName; Kind = 'runs'; T = $r.LastWriteTime } } }
    }
    foreach ($c in $cand | Sort-Object T) {
        if (-not $WhatIf -and (Get-FreeGB) -ge $MinFreeGB) { break }
        Remove-Tree $c.Path $c.Kind
    }
}

$free1 = Get-FreeGB
$msg = 'sandbox-prune: {0} runs and {1} sandboxes {2}; {3}: free {4:n1} -> {5:n1} GB' -f $script:gone.runs, $script:gone.boxes,
       $(if ($WhatIf) { 'would go' } else { 'removed' }), $drive.Name, $free0, $free1
if ($script:gone.skipped.Count) { $msg += '; skipped (link inside or in use): ' + ($script:gone.skipped -join ', ') }
Write-Host $msg
if ($free1 -lt $MinFreeGB) {
    $left = (Get-ChildItem -LiteralPath $root -Recurse -File -Force -ErrorAction SilentlyContinue | Measure-Object Length -Sum).Sum / 1GB
    Write-Warning ('sandbox-prune: {0:n1} GB free is below {1} GB after pruning; work\sandbox still holds {2:n1} GB (young runs, -Except, skipped folders)' -f $free1, $MinFreeGB, $left)
}
