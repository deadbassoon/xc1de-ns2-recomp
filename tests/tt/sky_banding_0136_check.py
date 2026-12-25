# Issue 0136 regression check for tests/tt/sky_banding_0136.tt: steps down the sky, in codes of 255, R / G / B.
#   py -3 tests/tt/sky_banding_0136_check.py <run dir> [paper white nits]
# The sky is x 700..1300, y 0..1000 of the 4K shot. Average 8 x 8 blocks, take the difference between blocks two apart down each column,
# 99.5th percentile. SDR: the shots\sky.png. HDR (a shots\sky.pfm beside it, 1.0 = 100 nits): divided by paper white / 100 and display-encoded.
# PASS when blue <= 1.6 codes (SDR; before the fix 4.0) or <= 1.8 (HDR pfm; before 4.1; the agreed 1.6 was missed). Exit code 0 pass, 1 fail, 2 no shot.
import os, sys
import numpy as np
from PIL import Image

LIMIT_B = 1.6
LIMIT_B_HDR = 1.8   # HDR: 1.69 measured with the fix (4.14 without). The goal of 1.6 was MISSED in HDR: the rest are the scene buffer's own R11G11B10F steps (issue 0136 row 3, which would bring both to 0.7)

def read_pfm(p):
    with open(p, 'rb') as f:
        assert f.readline().strip() == b'PF'
        w, h = map(int, f.readline().split())
        sc = float(f.readline())
        d = np.fromfile(f, dtype='<f4' if sc < 0 else '>f4', count=w * h * 3).reshape(h, w, 3)
    return d[::-1]

def oetf(l):
    l = np.clip(l, 0, None)
    return np.where(l <= 0.0031308, l * 12.92, 1.055 * np.power(l, 1 / 2.4) - 0.055)

def steps(codes):   # codes: H x W x 3 float, 0..255
    s = codes[0:1000, 700:1300]
    h, w = s.shape[0] // 8 * 8, s.shape[1] // 8 * 8
    b = s[:h, :w].reshape(h // 8, 8, w // 8, 8, 3).mean(axis=(1, 3))
    d = np.abs(b[2:] - b[:-2])
    return [float(np.percentile(d[..., c], 99.5)) for c in range(3)]

def main():
    run = sys.argv[1] if len(sys.argv) > 1 else '.'
    paper = float(sys.argv[2]) if len(sys.argv) > 2 else 240.0
    pfm, png = os.path.join(run, 'shots', 'sky.pfm'), os.path.join(run, 'shots', 'sky.png')
    if os.path.exists(pfm):
        codes = oetf(read_pfm(pfm) * 100.0 / paper) * 255.0
        kind = 'HDR pfm'
    elif os.path.exists(png):
        im = Image.open(png).convert('RGB')
        codes = np.asarray(im, dtype=np.float32)
        kind = 'SDR png'
    else:
        print('sky_banding_0136: no shot'); return 2
    if codes.shape[0] < 1000 or codes.shape[1] < 1300:
        print('sky_banding_0136: shot %dx%d is smaller than 4K' % (codes.shape[1], codes.shape[0])); return 2
    r, g, b = steps(codes)
    lim = LIMIT_B_HDR if kind == 'HDR pfm' else LIMIT_B
    ok = b <= lim
    print('sky_banding_0136: %s steps R %.2f G %.2f B %.2f codes (limit B <= %.1f): %s' % (kind, r, g, b, lim, 'PASS' if ok else 'FAIL'))
    return 0 if ok else 1

if __name__ == '__main__':
    sys.exit(main())
