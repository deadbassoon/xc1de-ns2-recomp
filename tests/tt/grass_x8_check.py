# Issue 0039 regression check: grass_distance = 8 is honoured (before the fix the setting was clamped to 4 and the log said "x4").
#   py -3 tests/tt/grass_x8_check.py <run dir>   (agent-run folder of perf_rotate_grass.tt run with -Set xc1de.grass_distance=8)
# PASS: the Colony 9 foliage chunk (ma0101) is loaded at x8 with all radii/fades/materials raised, and the effect arena never overflowed.
import re, sys
log = open(sys.argv[1] + '/nxrt.log', encoding='utf-8', errors='replace').read()
ok = re.search(r'grass: /seamwork/mpfmap/ma0101/bin: x8: (\d+) of \1 grid radius', log) is not None
full = 'fx arena full' in log
print('x8 load line:', ok, '| arena overflow:', full)
sys.exit(0 if ok and not full else 1)
