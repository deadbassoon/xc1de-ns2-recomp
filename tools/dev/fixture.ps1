<#
.SYNOPSIS
  Save-fixture library (issue 0048). The manifest tests/fixtures.tsv is committed; the save bytes live in
  <Install>\work\fixtures\<name>\save\ and never enter git. agent-run.ps1 -Save <name> copies one into the sandbox.

  list                         the manifest rows, whether the folder exists, and the tests that name each fixture
  check                        every row has its folder (and the files the game needs), every `-Save <name>` in tests/ tools/ docs/
                               (not docs/issues) names a row; exit 1 on a failure
  capture <name> -Slot <s>     copy ONE slot of a save folder (read only) into a new fixture, as slot bfsgame00, with bfssystem.sav,
                               the .meta files and the slot's picture; s = the file stem suffix: 00, 00a, 01, 02 (or 0, 1, 2)
          [-From <save dir>]   default <Install>\save; [-Map] [-Area] [-Time] [-Progress] [-Purpose] describe it (the save
                               format is not decoded: nothing here reads the map out of the file)
  compose <name> <part>...     a fixture whose slots 00, 01, 02 are the bfsgame00 of the named single-slot fixtures, in order
  add <name> -Whole ...        register an existing whole-folder fixture (no copy), with the same description keys
.EXAMPLE
  powershell -File tools\dev\fixture.ps1 capture colony9-day -Slot 01 -Area "Colony 9, plaza" -Time day -Purpose "perf_rotate by day"
  powershell -File tools\dev\fixture.ps1 check
#>
param(
    [Parameter(Position = 0)][ValidateSet('list', 'check', 'capture', 'compose', 'add')][string]$Cmd = 'list',
    [Parameter(Position = 1, ValueFromRemainingArguments = $true)][string[]]$Names,
    [string]$Slot, [string]$From, [string]$Install = 'F:\Games\XB',
    [string]$Map = '', [string]$Area = '', [string]$Time = '', [string]$Progress = '', [string]$Purpose = '',
    [switch]$Whole, [switch]$Force
)
. "$PSScriptRoot\common.ps1"
$manifest = Join-Path $script:RepoRoot 'tests\fixtures.tsv'
$Install = [IO.Path]::GetFullPath($Install).TrimEnd('\')
$fxRoot = Join-Path $Install 'work\fixtures'
$protected = @((Join-Path $Install 'save'), (Join-Path $Install 'save_backups'))
if ($Cmd -in 'capture', 'compose', 'add') {
    # writes go only below <Install>\work\fixtures; an Install that is or lies inside a save folder is refused outright
    foreach ($seg in ($Install -split '[\\/]')) { if ($seg -in 'save', 'save_backups') { throw "refusing -Install ${Install}: it is or is inside a save / save_backups folder" } }
}
$cols = @('name', 'kind', 'source', 'map', 'area', 'time', 'progress', 'purpose', 'captured')
$noSlotNames = 'save'

function Read-Manifest {
    $rows = @()
    if (Test-Path -LiteralPath $manifest) {
        foreach ($l in Get-Content -LiteralPath $manifest -Encoding UTF8) {
            if (-not $l.Trim() -or $l.StartsWith('#') -or $l.StartsWith('name' + "`t")) { continue }
            $p = $l -split "`t"
            $o = [ordered]@{}
            for ($i = 0; $i -lt $cols.Count; $i++) { if ($i -lt $p.Count) { $o[$cols[$i]] = $p[$i] } else { $o[$cols[$i]] = '' } }
            $rows += [pscustomobject]$o
        }
    }
    return , $rows
}

function Write-Manifest($rows) {
    $head = Get-Content -LiteralPath $manifest -Encoding UTF8 | Where-Object { $_.StartsWith('#') }
    $out = @($head) + ($cols -join "`t")
    foreach ($r in ($rows | Sort-Object name)) { $out += (($cols | ForEach-Object { ([string]$r.$_) -replace "[`t`r`n]", ' ' }) -join "`t") }
    [IO.File]::WriteAllText($manifest, (($out -join "`n") + "`n"), (New-Object Text.UTF8Encoding($false)))
}

function Set-Row($rows, $row) {
    $rest = @($rows | Where-Object { $_.name -ne $row.name })
    return , ($rest + $row)
}

function Get-Uses {
    # fixture name -> files that pass -Save <name> (tests, tools, docs; the issue files are history, not users)
    $uses = @{}
    $files = @(Get-ChildItem -LiteralPath (Join-Path $script:RepoRoot 'tests') -Recurse -File -Include *.tt, *.ps1, *.py, *.md -ErrorAction SilentlyContinue) +
        @(Get-ChildItem -LiteralPath (Join-Path $script:RepoRoot 'tools') -Recurse -File -Include *.ps1, *.py, *.md -ErrorAction SilentlyContinue) +
        @(Get-ChildItem -LiteralPath (Join-Path $script:RepoRoot 'docs') -File -Include *.md -ErrorAction SilentlyContinue | Where-Object { $_.Name -ne 'DIAGNOSTICS.md' })
    foreach ($f in $files) {
        if ($f.FullName -like '*\tools\dev\fixture.ps1') { continue }
        $rel = $f.FullName.Substring($script:RepoRoot.Length + 1)
        foreach ($m in [regex]::Matches((Get-Content -LiteralPath $f.FullName -Raw), '-Save\s+([A-Za-z0-9][A-Za-z0-9._-]*)')) {
            $n = $m.Groups[1].Value
            if (-not $uses.ContainsKey($n)) { $uses[$n] = New-Object System.Collections.Generic.HashSet[string] }
            [void]$uses[$n].Add($rel)
        }
    }
    return $uses
}

function Get-Account([string]$saveDir) {
    $acc = Get-ChildItem -LiteralPath (Join-Path $saveDir 'account') -Directory | Where-Object { $_.Name -notlike '*.work.*' } | Select-Object -First 1
    if (-not $acc) { throw "no account folder under $saveDir\account" }
    return $acc.Name
}

function Copy-Meta([string]$src, [string]$dst, [string]$uid) {
    foreach ($rel in @("account\$uid.meta", "app0100f3400332c000\account\$uid.meta")) {
        $s = Join-Path $src $rel
        if (Test-Path -LiteralPath $s) {
            $d = Join-Path $dst $rel
            New-Item -ItemType Directory -Force -Path (Split-Path $d) | Out-Null
            Copy-Item -LiteralPath $s -Destination $d -Force
        }
    }
    New-Item -ItemType Directory -Force -Path (Join-Path $dst "app0100f3400332c000\account\$uid") | Out-Null
}

function Test-Reparse([string]$path) {
    $i = Get-Item -LiteralPath $path -Force -ErrorAction SilentlyContinue
    return [bool]($i -and ($i.Attributes -band [IO.FileAttributes]::ReparsePoint))
}

function Resolve-FixtureTarget([string]$name) {
    # the folder a fixture is written to: fully resolved, below <Install>\work\fixtures, outside the save folders,
    # and neither it nor a parent up to <Install> is a junction / symlink (a delete would follow it)
    $d = [IO.Path]::GetFullPath((Join-Path $fxRoot $name))
    if (-not $d.StartsWith($fxRoot + '\', [StringComparison]::OrdinalIgnoreCase)) { throw "refusing: $d is not below $fxRoot" }
    foreach ($b in $protected) {
        if ($d.Equals($b, [StringComparison]::OrdinalIgnoreCase) -or $d.StartsWith($b + '\', [StringComparison]::OrdinalIgnoreCase)) { throw "refusing: $d is inside $b" }
    }
    $c = $d
    while ($c.Length -gt $Install.Length) {
        if (Test-Reparse $c) { throw "refusing: $c is a junction or symlink" }
        $c = Split-Path -Parent $c
    }
    if (Test-Reparse $Install) { throw "refusing: $Install is a junction or symlink" }
    return $d
}

function New-Stage([string]$name) {
    # a fixture is built in a temp folder beside its target and renamed into place by Publish-Stage: a failure leaves nothing
    $dst = Resolve-FixtureTarget $name
    if ((Test-Path -LiteralPath $dst) -and -not $Force) { throw "fixture folder exists: $dst (use -Force to replace)" }
    New-Item -ItemType Directory -Force -Path $fxRoot | Out-Null
    $tmp = Resolve-FixtureTarget (".tmp-$name-" + [guid]::NewGuid().ToString('N').Substring(0, 8))
    New-Item -ItemType Directory -Path $tmp | Out-Null
    return [pscustomobject]@{ tmp = $tmp; dst = $dst }
}

function Remove-Stage($st) { if ($st -and (Test-Path -LiteralPath $st.tmp)) { Remove-Item -LiteralPath $st.tmp -Recurse -Force -ErrorAction SilentlyContinue } }

function Publish-Stage($st) {
    if (Test-Path -LiteralPath $st.dst) {
        $null = Resolve-FixtureTarget (Split-Path -Leaf $st.dst)
        Remove-Item -LiteralPath $st.dst -Recurse -Force
    }
    Move-Item -LiteralPath $st.tmp -Destination $st.dst
}

function Test-Name([string]$n) { if ($n -notmatch '^[a-z0-9][a-z0-9-]*$') { throw "fixture name '$n': lowercase letters, digits and '-' only" } }

$rows = Read-Manifest
$today = (Get-Date).ToString('yyyy-MM-dd')

switch ($Cmd) {
    'list' {
        $uses = Get-Uses
        foreach ($r in ($rows | Sort-Object name)) {
            $has = Test-Path -LiteralPath (Join-Path $fxRoot "$($r.name)\save")
            $u = if ($uses.ContainsKey($r.name)) { ($uses[$r.name] | Sort-Object) -join ', ' } else { '-' }
            '{0,-16} {1,-8} {2,-7} map={3} area={4} time={5}' -f $r.name, $r.kind, $(if ($has) { 'present' } else { 'MISSING' }), $r.map, $r.area, $r.time
            '    for: {0}' -f $r.purpose
            '    used by: {0}' -f $u
        }
        $known = @($rows | ForEach-Object { $_.name })
        if (Test-Path -LiteralPath $fxRoot) {
            foreach ($d in Get-ChildItem -LiteralPath $fxRoot -Directory) { if ($known -notcontains $d.Name) { "$($d.Name): folder without a manifest row" } }
        }
    }
    'check' {
        $bad = 0
        foreach ($r in $rows) {
            $save = Join-Path $fxRoot "$($r.name)\save"
            if (-not (Test-Path -LiteralPath $save)) { "FAIL $($r.name): no folder $save"; $bad++; continue }
            try {
                $uid = Get-Account $save
                $dir = Join-Path $save "account\$uid"
                if (-not (Test-Path -LiteralPath (Join-Path $dir 'bfssystem.sav'))) { "FAIL $($r.name): no bfssystem.sav"; $bad++ }
                if (-not (Get-ChildItem -LiteralPath $dir -Filter 'bfsgame*.sav')) { "FAIL $($r.name): no bfsgame*.sav"; $bad++ }
                if ($r.kind -ne 'whole') {
                    foreach ($f in 'bfsgame00.sav', 'bfsgame00.tmb') { if (-not (Test-Path -LiteralPath (Join-Path $dir $f))) { "FAIL $($r.name): no $f"; $bad++ } }
                }
            } catch { "FAIL $($r.name): $($_.Exception.Message)"; $bad++ }
        }
        $known = @($rows | ForEach-Object { $_.name })
        foreach ($kv in (Get-Uses).GetEnumerator()) {
            if ($known -notcontains $kv.Key -and $kv.Key -ne 'title-fixture') { "FAIL -Save $($kv.Key) is not in tests/fixtures.tsv (used by: $(($kv.Value | Sort-Object) -join ', '))"; $bad++ }
        }
        if ($bad) { "fixture check: $bad failure(s)"; exit 1 }
        "fixture check: OK ($($rows.Count) fixtures)"
    }
    'capture' {
        $name = $Names[0]; Test-Name $name
        if (-not $Slot) { throw 'capture needs -Slot (00, 00a, 01, 02)' }
        $stem = if ($Slot -match '^\d$') { "0$Slot" } else { $Slot }
        $src = if ($From) { $From } else { Join-Path $Install 'save' }
        $uid = Get-Account $src
        $sdir = Join-Path $src "account\$uid"
        foreach ($f in "bfsgame$stem.sav", "bfsgame$stem.tmb", 'bfssystem.sav') {
            if (-not (Test-Path -LiteralPath (Join-Path $sdir $f))) { throw "source lacks $f in $sdir" }
        }
        $st = New-Stage $name
        try {
        $dst = $st.tmp
        $ddir = Join-Path $dst "save\account\$uid"
        New-Item -ItemType Directory -Force -Path $ddir | Out-Null
        Copy-Item -LiteralPath (Join-Path $sdir "bfsgame$stem.sav") -Destination (Join-Path $ddir 'bfsgame00.sav')
        Copy-Item -LiteralPath (Join-Path $sdir "bfsgame$stem.tmb") -Destination (Join-Path $ddir 'bfsgame00.tmb')
        Copy-Item -LiteralPath (Join-Path $sdir 'bfssystem.sav') -Destination $ddir
        Copy-Meta $src (Join-Path $dst 'save') $uid
        Publish-Stage $st
        } catch { Remove-Stage $st; throw }
        $dst = $st.dst; $ddir = Join-Path $dst "save\account\$uid"
        $stamp = (Get-Item -LiteralPath (Join-Path $sdir "bfsgame$stem.sav")).LastWriteTime.ToString('yyyy-MM-dd HH:mm')
        $row = [pscustomobject][ordered]@{ name = $name; kind = 'slot'; source = "bfsgame$stem (saved $stamp)"; map = $Map; area = $Area; time = $Time; progress = $Progress; purpose = $Purpose; captured = $today }
        Write-Manifest (Set-Row $rows $row)
        "captured $name from bfsgame$stem -> $ddir\bfsgame00.sav (slot 1 in the load menu); manifest row written"
    }
    'compose' {
        $name = $Names[0]; Test-Name $name
        $parts = @($Names | Select-Object -Skip 1)
        if ($parts.Count -lt 1 -or $parts.Count -gt 3) { throw 'compose takes 1-3 part fixtures (slots 00, 01, 02)' }
        if ($parts -contains $name) { throw "part $name is the target itself" }
        # validate every part before anything is written
        $pinfo = @()
        foreach ($pn in $parts) {
            Test-Name $pn
            $p = $rows | Where-Object { $_.name -eq $pn }
            if (-not $p -or $p.kind -ne 'slot') { throw "part $pn is not a single-slot fixture in the manifest" }
            $psave = Resolve-FixtureTarget $pn | ForEach-Object { Join-Path $_ 'save' }
            if (-not (Test-Path -LiteralPath $psave)) { throw "part $pn has no folder $psave" }
            $uid = Get-Account $psave
            $pdir = Join-Path $psave "account\$uid"
            foreach ($f in 'bfsgame00.sav', 'bfsgame00.tmb', 'bfssystem.sav') { if (-not (Test-Path -LiteralPath (Join-Path $pdir $f))) { throw "part $pn lacks $f" } }
            $pinfo += [pscustomobject]@{ save = $psave; uid = $uid; dir = $pdir }
        }
        $st = New-Stage $name
        try {
            # every slot goes into part 0's account folder, with part 0's bfssystem and .meta: one account for the game
            $ddir = Join-Path $st.tmp "save\account\$($pinfo[0].uid)"
            New-Item -ItemType Directory -Force -Path $ddir | Out-Null
            for ($i = 0; $i -lt $pinfo.Count; $i++) {
                $n = '0{0}' -f $i
                Copy-Item -LiteralPath (Join-Path $pinfo[$i].dir 'bfsgame00.sav') -Destination (Join-Path $ddir "bfsgame$n.sav")
                Copy-Item -LiteralPath (Join-Path $pinfo[$i].dir 'bfsgame00.tmb') -Destination (Join-Path $ddir "bfsgame$n.tmb")
            }
            Copy-Item -LiteralPath (Join-Path $pinfo[0].dir 'bfssystem.sav') -Destination $ddir
            Copy-Meta $pinfo[0].save (Join-Path $st.tmp 'save') $pinfo[0].uid
            Publish-Stage $st
        } catch { Remove-Stage $st; throw }
        $row = [pscustomobject][ordered]@{ name = $name; kind = 'composed'; source = ($parts -join ' + '); map = $Map; area = $Area; time = $Time; progress = $Progress; purpose = $Purpose; captured = $today }
        Write-Manifest (Set-Row $rows $row)
        "composed $name from $($parts -join ', '); manifest row written"
    }
    'add' {
        $name = $Names[0]; Test-Name $name
        if (-not (Test-Path -LiteralPath (Join-Path $fxRoot "$name\save"))) { throw "no folder $fxRoot\$name\save" }
        $row = [pscustomobject][ordered]@{ name = $name; kind = 'whole'; source = 'copy of the user save folder'; map = $Map; area = $Area; time = $Time; progress = $Progress; purpose = $Purpose; captured = $today }
        Write-Manifest (Set-Row $rows $row)
        "registered $name"
    }
}
