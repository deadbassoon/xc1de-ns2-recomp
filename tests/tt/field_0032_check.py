# Issue 0032 regression check for tests/tt/field_0032.tt: grass distance applied live.
#   py -3 tests/tt/field_0032_check.py <run>/shots
# Edge density (mean |dx| of the grey image) per 40-pixel band of the middle distance, x 560-1580 at 1920x1080 (other sizes are
# scaled to it). Grass x4 places sparse tufts out towards the shore where x1 leaves bare ground, which raises the density of the
# bands at y 560 and 600 (investigator, load-time x1 2.37 / x4 4.35 at y 560). PASS when x4_live is at least 1.3x both x1 shots in
# the y 560 band; exit code 0 pass, 1 fail, 2 shots missing.
import os, sys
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
    d = sys.argv[1] if len(sys.argv) > 1 else '.'
    shots = {}
    for n in ('x1_before', 'x4_still', 'x4_live', 'x1_after'):
        p = os.path.join(d, n + '.png')
        if os.path.exists(p): shots[n] = density(p)
    for n, v in shots.items(): print('%-10s ' % n + '  '.join('y%d %.2f' % (y, v[y]) for y in BANDS))
    if not all(n in shots for n in ('x1_before', 'x4_live', 'x1_after')):
        print('field_0032: shots missing'); return 2
    hi = shots['x4_live'][560]
    lo = max(shots['x1_before'][560], shots['x1_after'][560])
    ok = hi >= 1.3 * lo
    print('field_0032: %s: x4_live %.2f vs x1 %.2f at y 560 (needs 1.3x)' % ('PASS' if ok else 'FAIL', hi, lo))
    return 0 if ok else 1

if __name__ == '__main__':
    sys.exit(main())
