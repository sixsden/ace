# Compares share/ with SaveGarage's own functions (ref/save-garage, read only, no save file is opened).
#   python -I -B test/diff_test.py build/share_tool.exe [scale]
import ast, collections, csv, os, random, re, subprocess, sys
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__)).replace('\\', '/')
ROOT = os.path.dirname(os.path.dirname(HERE)) + '/'
REF = ROOT + 'ref/save-garage/'
sys.path[:0] = [REF + 'engine']
import charlooks as L, charlooksdata as C, equip, featurelib as fl, garmentdrops, items, moddedlooks, npcdress as N, outfitdata as D, outfiteditor as O, outfitshare as S
SCALE = float(sys.argv[2]) if len(sys.argv) > 2 else 1.0
WHO, BASE = ('lucia', 'jason'), '44e21c90'
R = random.Random(20261227)
tool = subprocess.Popen([sys.argv[1], ROOT + 'hash/generated/ace-hash.bin', ROOT + 'catalog/generated/ace-items.bin'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, encoding='utf-8')
counts, bad = collections.Counter(), []


def ask(*words):
    tool.stdin.write(' '.join(str(w) for w in words) + '\n'); tool.stdin.flush()
    a = tool.stdout.readline()
    if not a: raise SystemExit('the tool stopped at: ' + ' '.join(map(str, words))[:3000])
    return a.split()
def same(name, a, b, *info):
    counts[name] += 1
    if a != b and len(bad) < 12: bad.append((name, a, b, *info))
    elif a != b: bad.append(name)
join = lambda kits: ','.join('%s.%s' % (k, s) for k, s in kits) or '-'
split = lambda t: [] if t == '-' else [tuple(x.split('.')) for x in t.split(',')]
n = lambda x: max(1, int(x * SCALE))


# ---- all outfits SaveGarage knows, and every code printed anywhere in ref/
def corpus():
    out = [(o['who'], [tuple(k) for k in o['kits']], 'bundled') for o in D.OUTFITS]
    out += [(k['who'], [tuple(x) for x in k['kits']], 'modded') for k in moddedlooks.LOOKS if k.get('kits')]
    for p in L.PRESETS.values():
        if p.get('outfit'): out.append((p['who'], [tuple(x) for x in p['outfit']], 'npc'))
    return [(w, list({k: (k, s) for k, s in reversed(ks)}.values())[::-1][:60], src) for w, ks, src in out if ks]
def codes_in_ref():
    found = set()
    for base, dirs, files in os.walk(ROOT + 'ref'):
        for f in files:
            if f.endswith(('.py', '.md', '.js', '.mjs', '.json', '.txt', '.cpp', '.hpp', '.inc')):
                try: t = open(os.path.join(base, f), encoding='utf-8', errors='replace').read()
                except OSError: continue
                found |= set(re.findall(r'SG[12]-[LJ]-[0-9A-Za-z*~$=.\-]{8,}', t)) | set(re.findall(r'SGBODY1-[0-9a-f.]{8,}', t)) | set(re.findall(r'SGV[12]-[0-9A-Za-z*~$=.\-]{8,}', t))
    return sorted(found)
def pxrp():                                  # the codes players posted, from SaveGarage's own test
    tree = ast.parse(open(REF + 'tests/test_outfit_share_chat.py', encoding='utf-8').read())
    return [c for _, c in ast.literal_eval(next(x.value for x in tree.body if isinstance(x, ast.Assign) and getattr(x.targets[0], 'id', '') == 'PXRP'))]
PXRP = pxrp()
OUTFITS, CODES = corpus(), codes_in_ref() + PXRP
for c in PXRP: o = S.decode(c); OUTFITS.append((o['character'], [tuple(k) for k in o['kits']], 'posted'))


# ---- 1. what is clothing, for every piece SaveGarage has ever heard of
UNI = sorted({'%08x' % i for i in items.ITEMS} | N.LOOK_CLOTHES | N.LOOK_PIECES | N.BUNDLED | N.VESTS | {'%08x' % i for i in garmentdrops.DROPPED} | set(L.SHAPE_LAYER) | set(C.OWN['lucia']) | set(C.OWN['jason']) | {'%08x' % i for i in O.ONE_BODY})
for w in WHO:
    for k in UNI + ['%08x' % R.getrandbits(32) for _ in range(500)]:
        a = ask('kind', w, k)
        same('clothes or look piece', a[:2], ['%d' % N.is_clothes(w, k), '%d' % N.is_piece(w, k)], w, k)
        same('wardrobe slot', int(a[3], 16), equip._slot_of_kit(int(k, 16)) or 0, k)


# ---- 2. an outfit goes on: SaveGarage's npcdress.plan(), run for real on made-up lists
class Now: pass
N._state = lambda t, who: ({'kits': ((0, 0), t.kits), 'ptr': {}, 'cache': None}, t.kits)
N.look_now = lambda t, who: {'pieces': []}
equip._wardrobes = lambda inv: {w: (0, []) for w in WHO}
equip._records = lambda t, who: [(int(k, 16), int(s, 16)) for k, s in t.kits]
def evidence(who, worn):                    # outfiteditor._Evidence without a save: the lists, and what is worn
    e = object.__new__(O._Evidence)
    e.who, e.t, e.states, e.story_states = who, Now(), {}, {}
    e.t.kits = worn
    for k, s in worn: e.states.setdefault(int(k, 16), set()).add(int(s, 16))
    for src, to in ((O.BUNDLED, e.states), (O.STORY, e.story_states)):
        for o in src[who]:
            for k, s in o['kits']: to.setdefault(int(k, 16), set()).add(int(s, 16))
    e.known_states = set(equip.STATES) | {x for d in (e.states, e.story_states) for v in d.values() for x in v} | {s for _, s in O.PS5_SEEN[who]} \
        | {x for _, v in O.wearstates.GAME[who].values() for x in v} | ({int(x, 16) for x in O.fursuit.HEAD_STATES} if who == 'jason' else set())
    e.rows, e.rowmap, e.owned, e.worn, e.inv_ok = [], {}, set(), set(), False
    return e
HARD = {'hides_outfit': 9, 'bad_state': 7, 'not_compatible': 4, 'not_shown': 11, 'garment_dropped': 10}
NAMES = ['none', 'unknown', 'child', 'car', 'other body', 'not clothes', 'version code', 'bad version', 'same place', 'hides', 'dropped', 'not shown', 'bare body']
fates = {}
with open(ROOT + 'catalog/generated/ace-items.tsv', encoding='utf-8', newline='') as f: # the versions of each piece, also of those SaveGarage has no data for
    VERSIONS = {r['id']: set(r['states'].split(',')) for r in csv.DictReader(f, delimiter='\t', quoting=csv.QUOTE_NONE)}
def outfit(who, worn, kits, src):
    can, after, why, preview, carry = ask('outfit', who, join(worn), join(kits))
    carry = split(carry)
    why = [(int(x[:-1]), x[-1] == '+') for x in why.split(',') if x]
    after = split(after)
    ev, put, slots = evidence(who, worn), [], []
    for (k, s), (y, on) in zip(kits, why):
        fates.setdefault(src, collections.Counter())[NAMES[y]] += 1
        g = int(k, 16)
        try: codes = set(ev.garment(g, int(s, 16), allow=True))
        except fl.FeatureError: codes = set()
        hard = {HARD[c] for c in codes if c in HARD}
        if y in (0, 1, 8) and hard == {7} and s in VERSIONS.get(k, ()): counts['  a version only the item list knows'] += 1
        elif y in (0, 1, 8): same('SaveGarage has nothing against it', hard, set(), who, k, s, y)
        elif y in (7, 9, 10, 11): same('refused for the same reason', hard, {y}, who, k, s)
        elif y == 4 and not hard: counts['  made for the other body, only the hash list knows'] += 1
        clash = O.slot_clash(slots + [(g, equip._slot_of_kit(g))])
        if on: same('one piece a slot', clash, False, who, k); slots.append((g, equip._slot_of_kit(g))); put.append((k, s))
        if y == 8: same('really the same slot', clash, True, who, k)
    if can == '2': return 0
    # The pieces Ace puts on that SaveGarage calls part of a look: plan() would leave them where they are
    if any(N.is_piece(who, k) for k, _ in put) or any(k in dict(worn) and not N.is_clothes(who, k) for k, _ in put): counts['  not compared: a piece SaveGarage never writes over a look'] += 1; return 0
    # what npcdress does not call clothes but the hash list does would stay on in SaveGarage: only lists without one compare
    if any(not N.is_clothes(who, k) and ask('kind', who, k)[2] == '0' for k, _ in worn): counts['  not compared: worn clothes only the hash list knows'] += 1; return 0
    t = Now(); t.kits = worn
    # Only the list counts here. plan() has refusals of its own, stricter about versions than the Outfit editor's import, which
    # Ace follows (compared above): they are switched off for this call.
    keep = equip.STATES, garmentdrops.DROPPED
    equip.STATES, garmentdrops.DROPPED = {int(s, 16): '' for _, s in put}, frozenset()
    try: new = N.plan(t, None, who, put, force=True)[2]
    except fl.FeatureError as e: new = None; bad.append(('SaveGarage refuses', str(e), who, join(worn), join(put)))
    finally: equip.STATES, garmentdrops.DROPPED = keep
    if new is None: return 0
    # The rule changed: the game keeps a new hat, glasses or headphones itself, outside every outfit, so Ace doesn't write
    # them into the list. Only those are missing in it, and all else stands where SaveGarage puts it
    same('only new hats, glasses and headphones are left to the game', [k for k in carry if k not in put or k[0] in dict(worn) or k in after], [], who, join(worn), join(put))
    counts['  hats, glasses and headphones left to the game'] += len(carry)
    new = [k for k in new if k not in carry]
    same('the outfit worn', *(map(sorted, (after, new)) if sorted(new) == sorted(worn) else (after, new)), who, join(worn), join(put))
    return 1
def worn_list(who):
    r, l = R.random(), []
    if r < .7: l = list(R.choice([o for o in OUTFITS if o[0] == who])[1])
    if R.random() < .5:                      # pieces of somebody's look, as a person swap leaves them
        p = R.choice([p for p in L.PRESETS.values() if p['who'] == who]); extra = [tuple(x) for x in p.get('worn') or []]
        at = R.randint(0, len(l)); l[at:at] = extra
    if R.random() < .15 and who == 'jason': l.insert(R.randint(0, len(l)), R.choice([('958612ae', BASE), ('708d30f7', 'f9c6ddd4'), ('e9b04016', BASE), ('e6303fc8', BASE)]))
    if R.random() < .3: l.insert(R.randint(0, len(l)), (R.choice(sorted(C.OWN[who])), BASE))
    return list({k: (k, s) for k, s in l}.values())
made = 0
for w, kits, src in OUTFITS:
    made += outfit(w, worn_list(w), kits, src)
CLOTHES = {w: [k for k in UNI if N.is_clothes(w, k)] for w in WHO}
STATES = sorted('%08x' % s for s in equip.STATES)
for _ in range(n(3000)):                     # mixed: other outfits' pieces, any clothes, any piece, any number, any version
    w = R.choice(WHO)
    kits = {}
    for _ in range(R.choice((1, 2, 5, 9, 15, 40))):
        r = R.random()
        k, s = R.choice(R.choice(OUTFITS)[1]) if r < .4 else (R.choice(CLOTHES[w]), BASE) if r < .8 else (R.choice(UNI), BASE) if r < .95 else ('%08x' % R.randint(1, 2**32 - 1), BASE)
        if R.random() < .1: s = R.choice(STATES)
        if R.random() < .02: s = '%08x' % R.randint(1, 2**32 - 1)
        kits.setdefault(k, s)
    made += outfit(w, worn_list(w), list(kits.items()), 'random')


# ---- 3. what is worn -> a code SaveGarage reads, with nothing to fit
for _ in range(n(3000)):
    w = R.choice(WHO)
    worn = worn_list(w)
    code, left = ask('export', w, join(worn))
    kinds = {k: ask('kind', w, k)[2] for k, _ in worn}
    want = [(k, s) for k, s in worn if kinds[k] == '0'][:60]
    for k, _ in worn:                        # Ace calls more pieces clothes than SaveGarage, never fewer, and never a look piece
        same('clothes in a code', (N.is_clothes(w, k) and kinds[k] != '0') or (N.is_piece(w, k) and kinds[k] == '0'), False, w, k)
    if not want: same('nothing to share', code, '-', w, join(worn)); continue
    if code == '-': bad.append(('no code', w, join(worn))); continue
    o = S.decode(code)
    same('exported outfit', (o['character'], [tuple(k) for k in o['kits']], o['label'], o['flag']), (w, want, 'cbe62f7c', 0), join(worn))
    fitted, notes = S.fit(o, ['cbe62f7c'], 0)
    same('nothing to fit', (fitted, list(notes)), (o, []))
    same('SaveGarage writes the same code', S.encode(w, [list(k) for k in want], 'cbe62f7c', 0), code)
    # and back on: the same outfit is "already on"
    can, after, why, _, _ = ask('outfit', w, join(worn), join(want))
    if all(x.endswith('+') for x in why.split(',') if x): same('an exported outfit is already on', sorted(split(after)), sorted(worn), w, join(worn))


# ---- 4. flag and name
for _ in range(n(3000)):
    labels = ['%08x' % R.choice((0xcbe62f7c, 1, 2, 3, R.getrandbits(32) or 1)) for _ in range(R.randint(0, 4))]
    o = {'character': 'lucia', 'kits': [['00000001', '00000001']], 'label': R.choice(labels + ['00000002', '00000009', 'cbe62f7c']), 'flag': R.choice((0, 0, 5, 7, 999))}
    slot = R.choice((0, 5, 7))
    f, notes = S.fit(o, labels, slot)
    a = ask('fit', o['label'], '%x' % o['flag'], '%x' % slot, join((x, x) for x in labels))
    same('fit', (int(a[0], 16), int(a[1], 16), int(a[2]) + int(a[3])), (int(f['label'], 16), f['flag'], len(notes)), o, labels, slot)


# ---- 5. sliders: body_shape, reset_shape and shape_now on every look SaveGarage has, and on mixed up ones
SL = L.SLIDERS
ZERO = {k for s in SL for a, k in s['opts'] if a == 0}
LOOKS = []
for p in L.PRESETS.values():
    kits = [tuple(k) for g in ('face', 'body', 'hair') for k in p.get(g) or []]
    if any(L.group_of(p['who'], k) == 'body' for k, _ in kits): LOOKS.append((p['who'], kits))
for w in WHO: LOOKS += [(w, [(k, BASE) for k in C.OWN[w]])] * 5
heads = {w: next(k for k, r in C.OWN[w].items() if r == 'head') for w in WHO}
def body(who, kits, code):
    kits = list({k: (k, s) for k, s in kits}.values())
    after, reset, back = ask('body', who, join(kits), code)
    picked = {s: k for s, k in ((L.SLIDER_KITS[k], k) for k in code[8:].split('.'))}
    pick = {s['id']: '' if picked.get(s['id'], '') in ZERO else picked.get(s['id'], '') for s in SL}
    same('body code', split(after), L.body_shape(who, kits, pick), who, join(kits), code)
    same('body reset', sorted(split(reset)), sorted(L.reset_shape(who, kits)), who, join(kits))
    now = L.shape_now(who, [(0, 0, kits)])
    want = '.'.join(now[s['id']] for s in SL if s['id'] in now)
    same('body as a code', back, 'SGBODY1-' + want if want else '-', who, join(kits))
def some_code(k): return 'SGBODY1-' + '.'.join(R.choice(s['opts'])[1] for s in (SL if k == 35 else sorted(R.sample(SL, k), key=SL.index)))
OTHER_SHAPES = [k for k in L.SHAPE_LAYER if k not in L.SLIDER_KITS]
for _ in range(n(6000)):
    w, kits = R.choice(LOOKS)
    kits = list(kits)
    if not any(L.is_head(w, k) for k, _ in kits): kits.insert(0, (heads[w], BASE))
    if R.random() < .3: R.shuffle(kits)
    for _ in range(R.choice((0, 0, 1, 3, 12))): kits.insert(R.randint(0, len(kits)), (R.choice(R.choice(SL)['opts'])[1] if R.random() < .8 else R.choice(OTHER_SHAPES), BASE))
    body(w, kits, some_code(R.choice((1, 1, 2, 5, 12, 35))))
    s = R.randrange(35); step = R.randrange(-1, len(SL[s]['opts']))
    kits = list({k: (k, x) for k, x in kits}.values())
    kit = '' if step < 0 or SL[s]['opts'][step][1] in ZERO else SL[s]['opts'][step][1]
    same('one slider', split(ask('slider', w, join(kits), s, step)[0]), L.body_shape(w, kits, {SL[s]['id']: kit}), w, join(kits), s, step)


# the app's list has the same sliders and steps, in another order: the header says to go by id
APP = {i.lower(): [round(float(v), 1) for v in vs.replace('f', '').split(',')] for i, vs in re.findall(r'0x([0-9A-Fa-f]{8})U?, \d+, \{([^}]*)\}', open(ROOT + 'app/src/sliders.inc', encoding='utf-8').read())}
same("the app's sliders by id", APP, {s['id']: [a for a, _ in s['opts']] for s in SL})


# ---- 6. which code is it
# 0 nothing, 1 outfit, 2 body, 3 car, 4 hash, 5 another Save Garage code, 6 broken
def look(text): return ask('look', text.encode('utf-8', 'replace').hex() or '-')
import vehicleshare as V
def reference(text):
    try: o = S.decode(text); return 1, [tuple(k) for k in o['kits']]
    except fl.FeatureError: return 0, []
seen_codes = collections.Counter()
for code in CODES:
    if code.startswith('SGBODY1'):
        ks = code[8:].strip('.').split('.')
        ok = all(k in L.SLIDER_KITS for k in ks) and len({L.SLIDER_KITS[k] for k in ks}) == len(ks) if all(ks) else False
        if ok: same('body codes in ref/', look(code)[0], '2', code); seen_codes['body'] += 1
        continue
    if code.startswith('SGV'):
        try: V.decode(code); ok = True
        except Exception: ok = False
        a = look(code)
        same('car codes in ref/', a[0], '3' if ok else '6', code); seen_codes['car' if ok else 'broken'] += 1
        same('a car says it is not in Ace yet', 'Cars are not in Ace yet.' in bytes.fromhex(a[2]).decode(), True)
        if ok: same('a car in a message', look('Look at this:\n`' + code + '`\nnice')[0], '3', code)
        continue
    for text in (code, 'Code: ' + code, 'my outfit\n```\n' + code + '\n```\nenjoy', '**' + code + '**', '> ' + code, code.lower(), code[:-1], code[:20]):
        ok, kits = reference(text)
        a = look(text)
        seen_codes['outfit' if ok else 'broken'] += 1
        same('outfit codes in ref/', (a[0], split(a[1])), ('1' if ok else '6', kits), text)
cars = 0
for mh in V.g.MODELS:                        # every car SaveGarage knows, with its own parts
    for _, _, words in list(V.bases(mh))[:4]:
        car = {'model': '%08x' % mh, 'preset': '00000000', 'name': ['00000000'] * 2, 'plate': 'BOB  RU\0', 'words': ['%08x' % x for x in dict.fromkeys(words) if x not in (0, 0xffffffff)], 'rows': []}
        code = V.encode(car)
        for text in (code, 'My car: ' + code, '```\n' + code + '\n``` have fun', '**' + code + '**'):
            a = look(text); cars += 1
            says = bytes.fromhex(a[2]).decode()
            same('car codes', (a[0], says.endswith(' %d part%s. Cars are not in Ace yet.' % (len(car['words']), '' if len(car['words']) == 1 else 's'))), ('3', True), text, says)
        same('half a car code', look(code[:len(code) // 2])[0], '6', code)
for _ in range(n(1500)):                     # damaged ones: what SaveGarage reads is read, the rest is called broken
    w, kits, _src = R.choice(OUTFITS)
    t = list('SG2 outfit ' + S.encode(w, [list(k) for k in kits], 'cbe62f7c', 0) if R.random() < .5 else S.encode(w, [list(k) for k in kits], 'cbe62f7c', 0))
    for _ in range(R.choice((0, 1, 2))):
        i = R.randrange(len(t))
        if R.random() < .5: t[i] = R.choice('0Zz-_ *\nx')
        else: del t[i]
    ok, got = reference(''.join(t))
    a = look(''.join(t))
    if ok: same('damaged outfit codes', (a[0], split(a[1])), ('1', got), ''.join(t))
    else: same('damaged outfit codes', a[0] in '046', True, ''.join(t), a)
for text, want in (('0x809A989F', 4), ('809a989f', 4), ('hello', 0), ('see you at 8', 0), ('', 0), ('SGP3-abc', 5), ('SGT3.abc', 5), ('SG2-L-', 6), ('SGBODY1-', 6), ('SGBODY1-00000000', 6), ('SGV2-x', 6)):
    a = look(text)
    same('other texts', int(a[0]), want, text)
    same('always a sentence', a[2] != '-', True, text)

tool.stdin.close(); tool.wait()
for k, v in counts.items(): print('%8d  %s' % (v, k))
print('outfits compared with npcdress.plan():', made, ' outfits known:', len(OUTFITS), ' codes found in ref/:', dict(seen_codes))
for src, c in fates.items(): print('  pieces of', src, 'outfits:', dict(c.most_common()))
if bad:
    print(len(bad), 'DIFFERENCES'); [print('  ', str(b)[:1500]) for b in bad[:12]]
    sys.exit(1)
print('no differences')
