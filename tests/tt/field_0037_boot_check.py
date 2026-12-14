# Issue 0037 review, findings 1 and 2: log check for tests/tt/field_0037_boot.tt (boot at grass_distance = 4, grass_probe on).
#   py -3 tests/tt/field_0037_boot_check.py <run dir>
# PASS when: every chunk with a dense group at x4 says "converted" (never "loaded at x1"); the load line names the level bias; the
# probe never saw the level bias change after it became readable (a change would make the stored level wrong: re-converted live).
import re, sys, os
log = os.path.join(sys.argv[1], 'nxrt.log')
if not os.path.exists(log): print('no nxrt.log'); sys.exit(2)
fails, biases, loads = [], [], 0
for l in open(log, encoding='utf-8', errors='replace'):
    m = re.search(r'level bias (-?\d+) -> (-?\d+)', l)
    if m: biases.append((int(m.group(1)), int(m.group(2))))
    if re.search(r'grass: /seamwork/mpfmap/\S+: x4: ', l):
        loads += 1
        if 'loaded at x1' in l or 'factor 1 at load' in l: fails.append('dense group kept at x4: ' + l.strip()[:200])
        if 'dense ring: radius' in l and ' at bias ' not in l: fails.append('no bias on the dense line: ' + l.strip()[:200])
        if 'dense ring: radius' in l: print(l.strip()[-200:])
readable = [b for _, b in biases if b >= 0]
print('chunk loads at x4: %d; bias changes: %s' % (loads, biases))
if not loads: fails.append('no chunk loaded at x4')
if len(set(readable)) > 1: fails.append('level bias changed while running: %s' % readable)
for f in fails: print('  ' + f)
print('field_0037_boot: %s' % ('PASS' if not fails else 'FAIL'))
sys.exit(1 if fails else 0)
