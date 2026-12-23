#!/usr/bin/env python3
"""Lays out the install's loose dump for Lichii (issue 0117): hard links to nup_dump plus a generated control.nacp, which the dump lacks and
without which the emulator cannot create the save data (the game stops with 2002-6905). Writes only below the output folder.

  py -3 tools/test/lichii_game.py [--dump F:\\Games\\XB\\nup_dump] [--out F:\\Games\\XB\\work\\tools\\lichii-game]
"""
import argparse
import os
import struct

LANGS = {'BritishEnglish': 1, 'Japanese': 2, 'French': 3, 'German': 4, 'Spanish': 6, 'Italian': 7, 'Korean': 12, 'Taiwanese': 13,
         'SimplifiedChinese': 14}


def nacp(title, version, aoc_base, owner):
    b = bytearray(0x4000)
    for i in range(16):
        b[i * 0x300:i * 0x300 + len(title)] = title
        b[i * 0x300 + 0x200:i * 0x300 + 0x200 + 1] = b'-'
    struct.pack_into('<I', b, 0x302C, sum(1 << n for n in LANGS.values()))
    b[0x3040:0x3060] = b'\xff' * 0x20                       # no age ratings
    b[0x3060:0x3060 + len(version)] = version
    struct.pack_into('<QQ', b, 0x3070, aoc_base, owner)
    struct.pack_into('<QQ', b, 0x3080, 64 << 20, 32 << 20)  # user save size and journal: generous, not the title's own numbers
    struct.pack_into('<QQ', b, 0x3148, 64 << 20, 32 << 20)  # ... and their maximum
    return bytes(b)


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--dump', default=r'F:\Games\XB\nup_dump')
    a.add_argument('--out', default=r'F:\Games\XB\work\tools\lichii-game')
    o = a.parse_args()
    n = 0
    for part in ('exefs', 'romfs'):
        src = os.path.join(o.dump, part)
        for d, _, files in os.walk(src):
            t = os.path.join(o.out, part, os.path.relpath(d, src))
            os.makedirs(t, exist_ok=True)
            for f in files:
                if part == 'exefs' and f.lower() == 'control.nacp':
                    continue   # written below: writing through a link would change the dump's
                if not os.path.exists(os.path.join(t, f)):
                    os.link(os.path.join(d, f), os.path.join(t, f))
                    n += 1
    with open(os.path.join(o.out, 'exefs', 'control.nacp'), 'wb') as f:
        f.write(nacp(b'XC1 DE NS2', b'2.0.0', 0x0100FF500E34B000, 0x0100FF500E34A000))
    print('%s: %d files linked, control.nacp written' % (o.out, n))


if __name__ == '__main__':
    main()
