# Compares hash/ with SaveGarage's own Python (ref/save-garage), answer by answer.
#   python -I -B hash/test/diff_test.py
# Every known piece, both characters, every part; then many thousand random and damaged texts, picks and outfit lists.
#
# Allowed differences. Each one is counted, and must show up in the test, so none of them can hide something else:
ALLOWED = {
    'child_piece': 'entries() refuses pieces of child characters, also with "anyway". check() gives the same answer and marks them.',
    'bare_body': 'entries() refuses layers of the bare body, genitals and pubic hair (catalog/bare.py) and the color of pubic hair (layer ceaa17c8), except the character\'s own.',
    'version_code': "entries() refuses the code of a version, also with \"anyway\". SaveGarage's page refuses it too, its engine does not.",
    'long_text': 'A text of more than 1200 bytes is no hash. SaveGarage reads one with that much blank space around it.',
    'bad_utf8': 'Text that is not UTF-8 is no hash. SaveGarage never gets such text: its web server turns it into other characters first.',
    'by_spot': 'A tattoo on the body goes with the body and make-up with the face, whatever part they were put on as (catalog/spots.py). SaveGarage goes by the part.',
    'other_colour': 'A new hair color replaces hair colors only. SaveGarage calls the colors of armpits, legs, brows and beards one too, and takes them away.',
    'bad_request_detail': 'For a refused list Ace returns the reason and the hash. SaveGarage also returns the typed text.',
}
import collections, functools, glob, json, multiprocessing as mp, os, random, re, subprocess, sys, time, zlib
sys.dont_write_bytecode = True
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace('\\', '/') + '/'
EXE, TABLE = os.environ.get('ACE_HASH_TOOL') or ROOT + 'hash/build/hash_tool.exe', ROOT + 'hash/generated/ace-hash.bin'
sys.path[:0] = [ROOT + 'hash/tools', ROOT + 'catalog']
from root import ACE  # noqa: E402  the main folder, also from a copy of hash/ below it
ACE = ACE.as_posix() + '/'
if not os.path.isfile(ROOT + 'catalog/evidence/save-definitions.json'): print('SKIPPED: the inputs of the item list are not in the repository (BUILD.md)'); sys.exit(0)
sys.path[:0] = [ACE + 'ref/save-garage/engine']
WHO = ('lucia', 'jason')
VERDICT = {'ok': 0, 'unknown': 1, 'wrong_part': 2, 'other_body': 3}
HOW = {'hex': 0, 'decimal': 1, 'name': 2, 'line': 3}
SLOTS = ('00000000', '022bd537', '85fc2386', '259c49af', '12345678')


def engine():
    """SaveGarage's code, unchanged, with the definitions and versions of Ace's list beside its own (make_hash_tables.with_the_list; table_test.py checks that
    nothing changed for the pieces SaveGarage has). Its answers for one piece are kept, because it works them out again every time."""
    global H, L, C, T, items, fl, PARTS, WHATS, CHILD, BARE, CODES
    import charlookshash as H, charlooks as L, charlooksdata as C, items, featurelib as fl, make_hash_tables as T
    PARTS, WHATS = T.PARTS, T.WHATS
    CHILD, _, listed, bodies = T.with_the_list(L, H)
    place = {k: int(c, 16) for k, (c, _, _) in T.layers(L, H, listed).items()}
    pubic = {k for k, layer in place.items() if layer == 0xceaa17c8}
    assert len(pubic) >= 50, len(pubic)
    BARE = {w: (set(bodies) | pubic) - set(C.OWN[w]) for w in WHO}
    # the same answers as SaveGarage for everything it knows, and Ace's list for the rest
    H.PLAIN_IS_VERSION = H.is_version
    # is_version() goes through 157 MB every time. The same question asked once for all; checked against the real one below
    CODES = {s for k, e in L.CUSTOM_CACHE.items() for s in H.states_of(k) if b'"0x%s"' % s.encode() in e} - set(L.CUSTOM_CACHE)
    H.is_version = lambda k: k in CODES
    by_spot(place); only_hair(place)
    for f in ('states_of', 'where_of', 'name_of'): setattr(H, f, functools.lru_cache(200000)(getattr(H, f)))
    plain = H.known
    keep = functools.lru_cache(200000)(plain)
    H.known = lambda w, k: (lambda r: r and {**r, 'parts': list(r['parts'])})(keep(w, k))


def by_spot(place):
    """Ace's own rule on top of SaveGarage's (ALLOWED, 'by_spot'): which group a tattoo or make-up belongs to. Everything else about it is SaveGarage's."""
    global SPOTS, OTHER_SPOT
    import spots
    SPOTS, PLAIN, OTHER_SPOT = spots.refile(L, place), dict(H.PART_GROUP), collections.Counter()
    def of(k, part):
        g = SPOTS.get(k) if part in ('overlay', 'tattoo') else None
        OTHER_SPOT['n'] += bool(g and g != PLAIN[part])
        return g or PLAIN.get(part)
    H._group = lambda who, k, hashes: (of(k, hashes[k][0]) if k in hashes else None) or L.group_of(who, k)
    put, out = H._put, L.hashes_out
    def _put(who, kits, e, *rest, **named):
        H.PART_GROUP = {**PLAIN, **({} if e['part'] == 'piece' else {e['part']: of(e['kit'], e['part'])})}
        try: return put(who, kits, e, *rest, **named)
        finally: H.PART_GROUP = PLAIN
    H._put = _put
    as_part = {'face': 'overlay', 'body': 'tattoo'}
    L.hashes_out = lambda who, kits, p, *rest, **named: out(who, kits, {**p, 'hashes': {k: (as_part[of(k, v[0])] if v[0] in ('overlay', 'tattoo') else v[0], v[1]) for k, v in p['hashes'].items()}}, *rest, **named)


def only_hair(place):
    """Ace's own rule (ALLOWED, 'other_colour'): the game has a layer of its own for each of these colors, 83bc550a is the hair's."""
    plain = H.fits
    def fits(who, kit, part, hashes):
        is_it = plain(who, kit, part, hashes)
        if is_it and part == 'haircolour' and kit not in hashes and place.get(kit, 0x83bc550a) != 0x83bc550a: OTHER_COLOUR['n'] += 1; return False
        return is_it
    H.fits = fits


OTHER_COLOUR = collections.Counter()


def ask(lines):
    p = subprocess.run([EXE, TABLE], input='\n'.join(lines).encode() + b'\n', stdout=subprocess.PIPE)
    out = p.stdout.decode('utf-8').replace('\r\n', '\n').split('\n')[:-1]   # Windows line ends
    assert p.returncode == 0 and len(out) == len(lines), (p.returncode, len(out), len(lines))
    return out


slot_text = lambda s: s or '-'
text_hex = lambda s: (s if isinstance(s, bytes) else s.encode('utf-8', 'surrogatepass')).hex() or '-'


def line(c):
    """check()'s answer, every field, the way hash_tool.cpp writes it"""
    if c['verdict'] == 'bad': return 'bad'
    w = c['where']
    where = '%s/%s/%d/%s' % (w['category'], w['label'] or '', PARTS.index(w['part']) if w['part'] else 9, slot_text(w['slot'])) if w else '-'
    assert set(c) <= {'hash', 'how', 'name', 'verdict', 'what', 'parts', 'body', 'cache', 'worn', 'states', 'where', 'lineState', 'version', 'slot'}
    return '|'.join((str(VERDICT[c['verdict']]), c['hash'], str(HOW[c['how']]), c['name'] or '', str(WHATS.index(c['what'])), str(sum(1 << PARTS.index(p) for p in c['parts'])),
                     str(sum(1 << WHO.index(b) for b in c['body'])), '%d%d%d' % (c['cache'], c['worn'], c.get('version', False)), ''.join(s + ',' for s in c['states']), where,
                     slot_text(c['lineState']), slot_text(c.get('slot'))))


def full(who, part, text, slot):
    try: return line(H.check(who, part, text, slot))
    except fl.FeatureError as e: return str(e)


def go(who, c):
    """the page's "Use this Part and Slot" button (app.js ahResult)"""
    w = c.get('where')
    if not w or not w['part'] or w['part'] not in H.WHO_PARTS[who]: return '9/-'
    return '%d/%s' % (PARTS.index(w['part']), slot_text(w['slot'] if w['part'] == 'piece' else None))


def compare(bad, what, want, got):
    if want != got: # show the words around the first difference
        at = max(0, next((i for i, (a, b) in enumerate(zip(want, got)) if a != b), min(len(want), len(got))) - 60)
        bad.append('%s\n   SaveGarage ...%s\n   Ace        ...%s' % (what[:900], want[at:at + 300], got[at:at + 300]))


# ---- jobs, each in a process of its own
def pieces(ks):
    engine(); bad = []; n = 0
    q = [(k, SLOTS[zlib.crc32(k.encode()) % len(SLOTS)]) for k in ks]
    for (k, slot), got in zip(q, ask(['A %s %s' % x for x in q])):
        s = None if slot == '00000000' else slot; out = []
        for w in WHO:
            for p in PARTS: out.append('%08x' % zlib.crc32(full(w, p, '0x' + k, s).encode())); n += 1
            fits = sum(1 << i for i, p in enumerate(PARTS[:8]) if H.fits(w, k, p, {}))
            out.append('%d/%d/%s%s' % (fits, T.GROUPS.index(L.group_of(w, k)), 'h' * L.is_head(w, k), 'o' * (k in C.OWN[w])))
        out.append(('v' if H.is_version(k) else '-') + ('c' if k in CHILD else '-') + ''.join('b' if k in BARE[w] else '-' for w in WHO))
        compare(bad, 'piece %s, slot %s' % (k, slot), ' '.join(out), got); n += 1
    return n, bad, {}


def texts(seed):
    engine(); rnd = random.Random(seed); bad = []; seen = collections.Counter()
    cached = sorted(L.CUSTOM_CACHE); some = cached + sorted(set(H._index()) - set(cached))
    alphabet = '0123456789abcdefABCDEFxX -_./=:,\t\n'
    odd = ['K', 'İ', '٣', '７', '\u3000', '\xa0', '\x85', '\x1c', 'é', '🙂', '𝟗', '\0', '\u200b', '\ufeff', '߁', '²', 'ß', '\x7f', 'ſ']
    def one():
        k = rnd.choice(some); r = rnd.randrange(14)
        if r == 0: return '0x' + ''.join(rnd.choice('0123456789abcdefABCDEFg') for _ in range(rnd.randrange(11)))
        if r == 1: return ''.join(rnd.choice('0123456789abcdefABCDEF') for _ in range(rnd.choice((7, 8, 8, 8, 9))))
        if r == 2: return str(rnd.choice((rnd.randrange(-2**31 - 3, 2**32 + 3), int(k, 16), int(k, 16) - 2**32, 2**32 - 1, 2**32, -2**31, -2**31 - 1, 0, rnd.randrange(10**10))))
        if r == 3: return ''.join(rnd.choice('abcdefghijklmnopqrstuvwxyzABCXYZ0123456789_.-/') for _ in range(rnd.choice((1, 5, 20, 95, 96, 97, 98))))
        if r in (4, 5, 6, 7):
            st = H.states_of(k); toks = [rnd.choice((k, k, rnd.choice(some), rnd.choice(st or [k]), '00000000', '%08x' % rnd.randrange(2**32))) for _ in range(rnd.randrange(1, 6))]
            t = rnd.choice((' ', ':', ',', '\t', ' | ', 'x', '=', 'é', '')).join(rnd.choice(('', '', '0x', '0X', '=')) + (x.upper() if rnd.random() < .5 else x) for x in toks)
            return t + ('' if rnd.random() < .9 else ' ' * rnd.choice((200, 250, 280)))
        if r == 8: return rnd.choice((' ', '\n', '\u3000', '')) * rnd.randrange(4) + k + rnd.choice(odd + ['']) * rnd.randrange(3)
        if r == 9: return ''.join(rnd.choice(odd + list(alphabet)) for _ in range(rnd.randrange(14)))
        if r == 10: return ' ' * rnd.randrange(400) + rnd.choice(('0x1', k, 'abc', '')) + ' ' * rnd.randrange(400)
        if r == 11: return ''.join(rnd.choice('٠١٢٣٤٥٦٧٨٩７８９01𝟗') for _ in range(rnd.randrange(1, 12)))
        if r == 12: # a good text, damaged
            t = list(rnd.choice(('0x' + k, k, k + ' ' + k, str(int(k, 16))))); t[rnd.randrange(len(t))] = rnd.choice(odd + list(alphabet)); return ''.join(t)
        return rnd.choice(alphabet) * rnd.randrange(310)
    ts = [one() for _ in range(9000)] + ['', ' ', '0x', '0X1', 'x', '-', '-0', '-1', 'K', 'K' * 96, 'K' * 97, '809A989F 4B2B0CC9', '=809A989F:4B2B0CC9', '=25F7F467:E42FA6F7,=D0145B07:D7C6BADD']
    if seed == 1: ts += [' ' * 1300 + '0x1', ' ' * 1300 + 'hello', 'a' * 1300, ' ' * 1300]
    q, want = [], []
    for t in ts:
        a, b = H.parse(t), H.from_line(t)
        w = ('%08x%d' % (a[0], HOW[a[1]]) if a else '-') + ' ' + ('%s/%s' % (b[0], slot_text(b[1])) if b else '-')
        if len(t.encode()) > 1200 and w != '- -': seen['long_text'] += 1; w = '- -'
        q.append('P ' + text_hex(t)); want.append(('text %r' % t[:80], w))
        who, part = rnd.choice(WHO), rnd.choice(PARTS); s = rnd.choice(SLOTS)
        try: c = H.check(who, part, t, None if s == '00000000' else s); w = line(c)
        except fl.FeatureError as e: c, w = {}, str(e)
        if len(t.encode()) > 1200 and w != 'bad': c, w = {}, w if w == 'bad_request' else 'bad'
        q.append('C %s %d %s %s' % (who, PARTS.index(part), s, text_hex(t))); want.append(('check %s %s %s %r' % (who, part, s, t[:80]), w + '|' + ('child ' if c.get('hash') in CHILD else 'bare ' if c.get('hash') in BARE[who] else '') + go(who, c)))
    for _ in range(300): # not UTF-8: refused
        b = bytes(rnd.choice((0x61, 0x30, 0xff, 0xc0, 0xe2, 0x80, 0xf0, 0xed, 0xa0)) for _ in range(rnd.randrange(1, 12)))
        try: b.decode('utf-8'); continue
        except UnicodeDecodeError: seen['bad_utf8'] += 1
        q.append('P ' + b.hex()); want.append(('bytes ' + b.hex(), '- -'))
    for (what, w), got in zip(want, ask(q)): compare(bad, what, w, got)
    return len(q), bad, seen


def saved_lists():
    """Look lists and worn lists of real saves, when copies are at hand."""
    out = []
    for f in sorted(glob.glob(ACE + 'saves/*.jsav'))[:3]:
        try:
            t = fl.Save(open(f, 'rb').read()).text(L.LOOKS)
            for w in WHO: out.append((w, [k for _, _, k in L.records(t, w) if k], (L.worn_state(t, w)['kits'] or (0, None))[1] or []))
        except Exception: pass
    return out


def lists(seed):
    engine(); rnd = random.Random(seed); bad = []; seen = collections.Counter(); real = saved_lists(); seen['real'] = len(real)
    base = L.BASE; cached = sorted(set(L.CUSTOM_CACHE) - set(CHILD)); ix = sorted(H._index()); codes = sorted(CODES); child = sorted(CHILD); bare_body = {w: sorted(BARE[w]) for w in WHO}
    every = sorted(set(cached) | set(ix) | {'%08x' % h for h in items.ITEMS})
    by = {w: {p: [k for k in every if H.verdict(w, p, k)[0] == 'ok' and k not in CHILD and k not in BARE[w]] for p in H.WHO_PARTS[w]} for w in WHO}
    clothes = {w: ['%08x' % h for h, e in items.ITEMS.items() if e['k'] == 'clothing' and items.WHO_CODE[w] in e['c']] for w in WHO}
    looks = {w: [p for (x, _), p in L.PRESETS.items() if x == w and p['face']] for w in WHO}
    own = {w: L._preset(w, 'own') for w in WHO}
    unknown = lambda: '%08x' % rnd.randrange(1, 2**32)
    def entry(w):
        p = rnd.choice(H.WHO_PARTS[w] + ('piece', 'piece')); r = rnd.random(); k = rnd.choice(by[w][p]); any_ = r > .8
        if r < .1: k = rnd.choice(list(C.OWN[w]))
        elif r < .17: k = rnd.choice(every)
        elif r < .3 or r > .93: k = unknown()
        elif r > .91: k = rnd.choice(codes)
        elif r > .895: k = rnd.choice(child)
        elif r > .885: k = rnd.choice(bare_body[w])
        any_ = any_ or rnd.random() < .85
        e = {'part': p, 'hash': rnd.choice(('0x' + k, k, k.upper(), str(int(k, 16)))), 'anyway': any_}
        if p == 'piece' and rnd.random() < .6 or rnd.random() < .01: e['slot'] = rnd.choice(list(H.SLOTS)) if rnd.random() < .97 else unknown()
        st = H.states_of(k)
        if st and rnd.random() < .4: e['state'] = rnd.choice(st)
        elif rnd.random() < .02: e['state'] = unknown()
        if rnd.random() < .01: e['hash'] = rnd.choice(('', '0x', 'what?', '0'))
        if rnd.random() < .004: e['part'] = 'beard'
        return e
    def list_of(w, worn):
        if real and rnd.random() < .3:
            c = rnd.choice([x for x in real if x[0] == w]); ks = list(rnd.choice(c[1]) if not worn and c[1] else c[2])
        elif worn: ks = [(k, base) for k in rnd.sample(clothes[w], rnd.randrange(12))] + (list(rnd.choice(looks[w]).get('worn') or []) if rnd.random() < .5 else [])
        else:
            ks = [x for g in L.GROUPS for x in own[w][g]]; p = rnd.choice(looks[w])
            if rnd.random() < .6: ks = L.reskin(w, ks, p, [g for g in L.GROUPS if p[g] and rnd.random() < .7])
            if rnd.random() < .1: ks = rnd.sample(ks, rnd.randrange(len(ks)))
        for _ in range(rnd.choice((0, 1, 3, 8))):
            k = rnd.choice((unknown(), rnd.choice(every), rnd.choice(list(C.OWN[w])), rnd.choice(by[w][rnd.choice(H.WHO_PARTS[w])]), rnd.choice(clothes[w])))
            ks.insert(rnd.randrange(len(ks) + 1), (k, rnd.choice((base, unknown()))))
        out, once = [], set()                    # the game keeps a piece once in a list; SaveGarage's rules are asked with doubles too
        for k, s in ks:
            if k not in once or rnd.random() < .02: out.append((k, s))
            once.add(k)
        return out
    txt = lambda ks: ''.join('%s.%s,' % tuple(x) for x in ks) + ';'
    q, want = [], []
    for _ in range(6000):
        w = rnd.choice(WHO)
        es = [entry(w) for _ in range(rnd.choice((1, 1, 1, 2, 3, 6, 6, 31, 32, 33) if rnd.random() < .3 else (1, 1, 2, 3)))] if rnd.random() < .998 else []
        look, on = list_of(w, False), list_of(w, True)
        have = [k for k, _ in look + on]
        if es and have and rnd.random() < .2: e = rnd.choice(es); e['hash'] = rnd.choice(have); e.pop('state', None); e['anyway'] = True
        hs = []
        for _ in range(rnd.choice((0, 0, 1, 2, 5, 20))):
            p = rnd.choice(PARTS); hs.append([rnd.choice(have) if have and rnd.random() < .8 else unknown(), p] + ([rnd.choice(list(H.SLOTS))] if p == 'piece' and rnd.random() < .6 else []))
        page = [[('%08x' % H.parse(e['hash'])[0]), e['part']] + ([e['slot']] if e['part'] == 'piece' and e.get('slot') in H.SLOTS else []) for e in es if H.parse(e['hash'])]
        if rnd.random() < .5: hs = [h for h in hs if h[0] not in {x[0] for x in page}] + page      # as the page sends them: the new ones too
        hs = hs[-64:]
        look_kits = rnd.choice(looks[w]); mine = [x for g in L.GROUPS for x in look_kits[g]]
        groups = [g for g in L.GROUPS if rnd.random() < .6]; is_own = rnd.random() < .4; bare = rnd.random() < .4
        try: got = H.entries(w, es); err = None
        except fl.FeatureError as e: err = str(e); detail = getattr(e, 'detail', '')
        bad_entry = lambda s: next((H.parse(e['hash'])[0] for e in es if H.parse(e['hash']) and '%08x' % H.parse(e['hash'])[0] in s), None)
        kits = ['%08x' % (H.parse(e['hash']) or (0,))[0] for e in es]
        # where Ace stops earlier on purpose: at the first child piece, bare layer or version code, if SaveGarage has not refused before it
        stop = None
        for i, e in enumerate(es[:32] if len(es) <= 32 else []):
            k = kits[i]
            name = 'child_piece' if k in CHILD else 'bare_body' if k in BARE[w] else 'version_code' if k in CODES else None
            if name:
                try: before = H.entries(w, es[:i]) if i else []
                except fl.FeatureError: break
                if e['part'] not in H.WHO_PARTS[w] or 'slot' in e and (e['part'] != 'piece' or e['slot'] not in H.SLOTS): break
                stop = name, k; break
        if stop: out = 'e%d %s %d' % ({'child_piece': 7, 'version_code': 8, 'bare_body': 10}[stop[0]], stop[1], WHATS.index((H.known(w, stop[1]) or {}).get('what'))); seen[stop[0]] += 1
        elif err:
            seen['bad_request_detail'] += err == 'hash_bad'
            code = {'bad_request': 1, 'hash_bad': 2, 'hash_wrong_part': 3, 'hash_other_body': 4, 'hash_unknown': 5}[err]; seen[err] += 1
            k = detail[:8] if code >= 3 else '00000000'
            out = 'e%d %s %d' % (code, k, WHATS.index((H.known(w, k) or {}).get('what')) if code >= 3 else 0)
            if code == 3: assert detail == '%s:%s' % (k, WHATS[int(out.split()[2])])
        else:
            seen['taken'] += 1
            H_ = H._hashes(w, hs)
            r, o = H.record(w, look, got, H_), H.worn(w, on, got, H_, bare)
            seen['no_face'] += not H.face_ok(w, r, got)
            pr = {**{g: look_kits[g] for g in L.GROUPS}, 'id': 'own' if is_own else 'x', 'hashes': H_}
            out = 'e0 ' + ''.join('%d,%s,%s,%s,%d;' % (PARTS.index(e['part']), e['kit'], slot_text(e['slot']), slot_text(e['state']), e['anyway']) for e in got)
            assert all(e['known'] == (not e['anyway']) for e in got)
            out += ' %s %s %s %s %s same same' % (txt(r), txt(o), 'f' if H.face_ok(w, r, got) else '-', txt(L.hashes_out(w, look, pr, groups)), txt(L.hashes_out(w, on, pr, groups, worn=True)))
        q.append('L %s %s %s %s %s %d %s %d %d' % (w, ''.join('%d,%s,%s,%s,%d;' % (PARTS.index(e['part']), text_hex(e['hash']), e.get('slot', '-'), e.get('state', '-'), e['anyway']) for e in es) or ';'.replace(';', ''),
                 txt(look), txt(on), ''.join('%s,%d,%s;' % (h[0], PARTS.index(h[1]), h[2] if len(h) == 3 else '-') for h in hs) or ';', bare, txt(mine), sum(1 << L.GROUPS.index(g) for g in groups), is_own))
        want.append(('list %d: %s %s earlier %s bare %d' % (len(q), w, es[:4], hs[:6], bare), out))
    for (what, w), got, line_ in zip(want, ask(q), q):
        # Ace's way back is only asked for lists as the game keeps them: every piece once
        if w.endswith(' same same'):
            seen['taken off again'] += 1
            for at, tag in ((3, 'LOOK:'), (4, 'WORN:')):
                ids = [x[:8] for x in line_.split(' ')[at].strip(';').split(',') if x]
                if len(set(ids)) < len(ids): got = re.sub(tag + '\\S+', 'same', got); seen['with doubles'] += 1
        compare(bad, what, w, got)
    seen['by_spot'] = OTHER_SPOT['n']; seen['other_colour'] = OTHER_COLOUR['n']
    return len(q), bad, seen


def rest(_):
    """is_version() as it is, the texts of the page, the slots piece_slot() takes"""
    engine(); rnd = random.Random(5); bad = []; n = 0
    for k in rnd.sample(sorted(CODES), 60) + rnd.sample(sorted(L.CUSTOM_CACHE), 20) + ['%08x' % rnd.randrange(2**32) for _ in range(40)]:
        n += 1; compare(bad, 'is_version ' + k, str(H.PLAIN_IS_VERSION(k)), str(k in CODES))
    parts, whats, slots, states = T.page_texts()
    compare(bad, 'texts', (''.join(parts[p] + '|' for p in PARTS) + ''.join(whats[x] + '|' for x in WHATS[1:])).replace('olour', 'olor') + (''.join('%s=%s|' % x for x in slots + states)), ask(['T'])[0])
    ks = rnd.sample(sorted(L.CUSTOM_CACHE), 1500) + rnd.sample(['%08x' % h for h in items.ITEMS], 1500)
    q = [(k, s) for k in ks for s in SLOTS]
    for (k, s), got in zip(q, ask(['C lucia 8 %s %s' % (s, ('0x' + k).encode().hex()) for k, s in q])):
        n += 1; compare(bad, 'piece_slot %s %s' % (k, s), slot_text(H.piece_slot(k, s)), got.split('|')[11])
    return n + 1, bad, {}


def work(job): return (job[0],) + globals()[job[0]](job[1])


def main():
    if not os.path.isdir(ACE + 'ref/save-garage/engine'): print('diff_test: skipped, ref/save-garage is not here'); return 0
    t0 = time.time(); d = open(TABLE, 'rb').read(); at, n = (int.from_bytes(d[24 + i:28 + i], 'little') for i in (0, 4))
    ks = ['%08x' % int.from_bytes(d[at + 24 * i:at + 24 * i + 4], 'little') for i in range(n)]; cut = 6
    jobs = [('pieces', ks[i::cut]) for i in range(cut)] + [('texts', s) for s in (1, 2)] + [('lists', s) for s in (11, 12, 13, 14)] + [('rest', 0)]
    count, bad, seen = collections.Counter(), [], collections.Counter()
    with mp.Pool(min(len(jobs), max(2, (os.cpu_count() or 4) - 2)), maxtasksperchild=1) as pool: # engine() changes the modules: one job per process
        for name, n, b, s in pool.imap_unordered(work, jobs): count[name] += n; bad += b; seen.update(s)
    print('  compared:', dict(count)); print('  lists:', {k: v for k, v in seen.items() if k not in ALLOWED})
    for k, v in ALLOWED.items():
        print('  allowed %s: %d' % (k, seen[k]))
        if not seen[k]: bad.append('the allowed difference %s never came up' % k)
    for b in bad[:12]: print('DIFFERENT', b)
    print('diff_test: %d compared, %d different, %.0f s' % (sum(count.values()), len(bad), time.time() - t0))
    return bool(bad)


if __name__ == '__main__': sys.exit(main())
