"""Compares codes/body.cpp with SaveGarage: the page's own body code functions (ui/app.js, run in Node) and the engine's
own look record functions (engine/charlooks.py).

    python -I -B codes/test/body_diff.py <ace-codes-body.exe> [--only name,...] [--seed n] [--scale x]
                                         [--ref <save-garage folder>] [--saves <folder with *.jsav>]

Exit code 1 when anything differs, and when Node is missing: SaveGarage's code reader exists only in its page. Saves are
only read, and only counts are printed about them. ref/ is only read.
"""
import argparse
import collections
import io
import json
import random
import re
import shutil
import subprocess
import sys
import time
import unittest
from pathlib import Path

sys.dont_write_bytecode = True                            # never a __pycache__ in ref/
HERE = Path(__file__).resolve().parent
ACE = HERE.parents[1]
ap = argparse.ArgumentParser()
ap.add_argument('tool', type=Path)
ap.add_argument('--only', default='')
ap.add_argument('--seed', type=int, default=1)
ap.add_argument('--scale', type=float, default=1.0)
ap.add_argument('--ref', type=Path, default=ACE / 'ref' / 'save-garage')
ap.add_argument('--saves', type=Path, default=ACE / 'work' / 'save-format')
ARGS = ap.parse_args()
sys.path[:0] = [str(ARGS.ref / 'engine'), str(ARGS.ref / 'tests')]

import charlooks as L  # noqa: E402
import featurelib as fl  # noqa: E402
import items  # noqa: E402
import sharecode2_data  # noqa: E402

BASE, SLIDERS = L.BASE, L.SLIDERS
ORDER = [s['id'] for s in SLIDERS]
STEPS = {s['id']: [k for _, k in s['opts']] for s in SLIDERS}
UNLISTED = [k for k, layer in L.SHAPE_LAYER.items() if layer in L.SLIDER_LAYERS and k not in L.SLIDER_KITS]
OTHER_SHAPE = [k for k, layer in L.SHAPE_LAYER.items() if layer not in L.SLIDER_LAYERS]
body_shape, reset_shape, shape_now = L.body_shape, L.reset_shape, L.shape_now     # test_theirs replaces them in L


def many(n):
    return max(1, int(n * ARGS.scale))


# ---------------------------------------------------------------- the two sides
def pairs(items_, between):
    return ''.join('%s%s%s,' % (a, between, b) for a, b in items_) or '-'


def show_body(shape):
    """A body in the tool's form: the sliders in SaveGarage's order."""
    return pairs([(i, shape[i]) for i in ORDER if shape.get(i)], '=')


def show_pick(pick):
    return pairs([(layer, k or '00000000') for layer, k in pick.items()], '=')


def show_kits(kits):
    return pairs(kits, ':')


def unpairs(text):
    return [] if text == '-' else [(p[:8], p[9:]) for p in text.split(',') if p]


def hx(text):
    return (text if isinstance(text, bytes) else text.encode('utf-8')).hex() or '-'


def tool(requests):
    p = subprocess.run([str(ARGS.tool)], input='\n'.join(requests) + '\n', capture_output=True, text=True, encoding='utf-8')
    out = p.stdout.split('\n')[:-1]
    if p.returncode or len(out) != len(requests):
        raise SystemExit('the tool stopped after %d of %d answers (exit %d): %s' % (len(out), len(requests), p.returncode, p.stderr[-2000:]))
    return out


PAGE_JS = r"""
const fs = require('node:fs'), vm = require('node:vm');
const js = fs.readFileSync(process.argv[1], 'utf8'), R = {sliders: JSON.parse(fs.readFileSync(process.argv[2], 'utf8')).sliders};
const grab = (a, b) => { const i = js.indexOf(a); return js.slice(i, js.indexOf(b, i)); };
const c = {JSON, Object, Array, Map, String, Number, Math};
vm.runInNewContext(grab('  const clHex = ', '\n') + '\n' + grab('  function clShapeCode(', '  // full (1.62.0') + '\nthis.A = {clShapeCode, clShapeRead};', c);
const q = JSON.parse(fs.readFileSync(0, 'utf8'));
process.stdout.write(JSON.stringify({write: q.write.map(s => c.A.clShapeCode(R, s)), read: q.read.map(s => c.A.clShapeRead(R, s))}));
"""


def page(write=(), read=(), ref=None):
    """SaveGarage's own page functions on many bodies and texts."""
    ref = ref or ARGS.ref
    p = subprocess.run(['node', '-e', PAGE_JS, str(ref / 'ui' / 'app.js'), str(ref / 'engine' / 'bodysliders.json')],
                       input=json.dumps({'write': list(write), 'read': list(read)}), capture_output=True, text=True, encoding='utf-8')
    if p.returncode:
        raise SystemExit('Node could not run the page functions: ' + p.stderr[-2000:])
    r = json.loads(p.stdout)
    return r['write'], r['read']


def report(name, checked, wrong, note=''):
    """wrong: a list of (request, want, got)"""
    print('%-9s %7d checks, %d differences%s' % (name, checked, len(wrong), '; ' + note if note else ''), flush=True)
    for request, want, got in wrong[:3]:
        print('   %s\n     want %s\n     got  %s' % (request[:300], str(want)[:300], str(got)[:300]))
    return len(wrong)


def compare(name, requests, wants, note=''):
    got = tool(requests)
    return report(name, len(requests), [x for x in zip(requests, wants, got) if x[1] != x[2]], note)


# ---------------------------------------------------------------- made-up bodies and records
def some_body(r, least=1):
    return {i: r.choice(STEPS[i]) for i in r.sample(ORDER, r.randint(least, len(ORDER)))}


def code_of(shape):
    return 'SGBODY1-' + '.'.join(shape[i] for i in ORDER if shape.get(i))


UNIVERSE = sorted({'%08x' % h for h in items.ITEMS} | {'%08x' % h for h in L._HAIR | L._FACE | L._BEARD}
                  | {'%08x' % h for h in L.BB.LOOK_HAIR | set(sharecode2_data.TABLES['garments'])}
                  | set(L.ROLES) | set(L._PRESET_KITS) | set(L.SHAPE_LAYER) | set(L.C.OWN['lucia']) | set(L.C.OWN['jason']))
UNIVERSE = [k for k in UNIVERSE if k != '00000000']
GROOM = {w: [k for k in UNIVERSE if L._bkind(w, k) in L.GROOM_FIRST] for w in L.WHO}
BODY = {w: [k for k in UNIVERSE if L.group_of(w, k) == 'body' and k not in L.SHAPE_LAYER] for w in L.WHO}


def some_record(r, who):
    pools = [(list(L.SLIDER_KITS), 6), (UNLISTED, 1), (OTHER_SHAPE, 1), (GROOM[who], 2), (BODY[who], 3), (UNIVERSE, 4)]
    pools = [p for p in pools if r.random() < 0.7] or pools
    kits = [r.choice(r.choices([p for p, _ in pools], [n for _, n in pools])[0]) for _ in range(r.choice((0, 1, 2, 5, 12, 30, 60)))]
    if r.random() < 0.1:
        kits += ['%08x' % r.randint(1, 0xffffffff) for _ in range(3)]
        r.shuffle(kits)
    return [(k, BASE if r.random() < 0.9 else '%08x' % r.getrandbits(32)) for k in kits]


def some_pick(r):
    if r.random() < 0.03:
        return {}
    return {i: '' if r.random() < 0.3 else r.choice(STEPS[i]) for i in r.sample(ORDER, r.choice((1, 1, 2, 5, 20, 35)))}


def shape_request(who, kits, pick):
    """A pick put into a record, and what SaveGarage makes of it. Unplaced: it left out a step it was asked for."""
    new = body_shape(who, kits, pick)
    have = {k for k, _ in new}
    placed = all(k in have for k in pick.values() if k)
    return 'shape %s %s %s' % (who, show_kits(kits), show_pick(pick)), 'ok %s %s' % (show_kits(new), 'placed' if placed else 'unplaced'), new


def read_request(kits):
    """What sliders a record holds."""
    layers = [L.SLIDER_KITS[k] for k, _ in kits if k in L.SLIDER_KITS]
    want = 'ok %s %d %d' % (show_body(shape_now(None, [(0, None, kits)])), sum(k in UNLISTED_SET for k, _ in kits), len(layers) - len(set(layers)))
    return 'read ' + show_kits(kits), want


UNLISTED_SET = set(UNLISTED)


# ---------------------------------------------------------------- tests
def test_table(r):
    want = 'ok ' + ''.join('%s=%s=%s|' % (s['id'], s['name'], ''.join('%s:%d,' % (k, round(a * 10)) for a, k in s['opts'])) for s in SLIDERS)
    return compare('table', ['sliders'], [want], '%d sliders, %d steps' % (len(SLIDERS), len(L.SLIDER_KITS)))


def test_codes(r):
    """Every single step and many random bodies, written and read by both sides, upstream and fork."""
    bodies = [{layer: k} for k, layer in L.SLIDER_KITS.items()] + [some_body(r) for _ in range(many(5000))] + \
        [some_body(r, len(ORDER)) for _ in range(many(200))]
    mine = tool(['write ' + show_body(b) for b in bodies])
    wrong = 0
    for ref in dict.fromkeys((ARGS.ref, ARGS.ref.parent / 'save-garage-fork')):
        if not (ref / 'ui' / 'app.js').exists():
            print('codes     %s is not there, not compared' % ref.name)
            continue
        theirs, back = page(bodies, [m[3:] for m in mine], ref)
        wrong += report('codes', len(bodies), [('write', 'ok ' + t, m) for t, m in zip(theirs, mine) if 'ok ' + t != m], 'written, ' + ref.name)
        wrong += report('codes', len(bodies), [(m, b, x) for m, b, x in zip(mine, bodies, back) if b != x], 'SaveGarage reads ours, ' + ref.name)
        wrong += compare('codes', ['strict ' + hx(t) for t in theirs], ['ok ' + show_body(b) for b in bodies], 'we read theirs, ' + ref.name)
    return wrong + compare('codes', ['write -'], ['share_empty'], 'a neutral body has no code')


SPACES = list(' \t\n\r\v\f\u00a0\u1680\u2000\u2003\u200a\u2028\u2029\u202f\u205f\u3000\ufeff')
ODD = SPACES + list('.oOxgG0fF-\u2013*`_,;\u200b\u00ad\u00e9\u017f\u212a\uff11\U0001f600\u2026\x00\x01\x02\x03\x1c\x85')


def damaged(r, text):
    chars = list(text)
    for _ in range(r.choice((1, 1, 1, 2, 4))):
        at, how = r.randrange(len(chars) + 1), r.randrange(7)
        if how == 0:
            chars[at:at] = [r.choice(ODD)]
        elif how == 1:
            chars[at:at] = r.choices(SPACES, k=r.randint(1, 5))
        elif how == 2:
            del chars[at:at + 1]
        elif how == 3:
            chars[at:at + 1] = [r.choice('0123456789abcdefABCDEF')]
        elif how == 4:
            del chars[max(8, at):]
        elif how == 5:
            chars = list(''.join(chars).upper() if r.random() < 0.5 else ''.join(chars).swapcase())
        else:
            chars = list(''.join(chars).replace('0', r.choice('oO')))
        if not chars:
            break
    return ''.join(chars)


def test_strict(r):
    """The strict reader takes and refuses what SaveGarage's page does. The forgiving one takes at least that."""
    texts = ['', ' ', 'SGBODY1', 'SGBODY1-', 'SGBODY2-452ea98b', 'SGBODY1-452ea98b.', 'SGBODY1-.452ea98b', 'SGBODY1-452ea98b..e136982c',
             'S G B O D Y 1 - 4 5 2 e a 9 8 b', 'sgbody1-452EA98B', 'SGBODY1-__proto__', 'SGBODY1-c3f0ff7d', 'x' * 5000, 'hello', 'SG2-L-VD32B-G0G02-0GJF7-4']
    texts += ['SGBODY1-' + k for k in UNLISTED + OTHER_SHAPE[:20]]
    full = code_of({i: STEPS[i][0] for i in ORDER})
    for length in (583, 584, 585, 711, 712, 713, 2000):                      # the length limits, with spaces and without
        texts += [full + ' ' * (length - len(full)), full + '\u3000' * (length - len(full)), full + '.' + 'a' * (length - len(full) - 1),
                  full + '\U0001f600' * ((length - len(full)) // 2)]
    for _ in range(many(25000)):
        texts.append(damaged(r, code_of(some_body(r) if r.random() < 0.3 else {i: r.choice(STEPS[i]) for i in r.sample(ORDER, r.randint(1, 4))})))
        if r.random() < 0.1:                                                  # whole kits that don't belong together
            texts.append('SGBODY1-' + '.'.join(r.choices(list(L.SLIDER_KITS) + UNLISTED, k=r.choice((2, 3, 5, 34, 36, 60)))))
    _, theirs = page(read=texts)
    got, paste = tool(['strict ' + hx(t) for t in texts]), tool(['paste ' + hx(t) for t in texts])
    kinds = collections.Counter(g.split(' ')[0] for g in got)
    wrong = [(repr(t), w, g) for t, w, g in zip(texts, theirs, got) if (g != 'ok ' + show_body(w) if w is not None else g.startswith('ok'))]
    wrong += [('paste ' + repr(t), g, p) for t, g, p in zip(texts, got, paste) if g.startswith('ok') and g != p]
    return report('strict', 2 * len(texts), wrong, ', '.join('%s %d' % x for x in kinds.most_common()))


def test_paste(r):
    """Codes in chat messages. SaveGarage refuses these, so what is checked is that the right body is read or none."""
    a, b, c = '452ea98b', 'e136982c', 'a5ae809c'                              # three sliders
    two, both = 'SGBODY1-%s.%s' % (a, b), 'ok ' + show_body({L.SLIDER_KITS[k]: k for k in (a, b)})
    one = 'ok ' + show_body({L.SLIDER_KITS[a]: a})
    table = [('my body:\n**%s**\nenjoy' % two, both), ('`%s`' % two, both), ('_%s_, (%s)' % (two, 'nice'), both), ('"%s"' % two, both),
             ('SGBODY1 below ' + two, both), ('SGBODY1-<kit> looks like ' + two, both), (two.replace('Y1-', 'Y1\u2013'), both),
             (two.replace('ea9', 'e\u200ba9') + ' add me', both), (two.replace('.', '\n.') + ' bad cafe', both),
             ('SGBODY1-452ea98b.e13\n6982c dead beef', both), ('SGBODY1-452ea98b deadbeef', one), ('SGBODY2-%s' % a, 'share_version'),
             ('x SGBODY12-%s' % a, 'share_version'), ('mySGBODY1-%s' % a, 'share_not_code'), ('SGBODY-%s' % a, 'share_not_code'),
             ('see SGBODY1-%s.e13' % a, 'share_checksum'), ('see SGBODY1-%s.' % a, 'share_checksum'), ('see SGBODY1-%s .e136' % a, 'share_checksum'), ('see SGBODY1-%s .' % a, 'share_checksum'),
             ('see SGBODY1-%s\u2026' % a, 'share_checksum'), ('see SGBODY1-%s.12345678' % a, 'share_checksum'), ('see SGBODY1-', 'share_checksum'),
             ('SGBODY1-%s,.e136' % a, 'share_checksum'), ('SGBODY1-%s, %s' % (a, b), 'share_bad_code'), ('SGBODY1-%s %s' % (a, b), 'share_bad_code'), ('see SGBODY1-%s.%s' % (a, a), 'share_bad_code'),
             ('%s or SGBODY1-%s' % (two, c), 'share_bad_code'), ('SGBODY1-%s.e13 or SGBODY1-%s' % (a, c), 'share_checksum'), ('\u200b \n', 'share_empty'), ('x' * 6001, 'share_too_long'), ('x' * 6000, 'share_not_code'),
             (b'\xff\xfe ' + two.encode() + b' \xe2\x82', both), ('SGBODY1-' * 750, 'share_checksum'), ('SGBODY' * 1000, 'share_not_code'),
             # a wrong digit in a kit whose dot was lost: refused, never read as the body without that kit
             ('SGBODY1-%s\ne136982d' % a, 'share_checksum'), ('SGBODY1-%s,e136982d' % a, 'share_checksum'), ('SGBODY1-%s **e13698c**' % a, 'share_checksum'),
             ('SGBODY1-%s e136982cc add me' % a, 'share_checksum'), ('SGBODY1-%s, 2 butt sliders, call 555 1234' % a, one),
             # overlong UTF-8 is damage: E0 81 93 is not an S, F0 80 81 93 neither, E0 80 B4 not a 4
             (b'\xe0\x81\x93GBODY1-452ea98b', 'share_not_code'), (b'\xf0\x80\x81\x93GBODY1-452ea98b', 'share_not_code'), (b'SGBODY1-\xe0\x80\xb452ea98b', 'share_checksum')]
    wrong = compare('paste', ['paste ' + hx(t) for t, _ in table], [w for _, w in table], 'by hand')

    before, after = ['', 'my body ', 'try this:\n', '**', '`', '> ', 'SGBODY1 code: ', '\u00e9'], ['', ' enjoy', '**', '`', '\nadd me', ' (bad)', ', nice', '!']
    requests, wants = [], []
    for _ in range(many(10000)):
        shape = some_body(r)
        text = code_of(shape)
        for _ in range(r.choice((0, 0, 1, 3))):
            at = r.randrange(8, len(text))
            text = text[:at] + r.choice(('\n', ' ', '\r\n', '\u200b')) + text[at:]
        requests.append('paste ' + hx(r.choice(before) + text + r.choice(after)))
        wants.append('ok ' + show_body(shape))
    wrong += compare('paste', requests, wants, 'whole codes in messages')

    # a lost dot together with a wrong digit in the kit behind it: always an error
    requests = []
    for _ in range(many(16000)):
        text = code_of({i: r.choice(STEPS[i]) for i in r.sample(ORDER, r.randint(2, 6))})
        dot = r.choice([i for i, x in enumerate(text) if x == '.'])
        at = dot + r.randint(1, 8)
        digit = r.choice([x for x in '0123456789abcdef' if x != text[at]])
        text = text[:at] + digit + text[at + 1:]
        requests.append('paste ' + hx(r.choice(before) + text[:dot] + r.choice(('\n', ' ', ',', ', ', '** **', ' - ')) + text[dot + 1:]))
    got = tool(requests)
    read = [(q, 'an error', g) for q, g in zip(requests, got) if g.startswith('ok')]
    wrong += report('paste', len(requests), read, 'codes with a lost dot and a wrong digit')

    # damaged codes: an error, or the body itself (the damage was harmless), or the body less whole kits at its end
    # (nobody can tell), never another body
    cases, less, bad = [], 0, []
    for _ in range(many(30000)):
        shape = some_body(r)
        text = code_of(shape)
        cases.append((shape, r.choice(before) + text[:8] + damaged(r, text[8:]) + r.choice(after)))
    for (shape, text), got in zip(cases, tool(['paste ' + hx(t) for _, t in cases])):
        if not got.startswith('ok '):
            continue
        body = dict(unpairs(got[3:]))
        kits = [shape[i] for i in ORDER if shape.get(i)]
        if body != shape:
            less += 1
            if [body[i] for i in ORDER if body.get(i)] != kits[:len(body)]:
                bad.append((repr(text), kits, got))
    return wrong + report('paste', len(cases), bad, 'damaged codes in messages, %d read as the body less its last sliders' % less)


def test_record(r):
    requests, wants = [], []

    def put(who, kits, pick):
        request, want, new = shape_request(who, kits, pick)
        requests.append(request)
        wants.append(want)
        return new
    for _ in range(many(20000)):
        who = r.choice(L.WHO)
        kits = some_record(r, who)
        for x in read_request(kits):
            (requests if len(requests) == len(wants) else wants).append(x)
        pick = some_pick(r)
        new = put(who, kits, pick)
        put(who, new, pick)                                                   # the same again
        put(who, new, {i: '' for i in pick})                                  # and out again
        reset = show_kits(reset_shape(who, kits))
        requests.append('exact %s %s -' % (who, show_kits(kits)))             # a neutral body is SaveGarage's reset
        wants.append('ok %s placed' % reset)
        body = some_body(r)
        request, want, _ = shape_request(who, kits, {i: body.get(i, '') for i in ORDER})
        requests.append('exact %s %s %s' % (who, show_kits(kits), show_body(body)))
        wants.append(want)
    return compare('record', requests, wants, '%d not placed' % sum(w.endswith('unplaced') for w in wants))


def test_kits(r):
    """What each known kit is to the rule: alone in a record, before a shape kit, and after one."""
    pick, shape = {ORDER[3]: STEPS[ORDER[3]][0]}, OTHER_SHAPE[0]
    checks = [shape_request(who, [(k, BASE) for k in kits], pick)[:2]
              for who in L.WHO for x in UNIVERSE + ['%08x' % r.randint(1, 0xffffffff) for _ in range(many(5000))]
              for kits in ([x], [x, shape], [shape, x, '12345678'])]
    return compare('kits', *zip(*checks), '%d kits' % len(UNIVERSE))


def test_refused(r):
    """Sliders and steps that don't exist, against the engine's check of a request."""
    layers = ORDER + ['1e047664', '00000000', 'ffffffff', '12345678']
    kits = list(L.SLIDER_KITS) + UNLISTED + ['00000000', '12345678', 'ffffffff'] + ORDER
    requests, wants, refused = [], [], 0
    for _ in range(many(20000)):
        layer = r.choice(layers)
        kit = r.choice(STEPS[layer]) if layer in STEPS and r.random() < 0.3 else r.choice(kits)
        pick = {layer: '' if kit == '00000000' else kit}
        try:
            L._sliders('lucia', pick)
            want = shape_request('lucia', [], pick)[1]
        except fl.FeatureError:
            want, refused = 'share_unsupported', refused + 1
        requests.append('shape lucia - ' + show_pick(pick))
        wants.append(want)
    return compare('refused', requests, wants, '%d refused' % refused)


def test_saves(r):
    """The look records of real saves, when there are any here. Nothing about them is printed but counts."""
    requests, wants, saves, records, odd, groomed = [], [], 0, 0, 0, 0
    for path in sorted(ARGS.saves.glob('*.jsav')):
        try:
            text = fl.Save(path.read_bytes()).text(L.LOOKS)
        except Exception as e:
            print('saves     one save could not be opened (%s)' % type(e).__name__)
            continue
        saves += 1
        for who in L.WHO:
            try:
                recs = L.records(text, who)
            except fl.FeatureError as e:
                print('saves     no look records for one character (%s)' % e)
                continue
            for _, _, kits in recs:
                if kits is None:
                    odd += 1
                    continue
                records += 1
                groomed += any(L._bkind(who, k) in L.GROOM_FIRST for k, _ in kits)
                one = read_request(kits)
                requests.append(one[0])
                wants.append(one[1])
                for _ in range(many(100)):
                    pick = some_pick(r)
                    request, want, new = shape_request(who, kits, pick)
                    again, want2, _ = shape_request(who, new, some_pick(r))
                    requests += [request, again]
                    wants += [want, want2]
    if not requests:
        print('saves     no readable saves in %s, nothing compared' % ARGS.saves)
        return 0
    return compare('saves', requests, wants, '%d saves, %d look records, %d with hair or beard kits, %d in an odd form left out; %d not placed'
                   % (saves, records, groomed, odd, sum(w.endswith('unplaced') for w in wants)))


def test_snap(r):
    requests, wants = [], []
    for s in SLIDERS:
        steps = [(round(a * 10), k) for a, k in s['opts']]
        if all(t for t, _ in steps):
            steps.append((0, '00000000'))
        for n in range(-200, 201):                                            # in hundredths, so everything here is exact
            t, k = min(steps, key=lambda x: (abs(n - 10 * x[0]), abs(x[0])))
            requests.append('snap %s %s' % (s['id'], repr(n / 100)))
            wants.append('ok %s %d %s' % (k, t, 'exact' if n == 10 * t else 'snapped'))
    requests += ['snap %s 0.30000001192092896' % ORDER[3], 'snap %s 0.302' % ORDER[3], 'snap %s 1e308' % ORDER[3],
                 'snap %s nan' % ORDER[3], 'snap %s inf' % ORDER[3], 'snap 12345678 0.5']
    kit = {round(a * 10): k for a, k in SLIDERS[3]['opts']}
    wants += ['ok %s 3 exact' % kit[3], 'ok %s 3 snapped' % kit[3], 'ok %s 10 snapped' % kit[10]] + ['share_unsupported'] * 3
    return compare('snap', requests, wants)


def test_theirs(r):
    """SaveGarage's own tests of its body sliders, with the C++ code in the place of its functions."""
    p = subprocess.Popen([str(ARGS.tool)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, encoding='utf-8')
    asked = collections.Counter()

    def ask(what, line):
        asked[what] += 1
        p.stdin.write(line + '\n')
        p.stdin.flush()
        return p.stdout.readline().strip().split(' ')

    def live_shape(who, kits, pick):
        if not pick:
            return kits
        return unpairs(ask('body_shape', 'shape %s %s %s' % (who, show_kits(kits), show_pick(pick)))[1])

    def live_reset(who, kits):
        return unpairs(ask('reset_shape', 'exact %s %s -' % (who, show_kits(kits)))[1])

    def live_now(who, recs):
        kits = next((k for _, _, k in recs if k), [])
        return dict(unpairs(ask('shape_now', 'read ' + show_kits(kits))[1]))
    import test_bodysliders_158 as a
    import test_bodysliders_1591 as b
    import test_lookshape_170 as c
    import test_neckslider_164 as d
    import test_resetsliders_164 as e
    import test_slidebeard_160 as f
    suite = unittest.TestSuite()
    for module in (a, b, c, d, e, f):
        suite.addTests(unittest.defaultTestLoader.loadTestsFromModule(module))
    out = io.StringIO()
    try:
        L.body_shape, L.reset_shape, L.shape_now = live_shape, live_reset, live_now
        result = unittest.TextTestRunner(stream=out, verbosity=0).run(suite)
    finally:
        L.body_shape, L.reset_shape, L.shape_now = body_shape, reset_shape, shape_now
        p.stdin.close()
        p.wait(10)
    bad = len(result.failures) + len(result.errors)
    print('%-9s %7d SaveGarage tests on the C++ code, %d failed, %d skipped; %s' % (
        'theirs', result.testsRun, bad, len(result.skipped), ', '.join('%s %d' % x for x in asked.items())), flush=True)
    for test, why in result.skipped:
        print('   skipped: %s (%s)' % (test, why))
    if bad:
        print(out.getvalue()[-4000:])
    return bad


def test_errors(r):
    messages = dict(x.split('=', 1) for x in tool(['errors'])[0][3:].split('|') if x)
    used = [messages[k] for k in ('share_empty', 'share_too_long', 'share_not_code', 'share_version', 'share_checksum', 'share_bad_code', 'share_unsupported')]
    wrong = [('message', 'its own, short', m) for m in used if not m or len(m) > 120 or used.count(m) > 1 or re.search('outfit|car ', m)]
    return report('errors', len(used), wrong)


def main():
    if not shutil.which('node'):
        print('Node.js is not installed: SaveGarage\'s body code reader can not be run, so nothing was compared')
        return 1
    tests = {k[5:]: v for k, v in globals().items() if k.startswith('test_') and callable(v)}
    start, wrong = time.time(), 0
    for name in ARGS.only.split(',') if ARGS.only else tests:
        wrong += tests[name](random.Random('%s %d' % (name, ARGS.seed)))
    print('%s in %.0f s' % ('ZERO DIFFERENCES' if not wrong else '%d DIFFERENCES' % wrong, time.time() - start))
    return 1 if wrong else 0


if __name__ == '__main__':
    sys.exit(main())
