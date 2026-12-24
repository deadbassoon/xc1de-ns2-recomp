"""tools/test/virtual_display.py (issue 0127) with a fake driver and fake Windows calls: no display is added or changed.

  py -3 -m unittest tools/tests/test_virtual_display.py
"""
import os
import struct
import sys
import threading
import time
import unittest
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'test'))
if sys.platform != 'win32':
    raise unittest.SkipTest('Windows only')
import virtual_display as v  # noqa: E402

DESK, SIDE, TV = (bytes([i]) * 8 + struct.pack('<I', i) for i in (1, 2, 3))
MINE = b'M' * 8 + struct.pack('<I', 9)


class Windows:
    """The displays that are on. Like the real thing on the test machine: adding one switches the TV on, removing it leaves the TV as it is."""

    def __init__(self):
        self.on, self.fail, self.applied = [DESK, SIDE], 0, []

    def call(self, code, data=b'', size=0):
        if code == v.ADD:
            self.on = [DESK, SIDE, TV, MINE]
            return MINE
        if code == v.REMOVE:
            self.on = [t for t in self.on if t != MINE]
        return b''

    def layout(self):
        if self.fail:
            self.fail -= 1
            raise RuntimeError('query failed')
        return [bytes(20) + t + bytes(40) for t in self.on], []

    def apply(self, paths, modes, save):
        self.on = [p[20:32] for p in paths]
        self.applied.append(list(self.on))
        return 0

    def displays(self):
        return [('d%d' % i, 'SudoMaker' if t == MINE else 'real', i == 0, 0, 0, 1, 1, 120) for i, t in enumerate(self.on)]


class VirtualDisplay(unittest.TestCase):
    port = 47950

    def setUp(self):
        self.win = Windows()
        VirtualDisplay.port += 1
        for name, value in (('Driver', lambda: self.win), ('layout', self.win.layout), ('apply_layout', self.win.apply), ('displays', self.win.displays), ('PORT', VirtualDisplay.port),
                            ('set_hdr', lambda t, on: on), ('measured_hz', lambda d: 120.0), ('color_info', lambda t: (True, False))):
            p = mock.patch.object(v, name, value)
            p.start()
            self.addCleanup(p.stop)

    def owner(self):
        o = v.Owner(1, 1, 120)
        t = threading.Thread(target=o.run, daemon=True)
        t.start()
        return o, t

    def hold(self):
        c = v.connect(50)
        return c, v.ask(c, {'mode': [1, 1, 120], 'hdr': False})

    def stop(self):
        return v.ask(v.connect(), {'stop': True})

    def test_keeps_the_real_monitors_and_serves_a_batch(self):
        _, t = self.owner()
        c, answer = self.hold()
        self.assertTrue(answer.startswith('ready 3 '), answer)
        self.assertEqual(self.win.on, [DESK, SIDE, MINE])       # the TV is off again
        self.assertEqual(self.stop(), 'error in use by a run')
        c.close()
        time.sleep(0.5)
        c, answer = self.hold()                                 # the next run of the batch: the same display
        self.assertTrue(answer.startswith('ready 3 '), answer)
        self.assertEqual(len(self.win.applied), 1)
        c.close()
        time.sleep(0.5)
        self.assertEqual(self.stop(), 'removed; the displays are as before')
        t.join(5)
        self.assertFalse(t.is_alive())
        self.assertEqual(self.win.on, [DESK, SIDE])

    def test_owner_stays_until_a_slow_removal_is_done(self):
        o, t = self.owner()
        self.hold()[0].close()
        time.sleep(0.5)
        remove = o.remove

        def slow():
            o.gone.set()
            time.sleep(4)
            self.assertTrue(t.is_alive(), 'the owner ended while the display was being removed')
            return remove()
        o.remove = slow
        self.assertEqual(self.stop(), 'removed; the displays are as before')

    def test_owner_ends_when_the_stop_client_does_not_wait(self):
        _, t = self.owner()
        self.hold()[0].close()
        time.sleep(0.5)
        c = v.connect()
        c.sendall(b'{"stop": true}\n')
        time.sleep(0.5)         # the owner is busy removing it now, which takes over a second
        c.setsockopt(v.socket.SOL_SOCKET, v.socket.SO_LINGER, struct.pack('hh', 1, 0))      # a reset, as from a killed client
        c.close()
        t.join(10)
        self.assertFalse(t.is_alive())
        self.assertEqual(self.win.on, [DESK, SIDE])

    def test_a_failed_query_never_switches_a_monitor_off(self):
        self.win.fail = 1       # only the query before the display is added fails
        _, t = self.owner()
        self.assertEqual(self.hold()[1], 'error query failed')      # and the reason arrives
        t.join(20)
        self.assertEqual(self.win.on, [DESK, SIDE])
        self.assertEqual(self.win.applied, [])


class Layout(unittest.TestCase):
    def test_a_query_that_keeps_failing_is_an_error(self):
        with mock.patch.object(v, 'u32') as u32, mock.patch.object(v.time, 'sleep'):
            u32.QueryDisplayConfig.return_value = 5
            with self.assertRaises(RuntimeError):
                v.layout()


if __name__ == '__main__':
    unittest.main()
