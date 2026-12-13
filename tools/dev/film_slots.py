# Issue 0027 regression check: reads the [nvn] film_slot_trace lines (channel nvn.film) of a run's nxrt.log and says whether the film's
# pictures reach the GPU in order. Each "gpu present N" line (the bound picture buffer as the GPU read it) is matched with the decoder
# read whose picture has the same hash (a picture delivered more than once, such as black frames, matches the earliest such read
# that is not older than the picture before). PASS: no present shows an older picture than the one before it, and no present
# between the film's first and last decoded picture shows something that is not one of its pictures (a slot not yet written for
# this film, or a torn copy). Also says whether the film's last picture reached the screen and how many pictures never did.
#   py -3 tools\dev\film_slots.py <run folder or nxrt.log> [--show N]
import os
import re
import sys
from collections import Counter

kTail = 32   # presents at a film's end checked for a step back (the last picture must stay)

def main():
    args = sys.argv[1:]
    if not args:
        print(__doc__ or 'usage: film_slots.py <run folder or nxrt.log> [--show N]')
        return 2
    path = args[0]
    if os.path.isdir(path):
        path = os.path.join(path, 'nxrt.log')
    show = int(args[args.index('--show') + 1]) if '--show' in args else 0
    reads, gpu, binds = {}, [], []
    rx_read = re.compile(r'nvn\.film: read #(\d+) present (\d+) image \d+ y (\w+)')
    rx_gpu = re.compile(r'nvn\.film: gpu present (\d+) addr (\w+) y (\w+) cpu-at-replay (\w+)')
    rx_rep = re.compile(r'nvn\.film: rep present (\d+) addr (\w+)')
    rx_copy = re.compile(r'nvn\.film: copy (\w+) #')   # features/film_slot.cpp: done / clear (no picture ready) / ignored
    copies = Counter()
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            if 'nvn.film:' not in line:
                continue
            m = rx_read.search(line)
            if m:
                reads.setdefault(m.group(3), []).append((int(m.group(2)), int(m.group(1))))
                continue
            m = rx_gpu.search(line)
            if m:
                gpu.append((int(m.group(1)), m.group(2), m.group(3), m.group(4)))
                continue
            m = rx_rep.search(line)
            if m:
                binds.append((int(m.group(1)), m.group(2)))
                continue
            m = rx_copy.search(line)
            if m:
                copies[m.group(1)] += 1
    if not gpu or not reads:
        print('film_slots: no [nvn] film_slot_trace lines (film not reached, or the key was off)')
        return 2
    gpu.sort()
    binds.sort()

    # A picture the decoder delivers more than once (black frames, a still) matches several reads: take the earliest one that is not
    # older than the picture before, so only a real step back counts.
    seq, prev = [], -1
    for g in gpu:
        ks = sorted(k for p, k in reads.get(g[2], ()) if p <= g[0] + 1)
        fwd = [k for k in ks if k >= prev]
        lab = fwd[0] if fwd else (ks[-1] if ks else -1)
        seq.append(lab)
        if lab >= 0:
            prev = lab
    back = [i + 1 for i, (a, b) in enumerate(zip(seq, seq[1:])) if a >= 0 and b >= 0 and b < a]
    unknown = sum(1 for s in seq if s < 0)
    # Films: a film draws every present from its own ring of (up to) three slots, so a pause in the draws (more than 8 presents; 17
    # between the two films of 未来を掴む者) or a fourth slot address starts the next film.
    films, ring = [0], set()
    for i, g in enumerate(gpu):
        if i and (g[0] - gpu[i - 1][0] > 8 or (g[1] not in ring and len(ring) == 3)):
            films.append(i)
            ring = set()
        ring.add(g[1])
    films.append(len(gpu))
    allreads = sorted((p, k) for v in reads.values() for p, k in v)
    inside, film_lines = [], []
    for f, (lo, hi) in enumerate(zip(films, films[1:])):
        known = [i for i in range(lo, hi) if seq[i] >= 0]
        if not known:
            continue
        inside += [i for i in range(known[0], known[-1] + 1) if seq[i] < 0]
        # This film's reads: after the previous film's last present, before the next film's first one.
        end = gpu[hi][0] if hi < len(gpu) else 1 << 62
        start = gpu[lo - 1][0] if lo else -1
        ks = [k for p, k in allreads if start < p < end]
        shown = set(seq[i] for i in known)
        first, last = min(shown), max(ks + list(shown))
        never = sum(1 for k in set(ks) if first <= k <= last and k not in shown)
        # The film's end: once the game stops copying, the last copied picture must stay (a step back there is counted in "back" too).
        tail = sum(1 for i in back if hi - kTail <= i < hi)
        film_lines.append('  film %d: presents %d..%d, pictures #%d..#%d, not matched inside %d, never shown %d, last picture #%d shown: %s;'
                          ' ends on #%d, steps back in its last %d presents %d'
                          % (f + 1, gpu[lo][0], gpu[hi - 1][0], first, last,
                             sum(1 for i in range(known[0], known[-1] + 1) if seq[i] < 0), never, last,
                             'yes' if last in shown else 'no (last shown #%d)' % max(shown), seq[known[-1]], kTail, tail))
    diff = sum(1 for g in gpu if g[2] != g[3])
    names = {a: 'ABCDEFGH'[i] for i, a in enumerate(sorted(set(g[1] for g in gpu)))}
    runs, cur, n = [], None, 0
    for _, a in binds:
        if a != cur:
            if cur is not None:
                runs.append(n)
            cur, n = a, 0
        n += 1
    nreads = sum(len(v) for v in reads.values())
    print('film_slots: %d presents, %d decoder reads; steps back %d; pictures not matched %d; GPU != CPU at replay %d' %
          (len(gpu), nreads, len(back), unknown, diff))
    for line in film_lines:
        print(line)
    if copies:
        print('  game copies into the ring: %s' % ', '.join('%s %d' % kv for kv in sorted(copies.items())))
    print('  bound-slot run lengths (presents): %s' % ', '.join('%dx%d' % kv for kv in sorted(Counter(runs).items())))
    for i in (back + inside)[:10]:
        lo, hi = max(0, i - 4), min(len(gpu), i + 4)
        print('  %s at present %d: %s' % ('back' if i in back else 'unmatched', gpu[i][0], ' '.join('%s%d' % (names[gpu[j][1]], seq[j]) for j in range(lo, hi))))
    if show:
        mid = len(gpu) // 2
        print('  presents %d..: %s' % (gpu[mid][0], ' '.join('%s%d' % (names[g[1]], seq[mid + j]) for j, g in enumerate(gpu[mid:mid + show]))))
    ok = not back and not inside
    print('film_slots: %s' % ('PASS' if ok else 'FAIL'))
    return 0 if ok else 1

if __name__ == '__main__':
    sys.exit(main())
