# Issue 0032 regression check for tests/tt/field_0032.tt: grass distance applied live, without an area load.
#   py -3 tests/tt/field_0032_check.py <run dir>      (the agent-run folder: nxrt.log, shots\)
# PASS when, after the script's `@config xc1de grass_distance 4`, the log shows the loaded Colony 9 foliage chunk rewritten live
# (`grass: /seamwork/mpfmap/ma0101/bin: x1 -> x4 live: N grid radius(es)`, N > 0) and, after `@config ... 1`, rewritten back.
# Before the fix nothing reacts to the change until an area loads: FAIL. The radii are what the game reads every frame (issue 0032
# finding 4); that x4 radii are visible was measured at load time (investigator: mid-field band edge density 2.37 at x1, 4.35 at x4).
# The shots are reported, not judged: the camera does not come back to exactly the same view after the turn (it drifts a little
# each time, also with @rate), so the same band of two shots is not the same ground. Exit code 0 pass, 1 fail, 2 no log.
import os, re, sys
import numpy as np
from PIL import Image

BANDS = (520, 560, 600, 640)

def density(path):
    im = Image.open(path).convert('L')
    if im.size != (1920, 1080): im = im.resize((1920, 1080), Image.BILINEAR)
    a = np.asarray(im, dtype=np.float32)
    dx = np.abs(np.diff(a[:, 560:1580], axis=1))
    return {y: float(dx[y:y + 40].mean()) for y in BANDS}

def main():
    run = sys.argv[1] if len(sys.argv) > 1 else '.'
    for n in ('x1_before', 'x4_still', 'x4_live', 'x1_after'):
        p = os.path.join(run, 'shots', n + '.png')
        if os.path.exists(p):
            v = density(p)
            print('%-10s ' % n + '  '.join('y%d %.2f' % (y, v[y]) for y in BANDS))
    log = os.path.join(run, 'nxrt.log')
    if not os.path.exists(log):
        print('field_0032: no nxrt.log'); return 2
    want, seen = None, {}
    for line in open(log, encoding='utf-8', errors='replace'):
        m = re.search(r'script: config \[xc1de\] grass_distance = (\S+)', line)
        if m: want = m.group(1)
        m = re.search(r'grass: /seamwork/mpfmap/ma0101/bin: x(\S+) -> x(\S+) live: (\d+) grid radius', line)
        if m and want and m.group(2) == want and int(m.group(3)) > 0: seen[want] = line.strip()[:160]
    for k in ('4', '1'): print('live x%s: %s' % (k, seen.get(k, 'not seen')))
    ok = '4' in seen and '1' in seen
    print('field_0032: %s' % ('PASS' if ok else 'FAIL: the change did not reach the loaded grass'))
    return 0 if ok else 1

if __name__ == '__main__':
    sys.exit(main())
