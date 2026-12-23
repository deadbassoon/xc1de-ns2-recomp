#!/usr/bin/env python3
"""Sends script lines to a running live session ([test] live, tests/tt/live_slot.tt) and waits until they have run.

  py -3 tools/test/live.py <live file> [--wait 120] "@config xc1de ssr off" "@sleep 1000" "@shot ssr_off"
"""
import json
import os
import sys
import time


def status(path):
    try:
        with open(path + '.status', encoding='utf-8') as f:
            return json.loads(f.read().strip().splitlines()[-1])
    except (OSError, ValueError, IndexError):
        return None


def main(argv):
    wait = 120.0
    if '--wait' in argv:
        i = argv.index('--wait')
        wait = float(argv[i + 1])
        del argv[i:i + 2]
    path, lines = argv[0], argv[1:]
    end = time.time() + wait
    while status(path) is None:          # the load script has not finished yet
        if time.time() > end:
            sys.exit('live: no status after %.0f s (is the session up?)' % wait)
        time.sleep(1)
    if lines:
        # @shot only asks for the next frame's picture; the game stands still while the session waits for lines, so give it that frame (and
        # do not let a following @config change it).
        lines = [x for i, l in enumerate(lines) for x in
                 ([l, '@sleep 500'] if l.startswith('@shot') and not (i + 1 < len(lines) and lines[i + 1].startswith('@sleep')) else [l])]
        with open(path, 'a', encoding='utf-8', newline='\n') as f:
            f.write('\n'.join(lines) + '\n')
        with open(path, encoding='utf-8') as f:
            want = sum(1 for _ in f)
        while (status(path) or {}).get('lines', -1) < want:
            if time.time() > end:
                sys.exit('live: the lines did not finish in %.0f s: %s' % (wait, status(path)))
            time.sleep(0.2)
    print(json.dumps(status(path)))


if __name__ == '__main__':
    main(sys.argv[1:])
