@echo off
rem capture.cmd <name> [seconds] [caps dir]: records the primary monitor to <caps dir>\<name>.mkv (default
rem F:\Games\XB\work\caps), every new desktop frame once (no duplicates, so one captured frame = one presented game
rem frame), HEVC on the GPU (NVENC). Press q in this window to stop early. Writes <name>.mkv.start (unix time at the
rem start) for "uicap.py cadence --log". ffmpeg: %FFMPEG% if set, else the one on PATH.
setlocal
set N=%~1
if "%N%"=="" set N=cap
set T=%~2
if "%T%"=="" set T=60
set D=%~3
if "%D%"=="" set D=F:\Games\XB\work\caps
if "%FFMPEG%"=="" set FFMPEG=ffmpeg
set OUT=%D%\%N%.mkv
if not exist "%D%" mkdir "%D%"
powershell -NoProfile -Command "[DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()/1000.0" > "%OUT%.start"
echo Recording %T% s to %OUT% - switch to the game now (q here stops early)
"%FFMPEG%" -hide_banner -loglevel warning -y ^
  -f lavfi -i ddagrab=output_idx=0:framerate=240:dup_frames=0:draw_mouse=0 -t %T% ^
  -c:v hevc_nvenc -preset p4 -rc constqp -qp 18 -bf 0 -fps_mode passthrough "%OUT%"
echo Done: %OUT%
