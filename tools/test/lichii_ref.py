#!/usr/bin/env python3
"""Drives a portable Lichii (Switch 2 emulator) as a second renderer for picture comparisons (issue 0117). A review aid, never pass/fail.

  py -3 tools/test/lichii_ref.py start [--show] [--sound]    start the game, muted, with its window on the temporary virtual display (virtual_display.py; pictures need a
                                                         visible window); --show: on the real desktop
  py -3 tools/test/lichii_ref.py status
  py -3 tools/test/lichii_ref.py shot <file.png> [--height 1080]
  py -3 tools/test/lichii_ref.py press A [--frames 8] [--wait 60]
  py -3 tools/test/lichii_ref.py stick left|right <x> <y> --frames 60
  py -3 tools/test/lichii_ref.py stop                    stops only the process that `start` started

Lichii is a portable folder with its own user\\ data; the game is $XC1DE_LICHII_GAME: the original package, which holds the add-on the
game does not start without (read in place), or the install's loose dump laid out by lichii_game.py. Neither %APPDATA%\\lichii nor the user's
eden profile is read or written. The debug server listens on 127.0.0.1 only.
"""
import argparse
import base64
import ctypes
import json
import os
import re
import socket
import subprocess
import sys
import time
from ctypes import wintypes

ROOT = os.environ.get('XC1DE_LICHII', r'F:\Games\XB\work\tools\lichii-731')
GAME = os.environ.get('XC1DE_LICHII_GAME', r'F:\Games\XB\work\tools\lichii-game\exefs\main')
PORT = 47931
PIDFILE = os.path.join(ROOT, 'user', 'lichii_ref.pid')


def call(method, params=None, timeout=60):
    with socket.create_connection(('127.0.0.1', PORT), timeout=timeout) as s:
        s.sendall((json.dumps({'id': 1, 'method': method, 'params': params or {}}) + '\n').encode())
        buf = b''
        while not buf.endswith(b'\n'):
            part = s.recv(1 << 20)
            if not part:
                break
            buf += part
    r = json.loads(buf)
    if 'error' in r:
        sys.exit('lichii: ' + str(r['error']))
    return r['result']


def running():
    try:
        pid = int(open(PIDFILE).read())
    except (OSError, ValueError):
        return 0
    out = subprocess.run(['tasklist', '/FI', 'PID eq %d' % pid, '/FI', 'IMAGENAME eq eden-cli.exe', '/NH'], capture_output=True, text=True).stdout
    return pid if 'eden-cli.exe' in out else 0


def mute(user, on):
    """Sound off (or on) in the portable copy's own settings, at every start: the emulator writes the file itself."""
    ini = os.path.join(user, 'config', 'sdl2-config.ini')
    text = open(ini, encoding='utf-8').read() if os.path.exists(ini) else '[Audio]\n'
    want = {'audio_muted': 'true' if on else 'false', 'volume': '0' if on else '100'}
    out, audio = [], False
    for line in text.splitlines():
        if line.startswith('['):
            audio = line.strip() == '[Audio]'
        if audio and re.split(r'[\\=]', line)[0] in want:
            continue
        out.append(line)
        if line.strip() == '[Audio]':
            out += [l for k, v in want.items() for l in (k + '\\default=false', k + '=' + v)]
    if '[Audio]' not in out:
        sys.exit('no [Audio] in %s: cannot mute it' % ini)
    os.makedirs(os.path.dirname(ini), exist_ok=True)
    open(ini, 'w', encoding='utf-8').write('\n'.join(out) + '\n')


def place(pid):
    """Shows the emulator's hidden window on the virtual display, without the focus. The display is held until the emulator ends."""
    helper = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'virtual_display.py')
    p = subprocess.Popen([sys.executable, helper, 'hold', '--while', str(pid)], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                         creationflags=subprocess.CREATE_NO_WINDOW)
    ready = p.stdout.readline().split()
    if not ready or ready[0] != 'ready':
        return ' '.join(ready) or 'no virtual display'
    u32 = ctypes.WinDLL('user32')
    u32.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
    found = []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def each(h, _):
        owner, name = wintypes.DWORD(), ctypes.create_unicode_buffer(64)
        u32.GetWindowThreadProcessId(h, ctypes.byref(owner))
        u32.GetClassNameW(h, name, 64)
        if owner.value == pid and name.value == 'SDL_app':
            found.append(h)
        return True
    for _ in range(120):
        u32.EnumWindows(each, 0)
        if found:
            break
        time.sleep(0.5)
    if not found:
        return 'no window in 60 s'
    u32.SetWindowPos(wintypes.HWND(found[0]), None, int(ready[3]) + 100, int(ready[4]) + 100, 1920, 1080, 0x54)     # SHOWWINDOW | NOACTIVATE | NOZORDER
    return ''


def start(show, sound):
    if running():
        sys.exit('already running (pid %d)' % running())
    user = os.path.join(ROOT, 'user')
    if not os.path.isdir(user):
        sys.exit('no %s: a portable Lichii needs its own user folder' % user)
    mute(user, not sound)
    log = os.path.join(user, 'log')
    os.makedirs(log, exist_ok=True)
    env = dict(os.environ, EDEN_APPDATA_ROAMING=os.path.join(user, 'appdata'), EDEN_NX2_DEBUG_SERVER='127.0.0.1:%d' % PORT,
               EDEN_NX2_HIDE_WINDOW='0' if show else '1')
    os.makedirs(env['EDEN_APPDATA_ROAMING'], exist_ok=True)
    out = open(os.path.join(log, 'cli-out.txt'), 'wb')
    p = subprocess.Popen([os.path.join(ROOT, 'eden-cli.exe'), '-g', GAME], cwd=ROOT, env=env, stdout=out, stderr=subprocess.STDOUT,
                         creationflags=subprocess.CREATE_NO_WINDOW | subprocess.BELOW_NORMAL_PRIORITY_CLASS)
    open(PIDFILE, 'w').write(str(p.pid))
    for _ in range(120):
        if p.poll() is not None:
            sys.exit('lichii ended at start (exit %s): see %s' % (p.returncode, out.name))
        try:
            socket.create_connection(('127.0.0.1', PORT), timeout=1).close()
            why = '' if show else place(p.pid)
            print('started, pid %d%s' % (p.pid, ', without pictures: ' + why if why else ''))
            return
        except OSError:
            time.sleep(1)
    print('pid %d runs, but the debug server did not answer in 120 s' % p.pid)


def main():
    a = argparse.ArgumentParser()
    s = a.add_subparsers(dest='cmd', required=True)
    s.add_parser('start').add_argument('--show', action='store_true')
    s.choices['start'].add_argument('--sound', action='store_true')
    s.add_parser('status')
    s.add_parser('stop')
    q = s.add_parser('shot'); q.add_argument('file'); q.add_argument('--height', type=int, default=1080)
    q = s.add_parser('press'); q.add_argument('button', nargs='+'); q.add_argument('--frames', type=int, default=8); q.add_argument('--wait', type=int, default=0)
    q = s.add_parser('stick'); q.add_argument('which', choices=['left', 'right']); q.add_argument('x', type=float); q.add_argument('y', type=float); q.add_argument('--frames', type=int, default=60)
    o = a.parse_args()
    if o.cmd == 'start':
        start(o.show, o.sound)
    elif o.cmd == 'status':
        print(json.dumps(call('status'), indent=1))
    elif o.cmd == 'shot':
        r = call('screenshot', {'height': o.height, 'timeout_s': 30})
        with open(o.file, 'wb') as f:
            f.write(base64.b64decode(r['png_base64']))
        print('%dx%d -> %s' % (r['width'], r['height'], o.file))
    elif o.cmd == 'press':
        steps = [{'buttons': o.button, 'frames': o.frames}] + ([{'frames': o.wait}] if o.wait else [])
        print(call('input_sequence', {'steps': steps}, 300))
    elif o.cmd == 'stick':
        print(call('input_sequence', {'steps': [{o.which + '_stick': [o.x, o.y], 'frames': o.frames}]}, 300))
    elif o.cmd == 'stop':
        pid = running()
        if not pid:
            sys.exit('not running')
        subprocess.run(['taskkill', '/PID', str(pid), '/F'], check=False)
        os.remove(PIDFILE)


if __name__ == '__main__':
    main()
