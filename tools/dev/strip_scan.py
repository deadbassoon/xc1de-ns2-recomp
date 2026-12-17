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


def read_strip(path):
    frames = []
    with open(path, 'rb') as f:
        while True:
            h = f.read(20)
            if len(h) < 20:
                break
            magic, fno, w, hh = struct.unpack('<IQII', h)
            if magic != 0x50545358:
                raise SystemExit('bad record at frame %d' % len(frames))
            raw = f.read(w * hh * 4)
            if len(raw) < w * hh * 4:
                break
            frames.append((fno, np.frombuffer(raw, np.uint8).reshape(hh, w, 4)[:, :, :3].astype(np.int16)))
    frames.sort(key=lambda x: x[0])
    return frames


def outliers(frames, thresh, min_px):
    res = []
    for i in range(1, len(frames) - 1):
        a, b, c = frames[i - 1][1], frames[i][1], frames[i + 1][1]
        dab = np.abs(b - a).max(axis=2) > thresh
        dcb = np.abs(b - c).max(axis=2) > thresh
        agree = np.abs(a - c).max(axis=2) < thresh // 2
        n = int((dab & dcb & agree).sum())
        if n >= min_px:
            res.append((i, n))
    return res


def selftest():
    rng = np.random.default_rng(1)
    base = rng.integers(0, 60, (54, 96, 3)).astype(np.int16)
    fr = [(k, base.copy()) for k in range(6)]
    fr[3][1][10:20, 10:40] = 250   # explosion in one frame
    assert [i for i, _ in outliers(fr, 50, 40)] == [3], outliers(fr, 50, 40)
    fr2 = [(k, base.copy()) for k in range(6)]
    for k in range(3, 6): fr2[k][1][10:20, 10:40] = 250   # a change that stays (cut): not flagged
    assert outliers(fr2, 50, 40) == []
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
    frames = read_strip(a.strip)
    fl = outliers(frames, a.thresh, a.min_px)
    print('strip: %d frames (%d..%d), flagged %d' % (len(frames), frames[0][0] if frames else -1, frames[-1][0] if frames else -1, len(fl)))
    for i, n in fl:
        print('  frame %d: %d outlier pixels' % (frames[i][0], n))
    if a.out and fl:
        from PIL import Image
        os.makedirs(a.out, exist_ok=True)
        for i, n in fl[:a.max_save]:
            row = np.concatenate([frames[i - 1][1], frames[i][1], frames[i + 1][1]], axis=1).astype(np.uint8)
            Image.fromarray(row).save(os.path.join(a.out, 'flag_%06d.png' % frames[i][0]))
    return 1 if fl else 0


if __name__ == '__main__':
    sys.exit(main())
