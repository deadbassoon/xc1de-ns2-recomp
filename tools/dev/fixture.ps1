<#
.SYNOPSIS
  Save-fixture library (issue 0048). The manifest tests/fixtures.tsv is committed; the save bytes live in
  <Install>\work\fixtures\<name>\save\ and never enter git. agent-run.ps1 -Save <name> copies one into the sandbox.

  list                         the manifest rows, whether the folder exists, and the tests that name each fixture
  check                        every row has its folder (and the files the game needs), every `-Save <name>` in tests/ tools/ docs/
                               (not docs/issues) names a row; exit 1 on a failure
  capture <name> -Slot <s>     copy ONE slot of a save folder (read only) into a new fixture, as slot bfsgame00, with bfssystem.sav,
                               the .meta files and the slot's picture; s = the file stem suffix: 00, 00a, 01, 02 (or 0, 1, 2)
          [-From <save dir>]   default <Install>\save; [-Account <uid>] when it holds more than one account folder;
                               [-Map] [-Area] [-Time] [-Progress] [-Purpose] describe it (the save format is not decoded)
  compose <name> <part>...     a fixture whose slots 00, 01, 02 are the bfsgame00 of the named single-slot fixtures, in order;
                               parts of different accounts are refused unless -MixAccounts (all slots go into part 0's account)
  add <name> -Whole ...        register an existing whole-folder fixture (no copy), with the same description keys
  -Manifest <tsv>              another manifest (the safety test uses a scratch copy)
  -Protect <dir>...            more install roots whose save\ and save_backups\ are protected (F:\Games\XB and -Install always are)

  Safety (the user's saves must be impossible to damage): capture / compose write only to <Install>\work\fixtures\<x>, and only
  when the real final path of every folder written, renamed or deleted (GetFinalPathNameByHandle: every junction and symlink on
  the way resolved) is exactly <real Install>\work\fixtures\<x> and neither lies inside nor contains a real save / save_backups
  folder. A fixture is built in .tmp-<name>-<id>; -Force renames the old one to .old-<name>-<id>, moves the new one in (renames
  the old one back if that fails) and only then deletes the old one. Deletes go file by file and refuse any junction / symlink
  in the tree: nothing is ever deleted through a link.
.EXAMPLE
  powershell -File tools\dev\fixture.ps1 capture colony9-day -Slot 01 -Area "Colony 9, plaza" -Time day -Purpose "perf_rotate by day"
  powershell -File tools\dev\fixture.ps1 check
#>
param(
    [Parameter(Position = 0)][ValidateSet('list', 'check', 'capture', 'compose', 'add')][string]$Cmd = 'list',
    [Parameter(Position = 1, ValueFromRemainingArguments = $true)][string[]]$Names,
    [string]$Slot, [string]$From, [string]$Account, [string]$Install = 'F:\Games\XB', [string]$Manifest, [string[]]$Protect = @(),
    [string]$Map = '', [string]$Area = '', [string]$Time = '', [string]$Progress = '', [string]$Purpose = '',
    [switch]$Whole, [switch]$Force, [switch]$MixAccounts
)
. "$PSScriptRoot\common.ps1"
$manifest = if ($Manifest) { [IO.Path]::GetFullPath($Manifest) } else { Join-Path $script:RepoRoot 'tests\fixtures.tsv' }
$Install = [IO.Path]::GetFullPath($Install).TrimEnd('\')
$fxRoot = Join-Path $Install 'work\fixtures'
$cols = @('name', 'kind', 'source', 'account', 'map', 'area', 'time', 'progress', 'purpose', 'captured')
$OIC = [StringComparison]::OrdinalIgnoreCase

# ---- real paths ---------------------------------------------------------------------------------------------------------
if (-not ('Xc1deFxPath' -as [type])) {
    Add-Type -TypeDefinition @'
using System; using System.Text; using System.ComponentModel; using System.Runtime.InteropServices; using Microsoft.Win32.SafeHandles;
public static class Xc1deFxPath {
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern SafeFileHandle CreateFileW(string name, uint access, uint share, IntPtr sec, uint disp, uint flags, IntPtr tmpl);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern uint GetFinalPathNameByHandleW(SafeFileHandle h, StringBuilder buf, uint len, uint flags);
    // The path the OS really opens: every junction / symlink followed (no FILE_FLAG_OPEN_REPARSE_POINT). A dangling link throws.
    public static string Final(string path) {
        using (SafeFileHandle h = CreateFileW(path, 0, 7, IntPtr.Zero, 3, 0x02000000, IntPtr.Zero)) {
            if (h.IsInvalid) throw new Win32Exception(Marshal.GetLastWin32Error(), "cannot open " + path);
            StringBuilder sb = new StringBuilder(32768);
            uint n = GetFinalPathNameByHandleW(h, sb, (uint)sb.Capacity, 0);
            if (n == 0 || n >= sb.Capacity) throw new Win32Exception(Marshal.GetLastWin32Error(), "no final path for " + path);
            string s = sb.ToString();
            if (s.StartsWith(@"\\?\UNC\")) return @"\\" + s.Substring(8);
            if (s.StartsWith(@"\\?\")) return s.Substring(4);
            return s;
        }
    }
}
'@
}

function Test-Exists([string]$p) { try { [void][IO.File]::GetAttributes($p); return $true } catch { return $false } }  # does not follow links

function Get-RealPath([string]$p) {
    # the real final path of $p; for a path that does not exist yet: the real path of its nearest existing ancestor + the rest
    $c = [IO.Path]::GetFullPath($p); if ($c.Length -gt 3) { $c = $c.TrimEnd('\') }
    $tail = ''
    while (-not (Test-Exists $c)) {
        $parent = [IO.Path]::GetDirectoryName($c)
        if (-not $parent) { return ([IO.Path]::GetFullPath($p).TrimEnd('\')) }  # nothing of it exists: no link on the way
        $tail = '\' + [IO.Path]::GetFileName($c) + $tail; $c = $parent; if ($c.Length -gt 3) { $c = $c.TrimEnd('\') }
    }
    return ([Xc1deFxPath]::Final($c).TrimEnd('\') + $tail)
}

function Test-Within([string]$p, [string]$root) { return ($p.Equals($root, $OIC) -or $p.StartsWith($root.TrimEnd('\') + '\', $OIC)) }

function Initialize-Confinement {
    # computed once per write command: the real Install, the real fixtures root, the real protected folders
    $script:instReal = Get-RealPath $Install
    foreach ($seg in ($script:instReal -split '\\')) { if ($seg -in 'save', 'save_backups') { throw "refusing -Install ${Install}: its real path $($script:instReal) is or is inside a save / save_backups folder" } }
    $script:protectedReal = @(foreach ($r in (@($script:DefaultInstall, $Install) + $Protect)) { foreach ($s in 'save', 'save_backups') { Get-RealPath (Join-Path $r $s) } })
    $script:fxReal = Get-RealPath $fxRoot
    if (-not $script:fxReal.Equals($script:instReal + '\work\fixtures', $OIC)) { throw "refusing: $fxRoot resolves to $($script:fxReal), not below $($script:instReal) (a junction or symlink on the way)" }
    Assert-Unprotected $script:fxReal
}

function Assert-Unprotected([string]$real) {
    foreach ($b in $script:protectedReal) {
        if ((Test-Within $real $b) -or (Test-Within $b $real)) { throw "refusing: $real is inside or contains the protected $b" }
    }
}

function Get-Target([string]$leaf) {
    # the folder <Install>\work\fixtures\<leaf>, after proving that the OS really writes to <real fixtures root>\<leaf>
    if ($leaf -notmatch '^\.?[a-z0-9][a-z0-9-]*$') { throw "bad fixture folder name '$leaf'" }
    $d = Join-Path $fxRoot $leaf
    $real = Get-RealPath $d
    if (-not $real.Equals($script:fxReal + '\' + $leaf, $OIC)) { throw "refusing: $d resolves to $real (a junction or symlink)" }
    Assert-Unprotected $real
    return $d
}

# ---- deleting without following links -------------------------------------------------------------------------------------
function Assert-NoLinks([string]$dir) {
    if ([IO.File]::GetAttributes($dir) -band [IO.FileAttributes]::ReparsePoint) { throw "refusing to delete through $dir`: it is a junction or symlink" }
    foreach ($e in [IO.Directory]::GetFileSystemEntries($dir)) {
        $a = [IO.File]::GetAttributes($e)
        if ($a -band [IO.FileAttributes]::ReparsePoint) { throw "refusing to delete ${dir}: $e is a junction or symlink" }
        if ($a -band [IO.FileAttributes]::Directory) { Assert-NoLinks $e }
    }
}

function Remove-Entries([string]$dir) {
    foreach ($e in [IO.Directory]::GetFileSystemEntries($dir)) {
        $a = [IO.File]::GetAttributes($e)
        if ($a -band [IO.FileAttributes]::ReparsePoint) { throw "refusing to delete ${dir}: $e is a junction or symlink" }
        if ($a -band [IO.FileAttributes]::Directory) { Remove-Entries $e }
        else { if ($a -band [IO.FileAttributes]::ReadOnly) { [IO.File]::SetAttributes($e, [IO.FileAttributes]::Normal) }; [IO.File]::Delete($e) }
    }
    [IO.Directory]::Delete($dir, $false)  # never recursive: the OS cannot follow anything here
}

function Remove-FixtureDir([string]$leaf) {
    # the only delete in this script: a confined folder, checked link-free, then removed file by file
    $d = Get-Target $leaf
    if (-not (Test-Exists $d)) { return }
    Assert-NoLinks $d
    Remove-Entries $d
}

# ---- staging --------------------------------------------------------------------------------------------------------------
function New-Id { return [guid]::NewGuid().ToString('N').Substring(0, 8) }

function New-Stage([string]$name) {
    # a fixture is built in .tmp-<name>-<id> beside its target and moved into place by Publish-Stage: a failure leaves nothing
    $dst = Get-Target $name
    if (Test-Exists $dst) {
        if (-not $Force) { throw "fixture folder exists: $dst (use -Force to replace)" }
        Assert-NoLinks $dst  # refuse before anything is built, not after the swap
    }
    if (-not (Test-Exists $fxRoot)) { New-Item -ItemType Directory -Path $fxRoot | Out-Null; $null = Get-Target $name }
    $tmpLeaf = ".tmp-$name-$(New-Id)"
    $tmp = Get-Target $tmpLeaf
    New-Item -ItemType Directory -Path $tmp | Out-Null
    return [pscustomobject]@{ name = $name; tmpLeaf = $tmpLeaf; tmp = $tmp; dst = $dst }
}

function Remove-Stage($st) { if ($st) { try { Remove-FixtureDir $st.tmpLeaf } catch { Write-Warning "temp folder left: $($st.tmp): $($_.Exception.Message)" } } }

function Publish-Stage($st) {
    $dst = Get-Target $st.name; $tmp = Get-Target $st.tmpLeaf
    if (-not (Test-Exists $dst)) { [IO.Directory]::Move($tmp, $dst); return }
    # replace: old -> .old-<id> (a failure changes nothing), new -> dst (a failure renames the old one back), then delete the old
    Assert-NoLinks $dst
    $oldLeaf = ".old-$($st.name)-$(New-Id)"; $old = Get-Target $oldLeaf
    [IO.Directory]::Move($dst, $old)
    try { [IO.Directory]::Move($tmp, $dst) }
    catch {
        $err = $_.Exception.Message
        try { [IO.Directory]::Move($old, $dst) } catch { throw "replacing $dst failed ($err); the old fixture is kept at $old" }
        throw "replacing $dst failed ($err); the old fixture is back in place"
    }
    try { Remove-FixtureDir $oldLeaf } catch { Write-Warning "new fixture in place; the old one is left at ${old}: $($_.Exception.Message)" }
}

# ---- manifest -------------------------------------------------------------------------------------------------------------
function Read-Manifest {
    $rows = @()
    $hdr = $cols
    if (Test-Path -LiteralPath $manifest) {
        foreach ($l in Get-Content -LiteralPath $manifest -Encoding UTF8) {
            if (-not $l.Trim() -or $l.StartsWith('#')) { continue }
            if ($l.StartsWith('name' + "`t")) { $hdr = $l -split "`t"; continue }
            $p = $l -split "`t"
            $o = [ordered]@{}
            foreach ($c in $cols) { $o[$c] = '' }
            for ($i = 0; $i -lt $hdr.Count -and $i -lt $p.Count; $i++) { if ($cols -contains $hdr[$i]) { $o[$hdr[$i]] = $p[$i] } }
            $rows += [pscustomobject]$o
        }
    }
    return , $rows
}

function Write-Manifest($rows) {
    $head = @(Get-Content -LiteralPath $manifest -Encoding UTF8 | Where-Object { $_.StartsWith('#') })
    $out = $head + ($cols -join "`t")
    foreach ($r in ($rows | Sort-Object name)) { $out += (($cols | ForEach-Object { ([string]$r.$_) -replace "[`t`r`n]", ' ' }) -join "`t") }
    [IO.File]::WriteAllText($manifest, (($out -join "`n") + "`n"), (New-Object Text.UTF8Encoding($false)))
}

function Set-Row($rows, $row) {
    $rest = @($rows | Where-Object { $_.name -ne $row.name })
    return , ($rest + $row)
}

function New-Row([string]$name, [string]$kind, [string]$source, [string]$account) {
    return [pscustomobject][ordered]@{ name = $name; kind = $kind; source = $source; account = $account; map = $Map; area = $Area; time = $Time
        progress = $Progress; purpose = $Purpose; captured = (Get-Date).ToString('yyyy-MM-dd') }
}

function Get-Uses {
    # fixture name -> files that pass -Save <name> (tests, tools, docs; the issue files are history, not users)
    $uses = @{}
    $files = @(Get-ChildItem -LiteralPath (Join-Path $script:RepoRoot 'tests') -Recurse -File -Include *.tt, *.ps1, *.py, *.md -ErrorAction SilentlyContinue) +
        @(Get-ChildItem -LiteralPath (Join-Path $script:RepoRoot 'tools') -Recurse -File -Include *.ps1, *.py, *.md -ErrorAction SilentlyContinue) +
        @(Get-ChildItem -LiteralPath (Join-Path $script:RepoRoot 'docs') -File -Include *.md -ErrorAction SilentlyContinue | Where-Object { $_.Name -ne 'DIAGNOSTICS.md' })
    foreach ($f in $files) {
        if ($f.FullName -like '*\tools\dev\fixture.ps1' -or $f.FullName -like '*\tests\fixture_safety_test.ps1') { continue }
        $rel = $f.FullName.Substring($script:RepoRoot.Length + 1)
        foreach ($m in [regex]::Matches((Get-Content -LiteralPath $f.FullName -Raw), '-Save\s+([A-Za-z0-9][A-Za-z0-9._-]*)')) {
            $n = $m.Groups[1].Value
            if (-not $uses.ContainsKey($n)) { $uses[$n] = New-Object System.Collections.Generic.HashSet[string] }
            [void]$uses[$n].Add($rel)
        }
    }
    return $uses
}

# ---- save folders (read only) ---------------------------------------------------------------------------------------------
function Get-Account([string]$saveDir, [string]$want) {
    # the account folder of a save tree (the game's <uid>.work.<n> scratch folders are not accounts); ambiguity is an error
    $accs = @(Get-ChildItem -LiteralPath (Join-Path $saveDir 'account') -Directory -Force -ErrorAction SilentlyContinue | Where-Object { $_.Name -notlike '*.work.*' } | ForEach-Object { $_.Name })
    if ($want) {
        if ($accs -notcontains $want) { throw "no account folder $want under $saveDir\account (found: $($accs -join ', '))" }
        return $want
    }
    if ($accs.Count -eq 0) { throw "no account folder under $saveDir\account" }
    if ($accs.Count -gt 1) { throw "$saveDir\account has $($accs.Count) account folders ($($accs -join ', ')): name one with -Account <uid>" }
    return $accs[0]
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

function Test-Name([string]$n) { if ($n -notmatch '^[a-z0-9][a-z0-9-]*$') { throw "fixture name '$n': lowercase letters, digits and '-' only" } }

$rows = Read-Manifest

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
            foreach ($d in Get-ChildItem -LiteralPath $fxRoot -Directory -Force) { if ($known -notcontains $d.Name) { "$($d.Name): folder without a manifest row" } }
        }
    }
    'check' {
        $bad = 0
        foreach ($r in $rows) {
            $save = Join-Path $fxRoot "$($r.name)\save"
            if (-not (Test-Path -LiteralPath $save)) { "FAIL $($r.name): no folder $save"; $bad++; continue }
            try {
                $want = if ($r.account) { ($r.account -split '\+')[0] } else { '' }
                $uid = Get-Account $save $want
                if ($r.account -and $want -ne $uid) { "FAIL $($r.name): account folder $uid, manifest says $($r.account)"; $bad++ }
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
            if ($known -notcontains $kv.Key -and $kv.Key -ne 'title-fixture') { "FAIL -Save $($kv.Key) is not in $manifest (used by: $(($kv.Value | Sort-Object) -join ', '))"; $bad++ }
        }
        if ($bad) { "fixture check: $bad failure(s)"; exit 1 }
        "fixture check: OK ($($rows.Count) fixtures)"
    }
    'capture' {
        $name = $Names[0]; Test-Name $name
        if (-not $Slot) { throw 'capture needs -Slot (00, 00a, 01, 02)' }
        $stem = if ($Slot -match '^\d$') { "0$Slot" } else { $Slot }
        Initialize-Confinement
        $src = if ($From) { $From } else { Join-Path $Install 'save' }
        $uid = Get-Account $src $Account
        $sdir = Join-Path $src "account\$uid"
        foreach ($f in "bfsgame$stem.sav", "bfsgame$stem.tmb", 'bfssystem.sav') {
            if (-not (Test-Path -LiteralPath (Join-Path $sdir $f))) { throw "source lacks $f in $sdir" }
        }
        $st = New-Stage $name
        try {
            $ddir = Join-Path $st.tmp "save\account\$uid"
            New-Item -ItemType Directory -Force -Path $ddir | Out-Null
            Copy-Item -LiteralPath (Join-Path $sdir "bfsgame$stem.sav") -Destination (Join-Path $ddir 'bfsgame00.sav')
            Copy-Item -LiteralPath (Join-Path $sdir "bfsgame$stem.tmb") -Destination (Join-Path $ddir 'bfsgame00.tmb')
            Copy-Item -LiteralPath (Join-Path $sdir 'bfssystem.sav') -Destination $ddir
            Copy-Meta $src (Join-Path $st.tmp 'save') $uid
            Publish-Stage $st
        } catch { Remove-Stage $st; throw }
        $stamp = (Get-Item -LiteralPath (Join-Path $sdir "bfsgame$stem.sav")).LastWriteTime.ToString('yyyy-MM-dd HH:mm')
        Write-Manifest (Set-Row $rows (New-Row $name 'slot' "bfsgame$stem (saved $stamp)" $uid))
        "captured $name from bfsgame$stem (account $uid) -> $($st.dst)\save\account\$uid\bfsgame00.sav (slot 1 in the load menu); manifest row written"
    }
    'compose' {
        $name = $Names[0]; Test-Name $name
        $parts = @($Names | Select-Object -Skip 1)
        if ($parts.Count -lt 1 -or $parts.Count -gt 3) { throw 'compose takes 1-3 part fixtures (slots 00, 01, 02)' }
        if ($parts -contains $name) { throw "part $name is the target itself" }
        Initialize-Confinement
        # validate every part before anything is written
        $pinfo = @()
        foreach ($pn in $parts) {
            Test-Name $pn
            $p = $rows | Where-Object { $_.name -eq $pn }
            if (-not $p -or $p.kind -ne 'slot') { throw "part $pn is not a single-slot fixture in the manifest" }
            $psave = Join-Path $fxRoot "$pn\save"
            if (-not (Test-Path -LiteralPath $psave)) { throw "part $pn has no folder $psave" }
            $uid = Get-Account $psave
            $pdir = Join-Path $psave "account\$uid"
            foreach ($f in 'bfsgame00.sav', 'bfsgame00.tmb', 'bfssystem.sav') { if (-not (Test-Path -LiteralPath (Join-Path $pdir $f))) { throw "part $pn lacks $f" } }
            $pinfo += [pscustomobject]@{ save = $psave; uid = $uid; dir = $pdir }
        }
        $uids = @($pinfo | ForEach-Object { $_.uid } | Select-Object -Unique)
        if ($uids.Count -gt 1 -and -not $MixAccounts) { throw "parts belong to different accounts ($($uids -join ', ')); every slot would go into $($uids[0])'s folder: pass -MixAccounts to do that" }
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
        Write-Manifest (Set-Row $rows (New-Row $name 'composed' ($parts -join ' + ') ($uids -join '+')))
        "composed $name from $($parts -join ', ') (account $($uids -join '+')); manifest row written"
    }
    'add' {
        $name = $Names[0]; Test-Name $name
        $save = Join-Path $fxRoot "$name\save"
        if (-not (Test-Path -LiteralPath $save)) { throw "no folder $save" }
        Write-Manifest (Set-Row $rows (New-Row $name 'whole' 'copy of the user save folder' (Get-Account $save $Account)))
        "registered $name"
    }
}
