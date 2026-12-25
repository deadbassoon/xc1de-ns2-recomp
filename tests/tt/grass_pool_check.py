# Issues 0057 / 0064 regression check for tests/tt/pool_grass.tt: the dense grass ring past 1.5x has room.
#   py -3 tests/tt/grass_pool_check.py <run dir> [dense radius, default 125]
# PASS when the log shows:
#   - fx_arena reserved the memory ([xc1de] grass_dense: the pool block sets and the larger GPU heap for the instance stream,
#     entry hook 710075b2a0) and X's constructor hook (entry hook 71006d8920, issue 0064) appended a set to a renderer's cell pool,
#   - Colony 9's dense group (group 0 of ma0101) at the wanted radius in every probe line between POOL start and POOL end,
#   - in those lines: the cell pool never empty, counted over X0 and the blocks (free KiB "of" more than the game's 3584), the frame
#     instance stream's high-water under half of a frame's room and under 65535 instances (the game keeps a list's count in a u16),
#   - none of: nothing reserved (the setting short, the kernel region, the heap's config or size), the stream pointer check failing at
#     install, the instance stream not ours (E line), an X constructed with the game's pool only, a set kept out for good (cells still
#     in use at X's teardown), the code check failing,
#   - with an area change in the script (AREA start / AREA loaded / AREA end): between AREA start and AREA loaded a renderer X torn
#     down with its set free again (teardown hook 71006d9470) and a set appended to a new X, and the probe lines between AREA loaded
#     and AREA end judged as the POOL ones (the reloaded ring back at the wanted radius),
#   - no crash report.
# Reported, not judged: the dense ring cap changes; for each X constructed, whether its set was linked before or after the next
# radius write of ma0101 (issue 0064: the cap does not depend on the order); per scene of the script (the sampler's labels,
# [prof] sample_hz) fps from the script's frame counts and the game thread's time per frame in the dense group's draw (fn 0x6aa520,
# lifted; the native draw of issue 0060 shows under its host function) and in all its work.
# Exit code 0 pass, 1 fail, 2 no log.
import os, re, sys

SCENES = {'level_walk': 1440, 'level_turn': 1200, 'tilt_walk': 1440, 'tilt_turn': 1200, 'down_turn': 1200}   # frames, as the script counts
PROBE = re.compile(r'grass probe: X \w+: pool empty in (\d+) of (\d+) samples, free nodes (-?\d+)\.\.(-?\d+), free KiB (\d+)\.\.(\d+) of (\d+), '
                   r'.*stream max (\d+) KiB of (\d+) \((\d+) instances\); (?:largest list (\d+) instances; )?radii(.*)')
TIME = re.compile(r'^\[\s*([\d.]+) ')

def main():
    run = sys.argv[1] if len(sys.argv) > 1 else '.'
    want_r = int(sys.argv[2]) if len(sys.argv) > 2 else 125
    log = os.path.join(run, 'nxrt.log')
    if not os.path.exists(log):
        print('grass_pool: no nxrt.log'); return 2
    fails, inside, n = [], False, 0
    area = None   # None: no AREA section; else 'start' / 'loaded' / 'end'
    area_down = area_link = False; caps = []
    offered = linked = False
    order = []    # per set appended: 'before' / 'after' the next ma0101 radius write (or 'no write')
    pending = None
    bad = []      # lines that say a part of the extension did not take hold
    empty = 0; min_free = None; total = set(); smax = 0; room = set(); inst = 0; big = 0; radii = set()
    starts, ends, open_scene = {}, {}, None
    for line in open(log, encoding='utf-8', errors='replace'):
        if 'grass pool: reserved ' in line: offered = True
        if 'grass pool:' in line and 'appended to its cell pool' in line:
            linked = True
            if pending is not None: order.append('no write')
            pending = True
            if area == 'start': area_link = True
        if 'grass pool:' in line and 'torn down' in line and 'free again' in line and area == 'start': area_down = True
        if 'graphics: grass: ' in line and 'ma0101/bin: x' in line:
            if pending is not None: order.append('before')
            else: order.append('after')
            pending = None
        if 'graphics: grass: dense ring cap' in line: caps.append(re.search(r'cap ([\d.]+)x', line).group(1))
        for key in ('grass pool: the pointer at', 'grass pool: the instance stream', 'kept out for good', 'cell pool only',
                    'is not the expected code', 'nothing reserved', 'the GPU heap came out', 'not lifted functions'):
            if key in line and ('grass pool:' in line or 'grass:' in line): bad.append(line.strip()[:160])
        m = re.search(r'script: (POOL start|POOL end|AREA start|AREA loaded|AREA end|SCENE start (\w+)|SCENE end (\w+))', line)
        if m:
            t = float(TIME.match(line).group(1))
            if m.group(1) in ('POOL start', 'AREA loaded'): inside = True
            elif m.group(1) in ('POOL end', 'AREA end'): inside = False
            if m.group(1).startswith('AREA'): area = m.group(1).split()[1]
            if open_scene and open_scene not in ends: ends[open_scene] = t   # a scene ends at its `SCENE end` or the next start
            open_scene = m.group(2)
            if open_scene: starts[open_scene] = t
        m = PROBE.search(line)
        if not m or not inside: continue
        n += 1
        empty += int(m.group(1))
        if int(m.group(3)) >= 0: min_free = int(m.group(5)) if min_free is None else min(min_free, int(m.group(5)))
        total.add(int(m.group(7)))
        smax = max(smax, int(m.group(8))); room.add(int(m.group(9))); inst = max(inst, int(m.group(10))); big = max(big, int(m.group(11) or 0))
        r = re.search(r'ma0101/bin x[\d.]+: (-?\d+)', m.group(12))
        radii.add(int(r.group(1)) if r else None)
    print('memory reserved: %s, a set appended by the constructor hook: %s; probe lines judged: %d' % (offered, linked, n))
    print('dense ring cap changes: %s; set linked vs the next ma0101 radius write: %s%s' % (
          ' -> '.join(caps) or 'none', ', '.join(order) or 'none',
          '' if area is None else '; area change: X torn down (set free) %s, set appended %s, section %s' % (area_down, area_link, area)))
    print('dense radius %s (want %d); pool empty in %d samples, least free %s KiB of %s; stream max %d KiB of %s (%d instances; largest list %d)' %
          (sorted(radii, key=str), want_r, empty, min_free, sorted(total), smax, sorted(room), inst, big))
    if not offered: fails.append('no "grass pool: reserved" line ([xc1de] grass_dense auto or short, or an exe without the site 710075b2a0)')
    if not linked: fails.append('no set appended by the constructor hook (an exe without the site 71006d8920?)')
    if not n: fails.append('no probe line with the stream between POOL start and POOL end (grass_probe on? a build before issue 0057?)')
    else:
        if radii != {want_r}: fails.append('dense radius %s, want %d in every probe line' % (sorted(radii, key=str), want_r))
        if empty: fails.append('the cell pool was empty in %d samples' % empty)
        if not total or min(total) <= 3584: fails.append('pool total %s KiB: not above the game\'s 3584' % sorted(total))
        if len(room) != 1 or smax * 2 >= min(room): fails.append('stream max %d KiB is not under half of %s' % (smax, sorted(room)))
        if inst >= 65535: fails.append('%d instances in a frame: a list count may pass 65535' % inst)
    if area is not None:
        if area != 'end': fails.append('the AREA section did not finish (last marker AREA %s)' % area)
        if not area_down: fails.append('no renderer X torn down with its set free again between AREA start and AREA loaded')
        if not area_link: fails.append('no set appended between AREA start and AREA loaded')
    for b in bad[:5]: fails.append('log: ' + b)
    if os.path.exists(os.path.join(run, 'xc1de_boot_crash.txt')): fails.append('crashed (xc1de_boot_crash.txt)')

    prof = os.path.join(run, 'prof_samples.folded')   # the sampler writes into the sandbox folder: copy it beside the log after the run
    if os.path.exists(prof):
        hz = 250.0
        stat = {}   # label -> [busy, in 0x6aa520, in the grass grid 0x69e000..0x6a8800]
        for line in open(prof, encoding='utf-8', errors='replace'):
            m = re.match(r'# sampling profiler, (\d+) Hz', line)
            if m: hz = float(m.group(1)); continue
            stack, _, cnt = line.rstrip().rpartition(' ')
            parts = stack.split(';')
            if len(parts) < 3 or parts[1] != 'guest-83' or parts[-1] == '[wait]': continue
            s = stat.setdefault(parts[0], [0, 0, 0])
            c = int(cnt)
            s[0] += c
            if 'f_71006aa520' in parts: s[1] += c
            if any(re.match(r'f_71006(9[ef]|a[0-7])', p) or p.startswith('f_71006a80') for p in parts): s[2] += c
        print('scene        fps    game-thread ms per frame: all   in fn 0x6aa520   in the grid (0x69e000..0x6a8800)')
        for k, fr in SCENES.items():
            if k not in starts or k not in ends or k not in stat: continue
            dt = ends[k] - starts[k]
            b, d, g = stat[k]
            print('%-11s %5.1f   %27.2f   %12.2f   %10.2f      (%.1f s, %d busy samples)' %
                  (k, fr / dt, b * 1000 / hz / fr, d * 1000 / hz / fr, g * 1000 / hz / fr, dt, b))
    for f in fails: print('  ' + f)
    print('grass_pool: %s' % ('PASS' if not fails else 'FAIL'))
    return 0 if not fails else 1

if __name__ == '__main__':
    sys.exit(main())
