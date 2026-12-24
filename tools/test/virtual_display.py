#!/usr/bin/env python3
"""A temporary virtual display for test runs that need a window (issue 0127), through the SudoVDA driver that Apollo installs. Nothing is installed or configured here.

  py -3 tools/test/virtual_display.py query          read only: driver version, watchdog, the displays there are
  py -3 tools/test/virtual_display.py hold [--size 3840x2160] [--hz 120] [--hdr]      (size and rate: by default those of the primary display)
        [--while PID]: until that process ends instead of until stdin closes
        prints `ready <n> <device> <x> <y> <w> <h> <hz> <measured hz> <sdr|hdr>` (n = [display] monitor of controls.ini) and keeps the display until stdin closes.
        Fails when the display does not really run at its rate.
  py -3 tools/test/virtual_display.py stop           ends a batch: removes the display now

One display serves a batch of runs: the first `hold` starts a background process that owns it, later ones reuse it (HDR is switched as asked), and it goes away
IDLE seconds after the last one, or on `stop`. If the owner dies, the driver removes the display by itself after its watchdog time (3 s), unless Apollo is streaming
at that moment. A display that somebody else made (a stream) is never touched: `hold` refuses then. To Windows it is an ordinary display: the mouse can move onto it.
"""
import argparse
import ctypes
import json
import os
import re
import socket
import struct
import subprocess
import sys
import threading
import time
import uuid
from ctypes import wintypes as w

k32 = ctypes.WinDLL('kernel32', use_last_error=True)
u32 = ctypes.WinDLL('user32', use_last_error=True)
cfg = ctypes.WinDLL('cfgmgr32')
INTERFACE = uuid.UUID('e5bcc234-1e0c-418a-a0d4-ef8b7501414d')
MONITOR = uuid.UUID('7c1de127-5a0b-4d5e-9c1d-0e0f12720001')   # always the same one, so Windows remembers one display and not one per run
ADD, REMOVE, WATCHDOG, PING, VERSION = (0x220000 | n << 2 for n in (0x800, 0x801, 0x803, 0x888, 0x8ff))


class DisplayDevice(ctypes.Structure):
    _fields_ = [('cb', w.DWORD), ('name', w.WCHAR * 32), ('text', w.WCHAR * 128), ('flags', w.DWORD), ('id', w.WCHAR * 128), ('key', w.WCHAR * 128)]


class DevMode(ctypes.Structure):
    _fields_ = [('name', w.WCHAR * 32), ('spec', w.WORD), ('driver', w.WORD), ('size', w.WORD), ('extra', w.WORD), ('fields', w.DWORD), ('x', w.LONG), ('y', w.LONG),
                ('orientation', w.DWORD), ('fixed', w.DWORD), ('color', w.SHORT), ('duplex', w.SHORT), ('yres', w.SHORT), ('tt', w.SHORT), ('collate', w.SHORT),
                ('form', w.WCHAR * 32), ('logpix', w.WORD), ('bpp', w.DWORD), ('w', w.DWORD), ('h', w.DWORD), ('dflags', w.DWORD), ('hz', w.DWORD), ('rest', w.DWORD * 8)]


class MonitorInfo(ctypes.Structure):
    _fields_ = [('cb', w.DWORD), ('rect', w.RECT), ('work', w.RECT), ('flags', w.DWORD), ('name', w.WCHAR * 32)]


MONITORENUM = ctypes.WINFUNCTYPE(w.BOOL, w.HMONITOR, w.HDC, ctypes.POINTER(w.RECT), w.LPARAM)


def displays():
    """The active displays as SDL numbers them (EnumDisplayMonitors, the primary one first): [display] monitor = index + 1."""
    text, i = {}, 0
    while True:
        d = DisplayDevice(cb=ctypes.sizeof(DisplayDevice))
        if not u32.EnumDisplayDevicesW(None, i, ctypes.byref(d), 0):
            break
        i += 1
        text[d.name] = d.text
    out = []

    @MONITORENUM
    def one(h, _dc, _rect, _param):
        info = MonitorInfo(cb=ctypes.sizeof(MonitorInfo))
        if u32.GetMonitorInfoW(w.HMONITOR(h), ctypes.byref(info)):
            m = DevMode(size=ctypes.sizeof(DevMode))
            u32.EnumDisplaySettingsExW(info.name, 0xffffffff, ctypes.byref(m), 0)
            out.append((info.name, text.get(info.name, ''), bool(info.flags & 1), m.x, m.y, m.w, m.h, m.hz))
        return True
    u32.EnumDisplayMonitors(None, None, one, 0)
    return [d for d in out if d[2]] + [d for d in out if not d[2]]


def is_virtual(d):
    return 'SudoMaker' in d[1] or 'Virtual Display' in d[1]


def layout():
    """What Windows shows now: (active paths, modes) as raw DISPLAYCONFIG_PATH_INFO / _MODE_INFO records of 72 / 64 bytes."""
    for _ in range(5):
        np, nm = w.UINT(0), w.UINT(0)
        u32.GetDisplayConfigBufferSizes(2, ctypes.byref(np), ctypes.byref(nm))
        p, m = ctypes.create_string_buffer(72 * max(np.value, 1)), ctypes.create_string_buffer(64 * max(nm.value, 1))
        if u32.QueryDisplayConfig(2, ctypes.byref(np), p, ctypes.byref(nm), m, None) == 0:
            return [p.raw[i * 72:i * 72 + 72] for i in range(np.value)], [m.raw[i * 64:i * 64 + 64] for i in range(nm.value)]
        time.sleep(0.1)
    raise RuntimeError('Windows does not tell which displays are on')      # never taken for "none is on"


def monitors(paths):
    return {p[20:32] for p in paths}      # the target: adapter LUID and id


def apply_layout(paths, modes, save):
    """Shows exactly these paths. Only the modes they use are passed on, with their indices adjusted."""
    used, out = [], []
    for p in paths:
        b = bytearray(p)
        for at in (12, 32):
            i = struct.unpack_from('<I', b, at)[0]
            if i < len(modes):
                if i not in used:
                    used.append(i)
                struct.pack_into('<I', b, at, used.index(i))
        out.append(bytes(b))
    flags = 0x80 | 0x20 | 0x400 | (0x200 if save else 0)      # APPLY, USE_SUPPLIED_DISPLAY_CONFIG, ALLOW_CHANGES, SAVE_TO_DATABASE
    return u32.SetDisplayConfig(len(out), ctypes.create_string_buffer(b''.join(out)), len(used), ctypes.create_string_buffer(b''.join(modes[i] for i in used)), flags)


class Driver:
    def __init__(self):
        guid = (ctypes.c_char * 16).from_buffer_copy(INTERFACE.bytes_le)
        n = w.ULONG(0)
        if cfg.CM_Get_Device_Interface_List_SizeW(ctypes.byref(n), guid, None, 0) or n.value < 2:
            sys.exit('virtual display: the SudoVDA driver (it comes with Apollo) is not there')
        buf = ctypes.create_unicode_buffer(n.value)
        cfg.CM_Get_Device_Interface_ListW(guid, None, buf, n, 0)
        k32.CreateFileW.restype = w.HANDLE
        self.h = k32.CreateFileW(buf.value, 0xC0000000, 3, None, 3, 0x80, None)
        if self.h in (None, w.HANDLE(-1).value):
            sys.exit('virtual display: cannot open the driver (Windows error %d)' % ctypes.get_last_error())

    def call(self, code, data=b'', size=0):
        out, got = ctypes.create_string_buffer(max(size, 1)), w.DWORD(0)
        ok = k32.DeviceIoControl(w.HANDLE(self.h), code, data, len(data), out, size, ctypes.byref(got), None)
        return out.raw[:got.value] if ok else None


def color_info(target):
    """(HDR supported, HDR on) of one display target (adapter LUID bytes, id): DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2."""
    b = ctypes.create_string_buffer(struct.pack('<iI8sI', 15, 36, *target) + bytes(16), 36)
    if u32.DisplayConfigGetDeviceInfo(b):
        return False, False
    v, _, _, mode = struct.unpack_from('<IiIi', b.raw, 20)
    return bool(v & 0x10), mode == 2


def set_hdr(target, on):
    """DISPLAYCONFIG_SET_HDR_STATE for this one target. Windows remembers it per display, so it is set both ways."""
    if color_info(target)[1] != on:
        u32.DisplayConfigSetDeviceInfo(ctypes.create_string_buffer(struct.pack('<iI8sII', 16, 24, *target, int(on)), 24))
        for _ in range(25):
            time.sleep(0.2)
            if color_info(target)[1] == on:
                break
    return color_info(target)[1]


def measured_hz(device, seconds=1.0):
    """Vertical blanks a second as Windows signals them for this display (D3DKMTWaitForVerticalBlankEvent); 0 when it cannot be measured."""
    gdi = ctypes.WinDLL('gdi32')
    o = ctypes.create_string_buffer(device.encode('utf-16-le').ljust(64, b'\0') + bytes(16), 80)   # name[32], hAdapter, luid, source id
    if gdi.D3DKMTOpenAdapterFromGdiDisplayName(o):
        return 0.0
    adapter, _, source = struct.unpack_from('<I8sI', o.raw, 64)
    wait = ctypes.create_string_buffer(struct.pack('<III', adapter, 0, source), 12)
    try:
        if gdi.D3DKMTWaitForVerticalBlankEvent(wait):
            return 0.0
        n, t0 = 0, time.perf_counter()
        while time.perf_counter() - t0 < seconds:
            if gdi.D3DKMTWaitForVerticalBlankEvent(wait):
                return 0.0
            n += 1
        return n / (time.perf_counter() - t0)
    finally:
        gdi.D3DKMTCloseAdapter(ctypes.create_string_buffer(struct.pack('<I', adapter), 4))


PORT = 47932
IDLE = 300


class Owner:
    """The process that owns the display. Each client connection is a lease; its first line says what it wants, the answer is one line."""

    def __init__(self, width, height, hz):
        self.want, self.lock, self.leases, self.idle_since = (width, height, hz), threading.Lock(), 0, time.monotonic()
        self.drv, self.target, self.before, self.gone, self.finished = Driver(), None, displays(), threading.Event(), threading.Event()

    def add(self):
        if any(is_virtual(d) for d in self.before):
            raise RuntimeError('one is active already (a stream?): not touching it')
        real = layout()
        out = self.drv.call(ADD, struct.pack('<III', *self.want) + MONITOR.bytes_le + b'XC1DE test'.ljust(14, b'\0') + b'0127'.ljust(14, b'\0'), 12)
        if out is None:
            raise RuntimeError('the driver refused (Windows error %d)' % ctypes.get_last_error())
        self.target = struct.unpack('<8sI', out)
        threading.Thread(target=self.ping, daemon=True).start()
        for _ in range(50):
            time.sleep(0.2)
            if any(is_virtual(d) for d in displays()):
                time.sleep(1)
                return self.keep_monitors(real)
        raise RuntimeError('added, but Windows did not switch it on in 10 s')

    def keep_monitors(self, real):
        """With one display more, Windows may bring back a layout in which a connected monitor that the user keeps off (a TV) is on: seen. Off again, and remembered for
        this set of displays only. A slower monitor that is on would also cap the test window's rate."""
        mine = struct.pack('<8sI', *self.target)
        paths, modes = layout()
        if not real[0] or monitors(paths) - {mine} == monitors(real[0]):      # none was on: nothing to keep, and never switch one off for that
            return
        keep = [p for p in paths if p[20:32] == mine or p[20:32] in monitors(real[0])]
        err = apply_layout(keep, modes, True)
        time.sleep(1.5)
        if err or monitors(layout()[0]) - {mine} != monitors(real[0]):
            raise RuntimeError('Windows changed which real monitors are on, and that could not be undone (error %d)' % err)

    def ping(self):
        while not self.gone.wait(1):
            self.drv.call(PING)

    def remove(self):
        self.gone.set()
        if not self.target:
            return 'nothing to remove'
        mine = struct.pack('<8sI', *self.target)
        try:
            paths, modes = layout()
        except RuntimeError:
            paths, modes = [], []
        real = [p for p in paths if p[20:32] != mine]         # as they are now: the user may have changed them during the batch
        self.drv.call(REMOVE, MONITOR.bytes_le)
        after = displays()
        for _ in range(50):
            if not any(is_virtual(d) for d in after):
                break
            time.sleep(0.2)
            after = displays()
        time.sleep(1)
        try:
            if real and monitors(layout()[0]) != monitors(real):
                err = apply_layout(real, modes, False)
                time.sleep(1.5)
                after = displays()
                if err or monitors(layout()[0]) != monitors(real):
                    return 'removed; Windows changed which monitors are on, and that could not be undone (error %d): %s' % (err, after)
        except RuntimeError as e:
            return 'removed; not checked whether the monitors are as before: %s' % e
        after = displays()
        return 'removed; the displays are as before' if after == self.before else 'removed; the displays differ from before: %s -> %s' % (self.before, after)

    def ready(self, hdr):
        if set_hdr(self.target, hdr) != hdr:
            raise RuntimeError('Windows did not switch HDR %s (supported: %s)' % ('on' if hdr else 'off', color_info(self.target)[0]))
        n, d = next((i + 1, d) for i, d in enumerate(displays()) if is_virtual(d))
        hz = measured_hz(d[0])
        if hz and abs(hz - self.want[2]) > self.want[2] * 0.05:
            raise RuntimeError('it runs at %.1f Hz, not %d' % (hz, self.want[2]))
        return 'ready %d %s %d %d %d %d %d %.1f %s' % ((n, d[0]) + d[3:8] + (hz, 'hdr' if hdr else 'sdr'))

    def client(self, c):
        leased, ask = False, {}
        try:
            f = c.makefile('rw', encoding='utf-8', newline='\n')
            ask = json.loads(f.readline() or '{}')
            if ask.get('stop'):
                with self.lock:
                    answer = 'error in use by a run' if self.leases else 'it is already being removed' if self.gone.is_set() else self.remove()
            else:
                with self.lock:
                    try:
                        if self.gone.is_set():
                            raise RuntimeError('the last one is just being removed: try again')
                        if tuple(ask['mode']) != self.want:
                            raise RuntimeError('it is up as %dx%d @ %d Hz: `stop` it first for another size' % self.want)
                        if self.leases and ask['hdr'] != color_info(self.target)[1]:
                            raise RuntimeError('in use by a run with the other HDR setting')
                        answer = self.ready(ask['hdr'])
                        self.leases, leased = self.leases + 1, True
                    except (RuntimeError, StopIteration) as e:
                        answer = 'error %s' % (e or 'the display is gone')
            f.write(answer + '\n'); f.flush()
            if leased:
                f.readline()      # until the client is done or gone
        except (OSError, ValueError, KeyError):
            pass
        finally:
            c.close()
            if ask.get('stop') and self.gone.is_set():      # also when the client did not wait for the answer
                self.finished.set()
            with self.lock:
                if leased:
                    self.leases -= 1
                self.idle_since = time.monotonic()

    def run(self):
        srv = socket.create_server(('127.0.0.1', PORT))
        srv.settimeout(1)
        try:
            self.add()
        except RuntimeError as e:
            self.failed(srv, e)
            return
        while not self.finished.is_set():      # not `gone`: a client's thread may still be removing the display and putting the monitors back
            try:
                threading.Thread(target=self.client, args=(srv.accept()[0],), daemon=True).start()
            except socket.timeout:
                with self.lock:
                    if not self.leases and not self.gone.is_set() and time.monotonic() - self.idle_since > IDLE:
                        self.remove()
                        self.finished.set()
        time.sleep(0.5)

    def failed(self, srv, why):
        """Tells the client that started us why there is no display."""
        self.remove()
        srv.settimeout(15)
        try:
            c = srv.accept()[0]
            c.settimeout(5)
            c.makefile('r', encoding='utf-8').readline()      # read the request first: closing with it unread resets the connection and loses the answer
            c.sendall(('error %s\n' % why).encode())
            c.close()
        except OSError:
            pass


def connect(tries=1):
    for i in range(tries):
        try:
            c = socket.create_connection(('127.0.0.1', PORT), timeout=2)
            c.settimeout(60)
            return c
        except OSError:
            if i + 1 < tries:
                time.sleep(0.2)
    return None


def ask(c, what):
    try:
        c.sendall((json.dumps(what) + '\n').encode())
        answer = c.makefile('r', encoding='utf-8').readline().strip()
    except OSError:
        answer = ''
    return answer or 'error the owner of the display ended'


def hold(a):
    primary = next(iter(displays()), None)
    if not primary and not (a.size and a.hz):
        sys.exit('virtual display: no display is on, so give --size and --hz')
    m = re.fullmatch(r'(\d+)x(\d+)', a.size or '%dx%d' % primary[5:7])
    if not m:
        sys.exit('--size WxH')
    mode = [int(m[1]), int(m[2]), a.hz or primary[7]]
    c = connect()
    if not c:
        Driver()      # says here why when there is none: the owner has no console
        subprocess.Popen([sys.executable, os.path.abspath(__file__), 'own'] + [str(v) for v in mode], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                         creationflags=subprocess.CREATE_NO_WINDOW | subprocess.CREATE_NEW_PROCESS_GROUP)
        c = connect(50)
        if not c:
            sys.exit('virtual display: its owner did not start')
    answer = ask(c, {'mode': mode, 'hdr': a.hdr})
    if not answer.startswith('ready '):
        sys.exit('virtual display: ' + answer.replace('error ', '', 1))
    print(answer, flush=True)
    if a.pid:
        k32.OpenProcess.restype = w.HANDLE
        p = k32.OpenProcess(0x100000, False, a.pid)     # SYNCHRONIZE
        if p:
            k32.WaitForSingleObject(w.HANDLE(p), 0xffffffff)
        c.close()
        return
    sys.stdin.read()
    c.close()
    print('released: it stays up to %d s for the next run (`virtual_display.py stop` removes it now)' % IDLE, flush=True)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    s = a.add_subparsers(dest='cmd', required=True)
    s.add_parser('query')
    s.add_parser('stop')
    h = s.add_parser('hold'); h.add_argument('--size'); h.add_argument('--hz', type=int); h.add_argument('--hdr', action='store_true'); h.add_argument('--while', dest='pid', type=int)
    o = s.add_parser('own'); o.add_argument('mode', type=int, nargs=3)      # internal
    a = a.parse_args()
    u32.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
    if a.cmd == 'hold':
        hold(a)
    elif a.cmd == 'own':
        Owner(*a.mode).run()
    elif a.cmd == 'stop':
        c = connect()
        print(ask(c, {'stop': True}) if c else 'there is none')
    else:
        drv = Driver()
        v, t = drv.call(VERSION, size=4), drv.call(WATCHDOG, size=8)
        print('driver protocol', '.'.join(str(b) for b in v[:3]) if v else '?', '| watchdog', int.from_bytes(t[:4], 'little') if t else '?', 's')
        for i, d in enumerate(displays()):
            print('%d: %s %s%s %dx%d at %d,%d, %d Hz (measured %.1f)' % (i + 1, d[0], d[1], ' (primary)' if d[2] else '', d[5], d[6], d[3], d[4], d[7], measured_hz(d[0])))


if __name__ == '__main__':
    main()
