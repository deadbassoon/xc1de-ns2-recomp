# Check of tests/tt/dense_range.tt (issue 0056): the dense grass ring at 4x on Gaur Plain.
#   py -3 tests\tt\dense_range_check.py <run folder> [range [any]]    range: the grass_dense of the run (default 4); any: a map with no list
#   past 65535 (glowing-tendrils) passes without it
# Passes when, between DENSE_START and DENSE_END: a list passed 65535 instances (the scene exercises the 16-bit limit: else INCONCLUSIVE,
# exit 3), the cell pool was never empty, the stream stayed under its half, the stream advanced by at least the largest list (it follows the game's 16-bit count, which wraps), the dense ring reached range x 50, nothing was reserved short.
# Before the fix of issue 0056 (the game's 16-bit count wrapped) the same run drew garbage, and the pool ran empty from 3.5x: this check
# fails there on the pool and the missing `largest list`. The shots dr_*.png are judged by eye. Exit 0 pass, 1 fail, 2 no log, 3 inconclusive.
import os, re, sys

PROBE = re.compile(r'grass probe: X \w+: pool empty in (\d+) of (\d+) samples, free nodes (-?\d+)\.\.(-?\d+), free KiB (\d+)\.\.(\d+) of (\d+), '
                   r'.*stream max (\d+) KiB of (\d+) \((\d+) instances\); (?:largest list (\d+) instances; )?radii(.*)')

def main():
    run = sys.argv[1] if len(sys.argv) > 1 else '.'
    rng = float(sys.argv[2]) if len(sys.argv) > 2 else 4.0
    log = os.path.join(run, 'nxrt.log')
    if not os.path.exists(log):
        print('dense_range: no nxrt.log'); return 2
    inside = False; n = 0; empty = 0; big = 0; smax = 0; room = set(); least = None; total = set(); radii = set(); inst = 0
    reserved = None; caps = []; fails = []
    for line in open(log, encoding='utf-8', errors='replace'):
        if 'grass pool: reserved' in line: reserved = line.strip()[:200]
        if 'graphics: grass: dense ring cap' in line: caps.append(line.split('dense ring cap')[1].strip()[:80])
        if 'DENSE_START' in line: inside = True
        if 'DENSE_END' in line: inside = False
        if 'EXCEPTION' in line or 'FATAL' in line: fails.append(line.strip()[:160])
        m = PROBE.search(line)
        if not m or not inside: continue
        n += 1
        empty += int(m.group(1))
        if int(m.group(3)) >= 0: least = int(m.group(5)) if least is None else min(least, int(m.group(5)))
        total.add(int(m.group(7))); smax = max(smax, int(m.group(8))); room.add(int(m.group(9))); inst = max(inst, int(m.group(10)))
        big = max(big, int(m.group(11) or 0))
        r = re.search(r'ma\d+/bin x[\d.]+:((?: -?\d+)+)', m.group(12))
        if r: radii.update(int(v) for v in r.group(1).split())
    print('probe lines %d; largest list %d instances; pool empty in %d samples, least free %s KiB of %s; stream max %d KiB of %s (%d instances); '
          'group radii seen %s (the dense ring: %g)' % (n, big, empty, least, sorted(total), smax, sorted(room), inst, sorted(radii), rng * 50))
    print('reserved: %s; caps: %s' % (reserved, ' -> '.join(caps) or 'none'))
    if os.path.exists(os.path.join(run, 'xc1de_boot_crash.txt')): fails.append('crashed (xc1de_boot_crash.txt)')
    if not reserved: fails.append('no "grass pool: reserved" line')
    if not n: fails.append('no probe line between DENSE_START and DENSE_END (grass_probe on?)')
    else:
        if empty: fails.append('the cell pool was empty in %d samples' % empty)
        if not room or smax * 2 >= min(room): fails.append('stream max %d KiB is not under half of %s' % (smax, sorted(room)))
        if inst < big: fails.append('the stream advanced by %d instances in a frame, less than the largest list (%d): the game\'s 16-bit count wrapped' % (inst, big))
        if int(rng * 50) not in radii: fails.append('the ring never reached radius %g (%s)' % (rng * 50, sorted(radii, key=str)))
    for f in fails: print('FAIL:', f)
    if fails: return 1
    if rng > 2.5 and big <= 65535 and not (len(sys.argv) > 3 and sys.argv[3] == 'any'):
        print('INCONCLUSIVE: no list passed 65535 instances (largest %d): the scene did not exercise the limit' % big); return 3
    print('PASS'); return 0

sys.exit(main())
