# Shared helpers for the tools/dev scripts. Dot-source it: . "$PSScriptRoot\common.ps1"
# Windows PowerShell 5.1 compatible (no ternary, no &&, no ??).

$ErrorActionPreference = 'Stop'

# The checkout (or worktree) this script lives in.
$script:RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path

# The game install. Override with -Install on the scripts that take it.
$script:DefaultInstall = 'F:\Games\XB'

# The ignored ASTC transcoder sources a DLL build compiles (tools/textures/cmake/a2b_cpp.cmake). The rest of
# tools\textures\third_party (ispc, bc7enc_rdo: 650 MB) is not needed for the DLL.
$script:AstcSrcRel = 'third_party\fefw-recomp\tools\textures\third_party\astc-encoder\Source'

function Get-MainCheckout {
    # `git worktree list` always names the main checkout first.
    $line = git -C $script:RepoRoot worktree list --porcelain | Where-Object { $_ -like 'worktree *' } | Select-Object -First 1
    return ($line.Substring(9) -replace '/', '\')
}

function Test-GameRunning {
    return [bool](Get-Process -Name 'xc1de_boot' -ErrorAction SilentlyContinue)
}

function Get-GitInfo([string]$Root) {
    $branch = (git -C $Root rev-parse --abbrev-ref HEAD).Trim()
    $commit = (git -C $Root rev-parse --short HEAD).Trim()
    $dirty = [bool](git -C $Root status --porcelain --untracked-files=no)
    return [pscustomobject]@{ Branch = $branch; Commit = $commit; Dirty = $dirty }
}

function Get-BuildInfo([string]$BuildDir) {
    # build-dll.ps1 writes build-info.txt beside the DLL: which tree it came from.
    $f = Join-Path $BuildDir 'build-info.txt'
    $info = @{}
    if (Test-Path -LiteralPath $f) {
        foreach ($l in Get-Content -LiteralPath $f) {
            $i = $l.IndexOf('=')
            if ($i -gt 0) { $info[$l.Substring(0, $i)] = $l.Substring($i + 1) }
        }
    }
    return $info
}

function Read-KeyValueFile([string]$Path) {
    # KEY=VALUE lines, '#' comments (launch.env).
    $pairs = [ordered]@{}
    if (-not (Test-Path -LiteralPath $Path)) { return $pairs }
    foreach ($l in Get-Content -LiteralPath $Path) {
        $t = $l.Trim()
        if (-not $t -or $t.StartsWith('#')) { continue }
        $i = $t.IndexOf('=')
        if ($i -gt 0) { $pairs[$t.Substring(0, $i).Trim()] = $t.Substring($i + 1).Trim() }
    }
    return $pairs
}

function Set-IniValue([string]$Path, [string]$Section, [string]$Key, [string]$Value) {
    # Sets [Section] Key = Value in an ini file, adding the section or key if missing. Keeps comments and order.
    $lines = New-Object System.Collections.Generic.List[string]
    if (Test-Path -LiteralPath $Path) { foreach ($l in Get-Content -LiteralPath $Path) { $lines.Add($l) } }
    $cur = ''
    $secEnd = -1
    for ($i = 0; $i -lt $lines.Count; $i++) {
        $t = $lines[$i].Trim()
        if ($t -match '^\[(.+)\]$') {
            if ($cur -eq $Section) { break }
            $cur = $Matches[1].Trim()
            if ($cur -eq $Section) { $secEnd = $i + 1 }
            continue
        }
        if ($cur -eq $Section) {
            if ($t -match '^([^=;#]+?)\s*=') {
                if ($Matches[1].Trim() -eq $Key) {
                    $lines[$i] = "$Key = $Value"
                    Set-Content -LiteralPath $Path -Value $lines -Encoding ascii
                    return
                }
            }
            if ($t) { $secEnd = $i + 1 }
        }
    }
    if ($secEnd -lt 0) {
        $lines.Add('')
        $lines.Add("[$Section]")
        $lines.Add("$Key = $Value")
    } else {
        $lines.Insert($secEnd, "$Key = $Value")
    }
    Set-Content -LiteralPath $Path -Value $lines -Encoding ascii
}

function Get-Python {
    # A system Python 3 with numpy/PIL for the analysis tools; the install's embedded python for setup steps.
    $py = Get-Command py -ErrorAction SilentlyContinue
    if ($py) { return @($py.Source, '-3') }
    return @('python')
}

function Get-KnownKeys([string]$Root) {
    # Every key the runtime reads, "section.key" lower-case: config/keys.tsv (generated from the code by tools/ci/config_table.py,
    # debug keys included; a sectionless key is just "key").
    $set = New-Object 'System.Collections.Generic.HashSet[string]'
    foreach ($l in Get-Content -LiteralPath (Join-Path $Root 'config\keys.tsv')) {
        if ($l.StartsWith('#') -or -not $l.Trim()) { continue }
        $f = $l -split "`t"
        if ($f.Count -lt 2) { continue }
        if ($f[0]) { [void]$set.Add(("{0}.{1}" -f $f[0], $f[1]).ToLower()) } else { [void]$set.Add($f[1].ToLower()) }
    }
    return ,$set
}

function Get-IniKeys([string]$Path) {
    # "section.key" (lower-case) of every key line of an ini file.
    $sec = ''; $out = @()
    foreach ($l in (Get-Content -LiteralPath $Path)) {
        $t = $l.Trim()
        if ($t -match '^\[(.+)\]$') { $sec = $Matches[1].Trim(); continue }
        if ($t -match '^([^=;#\[]+?)\s*=') { $out += (Join-KeyId $sec $Matches[1].Trim()) }
    }
    return $out
}

function Join-KeyId([string]$Section, [string]$Key) {
    # "section.key" lower-case; a key before any section header is just "key" (as in keys.tsv)
    if ($Section) { return ("{0}.{1}" -f $Section, $Key).ToLower() }
    return $Key.ToLower()
}

function Get-KeyEnvMap([string]$Root) {
    # environment variable name -> "section.key", from the env column of config/keys.tsv (never guessed from underscores)
    $map = @{}
    foreach ($l in Get-Content -LiteralPath (Join-Path $Root 'config\keys.tsv')) {
        if ($l.StartsWith('#') -or -not $l.Trim()) { continue }
        $f = $l -split "`t"
        if ($f.Count -ge 4 -and $f[3]) { $map[$f[3]] = (Join-KeyId $f[0] $f[1]) }
    }
    return $map
}
