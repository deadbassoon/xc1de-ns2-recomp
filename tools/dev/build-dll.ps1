<#
.SYNOPSIS
  Builds the runtime DLL (xc1de_rt.dll + .map) from this checkout or worktree. No re-lift needed: the DLL is our own
  code plus the runtime, and the hooks live in xc1de/src.

.EXAMPLE
  powershell -File tools\dev\build-dll.ps1                 # -> <root>\build\rt\xc1de_rt.dll
  powershell -File tools\dev\build-dll.ps1 -Out D:\b\rt    # another build dir

.NOTES
  Clang-cl + Ninja, Release, at below-normal priority (a full build is ~10 min; incremental is seconds).
  The stamp stays "unknown" by default so the DLL pairs with the installed exe (xc1de_stub.cpp check_build_pair);
  build-info.txt beside the DLL records the branch and commit instead, and install.ps1 / agent-run.ps1 report it.
#>
param(
    [string]$Root = '',
    [string]$Out = '',
    [string]$Stamp = 'unknown',
    [string]$FFmpeg = 'C:/Users/elija/source/lan/ffmpeg/ffmpeg-master-latest-win64-gpl-shared',
    [string]$Vcpkg = 'C:/vcpkg/installed/x64-windows-static',
    [switch]$Reconfigure
)
. "$PSScriptRoot\common.ps1"

if (-not $Root) { $Root = $script:RepoRoot }
$Root = (Resolve-Path $Root).Path
if (-not $Out) { $Out = Join-Path $Root 'build\rt' }
New-Item -ItemType Directory -Force -Path $Out | Out-Null

$astc = Join-Path $Root $script:AstcSrcRel
if (-not (Test-Path -LiteralPath (Join-Path $astc 'astcenc.h'))) {
    throw "No ASTC transcoder sources at $astc. Copy them from the main checkout: " +
          "robocopy `"$(Join-Path (Get-MainCheckout) $script:AstcSrcRel)`" `"$astc`" /E"
}

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vcvars = $null
if (Test-Path $vswhere) {
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if ($vs) { $vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat' }
}
if (-not $vcvars -or -not (Test-Path $vcvars)) { $vcvars = 'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat' }

$src = Join-Path $Root 'xc1de\release'
$configure = -not (Test-Path (Join-Path $Out 'build.ninja')) -or $Reconfigure
$cmd = New-Object System.Text.StringBuilder
[void]$cmd.AppendLine('@echo off')
[void]$cmd.AppendLine("call `"$vcvars`" >nul 2>&1 || exit /b 1")
if ($configure) {
    [void]$cmd.AppendLine(("cmake -S `"$src`" -B `"$Out`" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-cl " +
        "-DCMAKE_CXX_COMPILER=clang-cl -DXC1DE_BUILD_STAMP=$Stamp " +
        "-UNXRT_LIBVPX_INCLUDE -UNXRT_LIBVPX_LIB -UNXRT_VORBIS_INCLUDE -UNXRT_VORBIS_LIB -UNXRT_OGG_LIB -UNXRT_ALLOW_NO_VORBIS " +
        "-DNXRT_ASTC2BC7=ON -DNXRT_LIBVPX_ROOT=$Vcpkg -DNXRT_VORBIS_ROOT=$Vcpkg -DNXRT_FFMPEG_DIR=$FFmpeg || exit /b 2"))
}
[void]$cmd.AppendLine("cmake --build `"$Out`" --target xc1de_rt || exit /b 3")
$tmp = Join-Path $env:TEMP ("xc1de-build-dll-{0}.cmd" -f [guid]::NewGuid().ToString('N'))
Set-Content -LiteralPath $tmp -Value $cmd.ToString() -Encoding ascii

$git = Get-GitInfo $Root
Write-Host ("build-dll: {0} @ {1}{2} -> {3}" -f $git.Branch, $git.Commit, $(if ($git.Dirty) { ' (dirty)' } else { '' }), $Out)
$t0 = Get-Date
try {
    $p = Start-Process -FilePath 'cmd.exe' -ArgumentList '/d', '/c', "`"$tmp`"" -NoNewWindow -PassThru
    $null = $p.Handle   # cache the handle: without it PS 5.1 reports no ExitCode
    try { $p.PriorityClass = 'BelowNormal' } catch { }
    $p.WaitForExit()
    $code = $p.ExitCode
} finally {
    Remove-Item -LiteralPath $tmp -ErrorAction SilentlyContinue
}
if ($code -ne 0) { throw "build-dll: failed (exit ${code}: 1 vcvars, 2 configure, 3 build)" }

$dll = Join-Path $Out 'xc1de_rt.dll'
@(
    "branch=$($git.Branch)",
    "commit=$($git.Commit)",
    "dirty=$($git.Dirty)",
    "root=$Root",
    "stamp=$Stamp",
    "built=$((Get-Date).ToString('s'))"
) | Set-Content -LiteralPath (Join-Path $Out 'build-info.txt') -Encoding ascii
Write-Host ("build-dll: ok in {0:n0} s: {1}" -f ((Get-Date) - $t0).TotalSeconds, $dll)
