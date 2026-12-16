<#
.SYNOPSIS
  Keeps F:\Games\XB\work\sandbox bounded (issue 0085): agent-run calls it before every run, under its lock.

.DESCRIPTION
  1. Age: a run folder older than -KeepDays goes; so does a whole sandbox whose newest run is older (with its traces, texture
     dumps and save copy: agent-run rebuilds a sandbox on its next run, fixtures live in work\fixtures).
  2. Space: while the drive has less than -MinFreeGB free, the oldest remaining run goes, never one younger than -MinAgeHours
     (this session's evidence; a waiting agent-run's fresh folder).
  -Except <topic> keeps that sandbox whole (the run about to start). Nothing outside work\sandbox is touched. A folder that holds a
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
    cmd /c rmdir /s /q "`"$Path`"" 2>$null | Out-Null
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

# ---- 2. space: oldest runs first, never young ones ----
if ((Get-FreeGB) -lt $MinFreeGB) {
    $old = @(Get-ChildItem -LiteralPath $root -Directory | ForEach-Object { Get-Runs $_.FullName } |
             Where-Object { $_.LastWriteTime -lt $youngCut } | Sort-Object LastWriteTime)
    foreach ($r in $old) {
        if (-not $WhatIf -and (Get-FreeGB) -ge $MinFreeGB) { break }
        Remove-Tree $r.FullName 'runs'
    }
}

$free1 = Get-FreeGB
$msg = 'sandbox-prune: {0} runs and {1} sandboxes {2}; {3}: free {4:n1} -> {5:n1} GB' -f $script:gone.runs, $script:gone.boxes,
       $(if ($WhatIf) { 'would go' } else { 'removed' }), $drive.Name, $free0, $free1
if ($script:gone.skipped.Count) { $msg += '; skipped (link inside or in use): ' + ($script:gone.skipped -join ', ') }
Write-Host $msg
if ($free1 -lt $MinFreeGB) { Write-Warning ('sandbox-prune: {0:n1} GB free is below {1} GB after pruning: the rest is outside work\sandbox' -f $free1, $MinFreeGB) }
