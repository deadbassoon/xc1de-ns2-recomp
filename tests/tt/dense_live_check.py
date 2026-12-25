#!/usr/bin/env python3
# Check of tests/tt/dense_live.tt (issue 0056): the dense ring of Gaur Plain (ma0301) as the log gives it. It must load at 50 (held), then
# go 50 -> 200, then 200 -> 50 -> 200 for each of the four directions, with material fade ends changed each time.   py -3 dense_live_check.py <run folder>
import glob, os, re, sys

run = sys.argv[1]
text = open(sorted(glob.glob(os.path.join(run, 'nxrt.log')))[0], encoding='utf-8', errors='replace').read()
loads = [int(m) for m in re.findall(r'grass: \S*ma0301\S*: x\S+: .*?dense ring: radius (\d+)', text)]
live = [(int(a), int(b), int(m)) for m, a, b in re.findall(r'grass: \S*ma0301\S*: x\S+ -> x\S+ live: .*?(\d+) material fade end\(s\) changed.*?dense ring radius (\d+) -> (\d+)', text)]
fails = []
if not loads or loads[-1] != 50: fails.append('ma0301 did not load at radius 50 while held: %s' % loads)
if [(a, b) for a, b, _ in live] != [(50, 200)] + 4 * [(200, 50), (50, 200)]: fails.append('live ring changes are not 50->200, then 4 times 200->50->200: %s' % live)
if any(m == 0 for _, _, m in live): fails.append('a ring change left the material fade ends as they were: %s' % live)
print('dense_live: loaded at %s, live (from, to, fade ends changed) %s' % (loads, live))
print('PASS (now compare the pairs dl_<n>_1x / dl_<n>_4x by eye)' if not fails else 'FAIL: ' + '; '.join(fails))
sys.exit(1 if fails else 0)
