# Issue 0017 regression check: [upscale] render_quality must apply on a non-16:9 window.
#   powershell -File tools\dev\agent-run.ps1 -Wait 1800 -Seconds 60 -Windowed -Set gfx.window_width=2560,gfx.window_height=1080,upscale.render_quality=native
#   py -3 tests/tt/aspect_quality_0017_check.py <run dir>      (the agent-run folder: nxrt.log)
# PASS when the log has the `nvn.tex: render quality <mode> ... scene scale` line and the `dynamic-resolution lock on` line, and no
# "handled in-engine" line (the XC2-era claim that made the runtime skip both on a window outside 16:9).
# Exit code 0 pass, 1 fail, 2 no log.
import os, sys

def main():
    run = sys.argv[1] if len(sys.argv) > 1 else '.'
    p = os.path.join(run, 'nxrt.log')
    if not os.path.isfile(p):
        print('no nxrt.log in', run); return 2
    log = open(p, encoding='utf-8', errors='replace').read().splitlines()
    win = [l for l in log if 'boot: window' in l]
    quality = [l for l in log if 'nvn.tex: render quality' in l and 'scene scale' in l]
    lock = [l for l in log if 'dynamic-resolution lock on' in l]
    claimed = [l for l in log if 'handled in-engine' in l]
    print('window:', win[0].split('boot: ')[-1] if win else '(none)')
    ok = bool(quality) and bool(lock) and not claimed
    print('render quality line: %s | lock on: %s | handled in-engine lines: %d' % (bool(quality), bool(lock), len(claimed)))
    print('PASS' if ok else 'FAIL')
    return 0 if ok else 1

sys.exit(main())
