#!/usr/bin/env python3
# Check of tests/tt/dense_live.tt (issue 0056): the dense ring of Gaur Plain (ma0301) as the log gives it. It must load at 50 (held), then
# go 50 -> 200 -> 50 -> 200 with material fade ends changed each time, and the largest list must follow (measured: 8284 at 50, 72000 to
# 86000 at 200; read at each DENSE_LIVE mark, after the camera moved).   py -3 dense_live_check.py <run folder>
import os, re, sys

text = open(os.path.join(sys.argv[1], 'nxrt.log'), encoding='utf-8', errors='replace').read()
loads = [int(m) for m in re.findall(r'grass: \S*ma0301\S*: x\S+: .*?dense ring: radius (\d+)', text)]
live = [(int(a), int(b), int(m)) for m, a, b in re.findall(r'grass: \S*ma0301\S*: x\S+ -> x\S+ live: .*?(\d+) material fade end\(s\) changed.*?dense ring radius (\d+) -> (\d+)', text)]
lists, last, t_mark = {}, 0, None
for m in re.finditer(r'\[\s*([\d.]+)[^\n]*?(?:DENSE_LIVE (\S+)|largest list (\d+) instances)', text):
    if m[2]: t_mark = m[2]
    elif t_mark: lists.setdefault(t_mark, int(m[3])); t_mark = None   # the first probe line after the mark
fails = []
if not loads or loads[-1] != 50: fails.append('ma0301 did not load at radius 50 while held: %s' % loads)
if [(a, b) for a, b, _ in live] != [(50, 200), (200, 50), (50, 200)]: fails.append('live ring changes are not 50->200, 200->50, 50->200: %s' % live)
if any(m == 0 for _, _, m in live): fails.append('a ring change left the material fade ends as they were: %s' % live)
for k in ('held', '1x'):
    if not 0 < lists.get(k, 0) < 20000: fails.append('%s: largest list %s, want the console ring (under 20000)' % (k, lists.get(k)))
for k in ('4x', '4x_again'):
    if lists.get(k, 0) < 40000: fails.append('%s: largest list %s, want the wide ring (over 40000)' % (k, lists.get(k)))
print('dense_live: loaded at %s, live (from, to, fade ends changed) %s, largest lists %s' % (loads, live, lists))
print('PASS (the shots: bare slope in dl_held and dl_1x, grass in dl_4x and dl_4x_again)' if not fails else 'FAIL: ' + '; '.join(fails))
sys.exit(1 if fails else 0)
