<#
.SYNOPSIS
  Starts work on a topic: branch feature/<topic> off dev (or -From), a worktree at .claude\worktrees\<topic>, the
  ASTC transcoder sources copied in (4 MB), and a plan from the template if the topic has none yet.

.EXAMPLE
  powershell -File tools\dev\new-worktree.ps1 cleanup-dead-probes
  powershell -File tools\dev\new-worktree.ps1 tex-garble -Existing      # check out an existing feature/<topic> branch

.NOTES
  Prints the worktree path. Build it with: powershell -File <worktree>\tools\dev\build-dll.ps1
#>
param(
    [Parameter(Mandatory = $true, Position = 0)][string]$Topic,
    [string]$From = 'dev',
    [switch]$Existing,
    [switch]$NoPlan
)
. "$PSScriptRoot\common.ps1"

if ($Topic -notmatch '^[a-z0-9][a-z0-9-]*$') { throw "topic must be lower-case words with dashes: $Topic" }
$main = Get-MainCheckout
$branch = "feature/$Topic"
$wt = Join-Path $main ".claude\worktrees\$Topic"
if (Test-Path -LiteralPath $wt) { throw "worktree already exists: $wt" }

$exists = [bool](git -C $main branch --list $branch)
if ($Existing) {
    if (-not $exists) { throw "no branch $branch" }
    git -C $main worktree add $wt $branch
} else {
    if ($exists) { throw "branch $branch exists; use -Existing to check it out" }
    git -C $main worktree add -b $branch $wt $From
}
if ($LASTEXITCODE -ne 0) { throw 'git worktree add failed' }

# Only astc-encoder\Source (4 MB) is needed for the C++ transcoder build. Copied, never linked: `git worktree remove`
# deletes the contents behind a junction (tested 2026-12-11), which would wipe the main checkout's copy.
$astcSrc = Join-Path $main $script:AstcSrcRel
$astcDst = Join-Path $wt $script:AstcSrcRel
if (Test-Path -LiteralPath $astcSrc) {
    robocopy $astcSrc $astcDst /E /NFL /NDL /NJH /NJS /NP | Out-Null
    if ($LASTEXITCODE -ge 8) { Write-Warning "copying the ASTC sources into $astcDst failed; the DLL build will stop" }
} else {
    Write-Warning "the main checkout has no $script:AstcSrcRel (tools\textures\scripts\fetch_third_party.ps1); the DLL build will stop"
}

if (-not $NoPlan -and -not $Existing) {
    $plan = Join-Path $wt "docs\plans\$Topic.md"
    $tpl = Join-Path $wt 'docs\plans\_TEMPLATE.md'
    if (-not (Test-Path -LiteralPath $plan) -and (Test-Path -LiteralPath $tpl)) {
        (Get-Content -LiteralPath $tpl -Raw).Replace('<topic>', $Topic) | Set-Content -LiteralPath $plan -Encoding utf8
        Write-Host "plan: $plan (fill it in, or delete it if an issue file is the whole brief)"
    }
}
Write-Host "worktree: $wt ($branch from $(if ($Existing) { 'existing branch' } else { $From }))"
