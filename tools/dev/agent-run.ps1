<#
.SYNOPSIS
  A timed game run of a branch's DLL in a sandbox: the only way an agent starts the game (docs/INVARIANTS.md rule 1).

.DESCRIPTION
  F:\Games\XB\work\sandbox\<topic>\ gets hard links to the install's exe, FFmpeg DLLs and Streamline (DLSS) package, a copy of the branch's
  xc1de_rt.dll, its own nxrt.ini (the install's, copied), its own save folder, pipeline cache and log. Game data
  (romfs, add-on content, shader cache) is read from the install, which is never written to. The run stops after
  -Seconds (only the process this script started is stopped) and a summary is printed and written as summary.json in
  the run folder.

  Refuses while any xc1de_boot.exe runs (the user's game or another agent's run). One run at a time machine-wide (a lock
  file), with the 25 s gap after the previous exit that the runtime's lazy unmapping needs.

.EXAMPLE
  powershell -File tools\dev\agent-run.ps1 -Seconds 60
  powershell -File tools\dev\agent-run.ps1 -Seconds 90 -Set xc1de.fps=120,debug.enabled=1 -Shots 600,1200
  powershell -File tools\dev\agent-run.ps1 -Seconds 60 -Unset nvn.mirror_capture,nvn.present_ahead   # run on the built-in defaults
  powershell -File tools\dev\agent-run.ps1 -Exe F:\Games\XB\work\measure\x\xc1de_boot.exe   # another build of the lifted code
  powershell -File tools\dev\agent-run.ps1 -Script tests\tt\title.tt -Save title-fixture -Seconds 300

.NOTES
  The sandbox nxrt.ini is empty (built-in defaults) unless -UserIni; summary.json records ini / ini_keys and a baseline
  run with any key in its ini FAILs. Sound is muted ([audio] volume = 0) unless -Sound is given.
  Verdict: FAIL on a crash, freeze, fatal or device-lost report, or no presented frames; otherwise PASS (errors in
  the log are counted and listed, not judged: compare with a baseline run). With -Script the testtools verdict
  (result.json) decides.
#>
param(
    [string]$Build = '',
    [string]$Topic = '',
    [int]$Seconds = 60,
    [string[]]$Set = @(),
    [string[]]$Unset = @(),
    [string]$Shots = '',
    [string]$Script = '',
    [string]$Save = '',
    [switch]$Headless,
    [switch]$DebugMode,
    [string]$Install = '',
    [string]$Exe = '',
    [switch]$Sound,
    [switch]$UserIni
)
. "$PSScriptRoot\common.ps1"

if (-not $Build) { $Build = Join-Path $script:RepoRoot 'build\rt' }
if (-not $Install) { $Install = $script:DefaultInstall }
$dll = Join-Path $Build 'xc1de_rt.dll'
if (-not (Test-Path -LiteralPath $dll)) { throw "no DLL at $dll (run tools\dev\build-dll.ps1)" }
$info = Get-BuildInfo $Build
if (-not $Topic) {
    $b = $info['branch']
    if (-not $b) { $b = (Get-GitInfo $script:RepoRoot).Branch }
    $Topic = ($b -replace '^feature/', '' -replace '[^A-Za-z0-9-]', '-')
}

$sandRoot = Join-Path $Install 'work\sandbox'
$box = Join-Path $sandRoot $Topic
$stamp = (Get-Date).ToString('yyyyMMdd-HHmmss')
$run = Join-Path $box "runs\$stamp"
New-Item -ItemType Directory -Force -Path $run | Out-Null

# ---- one run at a time, never beside the user's game ----
if (Test-GameRunning) { throw 'xc1de_boot.exe is already running (the user''s game or another run): not starting.' }
$lock = Join-Path $sandRoot '.lock'
$lastExit = Join-Path $sandRoot '.last-exit'
$fs = $null
try { $fs = [System.IO.File]::Open($lock, 'OpenOrCreate', 'ReadWrite', 'None') } catch { throw "another agent-run holds $lock" }
try {
    if (Test-Path -LiteralPath $lastExit) {
        $t = [datetime]::Parse((Get-Content -LiteralPath $lastExit -Raw).Trim())
        $wait = 25 - ((Get-Date) - $t).TotalSeconds
        if ($wait -gt 0) { Write-Host ("agent-run: waiting {0:n0} s after the previous run's exit" -f $wait); Start-Sleep -Seconds ([math]::Ceiling($wait)) }
    }
    if (Test-GameRunning) { throw 'xc1de_boot.exe started meanwhile: not starting.' }

    # ---- sandbox: links to the install's read-only files, copies of what a run writes ----
    $links = @('xc1de_boot.exe', 'xc1de_boot.names') + (Get-ChildItem -LiteralPath $Install -Filter '*.dll' | Where-Object { $_.Name -ne 'xc1de_rt.dll' } | ForEach-Object { $_.Name })
    foreach ($n in $links) {
        $src = Join-Path $Install $n
        $dst = Join-Path $box $n
        if (-not (Test-Path -LiteralPath $src)) { continue }
        if (Test-Path -LiteralPath $dst) { Remove-Item -LiteralPath $dst -Force }
        New-Item -ItemType HardLink -Path $dst -Target $src | Out-Null
    }
    # DLSS: the runtime looks for Streamline in upscalers\streamline\ beside the exe; hard links to the install's (read-only) package
    $slSrc = Join-Path $Install 'upscalers\streamline'
    if (Test-Path -LiteralPath $slSrc) {
        $slDst = Join-Path $box 'upscalers\streamline'
        New-Item -ItemType Directory -Force -Path $slDst | Out-Null
        foreach ($f in (Get-ChildItem -LiteralPath $slSrc -File)) {
            $dst = Join-Path $slDst $f.Name
            if (Test-Path -LiteralPath $dst) { Remove-Item -LiteralPath $dst -Force }
            New-Item -ItemType HardLink -Path $dst -Target $f.FullName | Out-Null
        }
    }
    # -Exe <path>: run another xc1de_boot.exe (local tooling, for A/B builds of the lifted code; the install's exe is not replaced)
    if ($Exe) {
        if (-not (Test-Path -LiteralPath $Exe)) { throw "no exe at $Exe" }
        $dst = Join-Path $box 'xc1de_boot.exe'
        Remove-Item -LiteralPath $dst -Force -ErrorAction SilentlyContinue
        Copy-Item -LiteralPath $Exe -Destination $dst -Force
        Write-Host "agent-run: exe $Exe"
    }
    Copy-Item -LiteralPath $dll -Destination (Join-Path $box 'xc1de_rt.dll') -Force
    $map = Join-Path $Build 'xc1de_rt.map'
    if (Test-Path -LiteralPath $map) { Copy-Item -LiteralPath $map -Destination (Join-Path $box 'xc1de_rt.map') -Force }
    # The sandbox ini is empty (every key at its built-in default; paths and the run's switches come from the environment
    # and -Set), so a run does not depend on what the user has tuned. -UserIni copies the install's nxrt.ini instead.
    if ($UserIni) { Copy-Item -LiteralPath (Join-Path $Install 'nxrt.ini') -Destination (Join-Path $box 'nxrt.ini') -Force }
    else { Set-Content -LiteralPath (Join-Path $box 'nxrt.ini') -Value '; agent-run baseline: built-in defaults (-UserIni inherits the install nxrt.ini)' -Encoding ascii }
    # -Unset sec.key,...: drop those keys from the sandbox copy of nxrt.ini (the install's is never written), to run with a key's built-in default
    if ($Unset.Count) {
        $drop = @(); foreach ($u in $Unset) { $drop += ($u -split ',') | ForEach-Object { $_.Trim().ToLower() } | Where-Object { $_ } }
        $sec = ''; $keep = @()
        foreach ($l in (Get-Content -LiteralPath (Join-Path $box 'nxrt.ini'))) {
            $t = $l.Trim()
            if ($t -match '^\[(.+)\]$') { $sec = $Matches[1].Trim() }
            elseif ($t -match '^([^=;#]+?)\s*=' -and ($drop -contains ("$sec.$($Matches[1])").ToLower())) { continue }
            $keep += $l
        }
        Set-Content -LiteralPath (Join-Path $box 'nxrt.ini') -Value $keep
        Write-Host "agent-run: dropped from the sandbox nxrt.ini: $($drop -join ', ')"
    }
    foreach ($n in @('controls.ini')) { Copy-Item -LiteralPath (Join-Path $Install $n) -Destination (Join-Path $box $n) -Force -ErrorAction SilentlyContinue }
    foreach ($n in @('pipeline_cache.bin', 'pipeline_keys.bin', 'shader_order.txt')) {
        $d = Join-Path $box $n
        if (-not (Test-Path -LiteralPath $d)) { Copy-Item -LiteralPath (Join-Path $Install $n) -Destination $d -ErrorAction SilentlyContinue }
    }
    $saveDir = Join-Path $box 'save'
    if ($Save) {
        $fx = $Save
        if (-not (Test-Path -LiteralPath $fx)) { $fx = Join-Path $Install "work\fixtures\$Save\save" }
        if (-not (Test-Path -LiteralPath $fx)) { throw "no save fixture $Save (expected $fx)" }
        if (Test-Path -LiteralPath $saveDir) { Remove-Item -LiteralPath $saveDir -Recurse -Force }
        Copy-Item -LiteralPath $fx -Destination $saveDir -Recurse
    }
    New-Item -ItemType Directory -Force -Path $saveDir, (Join-Path $box 'missing') | Out-Null
    # reports a previous run left beside the exe would be mistaken for this run's
    Get-ChildItem -LiteralPath $box -Filter 'xc1de_boot_*.txt' | Remove-Item -Force

    # ---- environment: launch.env, then what the launcher sets, then -Set ----
    $envs = Read-KeyValueFile (Join-Path $Install 'launch.env')
    $log = Join-Path $run 'nxrt.log'
    $envs['NXRT_LOG'] = $log
    $envs['NXRT_INI'] = Join-Path $box 'nxrt.ini'
    $envs['NXRT_FS_ROMFS'] = Join-Path $Install 'game\romfs'
    $envs['NXRT_FS_SAVE_DIR'] = $saveDir
    $envs['NXRT_NVN_SHADER_CACHE'] = Join-Path $Install 'shader_cache\spirv'
    $envs['NXRT_NVN_DUMP_MISSING'] = Join-Path $box 'missing'
    $envs['NXRT_AOC_DIR'] = Join-Path $Install 'game\dlc'
    $envs['NXRT_LAUNCHER_DIR'] = $Install
    # The shader cache is the install's, read only: no preload pack, because the runtime writes <cache>.preload.pack.new
    # beside the install's cache directory (nvn_shaders.cpp). The loose .spv files are read instead (a slower start).
    $envs['NXRT_NVN_SHADER_PACK'] = '0'
    $ini = Get-Content -LiteralPath (Join-Path $box 'nxrt.ini')
    $fps = $null; $lang = $null; $sec = ''
    foreach ($l in $ini) {
        $t = $l.Trim()
        if ($t -match '^\[(.+)\]$') { $sec = $Matches[1].Trim(); continue }
        if ($t -match '^([^=;#]+?)\s*=\s*(.*)$') {
            if ($sec -eq 'xc1de' -and $Matches[1] -eq 'fps') { $fps = $Matches[2].Trim() }
            if ($sec -eq 'system' -and $Matches[1] -eq 'language') { $lang = $Matches[2].Trim() }
        }
    }
    # Muted unless -Sound: the runs need no audio (the sink still runs, so timing is unchanged); -Set audio.volume=... wins.
    if (-not $Sound) { $envs['NXRT_AUDIO_VOLUME'] = '0' }
    $sets = @()
    foreach ($s in $Set) { $sets += ($s -split ',') }
    foreach ($s in $sets) {
        if ($s -match '^\s*([A-Za-z0-9_]+)\.([A-Za-z0-9_]+)\s*=(.*)$') {
            if ($Matches[1] -eq 'xc1de' -and $Matches[2] -eq 'fps') { $fps = $Matches[3].Trim() }
            $envs[("NXRT_{0}_{1}" -f $Matches[1], $Matches[2]).ToUpper()] = $Matches[3].Trim()
        } elseif ($s.Trim()) { throw "bad -Set entry (want section.key=value): $s" }
    }
    # [xc1de] fps -> the two switches, as the launcher's fps_env_for_dir does
    $hz = '60'; $xf = '60'
    if ($fps -eq '0' -or $fps -eq '30') { $xf = '0'; $hz = '30' }
    elseif ($fps -match '^\d+$' -and [int]$fps -ge 31 -and [int]$fps -le 240) { $xf = $fps; $hz = $fps }
    $envs['NXRT_XC1DE_FPS'] = $xf
    $envs['NXRT_NVN_PRESENT_INTERVAL_HZ'] = $hz
    if ($lang) { $envs['NXRT_SYSTEM_LANGUAGE'] = $lang }
    if ($DebugMode -or $Shots) { $envs['NXRT_DEBUG_ENABLED'] = '1' }
    if ($Shots) { $envs['NXRT_NVN_SHOT_FRAMES'] = $Shots; $envs['NXRT_NVN_SHOT_DIR'] = Join-Path $run 'shots' }
    if ($Script) {
        $envs['NXRT_TEST_SCRIPT'] = (Resolve-Path $Script).Path
        $envs['NXRT_TEST_FRAME_SOURCE'] = 'tick'
        $envs['NXRT_TEST_OUT'] = Join-Path $run 'test'
        $envs['NXRT_TEST_SHOT_DIR'] = Join-Path $run 'shots'
    }

    $exefs = Join-Path $Install 'build\exefs-patched'
    if (-not ((Test-Path (Join-Path $exefs 'm3_state.json')) -and (Test-Path (Join-Path $exefs 'main')))) { $exefs = Join-Path $Install 'exefs' }
    $gfx = 'window'
    if ($Headless) { $gfx = 'headless' }

    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = Join-Path $box 'xc1de_boot.exe'
    $psi.Arguments = ('--exefs "{0}" --link host --gfx {1} --log "{2}"' -f $exefs, $gfx, $log)
    $psi.WorkingDirectory = $box
    $psi.UseShellExecute = $false
    $psi.RedirectStandardError = $true
    $psi.RedirectStandardOutput = $true
    foreach ($k in $envs.Keys) { $psi.EnvironmentVariables[$k] = [string]$envs[$k] }
    ($envs.GetEnumerator() | ForEach-Object { "$($_.Key)=$($_.Value)" }) | Set-Content -LiteralPath (Join-Path $run 'env.txt') -Encoding ascii

    Write-Host ("agent-run: {0} @ {1} in {2}, {3} s" -f $info['branch'], $info['commit'], $box, $Seconds)
    $p = [System.Diagnostics.Process]::Start($psi)
    $errTask = $p.StandardError.ReadToEndAsync()
    $outTask = $p.StandardOutput.ReadToEndAsync()
    $exited = $p.WaitForExit($Seconds * 1000)
    $stopped = $false
    if (-not $exited) { $p.Kill(); $p.WaitForExit(); $stopped = $true }
    $code = $p.ExitCode
    Set-Content -LiteralPath (Join-Path $run 'stderr.txt') -Value $errTask.Result
    Set-Content -LiteralPath (Join-Path $run 'stdout.txt') -Value $outTask.Result
    (Get-Date).ToString('o') | Set-Content -LiteralPath $lastExit
} finally {
    if ($fs) { $fs.Close() }
}

# ---- summary ----
$reports = @()
foreach ($f in Get-ChildItem -LiteralPath $box -Filter 'xc1de_boot_*.txt') {
    Move-Item -LiteralPath $f.FullName -Destination (Join-Path $run $f.Name) -Force
    $reports += $f.Name
}
$errors = @(); $warnCount = 0; $hitch = @(); $stampLine = ''
if (Test-Path -LiteralPath $log) {
    foreach ($l in Get-Content -LiteralPath $log) {
        if ($l -match '^\[\s*[\d.]+ E ') { $errors += $l }
        elseif ($l -match '^\[\s*[\d.]+ W ') { $warnCount++ }
        if ($l -match '\] hitch: (\d+) frames in ') { $hitch += $l }
        if (-not $stampLine -and $l -match 'build stamp: ') { $stampLine = $l }
    }
}
$frames = 0
foreach ($h in $hitch) { if ($h -match 'hitch: (\d+) frames in') { $frames += [int]$Matches[1] } }
$distinctErr = $errors | ForEach-Object { ($_ -replace '^\[[^\]]*\]\s*', '') -replace '0x[0-9a-fA-F]+', '0x?' -replace '\d+', 'N' } | Group-Object | Sort-Object Count -Descending | Select-Object -First 10
$missing = @(Get-ChildItem -LiteralPath (Join-Path $box 'missing') -File -Recurse -ErrorAction SilentlyContinue).Count
$test = $null
$resultJson = Join-Path $run 'test\result.json'
if (Test-Path -LiteralPath $resultJson) { $test = Get-Content -LiteralPath $resultJson -Raw | ConvertFrom-Json }

$iniKeys = @(Get-Content -LiteralPath (Join-Path $box 'nxrt.ini') | Where-Object { $_.Trim() -match '^[^;#\[=][^=]*=' }).Count
$iniMode = 'baseline'; if ($UserIni) { $iniMode = 'user' }
$verdict = 'PASS'; $why = @()
if (-not $UserIni -and $iniKeys -gt 0) { $verdict = 'FAIL'; $why += "baseline run has $iniKeys keys in its nxrt.ini (the user's ini leaked in)" }
if ($reports.Count) { $verdict = 'FAIL'; $why += "reports: $($reports -join ', ')" }
if ($frames -eq 0) { $verdict = 'FAIL'; $why += 'no presented frames (no hitch summary in the log)' }
if (-not $stopped -and -not $Script) { $verdict = 'FAIL'; $why += "the game exited by itself after less than $Seconds s (code $code)" }
if ($test) {
    if ($test.verdict -ne 'pass') { $verdict = 'FAIL'; $why += "testtools verdict: $($test.verdict) (exit $($test.exit_code))" }
} elseif ($Script) { $verdict = 'FAIL'; $why += 'no testtools result.json' }

$summary = [ordered]@{
    verdict = $verdict; why = $why; branch = $info['branch']; commit = $info['commit']; dirty = $info['dirty']
    seconds = $Seconds; stopped_by_script = $stopped; exit_code = $code; frames = $frames
    last_hitch = ($hitch | Select-Object -Last 2); errors = $errors.Count; warnings = $warnCount
    top_errors = @($distinctErr | ForEach-Object { "$($_.Count)x $($_.Name)" }); missing_shader_files = $missing
    ini = $iniMode; ini_keys = $iniKeys; reports = $reports; run_dir = $run; log = $log; sets = $sets
}
$summary | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $run 'summary.json') -Encoding utf8
Write-Host ''
Write-Host "agent-run: $verdict  ($run)"
foreach ($w in $why) { Write-Host "  - $w" }
Write-Host ("  frames {0}, errors {1}, warnings {2}, missing-shader files {3}" -f $frames, $errors.Count, $warnCount, $missing)
foreach ($h in ($hitch | Select-Object -Last 1)) { Write-Host ("  " + ($h -replace '^\[[^\]]*\]\s*', '')) }
foreach ($e in $summary.top_errors) { Write-Host "  E $e" }
if ($verdict -ne 'PASS') { exit 1 }
