# Safety test of tools\dev\fixture.ps1 (issue 0048). Everything happens in a scratch tree under $env:TEMP: a fake -Install with fake
# saves, a scratch manifest (-Manifest; the committed tests\fixtures.tsv is only hashed, never written) and -Protect naming the fake
# install as "the real one". One case per review finding: deletes never go through a junction (inner junction), -Force replace is
# rename-based (a held handle makes it fail with the old fixture intact), compose refuses mixed accounts, confinement compares real
# paths (junction above -Install, a junction under another name, a protected save that is itself a junction, a junction target or
# work\fixtures), capture refuses an ambiguous account. Prints ok / FAIL per check, exit 1 on a failure.
# Run: powershell -File tests\fixture_safety_test.ps1
$ErrorActionPreference = 'Continue'
$repoMan = Join-Path $PSScriptRoot 'fixtures.tsv'; $manHash = (Get-FileHash -LiteralPath $repoMan).Hash
$fx = Join-Path $PSScriptRoot '..\tools\dev\fixture.ps1'
$S = Join-Path $env:TEMP ('fxt-safety-' + [guid]::NewGuid().ToString('N').Substring(0, 8))
$links = New-Object System.Collections.Generic.List[string]
$handles = @()
$script:fail = 0

function Check($ok, [string]$what) {
    if ($ok) { "ok   $what" } else { "FAIL $what"; $script:fail++ }
    if ($r -and $r.code -ne 0) { "       ($(($r.out -split "`n")[0].Trim()))" }  # the refusal reason, to see which rule refused
}
function Link([string]$at, [string]$to) { cmd /c mklink /J "$at" "$to" | Out-Null; $links.Add($at) }
function Mk([string]$uid, [string]$dir) {
    $d = "$dir\account\$uid"; New-Item -ItemType Directory -Force $d | Out-Null
    foreach ($f in 'bfsgame00.sav', 'bfsgame01.sav', 'bfssystem.sav', 'bfsgame00.tmb', 'bfsgame01.tmb') { Set-Content "$d\$f" "$uid-$f" }
    Set-Content "$dir\account\$uid.meta" m; New-Item -ItemType Directory -Force "$dir\app0100f3400332c000\account" | Out-Null
    Set-Content "$dir\app0100f3400332c000\account\$uid.meta" m
}
function Get-Entries([string]$dir) {
    # every entry below $dir, never following a junction (links are listed, not entered)
    foreach ($e in [IO.Directory]::GetFileSystemEntries($dir)) {
        $a = [IO.File]::GetAttributes($e); $e
        if (($a -band [IO.FileAttributes]::Directory) -and -not ($a -band [IO.FileAttributes]::ReparsePoint)) { Get-Entries $e }
    }
}
function Snap([string]$dir) { (Get-Entries $dir | Sort-Object | ForEach-Object { $_ + '=' + $(if (Test-Path -LiteralPath $_ -PathType Leaf) { (Get-FileHash -LiteralPath $_).Hash }) }) -join "`n" }
function Run([string[]]$a, [string]$prot) {
    if (-not $prot) { $prot = $I }
    $o = & powershell -NonInteractive -NoProfile -File $fx @a -Manifest $M -Protect $prot 2>&1
    return [pscustomobject]@{ code = $LASTEXITCODE; out = (($o | Out-String).Trim()) }
}
function Row([string]$name) { Get-Content -LiteralPath $M -Encoding UTF8 | Where-Object { -not $_.StartsWith('#') } | ConvertFrom-Csv -Delimiter "`t" | Where-Object { $_.name -eq $name } }
function Leftovers { @(Get-ChildItem -LiteralPath "$I\work\fixtures" -Force -Name | Where-Object { $_ -like '.*' }) }
function Body([string]$fxName, [string]$uid, [string]$slot) { Get-Content -LiteralPath "$I\work\fixtures\$fxName\save\account\$uid\bfsgame$slot.sav" }

try {
    $I = "$S\inst"; $M = "$S\fixtures.tsv"
    New-Item -ItemType Directory -Force "$I\work\fixtures", "$I\save_backups" | Out-Null
    Mk 'uida' "$I\save"; Mk 'uidb' "$S\other"; Mk 'uidc' "$S\multi"; Mk 'uidd' "$S\multi"
    Set-Content "$I\save_backups\keep.txt" keep
    Get-Content -LiteralPath $repoMan -Encoding UTF8 | Where-Object { $_.StartsWith('#') -or $_.StartsWith("name`t") } | Set-Content -LiteralPath $M -Encoding UTF8
    $saveSnap = Snap "$I\save"; $bakSnap = Snap "$I\save_backups"

    "--- capture"
    $r = Run @('capture', 'fx-a', '-Slot', '01', '-Install', $I); Check ($r.code -eq 0 -and (Row 'fx-a').account -eq 'uida') "capture fx-a, row account uida"
    $r = Run @('capture', 'fx-a2', '-Slot', '00', '-Install', $I); Check ($r.code -eq 0) "capture fx-a2"
    $r = Run @('capture', 'fx-b', '-Slot', '00', '-From', "$S\other", '-Install', $I); Check ($r.code -eq 0 -and (Row 'fx-b').account -eq 'uidb') "capture fx-b -From, row account uidb"

    "--- finding 6: more than one account folder"
    $r = Run @('capture', 'fx-m', '-Slot', '00', '-From', "$S\multi", '-Install', $I)
    Check ($r.code -ne 0 -and $r.out -match '-Account' -and -not (Test-Path "$I\work\fixtures\fx-m") -and -not (Row 'fx-m')) "two accounts without -Account: refused, nothing written"
    $r = Run @('capture', 'fx-m', '-Slot', '00', '-From', "$S\multi", '-Account', 'uidd', '-Install', $I)
    Check ($r.code -eq 0 -and (Row 'fx-m').account -eq 'uidd' -and (Body 'fx-m' 'uidd' '00') -eq 'uidd-bfsgame00.sav') "-Account uidd: captured, row account uidd"

    "--- finding 5: confinement by real path"
    $r = Run @('capture', 'fx-c', '-Slot', '01', '-Install', "$I\save"); Check ($r.code -ne 0) "-Install inside save: refused"
    $r = Run @('capture', 'fx-c', '-Slot', '01', '-Install', "$I\save_backups"); Check ($r.code -ne 0) "-Install inside save_backups: refused"
    Link "$S\above" "$I\save"
    $r = Run @('capture', 'fx-c', '-Slot', '01', '-From', "$I\save", '-Install', "$S\above\x"); Check ($r.code -ne 0) "junction above -Install (into save): refused"
    Link "$S\renamed" "$I\save"
    $r = Run @('capture', 'fx-c', '-Slot', '01', '-From', "$I\save", '-Install', "$S\renamed"); Check ($r.code -ne 0) "-Install is a junction to save under another name: refused"
    New-Item -ItemType Directory -Force "$S\prot", "$S\vault" | Out-Null; Mk 'uidv' "$S\vault"; Link "$S\prot\save" "$S\vault"; $vaultSnap = Snap "$S\vault"
    $r = Run @('capture', 'fx-c', '-Slot', '01', '-From', "$I\save", '-Install', "$S\vault") "$S\prot"
    Check ($r.code -ne 0 -and $r.out -match 'protected' -and (Snap "$S\vault") -eq $vaultSnap) "protected save is a junction (no 'save' in the real path): refused by real-path compare, vault unchanged"
    Link "$I\work\fixtures\evil" "$I\save"
    $r = Run @('capture', 'evil', '-Slot', '01', '-Force', '-Install', $I); Check ($r.code -ne 0) "target is a junction to save, -Force: refused"
    $J = "$S\inst2"; New-Item -ItemType Directory -Force "$J\work", "$S\elsewhere" | Out-Null; Link "$J\work\fixtures" "$S\elsewhere"
    $r = Run @('capture', 'fx-d', '-Slot', '01', '-From', "$I\save", '-Install', $J)
    Check ($r.code -ne 0 -and @(Get-ChildItem -Force "$S\elsewhere").Count -eq 0) "work\fixtures is a junction: refused, its target empty"
    $r = $null; Check ((Snap "$I\save") -eq $saveSnap) "fake save unchanged after the confinement cases"

    "--- finding 1: never delete through a junction inside a fixture"
    Link "$I\work\fixtures\fx-a\save\lnk" "$I\save"
    $r = Run @('capture', 'fx-a', '-Slot', '00', '-Force', '-Install', $I)
    Check ($r.code -ne 0 -and $r.out -match 'junction' -and (Body 'fx-a' 'uida' '00') -eq 'uida-bfsgame01.sav' -and (Leftovers).Count -eq 0) "inner junction, -Force: refused before anything moved, fx-a unchanged, no temp left"
    $r = $null; Check ((Snap "$I\save") -eq $saveSnap) "fake save unchanged after the inner-junction case"
    cmd /c rmdir "$I\work\fixtures\fx-a\save\lnk"; [void]$links.Remove("$I\work\fixtures\fx-a\save\lnk")

    "--- finding 4: compose refuses mixed accounts"
    $r = Run @('compose', 'fx-ab', 'fx-a', 'fx-b', '-Install', $I)
    Check ($r.code -ne 0 -and $r.out -match 'MixAccounts' -and -not (Test-Path "$I\work\fixtures\fx-ab") -and (Leftovers).Count -eq 0) "uida + uidb: refused, nothing written"
    $r = Run @('compose', 'fx-ab', 'fx-a', 'fx-b', '-MixAccounts', '-Install', $I)
    $accs = @(Get-ChildItem "$I\work\fixtures\fx-ab\save\account" -Directory -Name)
    Check ($r.code -eq 0 -and (Row 'fx-ab').account -eq 'uida+uidb' -and ($accs -join ',') -eq 'uida' -and (Body 'fx-ab' 'uida' '01') -eq 'uidb-bfsgame00.sav') "-MixAccounts: one account folder uida, slot 01 from fx-b, row account uida+uidb"
    $r = Run @('compose', 'fx-same', 'fx-a', 'fx-a2', '-Install', $I)
    Check ($r.code -eq 0 -and (Row 'fx-same').account -eq 'uida') "same account: composed, row account uida"
    $r = Run @('compose', 'fx-a', 'fx-a', '-Install', $I); Check ($r.code -ne 0) "compose into a part: refused"
    $r = Run @('compose', 'fx-x', 'fx-a', 'nope', '-Install', $I); Check ($r.code -ne 0 -and -not (Test-Path "$I\work\fixtures\fx-x")) "unknown part: refused, nothing written"

    "--- finding 2: -Force replace by rename"
    $r = Run @('compose', 'fx-same', 'fx-a2', 'fx-a', '-Force', '-Install', $I)
    Check ($r.code -eq 0 -and (Body 'fx-same' 'uida' '00') -eq 'uida-bfsgame00.sav' -and (Leftovers).Count -eq 0) "replace: new content in place, no .tmp / .old left"
    $before = Snap "$I\work\fixtures\fx-same"
    $h = [IO.File]::Open("$I\work\fixtures\fx-same\save\account\uida\bfsgame01.sav", 'Open', 'Read', 'Read'); $handles += $h
    $r = Run @('compose', 'fx-same', 'fx-a', 'fx-a2', '-Force', '-Install', $I)
    $h.Close()
    Check ($r.code -ne 0 -and (Snap "$I\work\fixtures\fx-same") -eq $before -and (Leftovers).Count -eq 0) "held handle makes the rename fail: old fixture intact, no .tmp / .old left"
    $r = Run @('compose', 'fx-same', 'fx-a', 'nope', '-Force', '-Install', $I); Check ($r.code -ne 0 -and (Snap "$I\work\fixtures\fx-same") -eq $before) "failed compose with -Force: old fixture intact"

    "--- finding 3 and the end state"; $r = $null
    Check ((Snap "$I\save") -eq $saveSnap -and (Snap "$I\save_backups") -eq $bakSnap) "fake save and save_backups unchanged"
    Check ((Get-FileHash -LiteralPath $repoMan).Hash -eq $manHash) "committed tests\fixtures.tsv not written"
} finally {
    foreach ($h in $handles) { $h.Close() }
    foreach ($l in $links) { if (Test-Path -LiteralPath $l) { cmd /c rmdir "$l" } }
    # delete the scratch tree only when no link is left in it (Remove-Item -Recurse would follow one)
    $left = @(Get-Entries $S | Where-Object { [IO.File]::GetAttributes($_) -band [IO.FileAttributes]::ReparsePoint })
    if ($left.Count) { "scratch tree kept (links left: $($left -join ', ')): $S"; $script:fail++ } else { Remove-Item -LiteralPath $S -Recurse -Force }
}
if ($script:fail) { "fixture safety test: $($script:fail) failure(s)"; exit 1 }
"fixture safety test: OK"
