# Compares swap's planner with SaveGarage's own engine (ref/save-garage) on copies of real saves, list by list, in order.
#   python -I -B diff_test.py          every look on 2 saves (about a minute)
#   (made-up lists: the same saves with random other pieces mixed in, for rules no save at hand needs)
#   python -I -B diff_test.py full     every look, every sensible set of ticks, own skin on and off, on every different save
#   python -I -B diff_test.py full 0/6 only the first sixth of the work (full takes about ten minutes)
# The saves come from saves/ (your own, unpacked; not in the repository) and are only read. Without them, or without ref/, the test says so and is skipped.
import collections, csv, glob, hashlib, itertools, multiprocessing as mp, os, random, re, subprocess, sys, time, zlib
sys.dont_write_bytecode = True
SWAP = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/') + '/'
ROOT = os.path.dirname(SWAP[:-1]) + '/'
while not os.path.isdir(ROOT + 'ref') and len(ROOT) > 3: ROOT = os.path.dirname(ROOT[:-1]).rstrip('/') + '/'
EXE = os.environ.get('ACE_PLAN_SERVER') or SWAP + 'build/plan_server.exe'
sys.path[:0] = [ROOT + 'ref/save-garage/engine', os.path.dirname(SWAP[:-1]) + '/catalog', ROOT + 'catalog']
FACE, HAIR, BODY, CLOTHES = 1, 2, 4, 8
PERSON, OWN, PIERCE, UNDO, ANYWAY = range(5)
WHO = ('lucia', 'jason')
CHILD = {('jason', 'phil_jr')}                    # left out of Ace on purpose
names = lambda bits: [g for i, g in enumerate(('face', 'hair', 'body', 'outfit')) if bits >> i & 1]


def engine():
    global L, C, H, NO, LR, fl, BB, money, guns
    import charlooks as L, charlooksdata as C, charlookshash as H, npcoutfits as NO, lookrepair as LR, featurelib as fl, barber as BB, money, guns
    # left out of Ace on purpose: genitals and pubic hair, which seven men of the list bring
    with open(ROOT + 'catalog/generated/left-out-body.tsv', encoding='utf-8', newline='') as f:
        naked = {r['id'] for r in csv.DictReader(f, delimiter='\t') if r['why'] == 'pubic hair' or 'genitals' in r['why']}
    found = getattr(L, 'ace_naked', 0)             # a process is used for several jobs
    for (w, i), p in [*L.PRESETS.items(), *L.library().items()]:
        if i != 'own':
            for g in ('face', 'hair', 'body', 'outfit', 'worn', 'pieces'):
                if any(x[0] in naked for x in p.get(g) or []): p[g] = [x for x in p[g] if x[0] not in naked]; found += 1
    if not hasattr(L, 'ace_spots'):   # and Ace's own rule: tattoos and make-up go with the part they are on
        import spots
        L.ace_spots = spots.refile(L)
    L.ace_naked = found
    assert found, 'nobody had them'
    # left out of Ace on purpose too: the second body of seven people. The rule, from the scan's list of bodies and not from make_people.py: the first upper and the first lower stay
    with open(os.path.dirname(SWAP[:-1]) + '/catalog/evidence/skin/generated/skin-bodies.tsv', encoding='utf-8', newline='') as f: part = {r['id']: r['part'] for r in csv.DictReader(f, delimiter='\t')}
    two = set()
    for (w, i), p in [*L.PRESETS.items(), *L.library().items()]:
        if i == 'own': continue
        first = {}
        for k, *_ in p.get('body') or []: first.setdefault(part.get(k), k)
        more = {x[0] for x in p.get('body') or [] if x[0] in part and first[part[x[0]]] != x[0]}
        if more:
            two.add((w, i))
            for g in ('body', 'outfit', 'worn', 'pieces'): p[g] = [x for x in p.get(g) or [] if x[0] not in more]
    L.ace_two = getattr(L, 'ace_two', set()) | two
    assert len(L.ace_two) == 7, L.ace_two


def load(path):
    """{who: state} of one save, read with SaveGarage's own parser"""
    s = fl.Save(open(path, 'rb').read()); t = s.text(L.LOOKS); inv = guns._inventories(s.text(money.SEC_INV))[1]
    out = {}
    for w in WHO:
        st = L.worn_state(t, w); recs = {'%08x' % k: v[1] for k, v in L._slots(t, w).items()}
        ids = [L._kitid(e) for e in st['cache'][1]][:23]
        out[w] = {'recs': recs, 'looks': ['%08x' % x for x, _, _ in L.records(t, w)], 'places': ids + ['00000000'] * (23 - len(ids)),
                  'rows': ['%08x' % r['item'] for r in BB._rows(BB._state(inv, w), BB.SLOT['style'])],
                  'ptr': [st['ptr'][k][1] for k in (L.K_ACTIVE, L.K_LAST)], 't': t}
    for w in WHO:
        out[w]['other'] = sorted({k for ks in out[WHO[w == 'lucia']]['recs'].values() for k, _ in ks})
    return out


def saves():
    seen, out = set(), []
    for f in sorted(glob.glob(ROOT + 'saves/*.jsav')):
        try: st = load(f)
        except Exception: continue
        k = hashlib.sha256(repr([(st[w]['recs'], st[w]['places'], st[w]['rows'], st[w]['ptr']) for w in WHO]).encode()).digest()
        if k not in seen: seen.add(k); out.append(f)
    return out


txt = lambda kits: ''.join('%s.%s ' % (k, s) for k, s in kits)
crc = lambda kits: '%08x' % zlib.crc32(txt(kits).encode())


class Model:
    """the same edits made with SaveGarage's functions on lists"""
    def __init__(s, w, st, keep):
        s.w, s.recs = w, dict(st['recs']); s.looks = st['looks']; s.rows, s.ptr, s.keep, s.places = list(st['rows']), list(st['ptr']), keep, st['places']

    def choice(s, c): return L._choice(s.w, c)

    def base(s):                                   # Ace, saved outfit active: the clothes worn now are copied first
        return s.recs[s.ptr[0]] if s.keep and s.ptr[0] != '9d26590d' and s.recs.get(s.ptr[0]) else s.recs['9d26590d']

    def preset(s, c, wear=None):
        """c: one choice or several (a second person's face or hair); wear: (entries, bare)"""
        w, copied = s.w, s.keep and s.ptr[0] != '9d26590d' and bool(s.recs.get(s.ptr[0], 1)); worn = start = s.base(); point = moved = False
        for one in c:
            ch = L._choice(w, one); p, parts = ch[1]; before = worn
            if L.recipe_of(p):
                nk = L.recipe_of(p)
                for x in (nk.BASE, nk.COPY, nk.STORY):
                    if x in s.recs: s.recs[x] = L.recipe_list(nk, int(x, 16)); s.looks = list(dict.fromkeys(s.looks + [x]))
                worn = L.recipe_worn(w, p); point = True
            else:
                if not p.get('rawworn'):
                    by = p.get('bySlot') or {}
                    for x in s.looks:
                        k = int(x, 16); gs = [g for g in parts if g in L.GROUPS]
                        if p.get('kept'): s.recs[x] = L.reskin(w, s.recs[x], {**p, **by[k]} if k in by else p, gs if k in by else [g for g in gs if p[g]])
                        else: s.recs[x] = L.look_shape(w, s.recs[x], p, gs, None)
                        if p.get('hashes'): s.recs[x] = L.hashes_out(w, s.recs[x], p, gs)
                own_head = lambda l: any(L.is_head(w, k) and k not in L.WORN_KITS for k, _ in l)
                had = own_head(worn); worn = L.worn_for(w, worn, ch)
                if had and p.get('id') != 'own' and not own_head(worn): worn = L.worn_for(w, worn, ch)   # (Ace) the own head was worn: SaveGarage refuses this, Ace goes on
                lw = {k for k, _ in p.get('worn') or []}
                point |= bool(p.get('cw')) or any(k in L.ALL_CACHE for k, _ in worn if k in lw or (not L.grooming(w, k) and k not in C.OWN[w]))
            moved |= worn != before
            if L.cuts_style(w, p, parts):
                keep = L.look_styles(w, p); s.rows = [r for i, r in enumerate(s.rows) if r in keep][:1]
        if wear: worn = H.worn(w, worn, H.entries(w, wear[0]), {}, wear[1]); point = True
        if copied and moved: point = True          # (Ace) what was copied has to be the outfit that is on
        if point: s.ptr = ['9d26590d'] * 2
        if not copied or point: s.recs['9d26590d'] = worn

    def answer(s): return (' '.join(s.ptr), '[' + ''.join(r + ',' for r in s.rows) + ']', {k: crc(v) for k, v in s.recs.items()}, s.kept_by_game())
    def kept_by_game(s):
        """Ace adds nothing to an outfit that the game keeps in the hat, glasses or headphones place, whatever it is: some edited saves
        have eyes or a tattoo there. {list: what it is without some of those}"""
        out = {}
        for r, v in s.recs.items():
            there = {k for k, _ in v} & {s.places[i] for i in (0, 1, 22)}
            if there: out[r] = {crc([x for x in v if x[0] not in gone]) for n in range(1, len(there) + 1) for gone in itertools.combinations(sorted(there), n)}
        return out


def person_table():
    out = {}
    for (w, i), p in {**L.PRESETS, **L.library()}.items():
        if i == 'own' or (w, i) in CHILD or i == 'alien_npc15': continue
        bits = 15 if p.get('recipe') else sum(1 << n for n, g in enumerate(L.GROUPS) if p.get(g)) | (8 if (p.get('cw') and p.get('outfit')) or p.get('pieces') else 0)
        out.setdefault(w, []).append((i, p, bits, bool(L.own_skin_strips(p)) and not p.get('recipe')))
    return out


def subsets(bits): return [b for b in range(1, 16) if b & bits == b]


def all_kits(w):
    """every piece the data knows, and those with a rule of their own (piercings, make-up, barber colours, beards...)"""
    ids = re.findall(r'^\{0x([0-9a-f]{8}),.*$', '\n'.join(re.findall(r'\{0x[0-9a-f]{8},0x[0-9a-f]+,[\d,]+\}', open(SWAP + 'src/people_data.inc', encoding='utf8').read())), re.M)
    return ids, [k for k in ids if L.shop_piercing(k) or L._bkind(w, k) or L.grooming(w, k) or k in L.OWN_KEEP[w] or k in L.WORN_KITS or C.OWN[w].get(k) or L.is_style_kit(w, k)]


def mixed(st, rnd, kits):
    """a made-up character: random extra pieces between the real ones, for what no save at hand has"""
    recs = dict(st['recs'])
    for s in {*st['looks'], '9d26590d'}:
        l = list(recs[s]); have = {k for k, _ in l}
        for k in rnd.sample(kits[1], 12) + rnd.sample(kits[0], 4):
            if k not in have: l.insert(rnd.randrange(len(l) + 1), (k, L.BASE)); have.add(k)
        recs[s] = l
    return {**st, 'recs': recs}


PART_BIT = {'head': 1, 'brows': 1, 'beard': 1, 'overlay': 1, 'skin': 1, 'hair': 2, 'haircolour': 2, 'tattoo': 4, 'piece': 0}


def with_hashes(st, rnd, kits, p):
    """the same, and some of its pieces were put on as custom hashes: known ones, unknown ones, also pieces of the new look"""
    st = mixed(st, rnd, kits); recs = dict(st['recs']); where = [*st['looks'], '9d26590d']; hashes = []
    own = [k for g in L.GROUPS for k, _ in p.get(g) or []]
    known = [k for s in where for k, _ in recs[s] if not L.is_head(st['w'], k)]
    pick = rnd.sample(known, min(3, len(known))) + ['%08x' % rnd.randrange(1 << 28, 1 << 32) for _ in range(4)] + rnd.sample(own, min(2, len(own)))
    for k in dict.fromkeys(pick):
        part = rnd.choice(list(PART_BIT)); hashes.append([k, part] + (['022bd537'] if part == 'piece' else []))
        for s in where:
            l = list(recs[s])
            if rnd.random() < .6 and k not in {x for x, _ in l}: l.insert(rnd.randrange(len(l) + 1), (k, L.BASE)); recs[s] = l
    return {**st, 'recs': recs}, hashes


def work(job):
    engine(); path, w, k, n, full = job; st = load(path)[w]; T = person_table()[w]; rnd = random.Random('%s%s%d' % (os.path.basename(path), w, k))
    lines = ['S %d %s %s' % (WHO.index(w), *st['ptr'])] + ['R %s %s' % (s, txt(v)) for s, v in st['recs'].items()]
    lines += ['P ' + ' '.join(st['places']), 'H ' + ' '.join(st['rows']), 'O ' + ' '.join(st['other'])]
    want, stats = [], collections.Counter()
    fresh = lambda keep: Model(w, st, keep)
    def ask(kind, m, tag, pid='-', parts=-1, skin=0, ff='-', hf='-', mark=0, pieces=0, wear=-1, bare=1, chain=False, hashes=()):
        lines.append('%s %d %s %d %d %s %s %d %d %d %d %d 0' % ('C' if chain else 'Q', kind, pid, parts, skin, ff, hf, mark, pieces, wear, bare, m.keep) + ''.join(' %s %d' % (h[0], PART_BIT[h[1]]) for h in hashes)); want.append((tag, m.answer(), lines[-1])); stats[tag] += 1
    opt = lambda i, b, skin: {'preset': i, 'parts': names(b), **({'ownSkin': True} if skin else {})}
    simple = [x for x in T if not x[1].get('recipe') and not x[1].get('rawworn')]
    for j, (i, p, bits, skin) in enumerate(T):
        if j % n != k: continue
        for b in ([15] if p.get('recipe') else subsets(bits)):
            for os_ in ((0, 1) if skin else (0,)):
                m = fresh(0); m.preset([opt(i, b, os_)]); ask(PERSON, m, 'every look, ticks, own skin', i, b, os_)
        m = fresh(1); m.preset([{'preset': i, 'parts': names(bits)}]); ask(PERSON, m, 'a saved outfit is on', i, bits)
        m.preset([{'preset': i, 'parts': names(bits)}]); ask(PERSON, m, 'the same look twice', i, bits, chain=True)
        for _ in range(3 if full else 1):         # another person first, then this one, then her own look back
            f = rnd.choice(T); m = fresh(0); m.preset([{'preset': f[0], 'parts': names(f[2])}]); ask(PERSON, m, 'first of two looks', f[0], f[2])
            b = bits if p.get('recipe') else rnd.choice(subsets(bits)); o = int(skin and rnd.random() < .5)
            m.preset([opt(i, b, o)]); ask(PERSON, m, 'a second look over a first', i, b, o, chain=True)
            b = rnd.choice(subsets(7)); m.preset([{'preset': 'own', 'parts': names(b)}]); ask(OWN, m, 'own look put back', parts=b, chain=True)
        m = fresh(0); m.preset([{'preset': i, 'parts': names(bits)}]); ask(PERSON, m, 'first of two looks', i, bits)
        try: kept = L.kept_look(w, {int(s, 16): st['recs'][s] for s in st['looks']}, None)
        except fl.FeatureError: kept = None
        if kept:
            real = L._choice; L._choice = lambda who, c: ('preset', (kept, list(L.GROUPS)), None, None, None)
            m.preset([{}]); L._choice = real; m.rows = list(st['rows']); ask(ANYWAY, m, 'put it back anyway', chain=True)
        if (i, p, bits, skin) in simple:           # somebody else's face or hair with this person
            for g, key in ((FACE, 'face'), (HAIR, 'hair')):
                q = rnd.choice([x for x in simple if x[0] != i and x[2] & g]); b = bits & ~g
                if not b: continue
                m = fresh(0); m.preset([opt(i, b, 0), {'preset': q[0], 'parts': [key]}]); ask(PERSON, m, 'face or hair of a second person', i, b, ff=q[0] if g == FACE else '-', hf=q[0] if g == HAIR else '-')
        for x, o in enumerate(NO.of(p)):
            for bare in ((1, 0) if full else (1,)):
                m = fresh(0); m.preset([{'preset': i, 'parts': names(bits)}], (o['custom'], bool(bare))); ask(PERSON, m, 'their clothes too', i, bits, wear=x, bare=bare)
    if k == 0:
        for b in range(1, 8): m = fresh(0); m.preset([{'preset': 'own', 'parts': names(b)}]); ask(OWN, m, 'own look put back', parts=b)
        if w == 'lucia':
            m = fresh(0); m.preset([{'preset': 'mandy', 'parts': names(15), 'omitMandyDecals': True}]); ask(PERSON, m, 'extra switches', 'mandy', 15, mark=1)
        else:
            m = fresh(0); m.preset([{'preset': 'hitman', 'parts': names(15), 'addPieces': True}]); ask(PERSON, m, 'extra switches', 'hitman', 15, pieces=1)
        m = fresh(0)
        for a, (x, z), new, gone, where in LR.pierce_plan(st['t'], w):
            g = {'%08x' % q[0] for q in gone}; m.recs['%08x' % a] = [q for q in m.recs['%08x' % a] if q[0] not in g]
        ask(PIERCE, m, 'piercings out')
    kits = all_kits(w)
    for j, (i, p, bits, skin) in enumerate(T):     # last, because each one is its own character
        if j % n != k: continue
        for _ in range(4 if full else 1):
            st2 = mixed(st, rnd, kits)
            lines += ['S %d %s %s' % (WHO.index(w), *st2['ptr'])] + ['R %s %s' % (s, txt(v)) for s, v in st2['recs'].items()]
            lines += ['P ' + ' '.join(st2['places']), 'H ' + ' '.join(st2['rows']), 'O ' + ' '.join(st2['other'])]
            b = 15 if p.get('recipe') else rnd.choice(subsets(bits)); o = int(skin and rnd.random() < .5)
            m = Model(w, st2, 0); m.preset([opt(i, b, o)]); ask(PERSON, m, 'made-up lists', i, b, o)
        for own in ((0, 1, 0, 1) if full else (0, 1)):   # custom hashes were put on before
            q = L._choice(w, {'preset': 'own', 'parts': names(7)})[1][0] if own else p
            st2, hs = with_hashes({**st, 'w': w}, rnd, kits, q)
            lines += ['S %d %s %s' % (WHO.index(w), *st2['ptr'])] + ['R %s %s' % (s, txt(v)) for s, v in st2['recs'].items()]
            lines += ['P ' + ' '.join(st2['places']), 'H ' + ' '.join(st2['rows']), 'O ' + ' '.join(st2['other'])]
            b = rnd.choice(subsets(7)) if own else 15 if p.get('recipe') else rnd.choice(subsets(bits))
            m = Model(w, st2, rnd.randrange(2)); m.preset([{**opt('own' if own else i, b, 0), 'hashes': hs}])
            ask(OWN if own else PERSON, m, 'custom hashes, own look' if own else 'custom hashes, a person', '-' if own else i, b, hashes=hs)
    r = subprocess.run([EXE], input='\n'.join(lines) + '\n', capture_output=True, text=True)
    got = r.stdout.split('\n')[:-1]; bad = []; room = collections.Counter()
    if r.returncode or len(got) != len(want): return path, w, stats, [('the program stopped', r.returncode, len(got), len(want), want[len(got)][2] if len(got) < len(want) else '')], room, 0
    for (tag, (ptr, rows, recs, kept), line), g in zip(want, got):
        a, _, rule = g.partition(' !'); f = a.split(' '); have = dict(x.split(':') for x in f[7:])
        room[tag, {'0': 'ready', '1': 'nothing to do', '7': 'not enough room'}.get(f[0], f[0])] += 1
        if f[3] != '0': room[tag, 'something will not stay'] += 1
        d = [s for s in recs if have.get(s) != recs[s]]
        if d and all(have.get(s) in kept.get(s, ()) for s in d): room[tag, 'left in the hat places'] += 1; d = []
        if f[0] not in '017': d.append('refused ' + f[0])
        if ' '.join(f[4:6]) != ptr: d.append('pointers')
        if f[6] != rows: d.append('barber row')
        if rule: d.append(rule)
        if d: bad.append((tag, line, d))
    # the lists above came from SaveGarage's functions one by one: hold a sample to its complete plan() and extras() too
    whole = 0
    for j, (i, p, bits, skin) in enumerate(T):
        if j % n != k or (j // n + zlib.crc32(path.encode())) % 5: continue       # slow: a third of a second each
        ch = L._choice(w, {'preset': i, 'parts': names(bits)}); m = fresh(0); m.preset([{'preset': i, 'parts': names(bits)}]); whole += 1
        got = dict(st['recs']); got.update({'%08x' % a: x for a, _, _, x in L.plan(st['t'], w, ch)}); info = L.extras(st['t'], w, ch)[1]
        if 'worn' in info: got['9d26590d'] = info['worn']
        ptr = [info.get('ptr', {}).get(x, v) for x, v in zip((L.K_ACTIVE, L.K_LAST), st['ptr'])]
        if {a: txt(x) for a, x in got.items()} != {a: txt(x) for a, x in m.recs.items()} or ptr != m.ptr: bad.append(('test model against plan()', i, []))
    return path, w, stats, bad, room, whole


if __name__ == '__main__':
    if not os.path.isdir(ROOT + 'ref/save-garage/engine') or not os.path.isdir(ROOT + 'saves'): print('SKIPPED: ref/ or saves/ is not here'); sys.exit(0)
    t0 = time.time(); engine(); full = 'full' in sys.argv; files = saves(); print(len(files), 'different saves', flush=True)
    if not full: files = [f for f in files if os.path.basename(f) in sorted(os.path.basename(x) for x in files)[:2]]
    n = 4; jobs = [(f, w, k, n, full) for f in files for w in WHO for k in range(n)]
    for a in sys.argv[1:]:
        if '/' in a: x, y = map(int, a.split('/')); jobs = jobs[x::y]
    tot, room, bad, whole = collections.Counter(), collections.Counter(), [], 0
    with mp.Pool(min(14, os.cpu_count() - 2)) as pool:
        for path, w, s, b, r, h in pool.imap_unordered(work, jobs):
            tot += s; room += r; bad += [(os.path.basename(path), w, *x) for x in b]; whole += h
    for t in tot: print('%8d  %-34s different: %d' % (tot[t], t, sum(1 for x in bad if x[2] == t)))
    print('%8d  whole plan() and extras() runs of SaveGarage as a cross-check' % whole)
    print('room:', {'%s / %s' % k: v for k, v in sorted(room.items()) if k[1] not in ('ready', 'nothing to do')})
    for x in bad[:25]: print('DIFFERENT', x)
    print(sum(tot.values()), 'plans compared,', len(bad), 'different,', round(time.time() - t0, 1), 's'); sys.exit(1 if bad else 0)
