"""Checks generated/ by rules, and writes test/build/expected.txt: what the C++ reader has to answer.

    python -I -B test/test_data.py [folder with catalog/ and indexer/]"""
import csv, json, pathlib, re, random, struct, sys, zlib
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from make_patterns import *

GEN, OUT = HERE / 'generated', HERE / 'test/build'
base = base_folder(sys.argv[1:]); P, T = load(base); B = build(P, T); bad = []
def check(ok, what):
    if not ok: bad.append(what); print('WRONG', what)

# the same input gives the same files
data = pack(B)
check(data == (GEN / 'ace-patterns.bin').read_bytes(), 'ace-patterns.bin is not what the generator makes now')
P2, T2 = load(base); check(pack(build(P2, T2)) == data, 'two runs differ')
rows = list(csv.DictReader(open(GEN / 'patterns.tsv', encoding='utf-8', newline=''), delimiter='\t', quoting=csv.QUOTE_NONE)); by = {r['id']: r for r in rows}

# children, held-back wardrobes, animals
with open(base / 'catalog/generated/left-out.tsv', encoding='utf-8') as f: children = {l.split('\t')[0] for l in f}
with open(base / 'catalog/generated/left-out-body.tsv', encoding='utf-8') as f: bare = {l.split('\t')[0] for l in f}
shown = {x for r in rows for x in (r['example_jason'], r['example_lucia']) if x}
check(len(children) > 150 and 'a23818c0' in children, 'the list of children is not read')
check(not (children | bare) & {hex8(p['id']) for p in B['pieces']}, "a child's piece or a bare layer among the pieces")
check(not (children | bare) & shown, "a child's piece or a bare layer as an example")
KID, INFANT, KIDS = joaat('kid'), joaat('infant'), joaat('kids'); GROWN = {joaat(x) for x in ('male_xxl', 'female_xxl', 'male_bodybuilder', 'female_bodybuilder')}
for k in shown | {hex8(p['id']) for p in B['pieces'] if not p['no']}:
    body = set(tag(P[k], joaat('pedtype')))
    check(not body & {KID, INFANT} or body & GROWN, 'made for a child: ' + k); check(not set(tag(P[k], 0x2a8cdb1d)) & {KIDS, INFANT}, 'group kids: ' + k)
check(all(T[k]['access'] in ('loaded', 'can ask') for k in shown), 'an example only held-back people wear')
check(all(T[hex8(p['id'])]['access'] in ('loaded', 'can ask') for p in B['pieces'] if not p['no']), 'a piece only held-back people wear can be changed')
check(not any(MARK in [k for k, _ in P[hex8(p['id'])]['tags']] for p in B['pieces'] if not p['no']), 'a piece the game keeps no copy of can be changed')
for p in B['pieces']:       # the maker refuses all of these, so the list may not offer anything on them
    if T[hex8(p['id'])]['kind'] in ('Hats and caps', 'Glasses', 'Headphones', 'Masks'): check(p['no'] == 7 and not color_levels(B, p), 'the maker refuses it, the list does not: ' + hex8(p['id']))
check(not any(r['kinds'].startswith('Animal') for r in rows), 'a pattern of an animal')

# every pattern: on a known piece, a name of its own, an example that really has it and fits
check(len(rows) == len(by) == len({r['name'].lower() for r in rows}), 'double pattern or name')
check(all(len(r['name']) <= 70 and r['name'].isprintable() for r in rows), 'a name too long: %s' % [r['name'] for r in rows if len(r['name']) > 70][:3])
have = {hex8(p['number']) for p in P.values() if p['number']}
check(have == set(by), 'patterns lost or invented')
for r in rows:
    for who in ('jason', 'lucia'):
        if k := r['example_' + who]: check(hex8(P[k]['number']) == r['id'] and T[k]['who'] in (who, 'both'), 'wrong example %s for %s' % (k, r['id']))
    if r['look'] != 'not known': check(r['look_from'] != 'not known', 'a look from nowhere: ' + r['id'])
    if r['colors']: check(r['colors_from'] != 'not known', 'a color from nowhere: ' + r['id'])
check(all('camo' in r['name'].lower() for r in rows if r['look'] == 'camo'), 'camo without the word in a name')
check(by['f5dc2c7d']['look'] == 'camo' and 'purple' in by['f5dc2c7d']['colors'] and by['ff4d310d']['look'] == 'plain', 'what we have seen is not in the list')

# the labels never say more than there is
pieces = {hex8(p['id']): p for p in B['pieces']}; lv = lambda a, b: LEVELS[level(B, pieces[a], int(b, 16))[0]]
for t in B['tries']:
    if t['pattern'] and not t['palette'] and not t['average'] and not t.get('unclear'): check(lv(hex8(t['piece']), hex8(t['pattern'])) == ('proven' if t['yes'] else 'known not to work'), 'a try is told wrongly: %08x %08x' % (t['piece'], t['pattern']))
check(lv('6a2f99fe', 'f5dc2c7d') == 'likely' and lv('fffc9516', 'f5dc2c7d') == 'untested' and lv('858eaa22', 'a2c76512') == 'it has it now' and lv('3cb0712c', 'f5dc2c7d') == 'not possible', 'levels of four known cases')
# a try whose answer was nothing or unclear proves nothing. In the game: only purple on the gloves
colors_proven = {(p['id'], *c[:4]) for p in B['pieces'] for c in color_levels(B, p) if c[4] == 5}
check(colors_proven == {(0x3eb23070, 0x05317603, 156, 156, 156)}, 'colors called proven: %s' % sorted(colors_proven))
check(not any(t['yes'] and 'eak' in t['what'] for t in B['tries']), 'a weak try counts as a yes')
# the numbers in README.md are the ones of the generated files
counts, rule = json.loads((GEN / 'counts.json').read_text(encoding='utf-8'))['offers'], (GEN / 'rule-check.txt').read_text(encoding='utf-8'); readme = (HERE / 'README.md').read_text(encoding='utf-8')
for key, title in (('jason, clothing', 'Jason, clothing'), ('lucia, clothing', 'Lucia, clothing'), ('jason, hats, glasses, masks, headphones, helmets', 'Jason, hats, glasses, masks, headphones, helmets'), ('lucia, hats, glasses, masks, headphones, helmets', 'Lucia, the same')):
    c = counts[key]; line = '| %s | %s | %s | %s | %s / %s | %s |' % (title, *(format(c[x], ',') for x in ('pieces', 'can_take_a_pattern', 'game_or_likely', 'median_game_or_likely', 'most', 'plain_with_colors')))
    check(line in readme, 'README.md has other numbers than counts.json: ' + line)
fair = re.findall(r'as common in the kind \(\d+ cases\): found again ([\d.]+)%, the other one offered ([\d.]+)%', rule); fifth = re.findall(r'hidden at once: ([\d.]+)% of .* offers ([\d.]+)% are', rule)
check(len(fair) == 2 and len(fifth) == 1, 'check_rule.py has no fair comparison')
for x in [x + '%' for t in fair + fifth for x in t]: check(x in readme, 'README.md lacks a number of rule-check.txt: ' + x)

# underwear, bras and swimwear: no pattern that may be see-through, also not where the game has the pair itself
cover, thin = [p for p in B['pieces'] if p['flags'] & MUST_COVER], [int(k, 16) for k, r in by.items() if r['see_through']]
check(len(thin) > 100 and len(cover) > 2400 and all(p['flags'] & MUST_COVER for p in B['pieces'] if p['flags'] & COVERS), 'the see-through patterns or the pieces that have to cover are not marked')
worst = [(hex8(p['id']), hex8(q)) for p in cover for q in thin if level(B, p, q)[0] not in (0, 6)]
check(not worst, '%d see-through patterns on underwear or swimwear, for example %s' % (len(worst), worst[:3]))
check(all(pieces[k]['flags'] & MUST_COVER for k in ('02e4bec3', '02541ae6', '00aad5db', '056ee44f', '00410e74')), 'a G-string, a bra, swim shorts, board shorts, a bustier')
check(not any(pieces[k]['flags'] & MUST_COVER for k in ('858eaa22', '052e6d72', '3eb23070')), 'a vest, pants and gloves are no underwear')
check(all(by[k]['see_through'] for k in ('7730659e', 'c107e670', 'a4d0b4c4')), 'pink lace, white lace, and the pattern of a mesh bodysuit')

rnd = random.Random(5); alive = [p for p in B['pieces'] if not p['no']]; proven = {(t['piece'], t['pattern']) for t in B['tries'] if t['yes']}
expected, n = [], C()
def line(p, pattern):
    l, a = level(B, p, pattern); n[LEVELS[l]] += 1
    d = B['order'][p['group']] if p['group'] != 0xffff else None
    if l == 5: check((p['id'], pattern) in proven, 'proven without a try')
    if l == 4: check(any(P[k]['number'] == pattern and drawing(P[k]) == d for k in B['G'][d]['pats'][pattern]), 'not in the game')
    if p['flags'] & COVERS and not p['no']: check(l != 2, 'a guess on underwear')
    expected.append('F %08x %08x %d %d' % (p['id'], pattern, l, a))
ids = [a['id'] for a in B['patterns']]
for p in rnd.sample(B['pieces'], 1500):
    for q in rnd.sample(ids, 12): line(p, q)
for p in rnd.sample(alive, 1500):
    d = B['order'][p['group']]; own = sorted(B['G'][d]['pats']); more = sorted({x for e, _ in B['near'].get(d, ()) for x in B['G'][e]['pats']})
    for q in rnd.sample(own, min(4, len(own))) + rnd.sample(more, min(8, len(more))): line(p, q)
for t in B['tries']:
    if t['pattern']:
        for p in B['pieces']:
            if p['group'] == pieces[hex8(t['piece'])]['group']: line(p, t['pattern'])
for p in rnd.sample(alive, 25) + [pieces[k] for k in ('858eaa22', '3d087751', '4146e0e7', '052e6d72', '3eb23070')]:      # whole lists
    got = [(l, a, i) for i, q in enumerate(ids) for l, a in [level(B, p, q)] if l in (2, 3, 4, 5)]
    got.sort(key=lambda t: (-t[0], -t[1], t[2]))
    expected.append('O %08x %d %d %s' % (p['id'], len(got), sum(g[0] >= 3 for g in got), '%08x' % zlib.crc32(b''.join(struct.pack('<HBH', i, l, a) for l, a, i in got))))
plain = [p for p in alive if not p['pattern']]
dots = dot_names(B['table']); check(len(set(dots)) == len(dots), 'two dots with one name')
for p in rnd.sample(plain, 1200) + [pieces['3eb23070'], pieces['858eaa22']]:
    c = color_levels(B, p); expected.append('C %08x %d %s' % (p['id'], len(c), ' '.join('%08x,%d,%d,%d,%d,%s' % (*x[:5], dots[x[5]].replace(' ', '_')) for x in c)))
    n.update('color: ' + LEVELS[x[4]] for x in c)
for a in B['patterns']: expected.append('P %08x %s|%s|%s|%s|%s|%08x|%08x|%d|%d' % (a['id'], a['name'], a['look'], a['fabric'], ','.join(a['colors']), a['kinds'][0], int(a['jason'] or '0', 16), int(a['lucia'] or '0', 16), a['shapes'], len(a['rows'])))
OUT.mkdir(exist_ok=True); (OUT / 'expected.txt').write_text('\n'.join(expected) + '\n', encoding='utf-8', newline='\n')
print('%d patterns, %d pieces, %d answers for the reader: %s' % (len(rows), len(B['pieces']), len(expected), dict(n)))
print('test_data: %d wrong' % len(bad)); sys.exit(bool(bad))
