# Issue 0060 regression check: the host version of the dense grass draw (main+0x6aa520) writes the same bytes as the lifted function.
#   py -3 tests/tt/grass_draw_0060_check.py <run dir>
# The run: walk_grass.tt on fixture film-0027 with -DebugMode -Set xc1de.fps=120,xc1de.grass_draw_ab=1[,xc1de.grass_distance=1.5]
# and an exe lifted with `entryhook 71006aa520` (sites-main.txt). PASS: the hook fired, at least 5000 calls were compared with at
# least 10 million instances, records were written to the buckets' fronts and backs (steady and fading grass), and no call differs.
# FAIL on a run without the hook site or the key (nothing compared), and on any difference.
import re, sys
log = open(sys.argv[1] + '/nxrt.log', encoding='utf-8', errors='replace').read()
first = 'grass draw: first call' in log
rows = re.findall(r'grass draw ab: .*since start (\d+) calls compared \((\d+) other calls ran lifted only\), (\d+) instances '
                  r'\((\d+) front, (\d+) back\), (\d+) calls differ \((\d+) bytes\)', log)
if not rows:
    print('hook fired:', first, '| no `grass draw ab:` line: nothing was compared')
    sys.exit(1)
calls, other, inst, front, back, bad, bad_bytes = map(int, rows[-1])
print('hook fired: %s | compared %d calls (%d lifted only), %d instances, %d front + %d back records | differ: %d calls, %d bytes'
      % (first, calls, other, inst, front, back, bad, bad_bytes))
sys.exit(0 if first and calls >= 5000 and inst >= 10_000_000 and front and back and not bad else 1)
