"""extract_lifted_fn.py <out.cpp> <function> <as-name> [lift dir...]: copy one lifted function out of the local lift.

The lift is game-derived code and never committed: the equivalence tests (pose_blend_equiv_test) build it into a file in the build
folder. Without the lift (no install on this machine) the output defines have_lift = 0 and the test skips. Lift directories tried:
the arguments, $XC1DE_LIFT_DIR, F:/Games/XB/build/lift/main."""
import os
import re
import sys

out, fn, name = sys.argv[1:4]
dirs = sys.argv[4:] + [d for d in [os.environ.get('XC1DE_LIFT_DIR'), 'F:/Games/XB/build/lift/main'] if d]
text = None
for d in dirs:
    if not os.path.isdir(d):
        continue
    for f in sorted(os.listdir(d)):
        if not (f.startswith('c_') and f.endswith('.cpp')):
            continue
        src = open(os.path.join(d, f), encoding='utf-8', errors='replace').read()
        m = re.search(r'^void %s\(Ctx \*__restrict c\) \{\n' % re.escape(fn), src, re.M)
        if not m:
            continue
        end = src.find('\nvoid f_', m.end())
        text = src[m.start():end if end >= 0 else len(src)].rstrip() + '\n'
        break
    if text:
        break
with open(out, 'w', encoding='utf-8') as o:
    if text:
        calls = sorted(set(re.findall(r'\b(f_[0-9a-f]+)\(c\)', text)) - {fn})
        o.write('#include <nxrecomp/cxx.h>\n')
        for c in calls:
            o.write('extern "C" void %s(Ctx *__restrict c);\n' % c)
        o.write('extern "C" const int have_lift = 1;\nextern "C" ' + text.replace('void %s(' % fn, 'void %s(' % name, 1))
    else:
        o.write('#include <nxrecomp/cxx.h>\nextern "C" const int have_lift = 0;\nextern "C" void %s(Ctx *__restrict) {}\n' % name)
print('lifted %s: %s' % (fn, 'found' if text else 'not found (test will skip)'))
