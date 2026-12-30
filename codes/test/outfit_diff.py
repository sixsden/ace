"""Compares codes/outfits.cpp and codes/bits.hpp with SaveGarage's own engine, both ways.

    python -I -B codes/test/outfit_diff.py <ace-codes-outfit.exe> [--only name,...] [--seed n] [--scale x]
                                           [--ref <save-garage folder>]

Every request goes to the C++ tool and to engine/outfitshare.py (or sharecode2.py), and the two answers must be the
same: the same outfit, the same text byte for byte, or the same error name. Exit code 1 when any differs. Only
SaveGarage's own public data and made-up outfits are used, nothing from a save. ref/ is only read.

Two answers are put in one form before comparing, both about display names in files:
  * half a surrogate pair written as an escape (\\ud800) is U+FFFD in C++, because its text is always valid UTF-8;
  * an empty "pieces" object and none at all are the same in C++.
"""
import argparse
import ast
import base64
import collections
import importlib.util
import io
import json
import random
import re
import struct
import subprocess
import sys
import time
import unittest
import zlib
from pathlib import Path

sys.dont_write_bytecode = True                            # never a __pycache__ in ref/
HERE = Path(__file__).resolve().parent
ap = argparse.ArgumentParser()
ap.add_argument('tool', type=Path)
ap.add_argument('--only', default='')
ap.add_argument('--seed', type=int, default=1)
ap.add_argument('--scale', type=float, default=1.0)
ap.add_argument('--ref', type=Path, default=HERE.parents[1] / 'ref' / 'save-garage')
ARGS = ap.parse_args()
sys.path[:0] = [str(ARGS.ref / 'engine'), str(ARGS.ref / 'tests')]

import featurelib as fl  # noqa: E402
import outfitshare as S  # noqa: E402
import sharecode2 as sc2  # noqa: E402

# a second copy of the module, which the SaveGarage tests below don't redirect to the C++ tool
_spec = importlib.util.spec_from_file_location('outfitshare_reference', ARGS.ref / 'engine' / 'outfitshare.py')
REF = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(REF)

D = sc2.D
GARMENTS, STATES, LABELS = (list(D.TABLES[t]) for t in ('garments', 'states', 'labels'))
BASE, GENERIC = 0x44e21c90, 0xcbe62f7c


# ---------------------------------------------------------------- the two sides
def hx(b):
    if isinstance(b, str):
        b = b.encode('utf-8')
    return b.hex() or '-'


def unhx(h):
    return b'' if h == '-' else bytes.fromhex(h)


def ints(kits):
    return [tuple(x if isinstance(x, int) else int(x, 16) for x in k) for k in kits]


def line(who, kits, label, flag, name='', pieces=()):
    """An outfit in the tool's form."""
    label = label if isinstance(label, int) else int(label, 16)
    return '%s %08x %d %s %s %s' % (who, label, flag, ''.join('%08x:%08x,' % k for k in ints(kits)) or '-', hx(name),
                                   ''.join('%s=%s,' % (g, '!' if n is None else hx(n)) for g, n in dict(pieces).items()) or '-')


def whole(s):
    """A display name as C++ keeps it."""
    return s if s is None else re.sub('[\ud800-\udfff]', '\ufffd', s)


def shown(o):
    return line(o['character'], o['kits'], o['label'], o['flag'], whole(o.get('name', '')),
                {g: whole(n) for g, n in o.get('pieces', {}).items()})


def answer(fn):
    try:
        return 'ok ' + fn()
    except fl.FeatureError as e:
        return str(e)


def ref_read(text):
    return answer(lambda: shown(REF.decode(text)))


def ref_write(who, kits, label, flag):
    return answer(lambda: REF.encode(who, kits, label, flag))


def ref_file(data):
    return answer(lambda: ' | '.join(shown(o) for o in REF.parse_file(data)))


def ref_find(text):
    """The candidates, as the text of the longest and the length in bytes of each."""
    def fn():
        cs = [c.encode('utf-8') for c in REF.candidates(text)]
        longest = max(cs, key=len)
        assert all(longest.startswith(c) for c in cs)
        return ' '.join([hx(longest)] + [str(len(c)) for c in cs])
    return answer(fn)


class Checks:
    """Requests and what SaveGarage answers; run() asks the tool and counts the differences."""
    def __init__(self, name):
        self.name, self.items, self.kinds = name, [], collections.Counter()

    def add(self, request, want, kind=''):
        self.items.append((request, want))
        self.kinds[kind + want.split(' ', 1)[0]] += 1

    def read(self, text, kind=''):
        raw = text if isinstance(text, bytes) else text.encode('utf-8')
        self.add('read ' + hx(raw), ref_read(raw.decode('utf-8', 'replace')), kind)

    def find(self, text):
        raw = text if isinstance(text, bytes) else text.encode('utf-8')
        self.add('find ' + hx(raw), ref_find(raw.decode('utf-8', 'replace')), 'find ')

    def write(self, who, kits, label, flag):
        want = ref_write(who, kits, label, flag)
        self.add('write ' + line(who, kits, label, flag), want, 'write ')
        return want[3:] if want.startswith('ok ') else None

    def file(self, data):
        self.add('file ' + hx(data), ref_file(data), 'file ')

    def run(self):
        start = time.time()
        r = subprocess.run([str(ARGS.tool)], input='\n'.join(q for q, _ in self.items) + '\n', capture_output=True, text=True,
                           encoding='utf-8')
        took = time.time() - start
        got = r.stdout.split('\n')[:-1]
        bad = [(q, w, g) for (q, w), g in zip(self.items, got) if w != g]
        if r.returncode or len(got) != len(self.items):
            print('  the tool stopped: exit code %s after %d of %d answers\n%s' % (r.returncode, len(got), len(self.items), r.stderr[-3000:]))
            bad.append((self.items[min(len(got), len(self.items) - 1)][0], 'an answer', 'none'))
        print('%-10s %7d checks, %d differences (%s) [tool %.1f s]' % (
            self.name, len(self.items), len(bad), ', '.join('%s %d' % kv for kv in self.kinds.most_common()), took), flush=True)
        for q, w, g in bad[:5]:
            print('    request   %.300s\n    SaveGarage %.300s\n    Ace        %.300s' % (q, w, g))
        return len(bad)


# ---------------------------------------------------------------- made-up outfits
def pick(r, table, known=0.7):
    x = r.random()
    if x < known:
        return r.choice(table)
    if x < known + 0.05:
        return r.choice((1, 2, 0xffffffff, 0x80000000, min(table), max(table), min(table) - 1 or 1, (max(table) + 1) & 0xffffffff or 1))
    if x < known + 0.1:                                   # next to a known one
        return (r.choice(table) + r.choice((-1, 1))) & 0xffffffff or 1
    return r.getrandbits(32) or 1


def outfit(r):
    """(who, kits, label, flag), valid."""
    who = r.choice(('lucia', 'jason'))
    n = r.choice((0, 1, 2, 60, r.randint(0, 60), r.randint(3, 15), r.randint(3, 15)))
    known, few = r.choice((0.0, 0.7, 0.95, 1.0)), r.choice((1, 1, 2, 3, 5, 60))
    states = [BASE if r.random() < 0.5 else pick(r, STATES, known) for _ in range(few)]
    items = []
    while len(items) < n:
        g = pick(r, GARMENTS, known)
        if g not in items:
            items.append(g)
    if not n:
        return who, [], r.choice((0, GENERIC, pick(r, LABELS))), 0
    return who, [(g, r.choice(states)) for g in items], r.choice((GENERIC, pick(r, LABELS))), r.choice((0, 0, 0, 1, 2, 999, r.randint(0, 999)))


def corpus():
    """Every bundled, story and modded outfit and character look, as tests/test_sharecode2.py collects them, and the
    whole character looks (face, hair, body and outfit) too."""
    import charlooksdata as cld
    import moddedlooks as ml
    import outfitdata as od
    import outfiteditor as oe
    lists = [(o['who'], o['kits'], o['label'], o.get('flag', 0)) for o in od.OUTFITS]
    lists += [(who, o['kits'], o['label'], o.get('flag', 0)) for who in ('lucia', 'jason') for o in oe.STORY.get(who, ()) if o.get('kits')]
    lists += [(k['who'], k['kits'], ml.GENERIC, 0) for k in ml.LOOKS if k.get('kits')]
    for p in cld.PRESETS:
        for parts in (('outfit',), ('face', 'hair', 'body', 'outfit')):
            lists.append((p['who'], [k for part in parts for k in p.get(part) or ()], oe.GENERIC, 0))
    out = []
    for who, kits, label, flag in lists:
        ks = list({g: (g, s) for g, s in reversed(ints(kits))}.values())[::-1][:60]
        if ks:
            out.append((who, ks, label if isinstance(label, int) else int(label, 16), flag))
    return out


def from_source(path, *names):
    """The named top-level functions and constants of a SaveGarage test file, without running the rest of it."""
    tree = ast.parse(path.read_text('utf-8'))
    keep = [n for n in tree.body if getattr(n, 'name', None) in names or
            isinstance(n, ast.Assign) and any(getattr(t, 'id', None) in names for t in n.targets)]
    ns = {'S': S, 'sc2': sc2, 'random': random, 'zlib': zlib, 'struct': struct, 'base64': base64}
    exec(compile(ast.Module(keep, []), str(path), 'exec'), ns)
    return [ns[n] for n in names]


PXRP, pasted = from_source(ARGS.ref / 'tests' / 'test_outfit_share_chat.py', 'PXRP', 'pasted')


# ---------------------------------------------------------------- the checks
def n(count):
    return max(1, int(count * ARGS.scale))


def test_bits(r):
    c = Checks('bits')
    for _ in range(n(4000)):
        head = r.choice(('SG2L', 'SG2J', 'SGV2', 'SGP3'))
        size = r.choice((0, 1, 7, 8, 9, 31, 32, 33, r.randint(0, 80), r.randint(0, 400), r.randint(0, 3000)))
        v = r.getrandbits(size) if size else 0
        if r.random() < 0.1:
            v = r.choice((0, (1 << size) - 1))
        bits = format(v, '0%db' % size) if size else '-'
        for name, write, read, alphabet in (('crockford', sc2.to_crockford, sc2.from_crockford, sc2.CROCKFORD + 'oilU-u'),
                                            ('base62', sc2.to_base62, sc2.from_base62, sc2.BASE62 + '-_')):
            text = write(head, v, size)
            c.add('%s %s %s' % (name, head, bits), 'ok ' + text, name + ' ')
            for t in (text, text.lower(), mutate(r, text, alphabet), text[:-1], text + '0', '0' + text, ''):
                def back():
                    a, k = read(head, t)
                    return format(a, '0%db' % k) if k else '-'
                c.add('%s? %s %s' % (name, head, hx(t)), answer(back), name + '? ')
        raw = r.randbytes(r.randint(0, 40))
        c.add('crc32 ' + hx(raw), 'ok %08x' % zlib.crc32(raw), 'crc32 ')
        t = base64.urlsafe_b64encode(raw).decode().rstrip('=')
        for t in (t, mutate(r, t, 'ABab09-_+/='), t[:-1]):
            good = re.fullmatch('[A-Za-z0-9_-]*', t) and len(t) % 4 != 1
            back = base64.urlsafe_b64decode(t + '=' * (-len(t) % 4)) if good else b''
            good = good and base64.urlsafe_b64encode(back).decode().rstrip('=') == t
            c.add('base64? ' + hx(t), 'ok ' + hx(back) if good else 'share_checksum', 'base64? ')
    for size in (sc2.CHECK_BITS, 47000, 65535):           # as long as a code can be
        v = r.getrandbits(size)
        c.add('base62 SGV2 ' + format(v, '0%db' % size), 'ok ' + sc2.to_base62('SGV2', v, size))
        c.add('base62? SGV2 ' + hx(sc2.to_base62('SGV2', v, size)), 'ok ' + format(v, '0%db' % size))
    return c.run()


def both_codes(c, o):
    """An outfit written by both, and its SG2 and SG1 codes read by both."""
    code = c.write(*o)
    c.read(code, 'SG2 ')
    c.read(REF.encode_sg1(*o), 'SG1 ')
    return code


def test_outfits(r):
    c = Checks('outfits')
    for o in corpus():
        both_codes(c, o)
    for _ in range(n(20000)):
        both_codes(c, outfit(r))
    for _ in range(n(3000)):                              # not valid: refused the same
        who, kits, label, flag = outfit(r)
        kits = list(kits)
        what = r.randrange(7)
        if what == 0:
            flag = r.choice((1000, 1023, 1024, 65536))
        elif what == 1:
            kits += [(x, BASE) for x in r.sample(range(1, 1 << 32), 61 - len(kits) + r.randint(0, 5))]
        elif what == 2:
            kits = kits[:58] + [(0, BASE)]
        elif what == 3:
            kits = kits[:58] + [(5, 0)]
        elif what == 4:
            kits = kits[:58] + [(7, BASE), (7, GENERIC)]
        elif what == 5:
            label = 0
        else:
            kits, flag = [], 3
        c.write(who, kits, label, flag)
    c.add('write nobody cbe62f7c 0 - - -', ref_write('nobody', [], GENERIC, 0), 'write ')
    return c.run()


def test_grown(r):
    """More table sets, as later SaveGarages would have (tests/test_sharecode2.py does the same to its tables)."""
    c = Checks('grown')
    tables = 'garments', 'states', 'labels'
    saved = D.VERSIONS, {t: D.TABLES[t] for t in tables}, sc2.SETS

    def use(versions, values):
        D.VERSIONS, sc2.SETS = versions, len(versions)
        D.TABLES.update(values)
        sc2._IDX.clear()

    def fresh(count):
        return [x for x in (r.getrandbits(32) or 1 for _ in range(count)) if x not in saved[1]['garments']]
    G, G2, T, L = 0x0badf00d, 0x0badf010, 0x0badf00e, 0x0badf00f
    # the second and third set cost the same to name, so what only the second adds is as short in both: the older is
    # written. The last ones make a table need one more bit for a place (84 states to 128, 12,072 garments to 16,384).
    grown = ([([G], [], [])], [([G], [T], [L])], [([], [], [L])], [([G], [], []), ([], [T], [L])], [([G], [], []), ([G2], [], []), ([], [T], [])],
             [([G], fresh(44), []), ([G2], [T], [L])], [(fresh(4400), [], []), ([G, G2], [T], [L])])
    try:
        for steps in grown:
            for step in steps:
                version = dict(D.VERSIONS[-1])
                values = {}
                for t, added in zip(tables, step):
                    values[t] = D.TABLES[t] + tuple(added)
                    version[t] = len(values[t])
                use(D.VERSIONS + (version,), values)
                c.add('grow ' + ' '.join(','.join('%08x' % x for x in added) or '-' for added in step), 'ok')
            newer = []
            for _ in range(n(700)):
                who, kits, label, flag = outfit(r)
                if kits and r.random() < 0.7:
                    kits[r.randrange(len(kits))] = (r.choice((G, G, G2)), r.choice((BASE, T)))
                    label = r.choice((label, L))
                newer.append(both_codes(c, (who, kits, label, flag)))
                bits = sc2._outfit_bits(r.randint(1, sc2.SETS), ints(kits), label, flag)     # also with a longer set
                newer.append('SG2-L-' + sc2.to_crockford('SG2L', *bits))
                c.read(newer[-1], 'any set ')
            use(saved[0], saved[1])
            c.add('shrink', 'ok')
            for code in newer:                            # and by a version without those sets: share_version
                c.read(code, 'without it ')
    finally:
        use(saved[0], saved[1])
    return c.run()


SPACES = ' \t\r\n\f\v\u00a0\u1680\u2000\u200a\u2028\u2029\u202f\u205f\u3000'
HIDDEN = '\u00ad\u200b\u200c\u200d\u2060\ufeff'
DASHES = '\u2010\u2011\u2013\u2014\u2015\u2212\ufe58\ufe63\uff0d'
ODD = SPACES + HIDDEN + DASHES + '`\'"<>*_|~.,:;!?()[]/\\-\x00\x1c\x85\u017f\u0131\u0130\u212a\uff11\uff12\u0662\U0001d7da\u201c\u201d\U0001f600\u00e9LJSG12'


def mutate(r, text, alphabet):
    """One small damage to a text."""
    if not text:
        return r.choice(alphabet)
    i = r.randrange(len(text))
    k = r.randrange(9)
    if k <= 2:
        return text[:i] + r.choice(alphabet) + text[i + 1:]
    if k == 3:
        return text[:i] + text[i + 1:]
    if k == 4:
        return text[:i] + r.choice(alphabet) + text[i:]
    if k == 5:
        return text[:i] + text[i + 1:i + 2] + text[i] + text[i + 2:]
    if k == 6:
        return text[:i]
    if k == 7:
        return text[:i] + text[i:].swapcase()
    return text[:i] + text[i:i + r.randint(1, 6)] + text[i:]


def test_chat(r):
    c = Checks('chat')
    def both(text):
        c.read(text)
        c.find(text)
    for name, code in PXRP:
        o = REF.decode(code)
        code2 = REF.encode(o['character'], o['kits'], o['label'], o['flag'])
        for x in (code, code2):
            both('%s\nCode: %s' % (name, x))
            for text in pasted(x).values():
                both(text)
                both(text.replace('sg1-l-', 'sg2-l-').replace('SG1 - L - ', 'SG2 - L - '))
            for text in (x[:-1] + '.', 'Code: ' + x[:30] + 'x' + x[31:], 'see https://example.com/' + x, 'x' + x, x.replace('SG1', 'SG3'),
                         x.replace('-L-', '-X-'), 'a\n' + x + '\nb c', x + '\nlooks good', x.lower(), x.replace('-', ' '),
                         x[:6] + x[6:].replace('-', ' '), '__' + x + '__', '_' + x + '_', '/' + x, x + x, x + ' ' + x):
                both(text)
    for text in ('', '   \n', 'hello', 'just words', '``', '>>> ', 'SG', 'SG2', 'SG2-', 'SG2-L', 'SG2-L-', 'SG1-L-', 'SG3-L-', 'SG2-X-', 'SG02-L-',
                 'SG1234-L-AAAA', 'SG1-L-_', 'SG1-L-___ _', '\ufeff', 'SG2-L-' + 'A' * 2000, 'SG1-L-' + 'A' * 1494, 'SG1-L-' + 'A' * 1495,
                 'SG1-L-' + 'A' * 1494 + '_' * 900, 'SG1-L-' + 'A ' * 2990, 'SG2-L-' + '0 ' * 2990, 'SG1-L-' + '_ ' * 2990, 'SG1-L-A' + ' _' * 2990,
                 'SG ' * 2000, 'SG1 - ' * 1000, 'x' * 1500, 'x' * 1501, 'x' * 6000, 'x' * 6001, '\u20ac' * 6000, '\u20ac' * 6001, '\U0001f600' * 6000,
                 '\U0001f600' * 6001, 'x' * 10 ** 6, '\u200b' * 6000, ' ' * 6000, ' ' * 6001, '`' * 5000 + 'x'):
        both(text)
    for i in range(0x3100):                               # every character once as the space, the digit, the letter, the dash
        both('SG2%s-L-%s0' % (chr(i), chr(i)))
        if i % 3 == 0:
            both('%sSG%s-%s-0%s' % (chr(i), chr(i), chr(i), chr(i)))
    for i in list(range(0xfe00, 0x10000)) + list(range(0x1d7c0, 0x1d800)) + list(range(0x2100, 0x2140)):
        both('SG%s-L-%s0' % (chr(i), chr(i)))
        both('SG1%sL-0%s0' % (chr(i), chr(i)))
    for _ in range(n(12000)):
        o = outfit(r)
        code = r.choice((REF.encode, REF.encode_sg1))(*(o[0], o[1][:r.randint(1, 12)], o[2] or GENERIC, o[3]))
        text = code
        for _ in range(r.randint(0, 6)):
            i = r.randint(0, len(text))
            text = text[:i] + r.choice(ODD) * r.choice((1, 1, 2, 3)) + text[i:]
        before = ''.join(r.choice(ODD + 'abc Code:') for _ in range(r.randint(0, 8)))
        after = ''.join(r.choice(ODD + 'nice fit 0123') for _ in range(r.randint(0, 12)))
        both(before + text + after)
        if r.random() < 0.3:                              # bytes that aren't UTF-8
            raw = bytearray((before + text + after).encode('utf-8'))
            for _ in range(r.randint(1, 4)):
                raw.insert(r.randint(0, len(raw)), r.choice((0x80, 0xbf, 0xc0, 0xc2, 0xe0, 0xe2, 0xed, 0xf0, 0xf4, 0xf5, 0xff, r.randrange(256))))
            both(bytes(raw))
    return c.run()


def test_damaged(r):
    c = Checks('damaged')
    known = corpus()
    for _ in range(n(12000)):
        o = r.choice(known) if r.random() < 0.3 else outfit(r)
        two, one = REF.encode(*o), REF.encode_sg1(*o)
        for code, alphabet in ((two, sc2.CROCKFORD + 'oilU-_+*'), (one, 'ABCxyz0189-_+/=*')):
            for _ in range(r.choice((1, 1, 1, 2, 3))):
                code = mutate(r, code, alphabet)
            c.read(code)
    for o in known[:n(3)]:                                # every single character of a few codes
        for code in (REF.encode(*o), REF.encode_sg1(*o)):
            for i in range(len(code)):
                for x in '0A_-1ozU':
                    c.read(code[:i] + x + code[i + 1:])
                c.read(code[:i])
                c.read(code[:i] + code[i + 1:])
    return c.run()


def sg1_text(letter, body):
    crc = zlib.crc32(b'SG1' + letter.encode() + body)
    return 'SG1-%s-%s' % (letter, base64.urlsafe_b64encode(body + struct.pack('>I', crc)).decode().rstrip('='))


def test_crafted(r):
    """Codes whose checksum is right and whose content is damaged: what a hostile code looks like."""
    c = Checks('crafted')
    for _ in range(n(16000)):
        o = outfit(r)
        o = (o[0], o[1][:r.choice((1, 2, 3, 60))], o[2], o[3] if o[1] else 0)
        letter = 'L' if o[0] == 'lucia' else 'J'
        w = sc2.Writer()
        if r.random() < 0.15:                             # random fields
            for _ in range(r.randint(0, 12)):
                w.put(r.getrandbits(8), r.randint(1, 8))
        else:
            v, size = sc2._outfit_bits(1, ints(o[1]), o[2], o[3])
            for _ in range(r.randint(1, 3)):
                i, k = r.randrange(size), r.randrange(4)
                if k <= 1:
                    v ^= 1 << (size - 1 - i if r.random() < 0.5 else size - 1 - min(i, r.randint(0, 40)))
                elif k == 2 and size > 1:                 # cut short
                    v, size = v >> (i + 1 if r.random() < 0.2 else r.randint(1, 5)) if size > 5 else v, size
                    size = max(size - r.randint(1, 5), v.bit_length(), 1)
                else:                                     # more bits at the end
                    k = r.randint(1, 12)
                    v, size = v << k | r.choice((0, 0, 1, r.getrandbits(k))), size + k
            w.v, w.n = v & ((1 << size) - 1), size
        c.read('SG2-%s-%s' % (letter, sc2.to_crockford('SG2' + letter, w.v, w.n)), 'SG2 ')

        states = list(dict.fromkeys(s for _, s in o[1]))
        body = bytearray(struct.pack('>IHB', o[2], o[3], len(states)) + b''.join(struct.pack('>I', s) for s in states) +
                         struct.pack('>B', len(o[1])) + b''.join(struct.pack('>IB', g, states.index(s)) for g, s in o[1]))
        for _ in range(r.randint(1, 2)):
            i, k = r.randrange(len(body) or 1), r.randrange(5)
            if not body:
                break
            if k <= 1:
                body[i] ^= 1 << r.randrange(8)
            elif k == 2:
                body[min(i, 7 + 4 * len(states))] = r.choice((0, 1, 60, 61, 255))
            elif k == 3:
                del body[-r.randint(1, 6):]
            else:
                body += bytes(r.randint(1, 6))
        c.read(sg1_text(letter, bytes(body)), 'SG1 ')
    for zeros in range(0, 30):                            # table sets no one has, and numbers too large
        for tail in ('', '1', '1' * 40, '1' + '0' * 40):
            bits = '0' * zeros + tail
            if bits:
                c.read('SG2-L-' + sc2.to_crockford('SG2L', int(bits, 2), len(bits)), 'set ')
    return c.run()


# ---------------------------------------------------------------- files
class Raw(str):
    """A value written into the JSON as it stands."""


def dump(r, v, tidy):
    """JSON text in one of the ways people's tools write it; an object is a list of pairs, so a key can be repeated."""
    gap = lambda: '' if tidy else ''.join(r.choice(' \t\n\r') for _ in range(r.choice((0, 0, 0, 1, 2))))
    if isinstance(v, Raw):
        return str(v)
    if isinstance(v, str):
        if tidy:
            return json.dumps(v, ensure_ascii=r.random() < 0.5)
        return '"%s"' % ''.join('\\u%04x' % ord(x) if ord(x) < 0x10000 and r.random() < 0.1 else json.dumps(x, ensure_ascii=r.random() < 0.3)[1:-1]
                                for x in v)
    if isinstance(v, dict):
        v = Pairs(v.items())
    if isinstance(v, Pairs):
        return '{%s}' % ','.join(gap() + dump(r, k, tidy) + gap() + ':' + gap() + dump(r, x, tidy) + gap() for k, x in v)
    if isinstance(v, (list, tuple)):
        return '[%s]' % ','.join(gap() + dump(r, x, tidy) + gap() for x in v)
    return json.dumps(v)


class Pairs(list):
    pass


NAMES = ('Outfit', 'Tactical PJ\'s', 'caf\u00e9 \U0001f600', '', 'x' * 100, 'x' * 101, '\u20ac' * 100, '\U0001f600' * 100, '\U0001f600' * 101, 'a<b', 'a>b',
         'tab\t', 'nul\x00', '\x7f', '\x80\x9f', '\u2028', '"quoted"', 'back\\slash', '\ufeff', '\ud800', '\udc00\ud800', '\ud83d\ude00')
VALUES = tuple(Raw(x) for x in (
    'null', 'true', 'false', '0', '-0', '1', '-1', '1.0', '1e0', '10e-1', '0.1E+1', '1.00000000000000000000001', '0.99999999999999999999', '2', '999', '1000',
    '01', '1.', '.5', '-', '+1', '1e', '1e999', '-1e999', '1e-999', '0e0', 'NaN', 'Infinity', '-Infinity', 'nul', 'True', '""', '"x"', '"lucia"', '"jason"',
    '"Lucia"', '[]', '{}', '[1]', '[[]]', '{"a":1}', '{"a":1,}', '[1,]', '[,]', '"00000000"', '"cbe62f7c"', '"CBE62F7C"', '"0xcbe62f"', '"cbe62f7"',
    '"cbe62f7c0"', '"-1234567"', '"+1234567"', '" 1234567"', '"\\u0063be62f7c"', '"\\ud800"', '"\\ud83d\\ude00"', '"\\ud83dx"', '"\\ud83d\\u0041"',
    '"\\ud83d\\ud83d\\ude00"', '"\\u12"', '"\\x41"', '"\\', '"\t"', "'x'", '9' * 4300, '9' * 4301, '-' + '9' * 4300, '1' + '0' * 30, '1.' + '0' * 5000,
    '"\uff11\uff12345678"', '999999999', '1000000000', '4294967296', '4294967297', '//x', ''))


def file_outfit(r):
    who, kits, label, flag = outfit(r)
    kits = kits[:r.choice((1, 2, 4, 60))]
    o = {'character': who, 'label': '%08x' % label, 'flag': flag if kits else 0, 'kits': [['%08x' % g, '%08x' % s] for g, s in kits]}
    if r.random() < 0.6:
        o['name'] = r.choice(NAMES if r.random() < 0.3 else NAMES[:4])
    if kits and r.random() < 0.5:
        o['pieces'] = {'%08x' % g: r.choice(NAMES[:4]) for g, _ in r.sample(kits, r.randint(0, min(len(kits), 5)))}
    if r.random() < 0.2:
        del o['flag']
    return o


def damage(r, pairs):
    """One change to an object's members."""
    k = r.randrange(7)
    i = r.randrange(len(pairs)) if pairs else 0
    if not pairs or k == 0:
        pairs.insert(i, (r.choice(('extra', '__proto__', 'Flag', 'name', 'pieces', 'labelName', 'slot', 'version', 'outfits', 'kits', 'format')), r.choice(VALUES)))
    elif k == 1:
        del pairs[i]
    elif k <= 4:
        pairs[i] = (pairs[i][0], r.choice(VALUES))
    elif k == 5:                                          # the same key again: the last counts
        pairs.insert(r.randint(0, len(pairs)), (pairs[i][0], r.choice((pairs[i][1], r.choice(VALUES)))))
    else:
        r.shuffle(pairs)


def test_files(r):
    c = Checks('files')
    head = {'format': 'save-garage-outfits', 'version': 1}
    for _ in range(n(16000)):
        old = r.random() < 0.2
        os_ = [Pairs(file_outfit(r).items()) for _ in range(1 if old else r.choice((1, 1, 1, 2, 3)))]
        for _ in range(r.choice((0, 1, 1, 2))):
            o = r.choice(os_)
            what = r.random()
            if what < 0.5:
                damage(r, o)
            else:
                for j, (k, v) in enumerate(o):
                    if k == 'kits' and isinstance(v, list) and v and all(isinstance(x, list) and len(x) == 2 for x in v) and what < 0.75:
                        v = list(v)
                        a = r.randrange(len(v))
                        v[a] = r.choice((v[a][:1], v[a] + v[a], [v[a][0].upper(), v[a][1]], [r.choice(VALUES), v[a][1]], [v[a][0], r.choice(VALUES)],
                                         v[a - 1], r.choice(VALUES)))
                        o[j] = (k, v)
                    elif k == 'pieces' and v and what >= 0.75 and isinstance(v, dict):
                        ps = Pairs(v.items())
                        for _ in range(r.randint(1, 3)):
                            g, name = r.choice(ps)
                            g = r.choice((g, g.upper(), g.capitalize(), ''.join(r.choice((x, x.upper())) for x in g), '0badf00d'))
                            ps.insert(r.randint(0, len(ps)), (g, r.choice((r.choice(NAMES), Raw('null'), r.choice(VALUES), name))))
                        o[j] = (k, ps)
        if old:
            top = Pairs([('format', 'save-garage-outfit'), ('version', 1)] + [(k, v) for k, v in os_[0] if k not in ('name', 'pieces')])
            if r.random() < 0.7:
                top.append(('labelName', r.choice(NAMES + VALUES)))
            if r.random() < 0.7:
                top.append(('slot', r.choice(('6d89bedc',) + VALUES)))
        else:
            top = Pairs(list(head.items()) + [('outfits', os_)])
        if r.random() < 0.25:
            damage(r, top)
        text = dump(r, top, r.random() < 0.5)
        if r.random() < 0.05:
            text = '\ufeff' * r.randint(1, 3) + text
        raw = text.encode('utf-8', 'replace' if r.random() < 0.5 else 'surrogatepass')
        if r.random() < 0.3:
            b = bytearray(raw)
            for _ in range(r.randint(1, 2)):
                i, k = r.randrange(len(b)), r.randrange(4)
                if k == 0:
                    b[i] = r.randrange(256)
                elif k == 1:
                    del b[i]
                elif k == 2:
                    b.insert(i, r.choice(b'{}[]",:\\0123456789eE.-+ntf \x00\x1f\xff\xc3\xed'))
                else:
                    del b[i:i + r.randint(1, 30)]
            raw = bytes(b)
        c.file(raw)

    one = {'character': 'lucia', 'label': 'cbe62f7c', 'flag': 0, 'kits': [['5d61ba5b', '44e21c90']]}
    good = json.dumps({**head, 'outfits': [one]})
    for v in VALUES:                                      # every odd value in every place
        for top in ('format', 'version', 'outfits'):
            c.file(json.dumps({**head, 'outfits': [one], top: '@'}).replace('"@"', v).encode('utf-8'))
        for f in ('character', 'label', 'flag', 'kits', 'name', 'pieces'):
            c.file(json.dumps({**head, 'outfits': [{**one, f: '@'}]}).replace('"@"', v).encode('utf-8'))
            c.file(json.dumps({'format': 'save-garage-outfit', 'version': 1, **one, 'labelName' if f == 'name' else f: '@'}).replace('"@"', v).encode('utf-8'))
        c.file(v.encode('utf-8'))
    for name in NAMES:
        for ascii_ in (True, False):
            c.file(json.dumps({**head, 'outfits': [{**one, 'name': name, 'pieces': {'5d61ba5b': name}}]}, ensure_ascii=ascii_).encode('utf-8', 'replace'))
    limit = REF.MAX_FILE
    for raw in (b'', b' ', b'\xef\xbb', b'\xef\xbb\xbf', b'\xef\xbb\xbf' * 3 + good.encode(), good.encode('utf-16'), b' ' * (limit - len(good)) + good.encode(),
                b' ' * (limit - len(good) + 1) + good.encode(), b' ' * (limit + 1), b'[' * limit, b'{"a":' * 50000, b'"' + b'\\' * (limit - 1),
                b'[' + b'1,' * 131000 + b'1]', b'9' * limit, b'0.' + b'1' * (limit - 2), json.dumps({**head, 'outfits': [one] * 50}).encode(),
                json.dumps({**head, 'outfits': [one] * 51}).encode(), json.dumps({**head, 'outfits': [5] * 51}).encode(),
                json.dumps({**head, 'version': 2, 'x': 1}).encode(), json.dumps({**head, 'outfits': [{**one, 'kits': [['%08x' % k, '44e21c90'] for k in range(1, 62)]}]}).encode(),
                ('{"format":"save-garage-outfits","version":1,"outfits":[{"character":"lucia","label":"cbe62f7c","kits":[["5d61ba5b","44e21c90"]],"pieces":{%s}}]}'
                 % ','.join('"5d61ba5b":"%d"' % k for k in range(12000))).encode(),
                ('{"format":"save-garage-outfits","version":1,"outfits":[{"character":"lucia","label":"cbe62f7c","kits":[["aaaaaaaa","44e21c90"]],"pieces":{%s}}]}'
                 % ','.join('"%s":"%d"' % (''.join(x.upper() if k >> j & 1 else x for j, x in enumerate('aaaaaaaa')), k) for k in range(60))).encode(),
                ('{"format":"save-garage-outfits","version":1,"outfits":[{"character":"lucia","label":"cbe62f7c","kits":[["aaaaaaaa","44e21c90"]],"pieces":{%s}}]}'
                 % ','.join('"%s":"%d"' % (''.join(x.upper() if k >> j & 1 else x for j, x in enumerate('aaaaaaaa')), k) for k in range(61))).encode()):
        c.file(raw)
    for depth in (3, 100, 2000, 2996, 2997, 5000):        # nested values: refused past Python's own limit
        for nest in ('[' * depth + ']' * depth, '{"a":' * depth + '1' + '}' * depth):
            c.file(nest.encode())
            c.file(('{"format":"save-garage-outfits","version":%s,"outfits":[]}' % nest).encode())
            c.file((good[:-1] + ',"outfits":%s,"outfits":[%s]}' % (nest, json.dumps(one))).encode())
    return c.run()


def test_save(r):
    """Files written by both, and what each wrote read by both."""
    c = Checks('save')
    def save(outfits):
        def fn():
            return hx(REF.build_file(outfits))
        want = answer(fn)
        c.add('save ' + ' | '.join(line(o['character'], o['kits'], o['label'], o.get('flag', 0), o.get('name') or '', o.get('pieces') or {})
                                   for o in outfits), want, 'save ')
        if want.startswith('ok '):
            c.file(unhx(want[3:]))
    for who, kits, label, flag in corpus():
        save([{'character': who, 'label': '%08x' % label, 'flag': flag, 'kits': [['%08x' % g, '%08x' % s] for g, s in kits], 'name': 'Bundled'}])
    for _ in range(n(4000)):
        outfits = [file_outfit(r) for _ in range(r.choice((1, 1, 2, 5, r.randint(1, 50))) if r.random() < 0.3 else 1)]
        for o in outfits:
            if '\ud800' <= max(o.get('name') or ' ') <= '\udfff':              # C++ text has no half pairs
                o['name'] = 'x'
            if o.get('pieces') and r.random() < 0.2:
                o['pieces'][r.choice(list(o['pieces']) + ['0badf00d'])] = r.choice((None, 'a"b\\c', '<', '\n', 'x' * 101, '\x7f'))
            if r.random() < 0.05:
                o['flag'] = r.choice((1000, 70000))
        save(outfits)
    big = {'character': 'jason', 'label': 'cbe62f7c', 'flag': 1, 'kits': [['%08x' % (0x1000 + k), '44e21c90'] for k in range(60)],
           'name': '\u20ac' * 100, 'pieces': {'%08x' % (0x1000 + k): '\u20ac' * 100 for k in range(60)}}
    for count in (1, 5, 8, 9, 10, 11, 50):
        save([big] * count)
    save([{**big, 'pieces': {}, 'name': 'x'}] * 51)
    save([])
    return c.run()


# ---------------------------------------------------------------- SaveGarage's own tests, on the C++ code
class Live:
    """The tool kept open for one question at a time, in place of outfitshare's functions."""
    def __init__(self):
        self.p = subprocess.Popen([str(ARGS.tool)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, encoding='utf-8')
        self.asked = self.different = 0

    def ask(self, request, want):
        self.p.stdin.write(request + '\n')
        self.p.stdin.flush()
        got = self.p.stdout.readline().rstrip('\n')
        self.asked += 1
        if got != want:
            self.different += 1
            print('    request   %.300s\n    SaveGarage %.300s\n    Ace        %.300s' % (request, want, got))
        if not got.startswith('ok'):
            raise fl.FeatureError(got)
        return got[3:]

    @staticmethod
    def outfit(text):
        who, label, flag, kits, name, pieces = text.split(' ')
        o = {'character': who, 'label': label, 'flag': int(flag), 'kits': [k.split(':') for k in kits.split(',') if ':' in k]}
        if name != '-':
            o['name'] = unhx(name).decode('utf-8')
        if pieces != '-':
            o['pieces'] = {p[:8]: None if p[9:] == '!' else unhx(p[9:]).decode('utf-8') for p in pieces.split(',') if p}
        return o

    def decode(self, text):
        if not isinstance(text, str):
            raise fl.FeatureError('share_empty')
        return self.outfit(self.ask('read ' + hx(text), ref_read(text)))

    def candidates(self, text):
        code, *ends = self.ask('find ' + hx(text), ref_find(text)).split(' ')
        return [unhx(code)[:int(e)].decode('utf-8') for e in ends]

    def encode(self, who, kits, label, flag=0):
        return self.ask('write ' + line(who, kits, label, flag), ref_write(who, kits, label, flag))

    def parse_file(self, text):
        raw = text.encode('utf-8') if isinstance(text, str) else text
        return [self.outfit(o) for o in self.ask('file ' + hx(raw), ref_file(raw)).split(' | ')]

    def build_file(self, outfits):
        want = answer(lambda: hx(REF.build_file(outfits)))
        return unhx(self.ask('save ' + ' | '.join(line(o['character'], o['kits'], o['label'], o.get('flag', 0), o.get('name') or '',
                                                       o.get('pieces') or {}) for o in outfits), want)).decode('utf-8')


def test_theirs(r):
    import test_outfit_share as a
    import test_outfit_share_chat as b
    import test_sharecode2 as d
    live = Live()
    suite = unittest.TestSuite()
    for case in (a.Code, a.File, b.PastedFromAChat, b.Fit):
        suite.addTests(unittest.defaultTestLoader.loadTestsFromTestCase(case))
    suite.addTest(d.Corpus('test_outfits'))
    names = ('decode', 'candidates', 'encode', 'parse_file', 'build_file')
    saved = {k: getattr(S, k) for k in names}
    out = io.StringIO()
    try:
        for k in names:
            setattr(S, k, getattr(live, k))
        result = unittest.TextTestRunner(stream=out, verbosity=0).run(suite)
    finally:
        for k, v in saved.items():
            setattr(S, k, v)
        live.p.stdin.close()
        live.p.wait(10)
    bad = len(result.failures) + len(result.errors)
    print('%-10s %7d SaveGarage tests on the C++ code, %d failed, %d skipped; %d answers compared, %d differences'
          % ('theirs', result.testsRun, bad, len(result.skipped), live.asked, live.different), flush=True)
    if bad:
        print(out.getvalue()[-4000:])
    return bad + live.different


def test_errors(r):
    p = subprocess.run([str(ARGS.tool)], input='errors\n', capture_output=True, text=True, encoding='utf-8')
    pairs = [x.split('=', 1) for x in p.stdout.strip()[3:].split('|') if x]
    bad = [k for k, v in pairs if k != 'none' and (not v or k == 'unknown' or len(v) > 120)]
    bad += [k for k in ('share_empty', 'share_too_long', 'share_not_code', 'share_version', 'share_checksum', 'share_bad_code', 'share_bad_file',
                        'share_too_big', 'share_base_changed') if k not in dict(pairs)]
    if len(set(v for _, v in pairs)) != len(pairs):
        bad.append('two errors with the same message')
    print('%-10s %7d error names and messages, %d wrong %s' % ('errors', len(pairs), len(bad), bad or ''))
    return len(bad)


def main():
    tests = {k[5:]: v for k, v in globals().items() if k.startswith('test_') and callable(v)}
    names = ARGS.only.split(',') if ARGS.only else list(tests)
    start, wrong = time.time(), 0
    for name in names:
        wrong += tests[name](random.Random('%s %d' % (name, ARGS.seed)))
    print('%s in %.0f s' % ('ZERO DIFFERENCES' if not wrong else '%d DIFFERENCES' % wrong, time.time() - start))
    return 1 if wrong else 0


if __name__ == '__main__':
    sys.exit(main())
