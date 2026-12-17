#!/usr/bin/env python3
"""Scan a frame strip (`[shot] strip`, issue 0091) for one-frame glitches: vertex explosions, black flicker.

  py -3 tools/dev/strip_scan.py <strip.raw> [--thresh 50] [--min-px 2000] [--out dir] [--max-save 20] [--singles dir] [--peaks dir]

A frame is flagged when at least --min-px pixels differ by more than --thresh (max over RGB, 0-255) from BOTH
neighbours while those two neighbours agree there (differ by less than thresh/2): the frame is an outlier in time.
Camera cuts and fast motion move the neighbours apart, so they are not flagged. The strip is every Nth frame, so
only glitches that last into a captured frame are seen; with N=1 each presented frame is checked.
Default --min-px 2000 (1.5% of a 480x270 frame): the baseline of ordinary motion flags 30-60% of frames at 40 (issue 0091). Flagged frames are saved (frame, its neighbours) as PNG to --out. Exit code 1 if anything was flagged.
--singles dir (issue 0073): small one-frame explosions (a strand of hair) sit far below --min-px. Scan at --single-floor (150)
as well and report the isolated flags: >= --single-px (400) outlier pixels and no other flag >= the floor within --single-gap (6)
frames. Ordinary motion and camera cuts flag runs of neighbouring frames; a one-frame glitch flags alone. Their triplets are saved
to dir; the line `singles: N` is what agent-run puts into summary.json.
--peaks dir (issue 0073): bursts of explosions (one every few frames for seconds) are not isolated, so --singles misses them.
A peak is a frame whose outlier count is >= --peak-px (300) and >= --peak-ratio (2) times every other count within
--peak-gap (1) frames. Per-frame counts go to dir/counts.csv (frame,n), the peaks' triplets to dir (at most --max-peaks-save),
the line `peaks: N` into summary.json. Dust and fast particles peak too, and at 60 fps a 30 Hz walk cycle: look at each.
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


def scan(frames_iter, thresh, min_px, keep=None, counts=None):
    """Sliding window of 3 records (memory: three frames). A size change starts a new segment: triplets of mixed sizes are skipped.
    Returns (frame count, [(frame, n)], number of size changes); keep(triplet, n) is called for each flagged one; counts (a list)
    gets (frame, n) for every triplet."""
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
            if counts is not None:
                counts.append((win[1][0], n))
            if n >= min_px:
                flagged.append((win[1][0], n))
                if keep:
                    keep(list(win), n)
    return total, flagged, changes


def isolated(flags, min_px, gap):
    """Flags (frame, n) with n >= min_px and no other flag within +-gap frames (flags sorted by frame)."""
    out = []
    for i, (f, n) in enumerate(flags):
        if n < min_px:
            continue
        near = (i > 0 and f - flags[i - 1][0] <= gap) or (i + 1 < len(flags) and flags[i + 1][0] - f <= gap)
        if not near:
            out.append((f, n))
    return out


def peaks(counts, min_px, ratio, gap):
    """Counts (frame, n) in strip order: n >= min_px and n >= ratio * every other n within +-gap entries."""
    out = []
    for i, (f, n) in enumerate(counts):
        if n < min_px:
            continue
        nb = [counts[j][1] for j in range(max(0, i - gap), min(len(counts), i + gap + 1)) if j != i]
        if n >= ratio * max(nb + [1]):
            out.append((f, n))
    return out


def save_triplets(path, want, outdir, prefix):
    """Second pass: prev|frame|next PNG for each frame in want."""
    from PIL import Image
    win = []
    for fno, w, h, px in iter_strip(path):
        if win and win[-1][1].shape != px.shape:
            win = []
        win.append((fno, px))
        if len(win) > 3:
            win.pop(0)
        if len(win) == 3 and win[1][0] in want:
            Image.fromarray(np.concatenate([x[1] for x in win], axis=1)).save(
                os.path.join(outdir, '%s_%06d.png' % (prefix, win[1][0])))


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
    fl4 = [(100, 500), (103, 200), (200, 450), (300, 300), (400, 160), (420, 900)]
    assert isolated(fl4, 400, 6) == [(200, 450), (420, 900)], isolated(fl4, 400, 6)
    c5 = [(1, 10), (2, 700), (3, 20), (4, 650), (5, 30), (6, 400), (7, 300), (8, 250), (9, 900)]   # a burst: 2, 4 and 9 peak
    assert peaks(c5, 300, 2, 1) == [(2, 700), (4, 650), (9, 900)], peaks(c5, 300, 2, 1)
    assert isolated([x for x in c5 if x[1] >= 150], 400, 6) == []   # the same burst gives no singles
    print('selftest ok')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('strip', nargs='?')
    ap.add_argument('--thresh', type=int, default=50)
    ap.add_argument('--min-px', type=int, default=2000)
    ap.add_argument('--out', default='')
    ap.add_argument('--max-save', type=int, default=20)
    ap.add_argument('--singles', default='', help='dir: report isolated one-frame flags and save their triplets there')
    ap.add_argument('--single-floor', type=int, default=150)
    ap.add_argument('--single-px', type=int, default=400)
    ap.add_argument('--single-gap', type=int, default=6)
    ap.add_argument('--peaks', default='', help='dir: report peaks (bursts included), counts.csv and their triplets there')
    ap.add_argument('--peak-px', type=int, default=300)
    ap.add_argument('--peak-ratio', type=float, default=2.0)
    ap.add_argument('--peak-gap', type=int, default=1)
    ap.add_argument('--max-peaks-save', type=int, default=60)
    ap.add_argument('--selftest', action='store_true')
    a = ap.parse_args()
    if a.selftest:
        return selftest()
    if a.out or a.singles or a.peaks:
        from PIL import Image
    for d in (a.out, a.singles, a.peaks):
        if d:
            os.makedirs(d, exist_ok=True)
    saved = [0]

    def keep(win, n):
        if a.out and n >= a.min_px and saved[0] < a.max_save:
            saved[0] += 1
            row = np.concatenate([x[1] for x in win], axis=1)
            Image.fromarray(row).save(os.path.join(a.out, 'flag_%06d.png' % win[1][0]))
    floor = min(a.min_px, a.single_floor) if a.singles else a.min_px
    counts = [] if (a.peaks or a.singles) else None
    total, low, changes = scan(iter_strip(a.strip), a.thresh, floor, keep, counts)
    fl = [x for x in low if x[1] >= a.min_px]
    print('strip: %d frames, flagged %d, size changes %d' % (total, len(fl), changes))
    sg = []
    if a.singles:
        fr_ = [c[0] for c in counts]
        step = max(1, int(np.median(np.diff(fr_)))) if len(fr_) > 1 else 1   # frames per strip entry (-Strip N)
        gap_fr = a.single_gap * step   # --single-gap counts strip entries, like --peak-gap
        sg = isolated(low, a.single_px, gap_fr)
        print('singles: %d (isolated one-frame flags: >= %d px, no flag >= %d px within +-%d strip entries (%d frames); %d flags >= %d px)'
              % (len(sg), a.single_px, a.single_floor, a.single_gap, gap_fr, len(low), floor))
        for f_, n in sg:
            print('  single %d: %d outlier pixels' % (f_, n))
        want = {f for f, _ in sg}
        if want:   # second pass: the triplets around each single (prev | frame | next)
            save_triplets(a.strip, want, a.singles, 'single')
    pk = []
    if a.peaks:
        with open(os.path.join(a.peaks, 'counts.csv'), 'w') as f:
            f.writelines('%d,%d\n' % x for x in counts)
        pk = peaks(counts, a.peak_px, a.peak_ratio, a.peak_gap)
        print('peaks: %d (>= %d px and >= %gx every count within +-%d frames; the first %d saved as triplets)'
              % (len(pk), a.peak_px, a.peak_ratio, a.peak_gap, min(len(pk), a.max_peaks_save)))
        for f_, n in pk:
            print('  peak %d: %d outlier pixels' % (f_, n))
        if pk:
            save_triplets(a.strip, {f for f, _ in pk[:a.max_peaks_save]}, a.peaks, 'peak')
    for f_, n in fl:
        print('  frame %d: %d outlier pixels' % (f_, n))
    return 1 if fl else 0   # exit 1 = min-px flags only; singles and peaks are reported, not failed (docs/DIAGNOSTICS.md)


if __name__ == '__main__':
    sys.exit(main())
