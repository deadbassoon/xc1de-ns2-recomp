# Issue 0108 regression check: the grass culls in host code (main+0x6a6700 node list, main+0x6a6ec0 layer BVH).
#   py -3 tests/tt/grass_cull_0108_check.py ab <run dir> [min_calls]
#     The run: perf_rotate.tt on fixture gaur-plain (or any grass field), -DebugMode -Set xc1de.grass_distance=4,xc1de.grass_cull_ab=1
#     (with or without xc1de.native_grass_cull=1), with an exe lifted with the issue's sites (sites-main.txt). PASS: both entry hooks
#     fired, each cull was compared at least min_calls times (default 1000) with member calls among them, and nothing differs
#     (memory, member calls, registers). FAIL on an exe without the sites (nothing compared) and on any difference.
import os, re, sys

mode, run = sys.argv[1], sys.argv[2]
log = open(os.path.join(run, 'nxrt.log'), encoding='utf-8', errors='replace').read()

if mode == 'ab':
    need = int(sys.argv[3]) if len(sys.argv) > 3 else 1000
    nl = 'grass cull: first node list cull' in log
    lc = 'grass cull: first layer cull' in log
    rows = re.findall(r'grass cull ab: .*since start node list (\d+) compared \((\d+) skipped\), layer cull (\d+) compared \((\d+) skipped\), '
                      r'(\d+) member calls; differ: memory (\d+)/(\d+) bytes, calls (\d+)/(\d+), registers (\d+)/(\d+)', log)
    if not rows:
        print('hooks fired: node list %s, layer cull %s | no `grass cull ab:` line: nothing was compared' % (nl, lc))
        sys.exit(1)
    n_nl, s_nl, n_lc, s_lc, calls, m0, m1, c0, c1, r0, r1 = map(int, rows[-1])
    times = re.findall(r'grass cull ab: last second node list \d+ calls .*?lifted ([\d.]+) ms, native ([\d.]+) ms; layer cull \d+ calls '
                       r'.*?lifted ([\d.]+) ms, native ([\d.]+) ms', log)
    print('hooks fired: node list %s, layer cull %s | compared: node list %d (%d skipped), layer cull %d (%d skipped), %d member calls '
          '| differ: memory %d/%d bytes, calls %d/%d, registers %d/%d' % (nl, lc, n_nl, s_nl, n_lc, s_lc, calls, m0, m1, c0, c1, r0, r1))
    if times:
        t = [sum(float(x[i]) for x in times) / len(times) for i in range(4)]
        print('per second (mean of %d lines): node list lifted %.2f ms, native %.2f ms; layer cull lifted %.2f ms, native %.2f ms'
              % (len(times), t[0], t[1], t[2], t[3]))
    ok = nl and lc and n_nl >= need and n_lc >= need and calls > 0 and not (m0 or m1 or c0 or c1 or r0 or r1)
    sys.exit(0 if ok else 1)

print('mode: ab')
sys.exit(2)
