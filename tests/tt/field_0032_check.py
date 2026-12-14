# Issue 0032 regression check for tests/tt/field_0032.tt: grass distance applied live, by the game thread, safe across an area change.
#   py -3 tests/tt/field_0032_check.py <run dir>      (the agent-run folder: nxrt.log, shots\)
# PASS when the log shows:
#   - the Colony 9 foliage chunk (/seamwork/mpfmap/ma0101/bin) loaded at x4 (the setting was raised on the title screen),
#   - it rewritten live at both later changes (`x4 -> x1 live`, `x1 -> x4 live`, N grid radius(es) > 0),
#   - the title map's chunk (ma0000) dropped by its map (teardown or stream-out) before it could be written stale: no line says a
#     chunk was found changed, and ma0000 is not written live after Colony 9's chunk is loaded,
#   - (issue 0037) the load line reports the six material fade ends of ma0101 raised and the live changes move them,
#   - (issue 0037, reopened) the load line reports the dense grass group converted to 10-unit cells with radius 50 x min(F, 1.5), and
#     the live changes move only its radius: x F -> x1 to 50 (the console's ring), x1 -> x F back,
#   - every live write logged on the thread that bound the chunks (the map's update on the game thread: a guest thread), never on a
#     host thread such as the old watcher (issue 0032 finding 6b; run 20261213-135647 crashed writing ma0000's freed buffer from it).
# The shots are reported, not judged: the camera does not come back to exactly the same view after the turn.
# Exit code 0 pass, 1 fail, 2 no log.
import os, re, sys
import numpy as np
from PIL import Image

BANDS = (520, 560, 600, 640)
PREFIX = re.compile(r'^\[\s*[\d.]+ \w t\d+ (\S+)\]')

def density(path):
    im = Image.open(path).convert('L')
    if im.size != (1920, 1080): im = im.resize((1920, 1080), Image.BILINEAR)
    a = np.asarray(im, dtype=np.float32)
    dx = np.abs(np.diff(a[:, 560:1580], axis=1))
    return {y: float(dx[y:y + 40].mean()) for y in BANDS}

def main():
    run = sys.argv[1] if len(sys.argv) > 1 else '.'
    F = sys.argv[2] if len(sys.argv) > 2 else '4'   # the raised factor (issue 0039: field_0039.tt uses 8)
    for n in ('x%s_load' % F, 'x1_live', 'x%s_live' % F):
        p = os.path.join(run, 'shots', n + '.png')
        if os.path.exists(p):
            v = density(p)
            print('%-10s ' % n + '  '.join('y%d %.2f' % (y, v[y]) for y in BANDS))
    log = os.path.join(run, 'nxrt.log')
    if not os.path.exists(log):
        print('field_0032: no nxrt.log'); return 2
    want, seen, fails = None, {}, []
    bind_threads, live_threads = set(), set()
    c9_loaded = None
    mat_load, mat_live = 0, {}
    dense_load, dense_live = None, {}
    dense_bias, dense_loaded_x1 = None, ''
    t0_dropped = False
    arena_kb, arena_full = None, []
    for line in open(log, encoding='utf-8', errors='replace'):
        # (issue 0039) the effect arena must cover the factor (F^2 x 128 KiB) and no frame may run past it
        m = re.search(r'fx arena: effect lists get an arena of (\d+) KiB', line)
        if m: arena_kb = int(m.group(1))
        if 'fx arena full' in line or 'fx arena overflow' in line: arena_full.append(line.strip()[:160])
        m = PREFIX.match(line)
        thread = m.group(1) if m else '?'
        m = re.search(r'script: config \[xc1de\] grass_distance = (\S+)', line)
        if m: want = m.group(1)
        if re.search(r'grass: /seamwork/mpfmap/\S+ at 0x\w+ loaded by map', line): bind_threads.add(thread)
        if re.search(r'grass: /seamwork/mpfmap/ma0000/bin at 0x\w+ (dropped at teardown|streamed out)', line): t0_dropped = True
        if 'is no longer loaded' in line or 'its values changed' in line: fails.append('stale chunk seen: ' + line.strip()[:160])
        m = re.search(r'grass: /seamwork/mpfmap/ma0101/bin: x(\S+): (\d+) of', line)
        if m: c9_loaded = m.group(1)
        m = re.search(r'grass: /seamwork/mpfmap/ma0101/bin: x\S+: .*, (\d+) of \d+ material fade end', line)
        if m: mat_load = int(m.group(1))
        m = re.search(r'level \d+ -> \d+ at bias (\d+)', line)
        if m: dense_bias = int(m.group(1))
        m = re.search(r'grass: /seamwork/mpfmap/\S+: x([\d.]+): .*dense ring: console \(', line)   # kept on 5-unit cells at a raised factor
        if m and float(m.group(1)) > 1: dense_loaded_x1 = line.strip()[:200]
        m = re.search(r'grass: /seamwork/mpfmap/ma0101/bin: x\S+: .*; dense ring: radius (\d+) \((\d+) group', line)
        if m: dense_load = (int(m.group(1)), int(m.group(2)))
        m = re.search(r'grass: /seamwork/mpfmap/(\w+)/bin: x(\S+) -> x(\S+) live: (\d+) grid radius', line)
        if m:
            live_threads.add(thread)
            if m.group(1) == 'ma0000' and c9_loaded is not None: fails.append('ma0000 written after Colony 9 loaded: ' + line.strip()[:160])
            if m.group(1) == 'ma0101' and want and m.group(3) == want and int(m.group(4)) > 0: seen[m.group(2) + '->' + want] = line.strip()[:160]
            mm = re.search(r', (\d+) material fade end\(s\) changed', line)
            if m.group(1) == 'ma0101' and mm: mat_live[m.group(2) + '->' + m.group(3)] = int(mm.group(1))
            mm = re.search(r', dense ring radius (\d+) -> (\d+)', line)
            if m.group(1) == 'ma0101' and mm: dense_live[m.group(2) + '->' + m.group(3)] = (int(mm.group(1)), int(mm.group(2)))
            if m.group(1) == 'ma0000': print('title live: ' + line.strip()[:160])
    print('Colony 9 loaded at: x%s' % c9_loaded)
    for k in (F + '->1', '1->' + F): print('live x%s: %s' % (k, seen.get(k, 'not seen')))
    print('bind thread(s): %s, live write thread(s): %s, ma0000 dropped: %s' % (sorted(bind_threads), sorted(live_threads), t0_dropped))
    print('material fade ends: raised at load %d, changed live %s' % (mat_load, mat_live))
    if mat_load < 6: fails.append('Colony 9 load line: %d material fade ends raised (want 6)' % mat_load)
    dense_r = int(50 * min(float(F), 1.5))
    print('dense ring: load %s (radius, groups), live %s' % (dense_load, dense_live))
    if dense_bias is None: fails.append('Colony 9 load line: no "at bias N" (issue 0037 review: the level bias the conversion used)')
    if dense_loaded_x1: fails.append('a chunk with a dense group was kept on 5-unit cells although the setting was raised: ' + dense_loaded_x1)
    if dense_load != (dense_r, 1): fails.append('Colony 9 load line: dense ring %s, want radius %d on 1 converted group' % (dense_load, dense_r))
    if dense_live.get(F + '->1') != (dense_r, 50): fails.append('live x%s->1: dense ring radius %s, want %d -> 50' % (F, dense_live.get(F + '->1'), dense_r))
    if dense_live.get('1->' + F) != (50, dense_r): fails.append('live x1->%s: dense ring radius %s, want 50 -> %d' % (F, dense_live.get('1->' + F), dense_r))
    for k in (F + '->1', '1->' + F):
        if mat_live.get(k, 0) < 1: fails.append('live x%s moved no material fade end' % k)
    if os.path.exists(os.path.join(run, 'xc1de_boot_crash.txt')): fails.append('crashed (xc1de_boot_crash.txt; issue 0039: a grid radius past the cell bitmap)')
    if c9_loaded != F: fails.append('Colony 9 not loaded at x' + F)
    print('effect arena: %s KiB, frames past it: %d' % (arena_kb, len(arena_full)))
    if arena_kb is None or arena_kb < float(F) ** 2 * 128: fails.append('effect arena %s KiB < x%s^2 x 128 KiB' % (arena_kb, F))
    for l in arena_full[:3]: fails.append('arena: ' + l)
    for k in (F + '->1', '1->' + F):
        if k not in seen: fails.append('live x%s not seen' % k)
    if not t0_dropped: fails.append('ma0000 record not dropped by its map')
    if not bind_threads or not live_threads <= bind_threads or not all(t.startswith('guest-') for t in live_threads):
        fails.append('live writes not (only) on the game thread that bound the chunks')
    for f in fails: print('  ' + f)
    print('field_0032: %s' % ('PASS' if not fails else 'FAIL'))
    return 0 if not fails else 1

if __name__ == '__main__':
    sys.exit(main())
