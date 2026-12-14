# Issue 0037 review rounds 1 and 2: log check for tests/tt/field_0037_boot.tt (boot at grass_distance = 4, grass held for the first
# 120 s by [xc1de] grass_hold_s, grass_probe on).
#   py -3 tests/tt/field_0037_boot_check.py <run dir>
# PASS when:
#   - no chunk loaded with the setting above 1 keeps its dense group on 5-unit cells ("dense ring: console (": the arena is armed here),
#   - a chunk with a dense group loaded while held (load line "x1: ...; setting x4, held"): its dense line says radius 50, the probe
#     reads 50 in the chunk while it is at x1 (the radius the game draws the converted ring with: round 2 finding 1), and the live
#     raise once the hold ends moves it 50 -> 75,
#   - every dense line names the level bias and the probe never saw the bias change once readable.
import re, sys, os
log = os.path.join(sys.argv[1], 'nxrt.log')
if not os.path.exists(log): print('no nxrt.log'); sys.exit(2)
LOAD = re.compile(r'grass: /seamwork/mpfmap/(\S+): x([\d.]+): .*; setting x([\d.]+)(, held)?')
PROBE = re.compile(r' (\S+/bin) x([\d.]+):((?: -?\d+| \?)+)')
fails, biases, loads = [], [], 0
held = {}        # chunk -> its dense line (a held load with a converted dense group)
probe_x1 = {}    # chunk -> set of group-0 radii the probe read while the chunk was at x1
raised = {}      # chunk -> (from, to) of the dense ring on its live raise from x1
for l in open(log, encoding='utf-8', errors='replace'):
    m = re.search(r'grass probe: level bias (-?\d+) -> (-?\d+)', l)
    if m: biases.append((int(m.group(1)), int(m.group(2))))
    m = LOAD.search(l)
    if m:
        name, f, want, h = m.group(1), float(m.group(2)), float(m.group(3)), bool(m.group(4))
        if want > 1: loads += 1
        if want > 1 and 'dense ring: console (' in l: fails.append('dense group kept with the setting at x%g: %s' % (want, l.strip()[-200:]))
        if 'dense ring: radius' in l:
            print(l.strip()[-260:])
            if ' at bias ' not in l: fails.append('no bias on the dense line: ' + l.strip()[-200:])
            if h:
                held[name] = l.strip()[-260:]
                if not re.search(r'dense ring: radius 50 \(', l): fails.append('held load of %s: dense line is not radius 50' % name)
    if 'grass probe:' in l:
        for pm in PROBE.finditer(l):
            if float(pm.group(2)) == 1.0 and pm.group(1) in held:
                probe_x1.setdefault(pm.group(1), set()).add(pm.group(3).split()[0])   # group 0: the dense ring of a field map
    m = re.search(r'grass: /seamwork/mpfmap/(\S+): x1 -> x[\d.]+ live: .*, dense ring radius (\d+) -> (\d+)', l)
    if m and m.group(1) in held and m.group(1) not in raised: raised[m.group(1)] = (int(m.group(2)), int(m.group(3)))
readable = [b for _, b in biases if b >= 0]
print('loads with the setting above 1: %d; held loads with a dense group: %s' % (loads, sorted(held)))
print('probe group-0 radius while held: %s; live raise: %s; bias changes: %s' % (probe_x1, raised, biases))
if not loads: fails.append('no chunk loaded with the setting above 1')
if not held: fails.append('no chunk with a dense group loaded while held (is [xc1de] grass_hold_s set past the Colony 9 load?)')
for n in held:
    if probe_x1.get(n) != {'50'}: fails.append('%s held: probe read dense radius %s in the chunk, want 50' % (n, sorted(probe_x1.get(n, ()))))
    if raised.get(n) != (50, 75): fails.append('%s: live raise after the hold moved the dense ring %s, want 50 -> 75' % (n, raised.get(n)))
if len(set(readable)) > 1: fails.append('level bias changed while running: %s' % readable)
for f in fails: print('  ' + f)
print('field_0037_boot: %s' % ('PASS' if not fails else 'FAIL'))
sys.exit(1 if fails else 0)
