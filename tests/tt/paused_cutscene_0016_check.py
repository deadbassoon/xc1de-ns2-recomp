# Issue 0016 regression check for tests/tt/paused_cutscene_0016.tt: a paused cutscene is a still picture.
#   py -3 tests/tt/paused_cutscene_0016_check.py <run dir> [max_percent]
# Metric: the worst share of pixels (percent) that differ by more than 8/255 between consecutive shots s000..s400, s_end, with the
# "Pause" label box (x 640-1280, y 500-575 of the 1920x1080 shot: its arrows animate) masked out.
# Also counts the dynamic-resolution ladder steps (`dynres: level a -> b`, needs xc1de.trace_dynres=1) logged between the
# `paused0016: paused` and `paused0016: end` script lines: the cause. PASS needs 0 steps AND worst <= max_percent. The pixel metric alone
# is luck-dependent (2 of 3 console runs stayed under it although the ladder stepped); the step count is not.
# PASS under max_percent (default 0.1). Measured: held top rung (default) 0.000-0.003; game's own ladder (dynamic_res=console) 0.842.
# Exit code 0 pass, 1 fail, 2 no shots.
import os, re, sys
import numpy as np
from PIL import Image

def load(p):
    im = Image.open(p).convert('RGB')
    if im.size != (1920, 1080): im = im.resize((1920, 1080), Image.BILINEAR)
    return np.asarray(im).astype(np.float32)

def main():
    run = sys.argv[1] if len(sys.argv) > 1 else '.'
    lim = float(sys.argv[2]) if len(sys.argv) > 2 else 0.1
    sd = os.path.join(run, 'shots')
    names = ['s%03d' % i for i in range(0, 401, 10)] + ['s_end']
    names = [n for n in names if os.path.exists(os.path.join(sd, n + '.png'))]
    if len(names) < 10:
        print('paused_cutscene_0016: only %d shots' % len(names)); return 2
    worst, at, prev = 0.0, '', load(os.path.join(sd, names[0] + '.png'))
    for n in names[1:]:
        cur = load(os.path.join(sd, n + '.png'))
        d = np.abs(cur - prev).mean(axis=2)
        d[500:575, 640:1280] = 0
        pct = float((d > 8).mean() * 100)
        if pct > worst: worst, at = pct, n
        prev = cur
    steps, seen_p, seen_e = 0, False, False
    log = os.path.join(run, 'nxrt.log')
    if os.path.exists(log):
        for l in open(log, errors='replace'):
            if 'paused0016: paused' in l: seen_p = True
            elif 'paused0016: end' in l: seen_e = True; break
            elif seen_p and 'dynres: level' in l: steps += 1
    if not (seen_p and seen_e):
        print('paused_cutscene_0016: log lacks the paused/end script lines (run with -DebugMode ... trace_dynres=1)'); return 2
    ok = worst <= lim and steps == 0
    print('paused_cutscene_0016: %d ladder steps while paused' % steps)
    print('paused_cutscene_0016: %d shots, worst %.3f %% of pixels > 8 (at %s), limit %.3f: %s' % (len(names), worst, at, lim, 'PASS' if ok else 'FAIL'))
    return 0 if ok else 1

if __name__ == '__main__':
    sys.exit(main())
