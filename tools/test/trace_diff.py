#!/usr/bin/env python3
"""What a setting changes in a frame's GPU work: compares the draws and dispatches of two traced frames (issue 0115).

  py -3 tools/test/trace_diff.py <run A> <run B> [--all]

A run is an agent-run folder (or an nxrt.log) with one traced frame (`@shot nvntrace_<name>` in a script, or [nvn] trace_sec). Draws are
grouped by what they are (shaders, target format and size, blend), not by texture ids or addresses, which differ between runs. A pass that
only one of the runs has is listed; counts that merely differ (culling, particles) are listed with --all.
Exit code: 0 = the runs have the same passes, 1 = a pass exists in one run only, 2 = no trace found.
"""
import collections
import os
import re
import sys

LINE = re.compile(r'nvn\.trace: (draw|dispatch) #(\d+) (.*)$')
RT = re.compile(r't\d+:(\w+) (\d+x\d+x\d+)')


def frames(path):
    log = os.path.join(path, 'nxrt.log') if os.path.isdir(path) else path
    out, cur = [], None
    with open(log, encoding='utf-8', errors='replace') as f:
        for line in f:
            if 'nvn.trace: ---- frame' in line:
                cur = collections.OrderedDict()
                out.append(cur)
                continue
            m = LINE.search(line)
            if not m or cur is None:
                continue
            kind, num, rest = m.group(1), int(m.group(2)), m.group(3)
            if kind == 'draw':
                vs = re.search(r'\bvs (\S+)', rest)
                fs = re.search(r'\bfs (\S+)', rest)
                rt = rest.split('| rt', 1)[-1].split('| blend', 1)[0]
                colour, _, depth = rt.partition(' ds ')
                blend = re.search(r'\| blend (\d+)', rest)
                key = ('draw', vs.group(1) if vs else '-', fs.group(1) if fs else '-',
                       ' + '.join(' '.join(x) for x in RT.findall(colour)) or '(depth only)',
                       ' '.join(RT.search(depth).groups()) if RT.search(depth) else '-', 'blend ' + (blend.group(1) if blend else '?'))
            else:
                cs = re.search(r'\bcs (\S+)', rest)
                key = ('dispatch', cs.group(1) if cs else rest[:40])
            first, n = cur.get(key, (num, 0))
            cur[key] = (first, n + 1)
    return [f for f in out if f]


def main(argv):
    args = [a for a in argv if not a.startswith('--')]
    if len(args) != 2:
        print(__doc__)
        return 2
    fa, fb = frames(args[0]), frames(args[1])
    if not fa or not fb:
        print('no traced frame in', args[0] if not fa else args[1])
        return 2
    a, b = fa[-1], fb[-1]
    print('A %s: %d draws in %d passes' % (args[0], sum(n for _, n in a.values()), len(a)))
    print('B %s: %d draws in %d passes' % (args[1], sum(n for _, n in b.values()), len(b)))
    only = 0
    for name, x, y in (('only in A', a, b), ('only in B', b, a)):
        for key, (first, n) in x.items():
            if key not in y:
                only += 1
                print('  %s: %4dx from #%-5d %s' % (name, n, first, ' | '.join(key)))
    if '--all' in argv:
        for key, (first, n) in a.items():
            if key in b and b[key][1] != n:
                print('  count: %d -> %d  %s' % (n, b[key][1], ' | '.join(key)))
    print('passes in one run only: %d' % only)
    return 1 if only else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
