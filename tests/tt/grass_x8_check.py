# Issue 0039 regression check: grass_distance = 8 is honoured (before the fix the setting was clamped to 4 and the log said "x4").
#   py -3 tests/tt/grass_x8_check.py <run dir>   (agent-run folder of perf_rotate_grass.tt run with -Set xc1de.grass_distance=8)
# PASS: the Colony 9 foliage chunk (ma0101) is loaded at x8 with all radii/fades/materials raised, the effect arena is at least
# 8192 KiB (x8 needs 8^2 x the game's 128 KiB) and never overflowed.
import re, sys
log = open(sys.argv[1] + '/nxrt.log', encoding='utf-8', errors='replace').read()
ok = re.search(r'grass: /seamwork/mpfmap/ma0101/bin: x8: (\d+) of \1 grid radius', log) is not None
full = 'fx arena full' in log
# (review of issue 0039) the arena must cover x8: 8^2 x 128 KiB = 8192 KiB (the default since then; the old 2048 did not)
m = re.search(r'fx arena: effect lists get an arena of (\d+) KiB', log)
kb = int(m.group(1)) if m else 0
print('x8 load line:', ok, '| arena overflow:', full, '| arena KiB:', kb)
sys.exit(0 if ok and not full and kb >= 8192 else 1)
