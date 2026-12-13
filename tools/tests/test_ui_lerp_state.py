"""The UI interpolation state (xc1de/src/features/ui_lerp_state.h), with no game.

Compiles tools/tests/ui_lerp_state_check.cpp with the first C++ compiler found (env NXH_CXX, then clang++, g++, c++, cl; the test is
skipped when there is none) and runs it.
"""
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))


def find_compiler():
    forced = os.environ.get('NXH_CXX')
    if forced:
        return forced
    for name in ('clang++', 'g++', 'c++', 'cl'):
        found = shutil.which(name)
        if found:
            return found
    return None


class UiLerpState(unittest.TestCase):
    def test_state_cases(self):
        cxx = find_compiler()
        if not cxx:
            self.skipTest('no C++ compiler (set NXH_CXX)')
        src = os.path.join(ROOT, 'tools', 'tests', 'ui_lerp_state_check.cpp')
        inc = os.path.join(ROOT, 'xc1de', 'src')
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, 'ui_lerp_state_check.exe')
            if os.path.basename(cxx).lower() in ('cl', 'cl.exe'):
                cmd = [cxx, '/nologo', '/std:c++17', '/EHsc', '/I' + inc, src, '/Fe' + exe, '/Fo' + tmp + os.sep]
            else:
                cmd = [cxx, '-std=c++17', '-I' + inc, src, '-o', exe]
            build = subprocess.run(cmd, capture_output=True, text=True, cwd=tmp)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
            run = subprocess.run([exe], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn('ok', run.stdout)


if __name__ == '__main__':
    unittest.main()
