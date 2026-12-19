# Issue 0110 regression checks: grass placement in host code (main+0x6a11c0, the sample loop of main+0x6a3ba0).
#   py -3 tests/tt/grass_place_0110_check.py ab <run dir>
#     The run: cutscene_perf.tt on fixture cutscene-glitch, -DebugMode -Set xc1de.grass_distance=4,xc1de.grass_place_ab=1, with an exe
#     lifted with the issue's sites (sites-main.txt). PASS: both hooks fired, at least 500 cells (100000 samples) and 100000 triangle
#     tests from lifted callers were compared, none differs. FAIL on an exe without the sites (nothing compared) and on any difference.
#   py -3 tests/tt/grass_place_0110_check.py cut <run dir> [max_ms]
#     The run: cutscene_perf.tt on cutscene-glitch with -UserIni (grass distance 4, dense x2.5) and -Set nvn.frame_csv=<file>. Prints
#     the start-interval spikes of the frame csv between 136 and 160 s (the cutscene's camera cuts: 143.3 s is a texture upload,
#     148.8 s and 154.8 s rebuild the grass) and the hitch summary's `presented:` line. PASS: the 148.8 s cut frame (largest interval
#     in 147.5-150.5 s) is under max_ms (default 40; it was 57 ms before the fix).
import json, os, re, statistics, sys

mode, run = sys.argv[1], sys.argv[2]
log = open(os.path.join(run, 'nxrt.log'), encoding='utf-8', errors='replace').read()

if mode == 'ab':
    tri = 'grass place: first triangle test' in log
    loop = 'grass place: first cell sample loop' in log
    rows = re.findall(r'grass place ab: .*since start (\d+) cells compared \((\d+) skipped\), (\d+) samples, (\d+) triangle tests, '
                      r'(\d+) heights, (\d+) cells differ \((\d+) bytes\); (\d+) triangle tests compared, (\d+) differ', log)
    if not rows:
        print('hooks fired: triangle %s, loop %s | no `grass place ab:` line: nothing was compared' % (tri, loop))
        sys.exit(1)
    cells, skipped, samples, tris, heights, bad_cells, bad_bytes, tcalls, tbad = map(int, rows[-1])
    print('hooks fired: triangle %s, loop %s | %d cells compared (%d skipped), %d samples, %d triangle tests, %d heights; '
          'differ: %d cells (%d bytes) | %d triangle tests from lifted callers, %d differ'
          % (tri, loop, cells, skipped, samples, tris, heights, bad_cells, bad_bytes, tcalls, tbad))
    ok = tri and loop and cells >= 500 and samples >= 100000 and tcalls >= 100000 and not bad_cells and not tbad
    sys.exit(0 if ok else 1)

if mode == 'cut':
    max_ms = float(sys.argv[3]) if len(sys.argv) > 3 else 40.0
    s = json.load(open(os.path.join(run, 'summary.json'), encoding='utf-8'))
    csv = s['settings']['nvn.frame_csv'].split(' (')[0]
    starts = []
    for line in open(csv, encoding='utf-8'):
        f = line.strip().split(',')
        if f and f[0].isdigit():
            starts.append(float(f[1]))
    iv = [(starts[i] / 1000.0, starts[i] - starts[i - 1]) for i in range(1, len(starts))]
    span = [d for t, d in iv if 136.0 <= t <= 160.0]
    med = statistics.median(span) if span else 0.0
    print('csv %s: median start interval %.2f ms over 136-160 s; spikes (> 2x median):' % (csv, med))
    for t, d in iv:
        if 136.0 <= t <= 160.0 and d > 2 * med:
            print('  %.2f s  %.1f ms' % (t, d))
    cut = max([d for t, d in iv if 147.5 <= t <= 150.5] or [0.0])
    pres = re.findall(r'presented: [^\n]*', log)
    print('last %s' % (pres[-1] if pres else 'presented: (none)'))
    print('cut frame (147.5-150.5 s): %.1f ms (limit %.0f)' % (cut, max_ms))
    sys.exit(0 if 0 < cut < max_ms else 1)

print('mode: ab | cut')
sys.exit(2)
