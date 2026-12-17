#!/usr/bin/env python3
"""Scan a frame strip (`[shot] strip`, issue 0091) for one-frame glitches: vertex explosions, black flicker.

  py -3 tools/dev/strip_scan.py <strip.raw> [--thresh 50] [--min-px 2000] [--out dir] [--max-save 20]

A frame is flagged when at least --min-px pixels differ by more than --thresh (max over RGB, 0-255) from BOTH
neighbours while those two neighbours agree there (differ by less than thresh/2): the frame is an outlier in time.
Camera cuts and fast motion move the neighbours apart, so they are not flagged. The strip is every Nth frame, so
only glitches that last into a captured frame are seen; with N=1 each presented frame is checked.
Default --min-px 2000 (1.5% of a 480x270 frame): the baseline of ordinary motion flags 30-60% of frames at 40 (issue 0091). Flagged frames are saved (frame, its neighbours) as PNG to --out. Exit code 1 if anything was flagged.
Record format: u32 'XSTP', u64 frame, u32 w, u32 h, w*h*4 RGBA8. `--selftest` checks the logic on synthetic frames.
"""
import argparse, os, struct, sys
import numpy as np


def iter_strip(path):
    """Yield (frame, w, h, RGB int16 array) one record at a time."""
    with open(path, 'rb') as f:
        while True:
            h = f.read(20)
            if len(h) < 20:
                return
            magic, fno, w, hh = struct.unpack('<IQII', h)
            if magic != 0x50545358:
                raise SystemExit('bad record after frame %d' % fno)
            raw = f.read(w * hh * 4)
            if len(raw) < w * hh * 4:
                return
            yield fno, w, hh, np.frombuffer(raw, np.uint8).reshape(hh, w, 4)[:, :, :3]


def outlier_count(a, b, c, thresh):
    a, b, c = (x.astype(np.int16) for x in (a, b, c))
    dab = np.abs(b - a).max(axis=2) > thresh
    dcb = np.abs(b - c).max(axis=2) > thresh
    agree = np.abs(a - c).max(axis=2) < thresh // 2
    return int((dab & dcb & agree).sum())


def scan(frames_iter, thresh, min_px, keep=None):
    """Sliding window of 3 records (memory: three frames). A size change starts a new segment: triplets of mixed sizes are skipped.
    Returns (frame count, [(frame, n)], number of size changes); keep(triplet) is called for each flagged one."""
    win = []
    total = changes = 0
    flagged = []
    for fno, w, h, px in frames_iter:
        total += 1
        if win and win[-1][1].shape != px.shape:
            changes += 1
            win = []
        win.append((fno, px))
        if len(win) > 3:
            win.pop(0)
        if len(win) == 3:
            n = outlier_count(win[0][1], win[1][1], win[2][1], thresh)
            if n >= min_px:
                flagged.append((win[1][0], n))
                if keep:
                    keep(list(win), n)
    return total, flagged, changes


def selftest():
    rng = np.random.default_rng(1)
    base = rng.integers(0, 60, (54, 96, 3)).astype(np.int16)
    def it(frs):
        return ((k, x.shape[1], x.shape[0], x.astype(np.uint8)) for k, x in frs)
    fr = [(k, base.copy()) for k in range(6)]
    fr[3][1][10:20, 10:40] = 250   # explosion in one frame
    assert [i for i, _ in scan(it(fr), 50, 40)[1]] == [3]
    fr2 = [(k, base.copy()) for k in range(6)]
    for k in range(3, 6): fr2[k][1][10:20, 10:40] = 250   # a change that stays (cut): not flagged
    assert scan(it(fr2), 50, 40)[1] == []
    fr3 = fr[:3] + [(k, np.zeros((27, 48, 3), np.int16)) for k in range(3, 6)]   # a size change: no crash, no mixed triplet
    t, fl, ch = scan(it(fr3), 50, 40)
    assert ch == 1 and fl == [], (ch, fl)
    print('selftest ok')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('strip', nargs='?')
    ap.add_argument('--thresh', type=int, default=50)
    ap.add_argument('--min-px', type=int, default=2000)
    ap.add_argument('--out', default='')
    ap.add_argument('--max-save', type=int, default=20)
    ap.add_argument('--selftest', action='store_true')
    a = ap.parse_args()
    if a.selftest:
        return selftest()
    if a.out:
        from PIL import Image
        os.makedirs(a.out, exist_ok=True)
    saved = [0]

    def keep(win, n):
        if a.out and saved[0] < a.max_save:
            saved[0] += 1
            row = np.concatenate([x[1] for x in win], axis=1)
            Image.fromarray(row).save(os.path.join(a.out, 'flag_%06d.png' % win[1][0]))
    total, fl, changes = scan(iter_strip(a.strip), a.thresh, a.min_px, keep)
    print('strip: %d frames, flagged %d, size changes %d' % (total, len(fl), changes))
    for f_, n in fl:
        print('  frame %d: %d outlier pixels' % (f_, n))
    return 1 if fl else 0


if __name__ == '__main__':
    sys.exit(main())
