# Safety test of tools\dev\fixture.ps1 (issue 0048): a scratch -Install with fake save trees under $env:TEMP; shows the refusals
# (-Install inside save / save_backups, a junction target, a junction parent, compose with bad parts) and that nothing is left behind.
# It writes rows into tests\fixtures.tsv while it runs and restores the file at the end. Run: powershell -File tests\fixture_safety_test.ps1
$ErrorActionPreference='Continue'
$man = Join-Path $PSScriptRoot 'fixtures.tsv'; $manBak = Get-Content -Raw -Encoding UTF8 $man
$S = Join-Path $env:TEMP 'fxt-safety'; New-Item -ItemType Directory -Force $S | Out-Null  # scratch -Install with fake saves: nothing real is touched
$fx = Join-Path $PSScriptRoot '..\tools\dev\fixture.ps1'
function Mk($uid,$dir){ $d="$dir\account\$uid"; New-Item -ItemType Directory -Force $d | Out-Null
 foreach($f in 'bfsgame00.sav','bfsgame01.sav','bfssystem.sav','bfsgame00.tmb','bfsgame01.tmb'){ Set-Content "$d\$f" "$uid-$f" }
 Set-Content "$dir\account\$uid.meta" m; New-Item -ItemType Directory -Force "$dir\app0100f3400332c000\account" | Out-Null; Set-Content "$dir\app0100f3400332c000\account\$uid.meta" m }
$I="$S\inst"; New-Item -ItemType Directory -Force "$I\work\fixtures","$I\save_backups" | Out-Null
Mk 'uidA' "$I\save"; Mk 'uidB' "$S\other"; Set-Content "$I\save_backups\keep.txt" keep
function Run($t){ $o = & powershell -NonInteractive -File $fx @t 2>&1; ($o | Out-String).Trim() -split "`n" | Select-Object -First 3 }
"--- capture a (uidA), b (uidB via -From)"
Run @('capture','fx-a','-Slot','01','-Install',$I)
Run @('capture','fx-b','-Slot','00','-From',"$S\other",'-Install',$I)
"--- install inside save"
Run @('capture','fx-c','-Slot','01','-Install',"$I\save")
Run @('capture','fx-c','-Slot','01','-Install',"$I\save_backups")
"--- junction target"
cmd /c mklink /J "$I\work\fixtures\evil" "$I\save" | Out-Null
Run @('capture','evil','-Slot','01','-Force','-Install',$I)
"save intact: $(Test-Path "$I\save\account\uidA\bfsgame01.sav")"
"--- junction parent (work\fixtures is a junction)"
$J="$S\inst2"; New-Item -ItemType Directory -Force "$J\work","$S\elsewhere" | Out-Null; cmd /c mklink /J "$J\work\fixtures" "$S\elsewhere" | Out-Null
Run @('capture','fx-d','-Slot','01','-From',"$I\save",'-Install',$J)
"elsewhere empty: $((Get-ChildItem "$S\elsewhere").Count -eq 0)"
"--- compose refusals leave nothing"
Run @('compose','fx-a','fx-a','-Install',$I)
Run @('compose','fx-x','fx-a','nope','-Install',$I)
Remove-Item "$I\work\fixtures\fx-b\save\account\uidB\bfsgame00.tmb"
Run @('compose','fx-y','fx-a','fx-b','-Install',$I)
Get-ChildItem "$I\work\fixtures" -Force | % Name
"--- good compose (a uidA + restored b uidB)"
Run @('capture','fx-b','-Slot','00','-From',"$S\other",'-Force','-Install',$I)
Run @('compose','fx-ab','fx-a','fx-b','-Install',$I)
Get-ChildItem "$I\work\fixtures\fx-ab" -Recurse -File | % { $_.FullName.Substring("$I\work\fixtures\fx-ab".Length) }
"--- -Force replace keeps old on failed compose"
Run @('compose','fx-ab','fx-a','nope','-Force','-Install',$I)
"fx-ab still there: $(Test-Path "$I\work\fixtures\fx-ab\save")"
"backups intact: $(Get-Content "$I\save_backups\keep.txt")"

[IO.File]::WriteAllText($man, $manBak, (New-Object Text.UTF8Encoding($false)))
foreach ($j in "$I\work\fixtures\evil", "$J\work\fixtures") { if (Test-Path $j) { cmd /c rmdir "$j" } }
Remove-Item -Recurse -Force $S -ErrorAction SilentlyContinue
