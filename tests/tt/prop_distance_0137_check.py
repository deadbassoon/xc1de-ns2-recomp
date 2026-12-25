#!/usr/bin/env python3
# Check of tests/tt/prop_distance_0137.tt (issue 0137): how many of ma2101's glowing stalks the traced frames draw. Their head is drawn
# with fragment shader 320d79d3: index count 90 = the full stalk, 3 = the far one (a single triangle).
#   py -3 prop_distance_0137_check.py <run loaded at 1x> [<run loaded at 4x>]
# Before the fix every state draws the same few; after it 4x draws many more full ones, loaded and live, and 1x the console's.
import os
import re
import sys

STATES = ('loaded', 'live4', 'live1')


def read(run):
    out, state, inside, stalk = {}, None, False, False
    log = open(os.path.join(run, 'nxrt.log'), encoding='utf-8', errors='replace').read().splitlines()
    for line in log:
        m = re.search(r'PROP_DISTANCE (\w+)$', line)
        if m:
            state = m[1]
        elif 'nvn.trace: ---- frame' in line:
            inside = state is not None and state not in out
            if inside:
                out[state] = {90: 0, 3: 0}
        elif inside and 'nvn.trace: draw #' in line:
            stalk = ' fs 320d79d3' in line
        elif inside and stalk:
            m = re.search(r'indexed: count (\d+) type \d+ instances (\d+)', line)
            if m and int(m[1]) in (90, 3):
                out[state][int(m[1])] += int(m[2])
                stalk = False
    limits = [tuple(map(int, m)) for m in re.findall(r'model constants (\d+) of 768 blocks, (\d+) KiB of 512; stream max (\d+) KiB of (\d+)', '\n'.join(log))]
    said = [l.split('] ', 1)[-1] for l in log if 'prop distance:' in l]
    return out, limits, said


def main(argv):
    fails, runs = [], []
    for run in argv:
        got, limits, said = read(run)
        runs.append(got)
        print(run)
        for line in said:
            print('  ' + line)
        print('  full / far: ' + ', '.join('%s %d / %d' % (s, got[s][90], got[s][3]) if s in got else s + ' no trace' for s in STATES))
        if limits:
            print('  most in a frame: model constants %d of 768 blocks, %d of 512 KiB; instance stream %d of %d KiB' % tuple(max(x[i] for x in limits) for i in range(4)))
            if max(x[0] for x in limits) > 600 or max(x[1] for x in limits) > 400:
                fails.append('the model constants come near their room')
        if any(s not in got or not sum(got[s].values()) for s in STATES):
            fails.append('no stalks traced in %s: not at the save, or the trace is missing' % run)
            continue
        if got['live4'][90] < 2 * got['live1'][90]:
            fails.append('%s: 4x live draws %d full stalks, 1x live %d' % (run, got['live4'][90], got['live1'][90]))
    if len(runs) == 2 and not fails:
        one, four = runs[0]['loaded'], runs[1]['loaded']
        if four[90] < 2 * one[90]:
            fails.append('loaded at 4x draws %d full stalks, loaded at 1x %d' % (four[90], one[90]))
        for a, b, what in ((runs[0]['live4'], four, '4x live and loaded'), (runs[1]['live1'], one, '1x live and loaded')):
            if abs(a[90] - b[90]) > 0.15 * max(a[90], b[90]) + 3:
                fails.append('%s differ: %d and %d full stalks' % (what, a[90], b[90]))
    print('PASS' if not fails else 'FAIL: ' + '; '.join(fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
