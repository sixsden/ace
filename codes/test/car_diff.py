"""Compares codes/cars.cpp with SaveGarage's own engine, both ways.

    python -I -B codes/test/car_diff.py <ace-codes-car.exe> [--only name,...] [--seed n] [--scale x]
                                        [--ref <save-garage folder>]

Every request goes to the C++ tool and to engine/vehicleshare.py, and the two answers must be the same: the same car, the
same text byte for byte, or the same error name. Exit code 1 when any differs. Only SaveGarage's own public data and
made-up cars are used, nothing from a save. ref/ is only read. Without --only every check runs in a process of its own.

Answers that are put in one form before comparing:
  * half a surrogate pair written as an escape (\\ud800) in a file's label or note is U+FFFD in C++, because its text is
    always valid UTF-8, and an empty label or note and none at all are the same in C++;
  * a car whose code needs more than 65,535 bits would make SaveGarage's writer stop with an OverflowError, where C++
    answers share_too_long. With today's tables no valid car gets there (the largest here comes to 65,421 bits).
"""
import argparse
import ast
import base64
import collections
import functools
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
import garage as g  # noqa: E402
import garagelooks as gl  # noqa: E402
import garagemods as gm  # noqa: E402
import garagepaint as gp  # noqa: E402
import garagepolicevariants as gpv  # noqa: E402
import garagevariants as gv  # noqa: E402
import sharecode2 as sc2  # noqa: E402
import standoutdata as sd  # noqa: E402
import vehicleshare as S  # noqa: E402

# a second copy of the module, which the SaveGarage tests below don't redirect to the C++ tool
_spec = importlib.util.spec_from_file_location('vehicleshare_reference', ARGS.ref / 'engine' / 'vehicleshare.py')
REF = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(REF)
REF.J = functools.lru_cache(None)(REF.J)                  # the same hashes and builds, only not worked out again each time
REF.bases = functools.lru_cache(None)(REF.bases)

D = sc2.D
M32 = 0xffffffff
MODELS, PRESETS = list(g.MODELS), list(D.TABLES['presets'])
WORDS, ITEMS = REF.vd.WORDS + D.TABLES['words'], REF.vd.ITEMS + D.TABLES['items']
SUFFIXES = REF.vd.SUFFIXES + D.TABLES['suffixes']
NAMES = [n[1] for n in REF.vn.NAMES]
ROWS_OF = collections.defaultdict(list)
for _w, _i, _s in D.TABLES['rowitems']:
    ROWS_OF[_w].append((_i, _s))


# ---------------------------------------------------------------- the two sides
def hx(b):
    if isinstance(b, str):
        b = b.encode('utf-8')
    return b.hex() or '-'


def unhx(h):
    return b'' if h == '-' else bytes.fromhex(h)


def line(car):
    """A car in the tool's form."""
    return '%s %s %s %s %s %s %s %s' % (
        car['model'].lower(), car.get('spec', 'base'), car['preset'].lower(), car['name'][0].lower(), car['name'][1].lower(), hx(car['plate']),
        ''.join(w.lower() + ',' for w in car['words']) or '-',
        ''.join('%s:%s:%d:%d,' % (i.lower(), s.lower(), e, q) for i, s, e, q in car['rows']) or '-')


def whole(s):
    """A label or note as C++ keeps it."""
    return re.sub('[\ud800-\udfff]', '\ufffd', s or '')


def file_line(car):
    return '%s %s %s' % (line(car), hx(whole(car.get('label'))), hx(whole(car.get('note'))))


def answer(fn):
    try:
        return 'ok ' + fn()
    except fl.FeatureError as e:
        return str(e)
    except OverflowError:
        return 'share_too_long'


def ref_read(text):
    return answer(lambda: line(REF.decode(text)))


def ref_write(car):
    return answer(lambda: REF.encode(car))


def ref_file(data):
    return answer(lambda: ' | '.join(file_line(c) for c in REF.parse_file(data)))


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

    def write(self, car, kind=''):
        want = ref_write(car)
        self.add('write ' + line(car), want, 'write ' + kind)
        return want[3:] if want.startswith('ok ') else None

    def file(self, data):
        self.add('file ' + hx(data), ref_file(data), 'file ')

    def save(self, cars):
        want = answer(lambda: hx(REF.build_file(cars)))
        self.add('save ' + ' | '.join(file_line(c) for c in cars), want, 'save ')
        if want.startswith('ok '):
            self.file(unhx(want[3:]))

    def run(self):
        start = time.time()
        r = subprocess.run([str(ARGS.tool)], input='\n'.join(q for q, _ in self.items) + '\n', capture_output=True, text=True,
                           encoding='utf-8')
        took = time.time() - start
        got = r.stdout.split('\n')[:-1]
        bad = [(q, w, a) for (q, w), a in zip(self.items, got) if w != a]
        if r.returncode or len(got) != len(self.items):
            print('  the tool stopped: exit code %s after %d of %d answers\n%s' % (r.returncode, len(got), len(self.items), r.stderr[-3000:]))
            bad.append((self.items[min(len(got), len(self.items) - 1)][0], 'an answer', 'none'))
        print('%-10s %7d checks, %d differences (%s) [tool %.1f s]' % (
            self.name, len(self.items), len(bad), ', '.join('%s %d' % kv for kv in self.kinds.most_common()), took), flush=True)
        for q, w, a in bad[:5]:
            k = next((i for i, (x, y) in enumerate(zip(w, a)) if x != y), min(len(w), len(a)))
            print('    request   %.300s\n    differ at %d\n    SaveGarage %.300s\n    Ace        %.300s' % (q, k, w[max(0, k - 60):], a[max(0, k - 60):]))
        return len(bad)


# ---------------------------------------------------------------- SaveGarage's own builds as cars
def slot_of(mh, suffix):
    return REF.J('slotid_vmod_%s_base_%s' % (g.MODELS[mh]['name'], suffix)) & M32


def a_car(mh, words, rows=(), preset=0, name=(0, 0), plate='BOB  RU\0', police=False):
    car = {'model': '%08x' % mh, 'preset': '%08x' % (preset & M32), 'name': ['%08x' % x for x in name], 'plate': plate,
           'words': ['%08x' % w for w in words], 'rows': [['%08x' % (i & M32), '%08x' % (s & M32), bool(e), q] for i, s, e, q in rows]}
    if police:
        car['spec'] = 'police'
    return car


def corpus():
    """Every stock build, donor, recipe, look, standout, mission car and police car SaveGarage has, with its rows."""
    out, sources = [], collections.Counter()

    def add(source, mh, words, children=(), preset=0, police=False):
        rows = {s & M32: (i, s, e, 1) for i, s, e in reversed([(c[0], c[1], c[2]) for c in children]) if s & M32 not in REF.NEVER_SLOTS}
        car = a_car(mh, list(dict.fromkeys(w for w in words if w not in (0, M32))), list(rows.values())[::-1], preset, police=police)
        REF.check_car(car)
        sources[source] += 1
        out.append(car)
    for mh in MODELS:
        for kind, key, words in REF.bases(mh):
            add({1: 'stock', 2: 'donor', 3: 'recipe or look'}[kind], mh, words)
            if mh in g.POLICE_SPEC:
                add('on the police spec', mh, words, police=True)
    for name, table in (('recipe', sd.RECIPES), ('look', gl.LOOKS), ('variant look', gv.LOOKS), ('standout', gv.STANDOUTS), ('called', gv.CALLED),
                        ('mission', gv.MISSION)):
        for (mh, key), r in table.items():
            if mh in g.MODELS and r.get('parts'):
                add(name, mh, r['parts'], r.get('children') or (), r.get('saved_preset') or key)
    for mh, d in gv.GAME_STOCK.items():
        if mh in g.MODELS:
            add('game stock', mh, gm.words(d['parts_hex']))
    for x in gpv.VARIANTS:
        parts = x.get('parts') or (gm.words(x['parts_hex']) if x.get('parts_hex') else ())
        if parts:
            add('police variant', x['model'], parts, x.get('children') or (), x['preset'] or 0, police=x['model'] in g.POLICE_SPEC)
    return out, sources


# ---------------------------------------------------------------- made-up cars
def raw(r):
    return r.choice((1, 2, 0x7fffffff, 0x80000000, 0xfffffffe, r.getrandbits(32) or 1, r.getrandbits(32) or 1, r.getrandbits(32) or 1))


def a_word(r):
    x = r.random()
    if x < 0.3:
        return WORDS[r.randrange(256)]
    if x < 0.5:
        return WORDS[r.randrange(256, 4352)]
    if x < 0.8:
        return r.choice(WORDS)
    if x < 0.85:                                          # around the tiers' and the tables' ends
        return WORDS[r.choice((0, 255, 256, 4351, 4352, len(REF.vd.WORDS) - 1, len(REF.vd.WORDS), len(WORDS) - 1))]
    if x < 0.9:
        return r.choice(list(ROWS_OF))
    return raw(r)


def random_car(r, mh=None):
    mh = mh or r.choice(MODELS)
    named = bool(g.MODELS[mh]['name'])
    builds = REF.bases(mh)
    words = []
    if builds and r.random() < 0.8:                       # a build with changes, as a player's car is
        words = list(r.choice(builds)[2])
        for _ in range(r.choice((0, 1, 2, 5, 20, 60))):
            k = r.randrange(6)
            i = r.randint(0, len(words))
            if k == 0 and words:
                del words[i:i + r.choice((1, 1, 2, 10))]
            elif k <= 2:
                words[i:i] = [a_word(r) for _ in range(r.choice((1, 1, 2, 8)))]
            elif k == 3 and i < len(words):
                words[i] = a_word(r)
            elif k == 4 and len(words) > 3:               # words moved
                j = r.randrange(len(words))
                part = words[j:j + r.randint(1, 12)]
                del words[j:j + len(part)]
                words[i:i] = part
            elif k == 5 and i < len(words):
                j = r.randrange(len(words))
                words[i], words[j] = words[j], words[i]
        if r.random() < 0.05:
            r.shuffle(words)
        if r.random() < 0.05:                             # another model's build
            words += list(r.choice(REF.bases(r.choice(MODELS)) or [(0, 0, ())])[2])
    else:
        words = [a_word(r) for _ in range(r.choice((1, 2, 3, 50, 150, 300)))]
    words = list(dict.fromkeys(words))[:1024] or [a_word(r)]

    rows, offered = {}, [(i, s) for w in words for i, s in ROWS_OF.get(w, ())]
    for _ in range(r.choice((0, 0, 1, 3, 10, 40, 80))):
        k = r.random()
        if offered and k < 0.6 and named:
            item, suffix = r.choice(offered)
            slot = slot_of(mh, suffix)
            if r.random() < 0.15:
                item = r.choice(offered)[0]
            if r.random() < 0.1:
                slot = slot_of(mh, r.choice(SUFFIXES))
        else:
            item = r.choice((r.choice(ITEMS), ITEMS[r.choice((0, len(REF.vd.ITEMS) - 1, len(REF.vd.ITEMS), len(ITEMS) - 1))], raw(r)))
            slot = r.choice((slot_of(mh, r.choice(SUFFIXES)), slot_of(r.choice(MODELS), r.choice(SUFFIXES)), g.S_TRUNK, g.S_REGISTRATION, raw(r)))
        slot &= M32
        if slot in REF.NEVER_SLOTS:
            continue
        rows[slot] = (item, slot, r.random() < 0.3, r.choice((1, 1, 1, 1, 2, 3, 4, 100, 65534, 65535, r.randint(1, 65535))))
    name = (0, 0) if r.random() < 0.4 else (r.choice(NAMES + [0]), r.choice(NAMES + [0]))
    plate = r.choice(('BOB  RU\0', 'BOB  RU ', 'GT3  RSS', ' ' * 8, ''.join(r.choice(REF.PLATE_ALPHABET) for _ in range(8))))
    preset = r.choice((0, 0, r.choice(PRESETS), PRESETS[-1], raw(r)))
    return a_car(mh, words, rows.values(), preset, name, plate, police=mh in g.POLICE_SPEC and r.random() < 0.5)


def odd_car(r, car):
    """A car with one thing wrong with it."""
    car = json.loads(json.dumps(car))
    k = r.randrange(17)
    words, rows = car['words'], car['rows']
    row = ['5eed5eed', '0badc0de', False, 1]
    if k == 0:
        words.append(r.choice(words))
    elif k == 1:
        words[r.randrange(len(words))] = r.choice(('00000000', 'ffffffff'))
    elif k == 2:
        car['words'] = []
    elif k == 3:
        car['words'] = ['%08x' % x for x in range(1, r.choice((1025, 1026)) + 1)]
    elif k == 4:
        car['model'] = r.choice(('00000000', '%08x' % raw(r)))
    elif k == 5:
        car['spec'] = 'police'
    elif k == 6:
        car['name'][r.randrange(2)] = '%08x' % raw(r)
    elif k == 7:
        car['plate'] = r.choice(('', 'ABC', 'abcdefgh', 'ABCDEFGHI', 'BOB  RU\x01', 'BOB\0RU  ', 'ABC-DEFG', 'BOB RU\0\0', '\u20ac' * 8))
    elif k == 8:
        rows += [row, row]
    elif k == 9:
        rows.append([r.choice(('00000000', '5eed5eed')), '00000000', False, 1])
    elif k == 10:
        rows.append(['00000000', '0badc0de', False, 1])
    elif k == 11:
        rows.append(['5eed5eed', '%08x' % r.choice(sorted(REF.NEVER_SLOTS)), False, 1])
    elif k == 12:
        rows.append(['5eed5eed', '0badc0de', False, r.choice((0, 65536, 999999999))])
    elif k == 13:
        car['rows'] = [['%08x' % x, '%08x' % x, False, 1] for x in range(1, r.choice((257, 258)))]
    elif k == 14:
        car['words'] = ['%08x' % (x * 0x01010101 & M32 | 1) for x in range(1, 256)] + ['%08x' % x for x in range(2, 771, 2)]
    elif k == 15:
        car['words'] = ['%08x' % w for w in r.sample(range(1, M32), r.choice((600, 1024)))]
    else:
        car['rows'] = [['%08x' % a, '%08x' % b, True, r.randint(2, 65535)] for a, b in zip(r.sample(range(1, M32), 256), r.sample(range(1, M32), 256))]
        car['words'] = ['%08x' % w for w in r.sample(range(1, M32), r.choice((1, 1023, 1024)))]   # nearly all the bits the format can count
    return car


def from_source(path, *names):
    """The named top-level constants of a SaveGarage test file, without running the rest of it."""
    tree = ast.parse(path.read_text('utf-8'))
    ns = {}
    for node in tree.body:
        if isinstance(node, ast.Assign) and any(getattr(t, 'id', None) in names for t in node.targets):
            ns[node.targets[0].id] = ast.literal_eval(node.value)
    return [ns[k] for k in names]


def posted():
    """The codes players posted and the documentation's, as SaveGarage's tests keep them."""
    tests = ARGS.ref / 'tests'
    codes = from_source(tests / 'test_presetcode_160.py', 'SGV2') + from_source(tests / 'test_truckcode_160.py', 'CODE') + \
        from_source(tests / 'test_anime_akane_157.py', 'CODE')
    doc = (ARGS.ref / 'docs' / 'vehicle-share.md').read_text('utf-8')
    return codes + re.findall(r'^SGV[12]-[0-9A-Za-z_-]{20,}$', doc, re.M)


# ---------------------------------------------------------------- the checks
def n(count):
    return max(1, int(count * ARGS.scale))


def both_codes(c, car, kind=''):
    """A car written by both, and its SGV2 and SGV1 codes, with and without a build, read by both."""
    code = c.write(car, kind)
    if code is None:
        return None
    c.read(code, 'SGV2 ')
    c.read(REF.encode(car, use_base=False), 'SGV2 list ')
    if 'spec' not in car:
        c.read(REF.encode_v1(car), 'SGV1 ')
        c.read(REF.encode_v1(car, use_base=False), 'SGV1 list ')
    return code


def test_builds(r):
    """Every build, as it is and as a player's car would have it."""
    c = Checks('builds')
    cars, sources = corpus()
    ways = collections.Counter()
    for car in cars:
        code = both_codes(c, car)
        ways[REF._code_base(code)] += 1
        words = [int(w, 16) for w in car['words']]
        rows = {slot_of(int(car['model'], 16), s): ('%08x' % i, '%08x' % slot_of(int(car['model'], 16), s), r.random() < 0.3, 1)
                for w in words for i, s in ROWS_OF.get(w, ())} if g.MODELS[int(car['model'], 16)]['name'] else {}
        rows = [list(x) for x in rows.values() if int(x[1], 16) not in {int(y[1], 16) for y in car['rows']}]
        if len(words) > 10:                               # with the rows its words name, a name, a plate and a few parts changed
            w2 = car['words'][:3] + car['words'][5:]
            w2.insert(len(w2) // 2, '0f0f0f0f')
            ways[REF._code_base(both_codes(c, dict(car, name=['18da80ad', 'f476ce8c'], plate='GT3  RSS', words=w2,
                                                   rows=(car['rows'] + rows)[:256])))] += 1
    print('builds     %d cars: %s; written against: %s' % (len(cars), dict(sources), dict(ways)))
    return c.run()


def test_random(r):
    c = Checks('random')
    ways = collections.Counter()
    for k in range(n(9000)):
        code = both_codes(c, random_car(r, MODELS[k] if k < len(MODELS) else None))
        ways[REF._code_base(code)] += 1
    print('random     written against: %s' % dict(ways))
    return c.run()


def test_odd(r):
    """Cars that are not valid, or as big as they get: refused the same, or written the same."""
    c = Checks('odd')
    for _ in range(n(1500)):
        c.write(odd_car(r, random_car(r)))
    many = a_car(MODELS[1], r.sample(WORDS, 1024), [(x, y, True, 65535) for x, y in zip(r.sample(ITEMS, 256), r.sample(range(1, M32), 256))])
    code = c.write(many)                                  # more than 8,000 characters: neither reads it
    c.read(code)
    # the most bits a car can need: nothing in a table but the model and one part word, whose item no row uses
    word = next(w for w in REF.vd.WORDS[4352:] if w in ROWS_OF)
    left = [x for x in r.sample(range(1, M32), 1400) if x not in set(WORDS) | set(ITEMS)]
    most = a_car(max(g.POLICE_SPEC), left[:1023] + [word], [(x, x, True, 65535) for x in left[1023:1279]], left[0], (NAMES[0], NAMES[1]), 'GT3  RSS', True)
    _, size = REF._bits2(REF.check_car(most), 1, True)
    print('odd        the largest car: %d bits, %d characters' % (size, len(c.write(most))))
    return c.run()


def posted_and_docs(c):
    codes = posted()
    for code in codes:
        c.read(code, 'posted ')
        car = REF.decode(code)
        both_codes(c, car, 'posted ')
    return codes


def wrapped(code, width):
    lines = [code[i:i + width] for i in range(0, len(code), width)]
    t = '\n'.join(lines)
    return '\u201c' + (t[:7] + '\u200b' + t[7:20] + '\u00ad' + t[20:]).replace('-', '\u2013', 1) + '\u201d'


SPACES = ' \t\r\n\f\v\x1c\x1f\x85\u00a0\u1680\u2000\u200a\u2028\u2029\u202f\u205f\u3000'
ODD = SPACES + '\u00ad\u200b\u200c\u200d\u200e\u2060\ufeff\u2010\u2011\u2013\u2014\u2015\u2212\ufe58\ufe63\uff0d`\'"<>*_|~.,:;!?()[]/\\-\x00' \
    '\u017f\u0131\uff11\uff12\u0662\U0001d7da\u201c\u201d\u2018\u2019\U0001f600\u00e9LJSGV12'


def test_text(r):
    """What a chat does to a code, and texts that are no code."""
    c = Checks('text')
    codes = posted_and_docs(c)
    short = [min(codes, key=len)] + [x for x in codes if x.startswith('SGV1')][-1:]
    print('text       %d posted codes and examples' % len(codes))
    for x in codes:
        for t in (wrapped(x, 40), wrapped(x, 7), '`%s`' % x, '``` %s ```' % x, '"%s"' % x, '<%s>' % x, '**%s**' % x, 'Code: ' + x, x + ' nice car', x + x,
                  x.lower(), x.upper(), x.swapcase(), 'sgv' + x[3:], x.replace('SGV', 'SG V '), x.replace('-', ''), x.replace('-', '\u2212'), '/' + x,
                  x.replace('SGV2', 'SGV1'), x.replace('SGV1', 'SGV2'), x.replace('SGV', 'SGV0'), x.replace('SGV', 'SGV00'), x.replace('SGV', 'SGV000'),
                  re.sub('SGV.', 'SGV3', x), 'SGV2-0' + x[5:], x[:9] + '_' + x[10:], x[:9] + '-' + x[10:], x + '=', x + '==', x[:-1], x + 'A'):
            c.read(t)
    for t in ('', '   \n', 'hello', '``', '`x', 'x`', 'SG', 'SGV', 'SGV-', 'SGV2', 'SGV2-', 'SGV2-A', 'SGV2-0', 'SGV2-ZZZZZZ', 'SGV1-', 'SGV1-A', 'SGV1-AAAAA',
              'SGV1-AAAAAA', 'SGV3-AAAA', 'SGV999-', 'SGV1234-AAAA', 'SG2-L-AAAA', 'sg1-j-AAAA', 'SG2-L-', 'SG2-L', 'SG2-X-AA', 'SG12-J-A', 'SG1234-L-A',
              'SG2-AAAA', 'SGP3-SP4JX', 'SGV2-\u00e9', 'SGV1-\u00e9', '\ufeff', '\u200b' * 32000, '\u200b' * 32001, ' ' * 32000, ' ' * 32001, 'x' * 8000,
              'x' * 8001, '`' + 'x' * 8000 + '`', '\u20ac' * 8000, '\u20ac' * 8001, '\U0001f600' * 32001, 'x' * 10 ** 6, 'SGV2-' + 'Z' * 7995,
              'SGV2-' + 'Z' * 7996, 'SGV2-1' + '0' * 7994, 'SGV1-' + 'A' * 7995, 'SGV1-' + 'A' * 7996, 'SGV1-' + '_' * 7996, 'SGV2-' + 'Z ' * 7995):
        c.read(t)
    for i in list(range(0x3100)) + list(range(0xfe00, 0x10000)) + list(range(0x1d7c0, 0x1d800)):   # every character as the digit, the dash,
        ch = chr(i)                                       # the first letter, inside the code and around it
        c.read('SGV%s-%s' % (ch, short[0][5:]))
        c.read(ch + 'SGV2%sA%s' % (ch, ch))
        if i % 5 == 0 or ch in ODD:
            c.read(ch + short[0][:9] + ch + short[0][9:] + ch)
            c.read('%sG2-%s-A' % (ch, ch))
            c.read('%sGV2-%s' % (ch, short[0][5:]))
    for _ in range(n(6000)):
        t = r.choice(short)
        for _ in range(r.randint(0, 6)):
            i = r.randint(0, len(t))
            t = t[:i] + r.choice(ODD) * r.choice((1, 1, 2, 3)) + t[i:]
        t = ''.join(r.choice(ODD) for _ in range(r.randint(0, 3))) + t + ''.join(r.choice(ODD) for _ in range(r.randint(0, 3)))
        c.read(t)
        if r.random() < 0.3:                              # bytes that aren't UTF-8
            b = bytearray(t.encode('utf-8'))
            for _ in range(r.randint(1, 4)):
                b.insert(r.randint(0, len(b)), r.choice((0x80, 0xbf, 0xc0, 0xc2, 0xe0, 0xe2, 0xed, 0xf0, 0xf4, 0xf5, 0xff, r.randrange(256))))
            c.read(bytes(b))
    return c.run()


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


def test_damaged(r):
    c = Checks('damaged')
    cars = [random_car(r) for _ in range(n(400))]
    pairs = [(REF.encode(x), sc2.BASE62 + '-_+') for x in cars] + [(x, sc2.BASE62 + '-_') for x in posted()]
    pairs += [(REF.encode_v1({k: v for k, v in x.items() if k != 'spec'}), 'ABCxyz0189-_+/=*') for x in cars]
    for _ in range(n(16000)):
        code, alphabet = r.choice(pairs)
        for _ in range(r.choice((1, 1, 1, 2, 3))):
            code = mutate(r, code, alphabet)
        c.read(code)
    for code in sorted((x for x, _ in pairs), key=len)[:2] + [x for x in posted() if len(x) < 60]:   # every character of short codes
        for i in range(len(code)):
            for x in '0A_-1ozU':
                c.read(code[:i] + x + code[i + 1:])
            c.read(code[:i])
            c.read(code[:i] + code[i + 1:])
    return c.run()


def sgv1_text(body):
    return 'SGV1-' + base64.urlsafe_b64encode(body + struct.pack('>I', zlib.crc32(b'SGV1' + body))).decode().rstrip('=')


def sgv2_text(v, size):
    return 'SGV2-' + sc2.to_base62('SGV2', v, size)


def damage_bits(r, v, size):
    """Bits flipped, near the start more often than not, bits cut off, more at the end."""
    for _ in range(r.choice((1, 1, 2, 3))):
        k = r.randrange(8)
        if k <= 5:
            i = r.randrange(min(size, r.choice((12, 40, 90, 200, size))))
            v ^= 1 << (size - 1 - i)
        elif k == 6 and size > 8:
            cut = r.choice((1, 2, 5, 8, r.randrange(1, size)))
            v, size = v >> cut, size - cut
        else:
            more = r.randint(1, 12)
            v, size = v << more | r.choice((0, 0, 1, r.getrandbits(more))), size + more
    return v & ((1 << size) - 1), size


def test_crafted(r):
    """Codes whose checksum is right and whose content is damaged: what a hostile code looks like."""
    c = Checks('crafted')
    for _ in range(n(8000)):
        car = random_car(r, r.choice((None, None, r.choice(sorted(g.POLICE_SPEC)))))
        if r.random() < 0.7:                              # small ones, so that a changed bit is often a field's
            car = dict(car, words=car['words'][:r.randint(1, 5)], rows=car['rows'][:r.randint(0, 5)])
        c.read(sgv2_text(*damage_bits(r, *REF._bits2(REF.check_car(car), 1, r.random() < 0.7))), 'SGV2 ')
        old = REF.encode_v1({k: v for k, v in car.items() if k != 'spec'}, r.random() < 0.7).split('-', 1)[1]
        body = base64.urlsafe_b64decode(old + '=' * (-len(old) % 4))[:-4]
        v, size = damage_bits(r, int.from_bytes(body, 'big'), 8 * len(body))
        size += -size % 8
        c.read(sgv1_text(v.to_bytes(size // 8, 'big')), 'SGV1 ')

    # fields written by hand, each as it should be or not
    def fields(two):
        w = sc2.Writer()
        good = lambda p: r.random() < p
        mh = r.choice(MODELS)
        builds = REF.bases(mh)
        words, items, suffixes = (WORDS, ITEMS, SUFFIXES) if two else (REF.vd.WORDS, REF.vd.ITEMS, REF.vd.SUFFIXES)

        def ref(name, value):
            count = D.VERSIONS[0][name]
            if good(0.97):
                sc2.put_ref(w, name, 1, value)
            else:
                w.put(r.randint(count - 1, (1 << count.bit_length()) - 1), count.bit_length())
                w.put(r.choice((value, 0, r.getrandbits(32))), 32)

        def word():
            k = r.randrange(4)
            if k < 3:
                tier = REF.WORD_TIERS[k]
                w.put(tier[0], tier[1])
                w.put(r.randrange(max(1, min(1 << tier[2], len(words) - tier[3]))) if good(0.99) else r.getrandbits(tier[2]), tier[2])
            else:
                w.put(0b111, 3)
                w.put(raw(r) if good(0.98) else r.choice((0, M32)), 32)
        if two:
            w.gamma(0 if good(0.99) else r.randrange(5))
            ref('models', mh)
        else:
            w.put(mh if good(0.98) else r.getrandbits(32), 32)
        if r.random() < 0.3:
            w.put(1, 1)
            ref('presets', r.choice(PRESETS)) if two else w.put(r.choice((0, r.getrandbits(32))), 32)
        else:
            w.put(0, 1)
        if r.random() < 0.3:
            w.put(1, 1)
            for _ in range(2):
                w.put(r.randint(0, 119) if good(0.97) else r.randint(0, 127), 7)
        else:
            w.put(0, 1)
        kind = r.choice((0, 1, 2, 2)) if good(0.98) else 3
        w.put(kind, 2)
        if kind == 2:
            for _ in range(8):
                w.put(r.randrange(37) if good(0.995) else r.randrange(64), 6)
        kind = r.choice([0] + [b[0] for b in builds]) if good(0.95) else r.randrange(4)
        w.put(kind, 2)
        if kind == 0:
            count = r.choice((1, 2, 3, 20)) if good(0.98) else r.choice((1024, 1025, 1 << 20))
            w.gamma(count - 1)
            for _ in range(min(count, 1100)):
                word()
        else:
            of_kind = [b for b in builds if b[0] == kind] or [(kind, r.getrandbits(32), WORDS[:9])]
            _, key, base = r.choice(of_kind)
            if kind == 3:
                key = key if good(0.97) else r.choice(PRESETS)
                ref('presets', key) if two else w.put(key, 32)
            w.put(REF._fingerprint(base) if good(0.98) else r.getrandbits(16), 16)
            at = 0
            for _ in range(40):                           # not the way the writer cuts it: any split reads the same
                left = max(len(base) - at, 0)
                copy = r.randint(0, left) if good(0.6) else left
                skip = r.randint(0, left - copy) if good(0.5) else 0
                if not good(0.99):
                    skip += r.choice((1, 1 << 24, (1 << 25) - 2))
                added = r.choice((0, 0, 1, 2)) if good(0.99) else r.choice((1000, 1 << 20))
                for x in (copy, skip, added):
                    w.gamma(x)
                for _ in range(min(added, 1100)):
                    word()
                at += copy + skip
                if at >= len(base) and good(0.95):
                    break
        count = r.choice((0, 1, 2, 6)) if good(0.98) else r.choice((256, 257, 1 << 24))
        w.gamma(count)
        for _ in range(min(count, 300)):
            def item_v1():
                if r.random() < 0.7:
                    w.put(0, 1)
                    w.put(r.randrange(len(items)) if good(0.98) else r.getrandbits(13), 13)
                else:
                    w.put(1, 1)
                    w.put(raw(r) if good(0.95) else 0, 32)
            if not two:
                item_v1()
            k = r.random()
            if k < 0.6:
                w.put(0, 1)
                w.put(r.randrange(len(suffixes)) if good(0.98) else r.getrandbits(7), 7)
            elif k < 0.8:
                w.put(*r.choice(((0b10, 2), (0b110, 3))))
            else:
                w.put(0b111, 3)
                w.put(raw(r) if good(0.95) else r.choice([0] + sorted(REF.NEVER_SLOTS)), 32)
            if two:                                       # whatever choices the words give, some bits say one
                w.put(r.getrandbits(r.choice((1, 2, 3))), r.choice((0, 0, 1, 2, 3)))
                w.put(r.randrange(len(items)), 14)
            w.put(r.getrandbits(1), 1)
            if r.random() < 0.8:
                w.put(0, 1)
            else:
                w.put(1, 1)
                w.gamma(r.choice((0, 1, 65533, 65534, r.randrange(1 << 17))))
        if two and r.random() < 0.1:
            w.put(r.getrandbits(1), r.choice((1, 1, 2)))
        if not two:
            pad = -w.n % 8
            w.put(0 if good(0.97) else r.getrandbits(pad) if pad else 0, pad)
            if not good(0.98):
                w.put(0, 8)
        return w.bits()
    for _ in range(n(9000)):
        c.read(sgv2_text(*fields(True)), 'by hand SGV2 ')
        v, size = fields(False)
        c.read(sgv1_text(v.to_bytes(size // 8, 'big')), 'by hand SGV1 ')
    for zeros in range(0, 30):                            # table sets no one has, and numbers too large
        for tail in ('', '1', '1' * 40, '1' + '0' * 40):
            bits = '0' * zeros + tail
            if bits:
                c.read(sgv2_text(int(bits, 2), len(bits)), 'set ')
    for two, table in ((True, WORDS), (False, REF.vd.WORDS)):   # part words at the ends of each version's table
        for place in (0, 255, 256, 4351, 4352, len(REF.vd.WORDS) - 1, len(REF.vd.WORDS), len(WORDS) - 1, len(WORDS), 4352 + (1 << 15) - 1):
            w = sc2.Writer()
            if two:
                w.gamma(0)
                sc2.put_ref(w, 'models', 1, MODELS[0])
            else:
                w.put(MODELS[0], 32)
            w.put(0, 4)
            w.put(0b00_1, 3)                              # a list of one word
            prefix, bits, size, first = next(t for t in REF.WORD_TIERS if place - t[3] < 1 << t[2])
            w.put(prefix, bits)
            w.put(place - first, size)
            w.gamma(0)
            v, size = w.bits()
            c.read(sgv2_text(v, size) if two else sgv1_text((v << -size % 8).to_bytes((size + 7) // 8, 'big')),
                   'word in the table ' if place < len(table) else 'word past the table ')
    for size in range(1, 9):
        for body in (bytes(size), b'\xff' * size, r.randbytes(size)):
            c.read(sgv1_text(body), 'tiny ')
    c.read(sgv1_text(b''), 'tiny ')
    # as many empty changes of a build as a code can hold: 3 bits each, and none of them ends it
    mh, (kind, _, base) = next((m, b) for m in MODELS for b in REF.bases(m) if b[0] == 1)
    w = sc2.Writer()
    w.gamma(0)
    sc2.put_ref(w, 'models', 1, mh)
    w.put(0, 4)
    w.put(kind, 2)
    w.put(REF._fingerprint(base), 16)
    w.put((1 << 47000) - 1, 47000)
    c.read(sgv2_text(*w.bits()), 'empty changes ')
    return c.run()


def test_grown(r):
    """More table sets, as later SaveGarages would have (tests/test_sharecode2.py does the same to its tables)."""
    c = Checks('grown')
    tables = ('models', 'presets', 'words', 'items', 'suffixes', 'rowitems')
    saved = D.VERSIONS, {t: D.TABLES[t] for t in tables}, sc2.SETS

    def use(versions, values):
        D.VERSIONS, sc2.SETS = versions, len(versions)
        D.TABLES.update(values)
        sc2._IDX.clear()
        REF._V2.clear()
    used = set(WORDS) | set(ITEMS) | set(PRESETS) | set(MODELS)
    fresh = lambda count: [x for x in (r.getrandbits(32) or 1 for _ in range(count)) if x not in used]
    W1, W2, W3, I1, I2, P1, M1 = fresh(7)
    spare = [w for w in WORDS if w not in ROWS_OF]
    # what each new set adds: a new word with a row item, a known word's first row item, a second row item for a word that
    # has one, a new suffix (72 + 7 to 128 stay in 7 bits; past that they need 8), a preset, a model the garage lacks, and
    # enough presets, items and suffixes that a place needs one more bit
    grown = (
        [([], [], [W1], [I1], [], [(W1, I1, 'bumper_f')])],
        [([], [], [W1], [I1], ['new_slot'], [(W1, I1, 'new_slot'), (spare[0], ITEMS[5], 'bumper_f'), (next(iter(ROWS_OF)), I1, 'skirts')])],
        [([], [P1], [W1], [], [], []), ([], [], [W2], [I1], ['new_slot'], [(W1, I1, 'spoiler'), (W1, I1, 'new_slot'), (W2, I1, 'spoiler')])],
        [([M1], fresh(300), [W1, W2, W3], [I1, I2], ['slot_%d' % k for k in range(60)], [(W1, I1, 'slot_3'), (W2, I2, 'slot_3'), (W3, I1, 'slot_3')])],
        [([], [], fresh(300), fresh(8200), [], []), ([], [], [W1], [I1], [], [(W1, I1, 'bonnet')])],
        [([], [], [], [], [], [])],                       # a set like the one before: the older is written
    )
    try:
        for steps in grown:
            suffixes, rows_of = list(SUFFIXES), {k: list(v) for k, v in ROWS_OF.items()}
            for step in steps:
                version, values = dict(D.VERSIONS[-1]), {}
                for t, added in zip(tables, step):
                    values[t] = D.TABLES[t] + tuple(added)
                    version[t] = len(values[t])
                use(D.VERSIONS + (version,), values)
                suffixes += step[4]
                for w, i, s in step[5]:
                    rows_of.setdefault(w, []).append((i, s))
                c.add('grow ' + ' '.join(','.join(x if isinstance(x, str) else '%08x:%08x:%s' % x if isinstance(x, tuple) else '%08x' % x for x in added) or '-'
                                         for added in step), 'ok')
            new_words = [w for s in steps for w in s[2]] + [w for s in steps for w, _, _ in s[5]]
            newer = []
            for _ in range(n(130)):
                car = random_car(r)
                mh = int(car['model'], 16)
                if r.random() < 0.8 and new_words:
                    for w in r.sample(new_words, min(len(new_words), r.randint(1, 3))):
                        if '%08x' % w not in car['words']:
                            car['words'].insert(r.randint(0, len(car['words'])), '%08x' % w)
                        for i, s in rows_of.get(w, ()):
                            slot = '%08x' % slot_of(mh, r.choice((s, s, r.choice(suffixes))))
                            if g.MODELS[mh]['name'] and slot not in {x[1] for x in car['rows']}:
                                car['rows'].append(['%08x' % r.choice((i, i, I1, I2)), slot, True, 1])
                if r.random() < 0.3:
                    car['preset'] = '%08x' % P1
                code = c.write(car)
                newer.append(code)
                c.read(code)
                newer.append(sgv2_text(*REF._bits2(REF.check_car(car), r.randint(1, sc2.SETS), True)))   # also with a longer set
                c.read(newer[-1], 'any set ')
                if 'spec' not in car:
                    c.read(REF.encode_v1(car), 'SGV1 ')
                c.read(sgv2_text(*damage_bits(r, *REF._bits2(REF.check_car(car), sc2.SETS, True))), 'damaged ')
            if steps[0][0]:                               # a model in the codes' table that the garage doesn't know
                w = sc2.Writer()
                w.gamma(1)
                sc2.put_ref(w, 'models', 2, M1)
                w.put(0, 40)
                newer.append(sgv2_text(*w.bits()))
                c.read(newer[-1])
            use(saved[0], saved[1])
            c.add('shrink', 'ok')
            for code in newer:                            # and by a version without those sets: share_version
                c.read(code, 'without it ')
    finally:
        use(saved[0], saved[1])
    return c.run()


# ---------------------------------------------------------------- files
class Raw(str):
    """A value written into the JSON as it stands."""


class Pairs(list):
    """An object as a list of pairs, so a key can be repeated."""


def dump(r, v, tidy):
    """JSON text in one of the ways people's tools write it."""
    gap = lambda: '' if tidy else ''.join(r.choice(' \t\n\r') for _ in range(r.choice((0, 0, 0, 1, 2))))
    if isinstance(v, Raw):
        return str(v)
    if isinstance(v, str):
        return json.dumps(v, ensure_ascii=tidy or r.random() < 0.5)
    if isinstance(v, dict):
        v = Pairs(v.items())
    if isinstance(v, Pairs):
        return '{%s}' % ','.join(gap() + dump(r, k, tidy) + gap() + ':' + gap() + dump(r, x, tidy) + gap() for k, x in v)
    if isinstance(v, (list, tuple)):
        return '[%s]' % ','.join(gap() + dump(r, x, tidy) + gap() for x in v)
    return json.dumps(v)


NOTES = ('Chavos XS', "'20 Marshall", 'caf\u00e9 \U0001f600', '', 'x' * 100, 'x' * 101, '\u20ac' * 100, '\U0001f600' * 100, '\U0001f600' * 101, 'a<b', 'a>b',
         'tab\t', 'nul\x00', '\x7f', '\x80\x9f', '\u2028', '"quoted"', 'back\\slash', '\ufeff', '\ud800', '\udc00\ud800', '\ud83d\ude00', '\b\f\n\r')
VALUES = tuple(Raw(x) for x in (
    'null', 'true', 'false', '0', '-0', '1', '-1', '1.0', '1e0', '0.1E+1', '2', '65535', '65536', '01', '1.', '1e999', 'NaN', 'Infinity', '-Infinity', '""',
    '"x"', '"police"', '"Police"', '"base"', '[]', '{}', '[1]', '[[]]', '{"a":1}', '[1,]', '"00000000"', '"ffffffff"', '"16186345"', '"0x161863"', '"1618634"',
    '"161863455"', '"-1234567"', '" 1234567"', '"18da80ad"', '"18DA80AD"', '"\\u0031\\u0036186345"', '["18da80ad","f476ce8c"]', '["00000000","00000000"]',
    '["18da80ad"]', '["18da80ad","f476ce8c","00000000"]', '["18da80ad",0]', '"BOB  RU\\u0000"', '"BOB  RU "', '"BOB  RU\\u0001"', '"bob  ru "', '"GT3  RSS"',
    '"GT3 RSS"', '"\\ud800"', '"\\ud83d\\ude00"', '9' * 4301, '1' + '0' * 30, '1.' + '0' * 3000, '999999999', '4294967297', '"\uff11\uff12345678"',
    '[["5eed5eed","0badc0de",false,1]]', '[["5eed5eed","0badc0de",0,1]]', '[["5eed5eed","0badc0de",false,1.0]]', '[["5eed5eed","0badc0de",false,true]]',
    '[["5eed5eed","0badc0de",false]]', '[["5eed5eed","0badc0de",false,1,1]]', '[["5eed5eed","0badc0de",true,65535],["5eed5eed","0BADC0DE",true,1]]',
    '[["5eed5eed","0badc0de",true,0]]', '[["5eed5eed","0badc0de",true,-0]]', '[["5eed5eed","1142580e",true,1]]', '[[["5eed5eed"],"0badc0de",true,1]]',
    '["12345678","12345678"]', '["12345678","1234567g"]', '["ABCDEF12","abcdef12"]', '["12345678",{"a":[1,2]}]', '//x', ''))
FIELDS = ('model', 'preset', 'name', 'plate', 'words', 'rows', 'spec', 'label', 'note')


def file_car(r):
    car = random_car(r)
    car['words'], car['rows'] = car['words'][:r.choice((1, 3, 200))], car['rows'][:r.choice((0, 2, 100))]
    if r.random() < 0.1:
        car['model'] = '%08x' % raw(r)                    # a file may hold a model no one knows
        car.pop('spec', None)
    for k in ('label', 'note'):
        if r.random() < 0.5:
            car[k] = r.choice(NOTES if r.random() < 0.2 else NOTES[:4])
    return car


def damage(r, pairs):
    """One change to an object's members."""
    k = r.randrange(7)
    i = r.randrange(len(pairs)) if pairs else 0
    if not pairs or k == 0:
        pairs.insert(i, (r.choice(FIELDS + ('extra', '__proto__', 'Model', 'version', 'format', 'vehicles')), r.choice(VALUES)))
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
    head = {'format': 'save-garage-vehicles', 'version': 1}
    for _ in range(n(9000)):
        cars = [Pairs(file_car(r).items()) for _ in range(r.choice((1, 1, 1, 1, 2, 3)))]
        for _ in range(r.choice((0, 1, 1, 2))):
            car = r.choice(cars)
            if r.random() < 0.6:
                damage(r, car)
                continue
            for j, (k, v) in enumerate(car):
                if k not in ('words', 'rows', 'name') or not isinstance(v, list) or not v or r.random() < 0.4:
                    continue
                v = [list(x) if isinstance(x, list) else x for x in v]
                a = r.randrange(len(v))
                if k == 'rows' and isinstance(v[a], list) and v[a] and r.random() < 0.7:
                    b = r.randrange(len(v[a]))
                    v[a][b] = r.choice(VALUES)
                else:
                    v[a] = r.choice((v[a - 1], r.choice(VALUES), v[a].upper() if isinstance(v[a], str) else v[a]))
                car[j] = (k, v)
        top = Pairs(list(head.items()) + [('vehicles', cars)])
        if r.random() < 0.2:
            damage(r, top)
        text = dump(r, top, r.random() < 0.5)
        if r.random() < 0.05:
            text = '\ufeff' * r.randint(1, 3) + text
        b = bytearray(text.encode('utf-8', 'replace' if r.random() < 0.5 else 'surrogatepass'))
        if r.random() < 0.3:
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
        c.file(bytes(b))

    one = a_car(0x16186345, (0x1135de7f, 0x240dea09), [(0x5eed5eed, 0x0badc0de, False, 1)], name=(0x18da80ad, 0xf476ce8c), plate='GT3  RSS')
    good = json.dumps({**head, 'vehicles': [one]})
    for v in VALUES:                                      # every odd value in every place
        for top in ('format', 'version', 'vehicles', 'extra'):
            c.file(json.dumps({**head, 'vehicles': [one], top: '@'}).replace('"@"', v).encode('utf-8'))
        for f in FIELDS:
            c.file(json.dumps({**head, 'vehicles': [{**one, f: '@'}]}).replace('"@"', v).encode('utf-8'))
        c.file(json.dumps({**head, 'vehicles': [one, '@']}).replace('"@"', v).encode('utf-8'))
        c.file(v.encode('utf-8'))
    for note in NOTES:
        for ascii_ in (True, False):
            c.file(json.dumps({**head, 'vehicles': [{**one, 'label': note, 'note': note}]}, ensure_ascii=ascii_).encode('utf-8', 'replace'))
    hashes = lambda count: ['%08x' % x for x in range(1, count + 1)]
    limit = REF.MAX_FILE
    for b in (b'', b' ', b'\xef\xbb', b'\xef\xbb\xbf', b'\xef\xbb\xbf' * 3 + good.encode(), good.encode('utf-16'), b' ' * (limit - len(good)) + good.encode(),
              b' ' * (limit - len(good) + 1) + good.encode(), b' ' * (limit + 1), b'[' * limit, b'{"a":' * 200000, b'"' + b'\\' * (limit - 1),
              b'[' + b'1,' * 520000 + b'1]', b'9' * limit, json.dumps({**head, 'vehicles': [one] * 40}).encode(),
              json.dumps({**head, 'vehicles': [one] * 41}).encode(), json.dumps({**head, 'vehicles': [5] * 41}).encode(),
              json.dumps({**head, 'version': 2, 'x': 1}).encode(), json.dumps({**head, 'vehicles': [{**one, 'words': hashes(1024)}]}).encode(),
              json.dumps({**head, 'vehicles': [{**one, 'words': hashes(1025)}]}).encode(),
              json.dumps({**head, 'vehicles': [{**one, 'words': hashes(1024) * 80}]}).encode(),
              json.dumps({**head, 'vehicles': [{**one, 'rows': [[x, x, True, 1] for x in hashes(256)]}]}).encode(),
              json.dumps({**head, 'vehicles': [{**one, 'rows': [[x, x, True, 1] for x in hashes(257)]}]}).encode()):
        c.file(b)
    for depth in (3, 2996, 2997, 5000):                   # nested values: refused past Python's own limit
        for nest in ('[' * depth + ']' * depth, '{"a":' * depth + '1' + '}' * depth):
            c.file(('{"format":"save-garage-vehicles","version":%s,"vehicles":[]}' % nest).encode())
            c.file((good[:-1] + ',"vehicles":%s,"vehicles":[%s]}' % (nest, json.dumps(one))).encode())
    return c.run()


def test_save(r):
    """Files written by both, and what each wrote read by both."""
    c = Checks('save')
    whole_note = lambda car: {k: whole(v) if k in ('label', 'note') else v for k, v in car.items()}   # C++ text has no half pairs
    for car in corpus()[0]:
        c.save([dict(car, label=g.model_label(int(car['model'], 16)), note='Bundled')])
    for _ in range(n(1500)):
        cars = [whole_note(file_car(r)) for _ in range(r.choice((1, 1, 1, 2, r.randint(1, 12))))]
        if r.random() < 0.1:
            cars[r.randrange(len(cars))] = whole_note(odd_car(r, cars[0]))
        c.save(cars)
    big = a_car(MODELS[1], r.sample(WORDS, 1024), [(x, y, True, 65535) for x, y in zip(r.sample(ITEMS, 256), r.sample(range(1, M32), 256))])
    for count in (1, 20, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 40, 41):
        c.save([big] * count)
    small = a_car(MODELS[1], [5])
    c.save([small] * 40)
    c.save([small] * 41)
    c.save([small] * 41 + [dict(small, plate='x')])
    c.save([dict(small, note='<')] * 41)
    c.save([dict(small, note='\n' * 1100000)])
    c.save([dict(small, note='\n' * 520000)])             # under the limit as \n, over it as \u000a
    c.save([])
    return c.run()


def test_summary(r):
    """The import preview: names as SaveGarage's own page gets them."""
    c = Checks('summary')
    paint_slots = {s for s, _ in gm.SLOTS if s == 'livery' or s.startswith('respray_')}
    slot_words = collections.defaultdict(set)
    for mods in gm.MODS.values():
        for s in paint_slots & set(mods):
            for w in gm.words(mods[s][0]) + gm.words(mods[s][1]):
                slot_words[w].add(s)
    for w, s in gm.LOOSE_SLOT.items():
        if s in paint_slots:
            slot_words[w].add(s)
    named = [w for w in slot_words if w in gm.NAME]
    types = sorted(gp.PART_ITEM)

    def want(car):
        mh, words = int(car['model'], 16), [int(w, 16) for w in car['words']]
        s = REF.summary(car) if mh in g.MODELS else {'plate': None if car['plate'] in REF.PLACEHOLDERS else car['plate'].rstrip(' '),
                                                    'appName': REF.vn.text(int(car['name'][0], 16), int(car['name'][1], 16)), 'words': len(words), 'rows': len(car['rows'])}
        paint = []
        st = g._finish_state({'why': None, 'model': MODELS[-1] if not g.MODELS.get(mh, {}).get('name') else mh, 'words': words}, {'kids': {}}, {'guid': 0})
        f = gp.FINISHES[st['item']] if st['item'] is not None else None
        if f and (f['name'] or f['shift']):
            paint.append(('Paint', f['name'] or 'Colour shift'))
        for w in words:
            if w in gm.NAME and w in slot_words:
                (slot,) = slot_words[w]
                paint.append((gm.LABELS[slot], gm.NAME[w]))
        return 'ok %s %d %d %s %s %d %d %s' % (hx(g.model_label(mh)), mh in g.MODELS, 'spec' in car, hx(s['plate'] or ''), hx(s['appName'] or ''),
                                              s['words'], s['rows'], ''.join('%s=%s,' % (hx(a), hx(b)) for a, b in paint) or '-')
    assert g.MODELS[MODELS[-1]]['name']
    cars = corpus()[0] + [REF.decode(x) for x in posted()]
    for _ in range(n(4000)):
        car = random_car(r)
        words = [int(w, 16) for w in car['words'][:60]] + r.sample(named, r.randint(0, 5))
        k = r.random()
        if k < 0.6:
            words = [w for w in words if w not in gp.PART_ITEM] + list(gp.FINISHES[r.choice(sorted(gp.FINISHES))]['parts'][:r.choice((2, 3, 3, 3, 3))])
        if k < 0.2:
            words.append(r.choice(types))
        r.shuffle(words)
        car['words'] = ['%08x' % w for w in dict.fromkeys(words)]
        if r.random() < 0.1:
            car['model'] = '%08x' % raw(r)
            car.pop('spec', None)
        cars.append(car)
    for x in MODELS:
        cars.append(a_car(x, [5]))
    for x in NAMES:
        cars.append(a_car(MODELS[0], [5], name=(x, 0)))
        cars.append(a_car(MODELS[0], [5], name=(NAMES[0], x)))
    for k in range(0, len(named), 200):
        cars.append(a_car(MODELS[0], named[k:k + 200]))
    for car in cars:
        c.add('sum ' + line(car), want(car), 'paint ' if want(car)[-1] == ',' else 'no paint ')
    return c.run()


# ---------------------------------------------------------------- SaveGarage's own tests, on the C++ code
class Live:
    """The tool kept open for one question at a time, in place of vehicleshare's functions."""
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
    def car(text):
        model, spec, preset, n1, n2, plate, words, rows, *notes = text.split(' ')
        car = {'model': model, 'preset': preset, 'name': [n1, n2], 'plate': unhx(plate).decode(), 'words': [w for w in words.split(',') if len(w) == 8],
               'rows': [[x[:8], x[9:17], x[18] == '1', int(x[20:])] for x in rows.split(',') if len(x) > 8]}
        if spec == 'police':
            car['spec'] = spec
        for k, v in zip(('label', 'note'), notes):
            if v != '-':
                car[k] = unhx(v).decode('utf-8')
        return car

    def decode(self, text):
        if not isinstance(text, str):
            raise fl.FeatureError('share_empty')
        return self.car(self.ask('read ' + hx(text), ref_read(text)))

    def encode(self, car, use_base=True):
        if not use_base:                                  # for measuring only; C++ has no such switch
            return REF.encode(car, use_base=False)
        try:
            REF.check_car(car)
        except fl.FeatureError:
            return REF.encode(car)                        # may have a shape the tool's form can't hold
        return self.ask('write ' + line(car), ref_write(car))

    def parse_file(self, text):
        b = text.encode('utf-8') if isinstance(text, str) else text
        return [self.car(x) for x in self.ask('file ' + hx(b), ref_file(b)).split(' | ')]

    def build_file(self, cars):
        want = answer(lambda: hx(REF.build_file(cars)))
        return unhx(self.ask('save ' + ' | '.join(file_line(c) for c in cars), want)).decode('utf-8')


def test_theirs(r):
    import test_presetcode_160 as p
    import test_sharecode2 as d
    import test_sharecodemodel_164 as m
    import test_sharelivery_158 as s
    import test_truckcode_160 as t
    import test_vehicle_share as a
    load = unittest.defaultTestLoader.loadTestsFromTestCase
    suite = unittest.TestSuite([d.Corpus('test_cars')])
    for case in (a.Tables, a.Code, a.File, a.ExportImport):
        suite.addTests(load(case))
    for module in (p, m, s, t):                           # those of their tests that read or write a car code
        for case in vars(module).values():
            if isinstance(case, type) and issubclass(case, unittest.TestCase):
                for test in load(case):
                    code = getattr(case, test._testMethodName).__code__
                    if set(code.co_names) & {'decode', 'encode', 'export', 'share', 'preview', 'SGV2'}:
                        suite.addTest(test)
    live = Live()
    names = ('decode', 'encode', 'parse_file', 'build_file')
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
    for test, why in result.failures + result.errors:
        print('    %s\n%s' % (test, why[-1500:]))
    return bad + live.different


def main():
    tests = {k[5:]: v for k, v in globals().items() if k.startswith('test_') and callable(v)}
    start, wrong = time.time(), 0
    if ARGS.only:
        for name in ARGS.only.split(','):
            wrong += tests[name](random.Random('%s %d' % (name, ARGS.seed)))
        print('%s: %s in %.0f s' % (ARGS.only, 'zero differences' if not wrong else '%d differences' % wrong, time.time() - start), flush=True)
        return 1 if wrong else 0
    running = [subprocess.Popen([sys.executable, '-I', '-B', __file__, str(ARGS.tool), '--only', name, '--seed', str(ARGS.seed), '--scale', str(ARGS.scale),
                                 '--ref', str(ARGS.ref)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT) for name in tests]
    for p in running:
        print(p.communicate()[0].decode('utf-8', 'replace').replace('\r\n', '\n'), end='', flush=True)
        wrong += p.returncode != 0
    print('%s in %.0f s' % ('ZERO DIFFERENCES' if not wrong else 'DIFFERENCES in %d of %d checks' % (wrong, len(tests)), time.time() - start))
    return 1 if wrong else 0


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8', errors='replace')
    sys.exit(main())
