#!/usr/bin/env python3
"""Do two runs show a different picture? Compares two sets of screenshots against the scene's own frame-to-frame noise (issues 0007, 0115).

  py -3 tools/test/compare.py <run A> <run B> [--shots s1,s2,s3] [--shots-b t1,t2,t3] [--out diff.png] [--expect same|different]

A run is an agent-run folder (its shots\\ is used) or a folder of PNGs. Each set holds several shots of one standing-still scene. Per 8 x 8
block of the picture (at half size) the noise is the largest difference between two shots of the SAME run; a block counts as changed when the
two runs differ there, in every pair of shots, by more than that noise plus a margin. Wind, water and particles are noise; a setting is not.
Two separate runs of one build already differ by ~13 % (characters, clouds, time of day), so change the setting inside ONE run (live session,
tests/tt/live_slot.tt), go back to the first state, and give the A/A pair as the control: only a change clearly above it counts. Then look at
the --out picture: the change must be where the setting acts.
Exit code: with --expect, 0 when the result is as expected; without, 0.
"""
import argparse
import glob
import itertools
import os
import sys

import numpy as np
from PIL import Image

BLOCK, MARGIN, CHANGED_PCT = 8, 2.0, 1.5   # margin in 8-bit levels; "different" from 1.5 % changed blocks (repeats in one run: up to ~1 %)


def load(run, names):
    d = os.path.join(run, 'shots') if os.path.isdir(os.path.join(run, 'shots')) else run
    files = [os.path.join(d, n + '.png') for n in names] if names else sorted(glob.glob(os.path.join(d, '*.png')))
    out = []
    for f in files:
        im = Image.open(f).convert('RGB')
        im = im.resize((im.width // 2, im.height // 2), Image.BOX)
        a = np.asarray(im, dtype=np.float32)
        h, w = a.shape[0] // BLOCK * BLOCK, a.shape[1] // BLOCK * BLOCK
        a = a[:h, :w].reshape(h // BLOCK, BLOCK, w // BLOCK, BLOCK, 3).mean(axis=(1, 3))
        out.append(a)
    if len(out) < 2:
        sys.exit('compare: %s needs at least two shots (found %d)' % (d, len(out)))
    return out


def diff(a, b):
    return np.abs(a - b).max(axis=2)


def main():
    p = argparse.ArgumentParser()
    p.add_argument('a')
    p.add_argument('b')
    p.add_argument('--shots', default='')
    p.add_argument('--shots-b', default='', help='other shot names for B (two states of one live session)')
    p.add_argument('--out', default='')
    p.add_argument('--expect', choices=['same', 'different'])
    o = p.parse_args()
    names = [n for n in o.shots.split(',') if n]
    A, B = load(o.a, names), load(o.b, [n for n in o.shots_b.split(',') if n] or names)
    if A[0].shape != B[0].shape:
        sys.exit('compare: the pictures differ in size')
    noise = np.maximum.reduce([diff(x, y) for s in (A, B) for x, y in itertools.combinations(s, 2)])
    between = np.minimum.reduce([diff(x, y) for x in A for y in B])
    changed = between > noise + MARGIN
    pct = 100.0 * changed.mean()
    ma, mb = np.mean(A, axis=0), np.mean(B, axis=0)
    verdict = 'different' if pct >= CHANGED_PCT else 'same'
    print('changed blocks %.2f %%  (largest steady change %.1f levels; brightness %+.2f; scene noise median %.1f, p95 %.1f) -> %s'
          % (pct, float((between * changed).max()), float(mb.mean() - ma.mean()), float(np.median(noise)), float(np.percentile(noise, 95)), verdict))
    if o.out:
        heat = np.clip(np.where(changed, 64 + between * 6, 0), 0, 255).astype(np.uint8)
        grey = (ma.mean(axis=2) * 0.5).astype(np.uint8)
        img = np.stack([np.maximum(grey, heat), grey, grey], axis=2)
        Image.fromarray(img).resize((img.shape[1] * 6, img.shape[0] * 6), Image.NEAREST).save(o.out)
    return 0 if not o.expect or o.expect == verdict else 1


if __name__ == '__main__':
    sys.exit(main())
