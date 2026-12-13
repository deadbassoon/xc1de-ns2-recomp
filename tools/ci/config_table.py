#!/usr/bin/env python3
"""The setting registry: config/keys.tsv, generated from the code (docs/DIAGNOSTICS.md section 1).

Scans every nxrt::config_get_str/int/double/bool, config_has and config_source call, and every ConfigValue<T> /
DebugFlag declaration (include/nxrt/config_value.h), whose section and key are string literals in the runtime (third_party/fefw-recomp/runtime/src and games) and xc1de/src, plus the kDebugKeys table in
RT/src/diag/config.cpp, and writes config/keys.tsv: section, key, default (as the code passes it), environment variable,
debug (a kDebugKeys entry: read only in debug mode), the files that read it, and the description.

Descriptions live in config/key-docs.tsv (section, key, read_by, default, description). read_by and default are
filled in only for a key the scan cannot see (its section or key comes from a table: play_ui options, the
[xc1de] graphics settings, ...); the named file must then hold the key as a string literal.

  py -3 tools/ci/config_table.py           rewrite config/keys.tsv
  py -3 tools/ci/config_table.py --check   exit 1 when the code, key-docs.tsv, keys.tsv or config/nxrt.ini.in disagree
"""
import argparse
import os
import re
import subprocess
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
RT = 'third_party/fefw-recomp/runtime/'
SCAN = [RT + 'src', RT + 'games', 'xc1de/src']
EXTS = ('.c', '.cc', '.cpp', '.h', '.hpp', '.inc')
DEBUG_TABLE = RT + 'src/diag/config.cpp'
KEYS = 'config/keys.tsv'
DOCS = 'config/key-docs.tsv'
INI_TEMPLATE = 'config/nxrt.ini.in'
TYPE_DEFAULT = {'get_str': '', 'get_int': '0', 'get_double': '0', 'get_bool': 'false'}
CALL = re.compile(r'\bconfig_(get_str|get_int|get_double|get_bool|has|source)\s*\(')
STRING = re.compile(r'^"((?:[^"\\]|\\.)*)"$')
# A live read: `ConfigValue<int64_t> g_x{"sec", "key", 0}` or `DebugFlag g_y{"sec", "key"}` (default false).
LIVE = re.compile(r'\b(?:ConfigValue\s*<\s*(bool|int64_t|double|std::string)\s*>|DebugFlag)\s+\w+\s*[({]')
LIVE_KIND = {'bool': 'get_bool', 'int64_t': 'get_int', 'double': 'get_double', 'std::string': 'get_str', None: 'get_bool'}
DEBUG_PAIR = re.compile(r'\{\s*"([^"]*)"\s*,\s*"([^"]*)"\s*\}')


def short(path):
    """Repo-relative path with the runtime prefix written RT/ (as the docs do)."""
    return 'RT/' + path[len(RT):] if path.startswith(RT) else path


def long_path(path):
    return RT + path[3:] if path.startswith('RT/') else path


def source_files():
    try:
        out = subprocess.run(['git', '-C', ROOT, 'ls-files', '--cached', '--others', '--exclude-standard', '--'] + SCAN,
                             capture_output=True, text=True, check=True).stdout.split('\n')
        files = [f for f in out if f]
    except (OSError, subprocess.CalledProcessError):
        files = []
        for d in SCAN:
            for dp, _, fns in os.walk(os.path.join(ROOT, d)):
                files += [os.path.relpath(os.path.join(dp, f), ROOT).replace('\\', '/') for f in fns]
    return sorted(f for f in files if f.endswith(EXTS) and os.path.isfile(os.path.join(ROOT, f)))


def strip_comments(text):
    """Blanks // and /* */ comments (newlines kept), leaving string and character literals alone."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if c == '/' and i + 1 < n and text[i + 1] == '/':
            j = text.find('\n', i)
            j = n if j < 0 else j
            out.append(' ' * (j - i))
            i = j
        elif c == '/' and i + 1 < n and text[i + 1] == '*':
            j = text.find('*/', i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r'[^\n]', ' ', text[i:j]))
            i = j
        elif c == 'R' and text.startswith('R"', i) and (i == 0 or not (text[i - 1].isalnum() or text[i - 1] == '_')):
            p = text.find('(', i + 2)
            delim = text[i + 2:p] if p >= 0 else ''
            j = text.find(')' + delim + '"', p) if p >= 0 else -1
            j = n if j < 0 else j + len(delim) + 2
            out.append(text[i:j])
            i = j
        elif c in '"\'':
            j = i + 1
            while j < n and text[j] != c and text[j] != '\n':
                j += 2 if text[j] == '\\' else 1
            j = min(j + 1, n)
            out.append(text[i:j])
            i = j
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def call_args(text, start):
    """The top-level arguments of the call whose '(' ends at `start`, stripped. None when unbalanced."""
    args, depth, cur, i, n = [], 0, [], start, len(text)
    while i < n:
        c = text[i]
        if c in '"\'':
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == '\\' else 1
            cur.append(text[i:j + 1])
            i = j + 1
            continue
        if c in '([{':
            depth += 1
        elif c in ')]}':
            if depth == 0:
                args.append(''.join(cur).strip())
                return args
            depth -= 1
        elif c == ',' and depth == 0:
            args.append(''.join(cur).strip())
            cur = []
            i += 1
            continue
        cur.append(c)
        i += 1
    return None


def literal(arg):
    m = STRING.match(arg or '')
    return m.group(1) if m else None


def norm_default(kind, arg):
    if arg is None:
        return TYPE_DEFAULT.get(kind, '')
    s = literal(arg)
    if s is not None:
        return s
    return ' '.join(arg.split())


def env_name(section, key):
    n = 'NXRT_' + (section + '_' if section else '') + key
    return ''.join(ch.upper() if ch.isalnum() and ch.isascii() else '_' for ch in n)


def scan():
    """{(section, key): {'defaults': set, 'files': set}}, the kDebugKeys set, {file: comment-free text}."""
    reads, texts = {}, {}
    for f in source_files():
        with open(os.path.join(ROOT, f), encoding='utf-8', errors='replace') as fh:
            text = strip_comments(fh.read())
        texts[f] = text
        calls = [(m.end(), m.group(1)) for m in CALL.finditer(text)]
        calls += [(m.end(), LIVE_KIND[m.group(1)]) for m in LIVE.finditer(text)]
        for end, kind in calls:
            args = call_args(text, end)
            if not args or len(args) < 2:
                continue
            sec, key = literal(args[0]), literal(args[1])
            if sec is None or key is None:
                continue   # table-driven: documented with read_by in key-docs.tsv
            r = reads.setdefault((sec.lower(), key.lower()), {'defaults': set(), 'files': set()})
            r['files'].add(short(f))
            if kind.startswith('get_'):
                r['defaults'].add(norm_default(kind, args[2] if len(args) > 2 else None))
    debug = set()
    table = texts.get(DEBUG_TABLE, '')
    m = re.search(r'kDebugKeys\s*\[\s*\]\s*\[\s*2\s*\]\s*=\s*\{(.*?)\};', table, re.S)
    if m:
        debug = {(a.lower(), b.lower()) for a, b in DEBUG_PAIR.findall(m.group(1))}
    return reads, debug, texts


def read_tsv(path, cols):
    rows, problems = [], []
    full = os.path.join(ROOT, path)
    if not os.path.isfile(full):
        return rows, ['%s does not exist' % path]
    with open(full, encoding='utf-8') as fh:
        for no, line in enumerate(fh, 1):
            line = line.rstrip('\r\n')
            if not line or line.startswith('#'):
                continue
            f = line.split('\t')
            if len(f) != cols:
                problems.append('%s:%d: %d columns, expected %d' % (path, no, len(f), cols))
                continue
            rows.append(f)
    return rows, problems


def build():
    """(generated keys.tsv text, list of problems)."""
    reads, debug, texts = scan()
    rows, problems = read_tsv(DOCS, 5)
    docs = {}
    for sec, key, read_by, default, desc in rows:
        k = (sec.strip().lower(), key.strip().lower())
        if k in docs:
            problems.append('%s: [%s] %s is listed twice' % (DOCS, k[0], k[1]))
        docs[k] = (read_by.strip(), default, desc.strip())
    table = {}
    for k, r in reads.items():
        table[k] = {'default': ' | '.join(sorted(r['defaults'])), 'files': sorted(r['files'])}
    for k, (read_by, default, desc) in docs.items():
        label = '[%s] %s' % k if k[0] else k[1]
        if k in reads:
            if read_by or default:
                problems.append('%s: %s is read with literals (%s): clear its read_by and default columns'
                                % (DOCS, label, ', '.join(sorted(reads[k]['files']))))
            continue
        if not read_by:
            problems.append('%s: %s is documented but nothing reads it (remove the row, or give read_by for a '
                            'table-driven read)' % (DOCS, label))
            continue
        files = [f.strip() for f in read_by.split(',') if f.strip()]
        missing = [f for f in files if '"%s"' % k[1] not in texts.get(long_path(f), '')]
        if missing:
            problems.append('%s: %s names %s as its reader, which does not hold "%s"' % (DOCS, label, ', '.join(missing), k[1]))
            continue
        table[k] = {'default': default.strip(), 'files': sorted(files)}
    for k in sorted(debug):
        if k not in table:
            problems.append('%s: kDebugKeys lists [%s] %s, which nothing reads' % (DEBUG_TABLE, k[0], k[1]))
    out = ['# section\tkey\tdefault\tenv\tdebug\tread_by\tdescription',
           '# GENERATED by tools/ci/config_table.py from the code and config/key-docs.tsv: do not edit. A new key: add its',
           '# description to config/key-docs.tsv, then run the script. debug = kDebugKeys (read only with [debug] enabled).']
    for k in sorted(table):
        doc = docs.get(k)
        label = '[%s] %s' % k if k[0] else k[1]
        if not doc or not doc[2]:
            problems.append('%s is read (%s) but has no description in %s' % (label, ', '.join(table[k]['files']), DOCS))
        out.append('\t'.join([k[0], k[1], table[k]['default'], env_name(*k), 'debug' if k in debug else '',
                              ', '.join(table[k]['files']), doc[2] if doc else '']))
    known = set(table)
    sec = ''
    ini = os.path.join(ROOT, INI_TEMPLATE)
    if os.path.isfile(ini):
        with open(ini, encoding='utf-8') as fh:
            for no, line in enumerate(fh, 1):
                s = line.strip()
                if not s or s[0] in ';#':
                    continue
                if s.startswith('['):
                    sec = s[1:s.find(']')].strip().lower()
                elif '=' in s:
                    key = s.split('=', 1)[0].strip().lower()
                    if (sec, key) not in known:
                        problems.append('%s:%d: [%s] %s is not a key the code reads' % (INI_TEMPLATE, no, sec, key))
    return '\n'.join(out) + '\n', problems


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--check', action='store_true', help='compare instead of writing; exit 1 on any difference')
    a = ap.parse_args()
    text, problems = build()
    path = os.path.join(ROOT, KEYS)
    current = None
    if os.path.isfile(path):
        with open(path, encoding='utf-8', newline='') as fh:
            current = fh.read().replace('\r\n', '\n')   # a CRLF checkout is the same table
    if a.check:
        if current != text:
            problems.append('%s is out of date: run py -3 tools/ci/config_table.py' % KEYS)
        for p in problems:
            print('config_table: ' + p)
        print('config_table: %s (%d keys)' % ('FAIL' if problems else 'ok', text.count('\n') - 3))
        return 1 if problems else 0
    if current != text:
        with open(path, 'w', encoding='utf-8', newline='') as fh:
            fh.write(text)
        print('config_table: wrote %s (%d keys)' % (KEYS, text.count('\n') - 3))
    for p in problems:
        print('config_table: ' + p)
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
