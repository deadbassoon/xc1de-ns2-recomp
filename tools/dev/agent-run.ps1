<#
.SYNOPSIS
  A timed game run of a branch's DLL in a sandbox: the only way an agent starts the game (docs/INVARIANTS.md rule 1).

.DESCRIPTION
  F:\Games\XB\work\sandbox\<topic>\ gets hard links to the install's exe, FFmpeg DLLs and Streamline (DLSS) package, a copy of the branch's
  xc1de_rt.dll, its own nxrt.ini (the install's, copied), its own save folder, pipeline cache and log. Game data
  (romfs, add-on content, shader cache) is read from the install, which is never written to. The run stops after
  -Seconds (only the process this script started is stopped) and a summary is printed and written as summary.json in
  the run folder.

  Refuses while any xc1de_boot.exe runs (the user's game or another agent's run).  -Wait <s> waits for another run and for a sandbox game to end (never for a game outside work\sandbox: the user's). One run at a time machine-wide (a lock
  file), with the 25 s gap after the previous exit that the runtime's lazy unmapping needs.
  Before each run, under the lock, tools\dev\sandbox-prune.ps1 removes runs older than 3 days, sandboxes unused as long, and the oldest
  runs while the drive has under 60 GB free (issue 0085); a run refuses to start with under 10 GB free.

.EXAMPLE
  powershell -File tools\dev\agent-run.ps1 -Seconds 60
  powershell -File tools\dev\agent-run.ps1 -Seconds 90 -Set xc1de.fps=120,debug.enabled=1 -Shots 600,1200
  powershell -File tools\dev\agent-run.ps1 -Seconds 60 -Unset nvn.mirror_capture,nvn.present_ahead   # run on the built-in defaults
  powershell -File tools\dev\agent-run.ps1 -Exe F:\Games\XB\work\measure\x\xc1de_boot.exe   # another build of the lifted code
  powershell -File tools\dev\agent-run.ps1 -Script tests\tt\title.tt -Save title-fixture -Seconds 300

.NOTES
  The sandbox nxrt.ini is tests\ini\reference.ini (the test machine's setup) unless -UserIni (the install's). Keys of the
  ini, -Set, -SetIni and -Unset must be in config/keys.tsv: unknown ones refuse the run (with -UserIni: a warning).
  -Set goes through the environment, which wins over the ini and over a change made during the run (a script's @config, the F1 page):
  to test "saved, then changed in game" use -SetIni. summary.json
  "settings" lists every key that differs from its default with its source. Sound is muted ([audio] volume = 0) unless -Sound is given.
  Verdict: FAIL on a crash, freeze, fatal or device-lost report, or no presented frames; otherwise PASS (errors in
  the log are counted and listed, not judged: compare with a baseline run). With -Script the testtools verdict
  (result.json) decides.
  Window: a run has none unless it needs one (-Window, -Windowed, -Hdr, a script with a '# needs: window' line): nothing appears on the desktop and no monitor
  is needed. A window goes on a temporary virtual display (issue 0127; the driver that comes with Apollo), beside the real ones and without the keyboard focus;
  -Desktop puts it on the real desktop. Not covered without a window: swapchain, vsync, automatic HDR, frame generation, capture by OBS, frame rates to quote.
  HDR: the sandbox gets the same [hdr] settings as play (controls.ini is copied, reference.ini has mode = auto), but the output is
  decided by the display the window opens on: summary.json "output" quotes the runtime's HDR and swapchain lines. -Hdr asks the game for HDR
  and switches HDR on for the virtual display (never for a real one: with -Desktop, turn the HDR monitor on, as the primary one, first); it
  adds a "why" line when the run was SDR all the same, without changing the verdict.
  -Strip N: frame strip (docs/DIAGNOSTICS.md): the run folder gets strip\strip.raw and the scan result in summary.json "strip";
  "strip_singles" counts isolated one-frame flags (small explosions, issue 0073), triplets in strip\singles; "strip_peaks" counts
  peaks (bursts included: >= 300 px and >= 2x both neighbours), per-frame counts and triplets in strip\peaks.
  summary.json (UTF-8, no BOM): "commit" / "dirty" come from build-info.txt beside the DLL as it is copied (after any -Wait),
  "head" is the build tree's HEAD then (a warning when they differ); "exited_at_limit" is a game that exited by itself as the
  -Seconds limit ran out (not killed, not a failure); "external_capture" lists obs64 / obs32 / GameSentenceMiner seen running
  at the start or the end of the run (a warning line: perf numbers taken under a capture are not clean).
#>
param(
    [string]$Build = '',
    [string]$Topic = '',
    [int]$Seconds = 60,
    [string[]]$Set = @(),
    [string[]]$Unset = @(),
    [string[]]$SetIni = @(),   # sec.key=value,...: saved settings in the sandbox's nxrt.ini, as the launcher and the F1 page write them
    [string]$Shots = '',
    [string]$Script = '',
    [string]$Save = '',
    [switch]$Headless,   # the default since issue 0116: no window, needs no monitor
    [switch]$Window,     # a real window on the desktop: frame rates, vsync, HDR, frame generation, OBS (-Windowed, -Hdr and a script with a '# needs: window' line take one by themselves)
    [switch]$DebugMode,
    [string]$Install = '',
    [string]$Exe = '',
    [switch]$Sound,
    [int]$Wait = 0,    # seconds to wait for another run's lock and for a sandbox game to end (0: refuse at once)
    [switch]$Windowed,   # the sandbox controls.ini gets [display] window_mode = windowed, so [gfx] window_width/height size a real window (the install's borderless takes the desktop size)
    [int]$Strip = 0,     # [shot] strip = N: every Nth presented frame read back small without a GPU wait (issue 0091); scanned after the run by tools\dev\strip_scan.py
    [string]$DisplayMode = '',   # WxH@Hz of the virtual display, e.g. 3840x2160@120 (default: the primary monitor's, which changes when the user's screen is off)
    [switch]$Desktop,    # a run with a window puts it on the real desktop instead of a temporary virtual display (issue 0127)
    [switch]$Hdr,        # run with the user's HDR setup ([hdr] mode = auto); says so in the summary when the window did not land on an HDR display (issue 0091)
    [switch]$UserIni   # run on the install's nxrt.ini instead of tests\ini\reference.ini
)
. "$PSScriptRoot\common.ps1"

$scriptWindow = $Script -and (Test-Path -LiteralPath $Script) -and [bool](Select-String -LiteralPath $Script -Pattern '^#\s*needs:\s*window' -Quiet)
$needsWindow = $Window -or $Windowed -or $Hdr -or $scriptWindow
if ($DisplayMode -and $DisplayMode -notmatch '^\d+x\d+@\d+$') { throw "-DisplayMode wants WxH@Hz, e.g. 3840x2160@120, not '$DisplayMode'" }
if ($Headless -and ($Window -or $Windowed -or $Hdr)) { throw '-Headless does not go with -Window, -Windowed or -Hdr' }
if (-not $needsWindow) { $Headless = $true }
$virtual = (-not $Headless) -and (-not $Desktop)
if ($Headless) { $display = 'none (headless)'; Write-Host "agent-run: display: $display" }

if (-not $Build) { $Build = Join-Path $script:RepoRoot 'build\rt' }
if (-not $Install) { $Install = $script:DefaultInstall }
$dll = Join-Path $Build 'xc1de_rt.dll'
if (-not (Test-Path -LiteralPath $dll)) { throw "no DLL at $dll (run tools\dev\build-dll.ps1)" }
$info = Get-BuildInfo $Build
if (-not $Topic) {
    # the calling worktree's branch (this script's repo), not the build's: -Build <other tree>\build\rt would file the run under that tree's topic
    $b = ''
    try { $b = (Get-GitInfo $script:RepoRoot).Branch } catch { }
    if (-not $b -or $b -eq 'HEAD') { $b = $info['branch'] }
    if (-not $b) { $b = 'detached' }
    $Topic = ($b -replace '^feature/', '' -replace '[^A-Za-z0-9-]', '-')
    if (-not $Topic) { $Topic = 'detached' }
}

# ---- key check: every key of the ini, -Set and -Unset must exist in the runtime's registry (config/keys.tsv) ----
$known = Get-KnownKeys $script:RepoRoot
$refIni = Join-Path $script:RepoRoot 'tests\ini\reference.ini'
if ($UserIni) { $srcIni = Join-Path $Install 'nxrt.ini' } else { $srcIni = $refIni }
$unknown = @(Get-IniKeys $srcIni | Where-Object { -not $known.Contains($_) })
if ($unknown.Count) {
    if ($UserIni) { Write-Warning ("the install's nxrt.ini has keys the runtime does not know (ignored by it): " + ($unknown -join ', ')) }
    else { throw ("tests\ini\reference.ini has unknown keys: " + ($unknown -join ', ')) }
}
$badArgs = @()
$iniSet = @()
foreach ($s0 in $SetIni) { foreach ($e in ($s0 -split ',')) {
    if ($e -notmatch '^\s*([A-Za-z0-9_]+)\.([A-Za-z0-9_]+)\s*=(.*)$') { throw "bad -SetIni entry (want section.key=value): $e" }
    $iniSet += [pscustomobject]@{ Section = $Matches[1]; Key = $Matches[2]; Value = $Matches[3].Trim() }
    if (-not $known.Contains("$($Matches[1]).$($Matches[2])".ToLower())) { $badArgs += "-SetIni $($Matches[1]).$($Matches[2])" }
} }
foreach ($s0 in $Set) { foreach ($e in ($s0 -split ',')) { if ($e -match '^\s*([A-Za-z0-9_]+\.[A-Za-z0-9_]+)\s*=' -and -not $known.Contains($Matches[1].ToLower())) { $badArgs += "-Set $($Matches[1])" } } }
foreach ($u0 in $Unset) { foreach ($e in ($u0 -split ',')) { $e = $e.Trim(); if ($e -and -not $known.Contains($e.ToLower())) { $badArgs += "-Unset $e" } } }
if ($badArgs.Count) { throw ("unknown keys (not in config/keys.tsv): " + ($badArgs -join ', ')) }

if (-not $Topic.Trim()) { throw 'empty sandbox topic: refusing' }
$sandRoot = Join-Path $Install 'work\sandbox'
$box = Join-Path $sandRoot $Topic
$stamp = (Get-Date).ToString('yyyyMMdd-HHmmss')
$run = Join-Path $box "runs\$stamp"
New-Item -ItemType Directory -Force -Path $run | Out-Null

# ---- one run at a time, never beside the user's game ----
# -Wait <s>: wait (saying so once) for another run's lock and for a sandbox game to end. A game that is not under work\sandbox is the
# user's: never waited on, always a refusal.
$deadline = (Get-Date).AddSeconds($Wait)
$script:waitNoted = $false
function Write-WaitNote([string]$What) { if (-not $script:waitNoted) { $script:waitNoted = $true; Write-Host ("agent-run: waiting up to {0} s for {1}" -f $Wait, $What) } }
$sandPrefix = ($sandRoot.TrimEnd('\') + '\').ToLower()
# A process's image path reads empty while it starts or exits (a sandbox game was judged foreign, issue 0044). Retry, fall back to
# Win32_Process; a path still unreadable after that counts as foreign (fail-safe). Names the path judged foreign.
function Get-GamePath([int]$ProcessId) {
    for ($i = 0; $i -lt 4; $i++) {
        $p = Get-Process -Id $ProcessId -ErrorAction SilentlyContinue
        if (-not $p) { return $null }
        $path = $null
        try { $path = $p.Path } catch { }
        if (-not $path) { try { $path = (Get-CimInstance Win32_Process -Filter "ProcessId=$ProcessId" -ErrorAction Stop).ExecutablePath } catch { } }
        if ($path) { return $path }
        Start-Sleep -Milliseconds 500
    }
    return ''
}
function Test-ForeignGame {
    foreach ($g in @(Get-Process -Name 'xc1de_boot' -ErrorAction SilentlyContinue)) {
        $path = Get-GamePath $g.Id
        if ($null -eq $path) { continue }   # exited meanwhile
        $norm = $path -replace '^\\\\\?\\', ''
        if (-not $norm -or -not $norm.ToLower().StartsWith($sandPrefix)) {
            Write-Host ("agent-run: xc1de_boot pid {0} path [{1}] is not under {2}: foreign" -f $g.Id, $path, $sandPrefix)
            return $true
        }
    }
    return $false
}
while (Test-GameRunning) {
    if (Test-ForeignGame) { throw 'xc1de_boot.exe is already running (not a sandbox run: the user''s game): not starting.' }
    if ((Get-Date) -ge $deadline) { throw 'xc1de_boot.exe is already running (another run): not starting.' }
    Write-WaitNote 'the running sandbox game to end'
    Start-Sleep -Seconds 2
}
$lock = Join-Path $sandRoot '.lock'
$lastExit = Join-Path $sandRoot '.last-exit'
$fs = $null
$vd = $null
while (-not $fs) {
    try { $fs = [System.IO.File]::Open($lock, 'OpenOrCreate', 'ReadWrite', 'None') }
    catch {
        if ((Get-Date) -ge $deadline) { throw "another agent-run holds $lock" }
        Write-WaitNote 'the other agent-run to finish'
        Start-Sleep -Seconds 2
    }
}
try {
    if (Test-Path -LiteralPath $lastExit) {
        $t = [datetime]::Parse((Get-Content -LiteralPath $lastExit -Raw).Trim())
        $wait = 25 - ((Get-Date) - $t).TotalSeconds
        if ($wait -gt 0) { Write-Host ("agent-run: waiting {0:n0} s after the previous run's exit" -f $wait); Start-Sleep -Seconds ([math]::Ceiling($wait)) }
    }
    if (Test-GameRunning) { throw 'xc1de_boot.exe started meanwhile: not starting.' }

    # ---- issue 0085: the sandboxes stay bounded (old runs and unused sandboxes go), and no run starts on a full drive ----
    try { & (Join-Path $PSScriptRoot 'sandbox-prune.ps1') -Install $Install -Except $Topic } catch { Write-Warning "sandbox-prune failed: $_" }
    $freeGB = (Get-PSDrive -Name (Split-Path -Qualifier $sandRoot).TrimEnd(':')).Free / 1GB
    if ($freeGB -lt 10) { throw ("{0:n1} GB free on the install's drive: not starting (a run writes up to a few GB; see tools\dev\sandbox-prune.ps1)" -f $freeGB) }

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
    # build-info.txt is read again now, beside the DLL just copied: a rebuild during -Wait is what runs, and the summary names it
    # (issue 0062). "head" is the build tree's HEAD at this moment; a different commit or a dirty build is said in the output.
    $info = Get-BuildInfo $Build
    $headNow = ''
    $infoRoot = $info['root']
    if (-not $infoRoot) { $infoRoot = $script:RepoRoot }
    try { $headNow = (Get-GitInfo $infoRoot).Commit } catch { }
    $codeMoved = @()
    if ($headNow -and $info['commit'] -and $headNow -ne $info['commit']) {
        # only commits that change more than docs\ make the DLL stale. A commit git cannot diff (rebased, amended away) is a warning,
        # never the end of the run: common.ps1's EAP Stop would turn git's stderr into a terminating error.
        $eap = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
        $codeMoved = @(git -C $infoRoot diff --name-only $info['commit'] $headNow -- . ':(exclude)docs' 2>$null)
        $diffExit = $LASTEXITCODE
        $ErrorActionPreference = $eap
        if ($diffExit -ne 0) {
            $codeMoved = @()
            Write-Warning ("the DLL was built at {0}, which {1} at {2} cannot compare with (rebased or amended?): rebuild if the run should test HEAD" -f $info['commit'], $infoRoot, $headNow)
        }
    }
    if ($codeMoved.Count) {
        Write-Warning ("the DLL was built at {0}, {1} is now at {2} ({3} files changed outside docs\): rebuild if the run should test HEAD" -f $info['commit'], $infoRoot, $headNow, $codeMoved.Count)
    }
    if ($info['dirty'] -eq 'True') { Write-Warning ("the DLL was built from a dirty tree ({0} plus uncommitted changes)" -f $info['commit']) }
    $map = Join-Path $Build 'xc1de_rt.map'
    if (Test-Path -LiteralPath $map) { Copy-Item -LiteralPath $map -Destination (Join-Path $box 'xc1de_rt.map') -Force }
    Copy-Item -LiteralPath $srcIni -Destination (Join-Path $box 'nxrt.ini') -Force
    # -Unset sec.key,...: drop those keys from the sandbox copy of nxrt.ini (the install's is never written), to run with a key's built-in default
    if ($Unset.Count -or $iniSet.Count) {
        $drop = @($iniSet | ForEach-Object { "$($_.Section).$($_.Key)".ToLower() }); foreach ($u in $Unset) { $drop += ($u -split ',') | ForEach-Object { $_.Trim().ToLower() } | Where-Object { $_ } }
        $sec = ''; $keep = @()
        foreach ($l in (Get-Content -LiteralPath (Join-Path $box 'nxrt.ini'))) {
            $t = $l.Trim()
            if ($t -match '^\[(.+)\]$') { $sec = $Matches[1].Trim() }
            elseif ($t -match '^([^=;#]+?)\s*=' -and ($drop -contains ("$sec.$($Matches[1])").ToLower())) { continue }
            $keep += $l
        }
        foreach ($e in $iniSet) { $keep += "[$($e.Section)]"; $keep += "$($e.Key) = $($e.Value)" }
        Set-Content -LiteralPath (Join-Path $box 'nxrt.ini') -Value $keep
        if ($Unset.Count) { Write-Host "agent-run: dropped from the sandbox nxrt.ini: $($Unset -join ', ')" }
        if ($iniSet.Count) { Write-Host "agent-run: set in the sandbox nxrt.ini: $($SetIni -join ', ')" }
    }
    foreach ($n in @('controls.ini')) { Copy-Item -LiteralPath (Join-Path $Install $n) -Destination (Join-Path $box $n) -Force -ErrorAction SilentlyContinue }
    if ($Windowed) {
        $ci = Join-Path $box 'controls.ini'
        if (Test-Path -LiteralPath $ci) { (Get-Content -LiteralPath $ci) -replace '^(\s*window_mode\s*=).*$', '$1 windowed' | Set-Content -LiteralPath $ci }
    }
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
    if ($Headless) { $envs['NXRT_GFX_HEADLESS_SIZE'] = 'window' }   # the output size a window would have, so pictures and GPU work compare with windowed runs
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
    if ($Hdr) { $envs['NXRT_HDR_MODE'] = 'auto'; if ($virtual) { $envs['NXRT_HDR_ASSUME_OFFERED'] = '1' } }
    if ($Strip -gt 0) { $envs['NXRT_SHOT_STRIP'] = [string]$Strip; $envs['NXRT_SHOT_STRIP_DIR'] = Join-Path $run 'strip'; $envs['NXRT_DEBUG_ENABLED'] = '1' }
    if ($Shots) { $envs['NXRT_NVN_SHOT_FRAMES'] = $Shots; $envs['NXRT_NVN_SHOT_DIR'] = Join-Path $run 'shots'; New-Item -ItemType Directory -Force -Path (Join-Path $run 'shots') | Out-Null }
    if ($Script) {
        $envs['NXRT_TEST_SCRIPT'] = (Resolve-Path $Script).Path
        $envs['NXRT_TEST_FRAME_SOURCE'] = 'tick'
        $envs['NXRT_TEST_OUT'] = Join-Path $run 'test'
        $envs['NXRT_TEST_SHOT_DIR'] = Join-Path $run 'shots'
    }

    # A window goes on a temporary virtual display (tools\test\virtual_display.py), away from the user's screens and without taking their keyboard focus.
    if (-not $Headless) {
        $display = 'desktop'
        if ($virtual) {
            $vi = New-Object System.Diagnostics.ProcessStartInfo
            $vi.FileName = 'py'; $vi.Arguments = ('-3 "{0}" hold{1}' -f (Join-Path $script:RepoRoot 'tools\test\virtual_display.py'), ($(if ($DisplayMode) { ' --size {0} --hz {1}' -f ($DisplayMode -split '@') } else { '' }) + $(if ($Hdr) { ' --hdr' } else { '' })))
            $vi.UseShellExecute = $false; $vi.CreateNoWindow = $true; $vi.RedirectStandardInput = $true; $vi.RedirectStandardOutput = $true; $vi.RedirectStandardError = $true
            $vd = [System.Diagnostics.Process]::Start($vi)
            $line = $vd.StandardOutput.ReadLine()
            if ($line -match '^ready (\d+) (\S+) (-?\d+) (-?\d+) (\d+) (\d+) (\d+) ([\d.]+) (sdr|hdr)$') {
                $monitor = $Matches[1]; $display = "virtual $($Matches[5])x$($Matches[6]) @ $($Matches[7]) Hz (measured $($Matches[8])), $($Matches[9].ToUpper())"
                $ci = Join-Path $box 'controls.ini'
                # no vsync here: with a slower real monitor on, Windows paces the window to that one (seen: 60 fps on a 120 Hz virtual display); the game's own limiter sets the rate
                if (-not (Test-Path -LiteralPath $ci)) { "[display]`nwindow_mode = $(if ($Windowed) { 'windowed' } else { 'borderless' })`nmonitor = auto`nvsync = 0" | Set-Content -LiteralPath $ci }
                (Get-Content -LiteralPath $ci) -replace '^(\s*monitor\s*=).*$', "`$1 $monitor" -replace '^(\s*vsync\s*=).*$', '$1 0' | Set-Content -LiteralPath $ci
                $envs['SDL_WINDOW_ACTIVATE_WHEN_SHOWN'] = '0'; $envs['NXRT_GFX_WINDOW_DISPLAY'] = $monitor
            } else {
                $why = $vd.StandardError.ReadToEnd().Trim(); $vd.WaitForExit(); $vd = $null
                throw "no virtual display for the window ($why): use -Desktop to run on the real desktop"
            }
        }
        Write-Host "agent-run: display: $display"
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
    # An outside capture (OBS, GameSentenceMiner's OBS) contaminates frame pacing: the summary labels the run (issue 0043's guard).
    $extCapNames = @('obs64', 'obs32', 'GameSentenceMiner')
    $extCap = @(Get-Process -Name $extCapNames -ErrorAction SilentlyContinue | ForEach-Object { $_.ProcessName })
    $p = [System.Diagnostics.Process]::Start($psi)
    $errTask = $p.StandardError.ReadToEndAsync()
    $outTask = $p.StandardOutput.ReadToEndAsync()
    $exited = $p.WaitForExit($Seconds * 1000)
    $stopped = $false
    $exitedAtLimit = $false
    if (-not $exited) {
        # A game that exits by itself at the limit makes Kill() throw (Access is denied, InvalidOperation): that is its own exit,
        # and the run goes on to the summary (issue 0092).
        # "Access is denied" comes while the process is still exiting, before its handle is signalled: give it a moment first.
        try { $p.Kill(); $stopped = $true } catch { $null = $p.WaitForExit(5000); if (-not $p.HasExited) { throw }; $exitedAtLimit = $true }
        $p.WaitForExit()
    }
    $code = $p.ExitCode
    $extCap = @(@($extCap) + @(Get-Process -Name $extCapNames -ErrorAction SilentlyContinue | ForEach-Object { $_.ProcessName }) | Sort-Object -Unique)
    Set-Content -LiteralPath (Join-Path $run 'stderr.txt') -Value $errTask.Result
    Set-Content -LiteralPath (Join-Path $run 'stdout.txt') -Value $outTask.Result
    (Get-Date).ToString('o') | Set-Content -LiteralPath $lastExit
} finally {
    if ($vd) { $vd.StandardInput.Close(); if ($vd.WaitForExit(20000)) { Write-Host ('agent-run: virtual display ' + $vd.StandardOutput.ReadToEnd().Trim()) } else { Write-Warning 'the virtual display helper did not end' } }
    if ($fs) { $fs.Close() }
}

# ---- summary ----
$reports = @()
foreach ($f in Get-ChildItem -LiteralPath $box -Filter 'xc1de_boot_*.txt') {
    Move-Item -LiteralPath $f.FullName -Destination (Join-Path $run $f.Name) -Force
    $reports += $f.Name
}
$errors = @(); $warnCount = 0; $hitch = @(); $presented = @(); $stampLine = ''
if (Test-Path -LiteralPath $log) {
    foreach ($l in Get-Content -LiteralPath $log) {
        if ($l -match '^\[\s*[\d.]+ E ') { $errors += $l }
        elseif ($l -match '^\[\s*[\d.]+ W ') { $warnCount++ }
        if ($l -match '\] hitch: (\d+) frames in ') { $hitch += [string]$l }
        if ($l -match '\] hitch: presented: ') { $presented += [string]$l }   # the cadence after the frame limiter (issue 0107): quote this 1% low   # [string]: no PSPath note properties in summary.json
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
$iniMode = 'reference'; if ($UserIni) { $iniMode = 'user' }
# settings: every key that is set, by the runtime's precedence (env over ini; env = launch.env, then agent-run's own values, then
# -Set), each with the source that won. The runtime's config dump (written once at startup, so without the keys the game's own
# features read later) supplies the effective values it lists.
$envMap = Get-KeyEnvMap $script:RepoRoot
$settings = [ordered]@{}
function Set-Setting([string]$Id, [string]$Val, [string]$Src) { $script:settings[$Id] = "$Val ($Src)" }
$sec = ''
foreach ($l in (Get-Content -LiteralPath (Join-Path $box 'nxrt.ini'))) {
    $t = $l.Trim()
    if ($t -match '^\[(.+)\]$') { $sec = $Matches[1].Trim(); continue }
    if ($t -match '^([^=;#\[]+?)\s*=\s*(.*?)\s*$') { Set-Setting (Join-KeyId $sec $Matches[1].Trim()) $Matches[2] 'ini' }
}
$launchEnv = Read-KeyValueFile (Join-Path $Install 'launch.env')
$setEnv = @{}
foreach ($s1 in $sets) { if ($s1 -match '^\s*([A-Za-z0-9_]+)\.([A-Za-z0-9_]+)\s*=(.*)$') { $setEnv[("NXRT_{0}_{1}" -f $Matches[1], $Matches[2]).ToUpper()] = $true } }
foreach ($k in $envs.Keys) {
    if (-not $envMap.ContainsKey($k)) { continue }
    $src = 'agent-run'
    if ($setEnv.ContainsKey($k)) { $src = '-Set' } elseif ($launchEnv.Contains($k) -and $launchEnv[$k] -eq $envs[$k]) { $src = 'launch.env' }
    Set-Setting $envMap[$k] $envs[$k] $src
}
if (Test-Path -LiteralPath $log) {
    foreach ($l in Get-Content -LiteralPath $log -TotalCount 400) {
        if ($l -notmatch 'config: (?:\[([^\]]+)\] )?(\S+) = (.*) \((env|ini|default)\)\s*$') { continue }
        $id = Join-KeyId $Matches[1] $Matches[2]
        if (-not $settings.Contains($id)) { if ($Matches[4] -ne 'default') { Set-Setting $id $Matches[3].Trim("'") $Matches[4] }; continue }
        if ($Matches[4] -eq 'default') { $settings.Remove($id) }
    }
}
$verdict = 'PASS'; $why = @()
$output = [ordered]@{}
if (Test-Path -LiteralPath $log) {
    foreach ($l in Get-Content -LiteralPath $log -TotalCount 600) {
        if ($l -match 'gfx: HDR: surface offers') { $output['display'] = ($l -replace '^\[[^\]]*\]\s*', '') }
        elseif ($l -match 'gfx: HDR: mode') { $output['hdr'] = ($l -replace '^\[[^\]]*\]\s*', '') }
        elseif ($l -match 'gfx: swapchain ' -and -not $output.Contains('swapchain')) { $output['swapchain'] = ($l -replace '^\[[^\]]*\]\s*', '') }
    }
}
if ($Hdr -and -not (($output['hdr'] -match 'scene HDR') -and ($output['swapchain'] -match '\((hdr10|scrgb)\)'))) { $why += "-Hdr asked, but the run was SDR: $($output['display'])" }
$stripScan = $null; $stripExit = $null; $stripSingles = $null; $stripPeaks = $null
$stripRaw = Join-Path $run 'strip\strip.raw'
if ($Strip -gt 0 -and (Test-Path -LiteralPath $stripRaw)) {
    # a scan failure must never cost the run's verdict: stderr to its own file, errors not terminating, exit code recorded (1 = flagged)
    $stripScanOut = Join-Path $run 'strip\scan.txt'
    $eap = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
    try {
        & py -3 (Join-Path $PSScriptRoot 'strip_scan.py') $stripRaw --out (Join-Path $run 'strip\flagged') --singles (Join-Path $run 'strip\singles') --peaks (Join-Path $run 'strip\peaks') 1> $stripScanOut 2> (Join-Path $run 'strip\scan.err.txt')
        $stripExit = $LASTEXITCODE
    } catch { $stripExit = -1 }
    $ErrorActionPreference = $eap
    $stripScan = ''
    if (Test-Path -LiteralPath $stripScanOut) { $stripScan = (Get-Content -LiteralPath $stripScanOut -TotalCount 40 | Out-String).Trim() }
    if ($stripScan -match '(?m)^singles: (\d+)') { $stripSingles = [int]$Matches[1] }
    if (Test-Path -LiteralPath $stripScanOut) { $pl = Select-String -LiteralPath $stripScanOut -Pattern '^peaks: (\d+)' | Select-Object -First 1; if ($pl) { $stripPeaks = [int]$pl.Matches[0].Groups[1].Value } }
    if ($stripExit -gt 1 -or $stripExit -lt 0) { $stripScan = "scan failed (exit $stripExit, see strip\scan.err.txt)`n$stripScan" }
    Write-Host $stripScan
}
if ($reports.Count) { $verdict = 'FAIL'; $why += "reports: $($reports -join ', ')" }
if ($frames -eq 0) { $verdict = 'FAIL'; $why += 'no presented frames (no hitch summary in the log)' }
if (-not $stopped -and -not $exitedAtLimit -and -not $Script) { $verdict = 'FAIL'; $why += "the game exited by itself after less than $Seconds s (code $code)" }
if ($exitedAtLimit -and $code -ne 0) { $verdict = 'FAIL'; $why += "the game exited by itself at the $Seconds s limit with code $code" }
if ($test) {
    if ($test.verdict -ne 'pass') { $verdict = 'FAIL'; $why += "testtools verdict: $($test.verdict) (exit $($test.exit_code))" }
} elseif ($Script) { $verdict = 'FAIL'; $why += 'no testtools result.json' }

$summary = [ordered]@{
    verdict = $verdict; why = $why; branch = $info['branch']; commit = $info['commit']; dirty = $info['dirty']
    head = $headNow; seconds = $Seconds; stopped_by_script = $stopped; exited_at_limit = $exitedAtLimit; exit_code = $code; frames = $frames
    external_capture = @($extCap)
    last_hitch = @($hitch | Select-Object -Last 2); last_presented = @($presented | Select-Object -Last 2); errors = $errors.Count; warnings = $warnCount
    top_errors = @($distinctErr | ForEach-Object { "$($_.Count)x $($_.Name)" }); missing_shader_files = $missing
    ini = $iniMode; display = $display; output = $output; strip = $stripScan; strip_singles = $stripSingles; strip_peaks = $stripPeaks; strip_scan_exit = $stripExit; settings = $settings; ini_keys = $iniKeys; reports = $reports; run_dir = $run; log = $log; sets = $sets
}
# UTF-8 without a BOM: PowerShell 5.1's -Encoding utf8 writes one, and Python's json.load(open(p)) then fails (issue 0062)
[System.IO.File]::WriteAllText((Join-Path $run 'summary.json'), ($summary | ConvertTo-Json -Depth 4), (New-Object System.Text.UTF8Encoding $false))
Write-Host ''
Write-Host "agent-run: $verdict  ($run)"
if ($extCap.Count) { Write-Warning ("outside capture running during the run (" + ($extCap -join ', ') + "): frame pacing and perf numbers are not clean") }
if ($exitedAtLimit) { Write-Host "  the game exited by itself at the $Seconds s limit (code $code)" }
foreach ($w in $why) { Write-Host "  - $w" }
Write-Host ("  frames {0}, errors {1}, warnings {2}, missing-shader files {3}" -f $frames, $errors.Count, $warnCount, $missing)
foreach ($h in (@($hitch | Select-Object -Last 1) + @($presented | Select-Object -Last 1))) { Write-Host ("  " + ($h -replace '^\[[^\]]*\]\s*', '')) }
foreach ($e in $summary.top_errors) { Write-Host "  E $e" }
if ($verdict -ne 'PASS') { exit 1 }
