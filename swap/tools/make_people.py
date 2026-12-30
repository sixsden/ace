# Builds swap/src/people_data.inc: every person Ace can swap to, one row per person AND variant, and what each kit is.
# Based on Save Garage by NotHGM (https://github.com/NotHGM/save-garage), GPL-3.0; model names from VANTA 11.20 (GPL-3.0).
# Reads ref/ and the item list's left-out-body.tsv, and asks SaveGarage's own functions, so no rule is written down twice. Run: python -I -B make_people.py
import collections, csv, os, re, sys
sys.dont_write_bytecode = True
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace('\\', '/') + '/'
SG, VT = ROOT + 'ref/save-garage/', ROOT + 'ref/vanta-1120/'
sys.path[:0] = [SG + 'engine', ROOT + 'catalog']
import barber as BB, charlooks as L, charlooksdata as C, charlookshash as H, charlooksnpc as G, charlooksworn as CW
import gamewardrobeitems, hairdata, items, npcoutfits as NO, npcpiecedata as D, outfitdata, storyhair as SH
import spots
OUT = ROOT + 'swap/src/people_data.inc'
WHO = ('lucia', 'jason')
M = (1 << 64) - 1
hx = lambda x: '%08x' % x if isinstance(x, int) else x


def murmur64(s):                                   # MurmurHash3 x64 128, low half, seed 0: the game's 64-bit model key
    rot = lambda x, r: ((x << r) | (x >> (64 - r))) & M
    def mix(k):
        k ^= k >> 33; k = k * 0xff51afd7ed558ccd & M; k ^= k >> 33; k = k * 0xc4ceb9fe1a85ec53 & M; return k ^ (k >> 33)
    b = s.lower().encode(); c1, c2 = 0x87c37b91114253d5, 0x4cf5ad432745937f; h1 = h2 = 0; n = len(b) // 16
    for i in range(n):
        k1 = int.from_bytes(b[i*16:i*16+8], 'little'); k2 = int.from_bytes(b[i*16+8:i*16+16], 'little')
        h1 ^= rot(k1 * c1 & M, 31) * c2 & M; h1 = (rot(h1, 27) + h2) * 5 + 0x52dce729 & M
        h2 ^= rot(k2 * c2 & M, 33) * c1 & M; h2 = (rot(h2, 31) + h1) * 5 + 0x38495ab5 & M
    t = b[n*16:]; k1 = int.from_bytes(t[:8], 'little'); k2 = int.from_bytes(t[8:], 'little')
    if len(t) > 8: h2 ^= rot(k2 * c2 & M, 33) * c1 & M
    if t: h1 ^= rot(k1 * c1 & M, 31) * c2 & M
    h1 ^= len(b); h2 ^= len(b); h1 = h1 + h2 & M; h2 = h2 + h1 & M
    h1 = mix(h1); h2 = mix(h2); return h1 + h2 & M


def joaat(s):
    h = 0
    for c in s.lower().encode(): h = (h + c) * 1025 & 0xffffffff; h ^= h >> 6
    h = h * 9 & 0xffffffff; h ^= h >> 11; return h * 32769 & 0xffffffff


assert murmur64('s_f_x_pg_stripclubdancers_00') == 0x56b067bc55b53e42 and joaat('s_f_x_pg_stripclubdancers_00') == 0x77958696
read = lambda p: open(p, encoding='utf-8', errors='replace').read()
# SaveGarage knows 393 people by a one-way 32-bit number only. The game wants the 64-bit key of the name: look the names up.
names = set(re.findall(r'^([a-z]\w+)', read(VT + 'plugins/vanta_people.txt'), re.M))
for f in ('npclibrary.py', 'charlooks.py'): names |= set(re.findall(r'\b[a-z]\w+_\w+\b', read(SG + 'engine/' + f)))
BY_JOAAT = {}
for n in sorted(names): BY_JOAAT.setdefault(joaat(n), n)
BY_KEY = {murmur64(n): n for n in names}
adult = read(VT + 'source/src/people_adult.inc')
CHILD_MODELS = {int(x, 16) for x in re.findall(r'0x([0-9A-Fa-f]{16})', adult[adult.index('CHILD_MODELS['):])}
z = re.search(r'\bCHILD_ITEMS\s*\[[^\]]*\]\s*=\s*\{(.*?)\};', read(VT + 'source/src/zrox_tables.hpp'), re.S).group(1)
CHILD_KITS = set(re.findall(r'0x([0-9a-f]{8})', z.lower()))

# Genitals and pubic hair never come with a person (catalog/bare.py names them). The one bare layer that may is the skin: Vicki brings her own for Lucia's
with open(ROOT + 'catalog/generated/left-out-body.tsv', encoding='utf-8', newline='') as f:
    NAKED = {r['id'] for r in csv.DictReader(f, delimiter='\t') if r['why'] in ('genitals', 'pubic hair') or 'genitals' in r['why']}
assert len(NAKED) > 20

# Seven people bring two bodies in Save Garage: their wardrobe has two outfits that are only a body. Both have the same skin, and one person has one body.
# The first one of Save Garage's list stays, these don't come
SECOND_BODY = {('lucia', 'swamp_witch'): ('a6577e3d', '085575a3'), ('jason', 'andres_deleon'): ('bd301170', '566682c8'), ('jason', 'dj_tipdollaz'): ('8669b4b1', 'b54c5b99'),
    ('jason', 'donnie'): ('2bf65238', '2199dbd1'), ('jason', 'burim'): ('bd301170', '566682c8'), ('jason', 'hollow_earther'): ('8c352341', '6326fdcb'),
    ('jason', 'liquid_wilson'): ('8669b4b1', 'b54c5b99')}

# ---- the looks
page = L.read(b'')['presets']
lib = L.library()
spots.refile(L)                                    # a tattoo on the leg goes with the body, lipstick with the face
raw = {**L.PRESETS, **lib}
people, dropped, own = [], [], {}
for w in WHO:
    for e in page[w]:
        p = lib.get((w, e['id'])) or L.PRESETS[(w, e['id'])]
        if e['id'] == 'own': own[w] = (e, p); continue
        m = e.get('model') or p.get('model') or ''
        key = 0
        if m.startswith('0x'):                     # 16 digits: the 64-bit key itself; 8 or fewer: the old 32-bit number
            if len(m) > 10: key = int(m, 16); m = BY_KEY.get(key, '')
            else: j = int(m, 16); m = BY_JOAAT.get(j, '')
        if m: key, j = murmur64(m), joaat(m)
        elif key: j = 0
        heads = {k for k, _ in p['face'] if (C.OWN[w].get(k) or L.ROLES.get(k)) == 'head'}
        if key in CHILD_MODELS or heads & CHILD_KITS: dropped.append((w, e['id'], e['name'])); continue
        people.append((w, e, p, m, key, j, (w, e['id']) in lib))
faceless = [(w, n) for n, w in D.PEOPLE if n not in {e['name'] for x in WHO for e in page[x] if (x, e['id']) not in lib}]

# ---- the kits: what each one is, asked from SaveGarage's own functions
outfits = {}
for w, e, p, *_ in people:
    r = []
    for o in NO.of(p):
        es = H.entries(w, o['custom'])
        r.append((o['name'] or 'Usual clothes', [(x['kit'], x['state'] or L.BASE, x['slot'] or '', a if (a := NO.area(x)) in NO.AREAS else '') for x in es], len(o['missing'])))
    outfits[(w, e['id'])] = r
nk = L.NK
uni = set(C.OWN['lucia']) | set(C.OWN['jason']) | set(L.ROLES) | set(L._PRESET_KITS) | set(L.WORN_KITS) | set(L.PIECE_KITS) | set(L.ALL_CACHE)
uni |= {hx(k) for s in (items.ITEMS, L._HAIR, L._FACE, L._BEARD, hairdata.STYLES, hairdata.COLOURS, SH.STORY_STYLE_IDS, BB.ALL_STYLES, BB.LOOK_HAIR,
        BB.ALL_COLOURS, BB.BEARD_KITS, BB.BC_ITEMS, BB.BC_SUBS, BB.BROW_IDS, BB.LASH_IDS, BB.BD.ALL_BEARD_COLOURS) for k in s}
import garmentdata
uni |= {k for k in garmentdata.FOUND if L.look_piercing(k)}
uni |= {k for p in raw.values() for g in L.PARTS + ('worn', 'pieces', 'npcOutfit') for k, *_ in p.get(g) or []}
uni |= {k for r in outfits.values() for o in r for k, *_ in o[1]} | {k for ks in nk.RECORDS.values() for k in ks}
uni = sorted(k for k in uni if re.fullmatch('[0-9a-f]{8}', k))
ROLE = ['', 'head', 'eyes', 'eyecaps', 'teeth', 'brows', 'lashes', 'overlay', 'complexion', 'decal', 'hair', 'haircolour',
        'hands', 'feet', 'build', 'shape', 'tattoo', 'bodydecal', 'skinset']
GROUP = [None, 'face', 'hair', 'body', 'outfit']
KIND = [None, 'style', 'colour', 'beard', 'beardColour', 'shade', 'brows', 'lashes', 'otherColour']
SLOTS = [''] + sorted(set(H.SLOTS) | {x for a in NO.AREAS.values() for x in a})
AREA = [''] + sorted(NO.AREAS)
GAME = {hx(x) for x in gamewardrobeitems.GAME_ITEMS}
WEARS = {w: {k for o in outfitdata.OUTFITS if o['who'] == w and o.get('src') != 'modded' for k, _ in o['kits']} for w in WHO}
WEARS['jason'] |= set(L.RECIPE_KEEP[('jason', 'hitman')])   # in Jason's own records in every save the game wrote, never stored
HEADWEAR = re.compile(r'hat|cap[^e]|glass|specs|sunglass|goggle|helmet|mask|bandana|headphone|beanie|visor|beret')


def tagged(e):                                     # the piece's definition says the game never needs it stored
    e = e.decode(); t = e[e.rfind('"$0x12f85293":'):]; t = t[:t.find('"$0x9a289423"')]
    return 'a752f342' in re.findall(r'\{"\$key":"0x([0-9a-f]{8})"', t)


FLAGS = ('Worn Piece ShopPiercing Piercing Preset StyleL StyleJ StyleKitL StyleKitJ SafeL SafeJ Tagged HasDef Headwear '
         'Clothing ForL ForJ KeepL KeepJ KeepConfirmed Drawn').split()
def kit_row(k):
    e = items.ITEMS.get(int(k, 16)) or {}; d = L.CUSTOM_CACHE.get(k); fam = NO.family(k); f = set()
    def put(n, on):
        if on: f.add(n)
    put('Worn', k in L.WORN_KITS); put('Piece', k in L.PIECE_KITS); put('ShopPiercing', L.shop_piercing(k)); put('Piercing', L.look_piercing(k))
    put('Preset', k in L._PRESET_KITS); put('Tagged', d is not None and tagged(d)); put('HasDef', d is not None)
    put('Headwear', NO.covers(k) in ('hat', 'glasses', 'mask') or bool(HEADWEAR.match(fam))); put('Clothing', e.get('k') == 'clothing')
    put('KeepConfirmed', k in L.KEEP_KITS); put('Drawn', k in L.ALL_CACHE)
    for w, x in (('lucia', 'L'), ('jason', 'J')):
        put('Style' + x, (L.ROLES.get(k) or C.OWN[w].get(k)) == 'hair' or SH.is_style(int(k, 16))); put('StyleKit' + x, L.is_style_kit(w, k))
        put('Safe' + x, k in GAME or k in C.OWN[w] or k in WEARS[w]); put('For' + x, items.WHO_CODE[w] in (e.get('c') or '')); put('Keep' + x, k in L.OWN_KEEP[w])
    s = e.get('s') or ''
    return [int(k, 16), sum(1 << FLAGS.index(x) for x in f), ROLE.index(C.OWN['lucia'].get(k) or ''), ROLE.index(C.OWN['jason'].get(k) or ''),
            ROLE.index(L.ROLES.get(k) or ''), GROUP.index(L.group_of('lucia', k)), GROUP.index(L.group_of('jason', k)),
            GROUP.index(L._PRESET_KITS.get(k)), KIND.index(L._bkind('lucia', k)), KIND.index(L._bkind('jason', k)),
            ROLE.index(L.grooming('lucia', k) or ''), ROLE.index(L.grooming('jason', k) or ''), SLOTS.index(s) if s in SLOTS else 0]


rows = [kit_row(k) for k in uni]
at = {k: i for i, k in enumerate(uni)}
state = {L.BASE: 0}
pool, lists = [], {}
def ref(xs):                                       # one shared pool; equal lists are kept once
    t = tuple(at[k] << 8 | state.setdefault(s, len(state)) for k, s in xs)
    if t not in lists: lists[t] = len(pool); pool.extend(t)
    return '{%d,%d}' % (lists[t], len(t))
q = lambda s: '"%s"' % s.replace('\\', '\\\\').replace('"', '\\"')
base_kits = lambda ks: [(k, L.BASE) for k in ks]
KINDS = ['HandMade', 'Cast', 'People', 'Library', 'NoHead', 'Own']
wear_rows, wear_pool, out = [], [], []
used = collections.Counter()
def shown_name(w, n):                              # "young" is the game's word for grown people too, but beside a name it reads like a child
    n = n.replace(', young)', ')'); used[w, n] += 1
    return n if used[w, n] < 2 or n in same[w] else '%s %d' % (n, used[w, n])
same = {w: {n for n, c in collections.Counter(e['name'] for x, e, *_ in people if x == w).items() if c > 1} for w in WHO}      # these are told apart by the menu
faces_of = collections.Counter((w, m or j) for w, e, p, m, key, j, il in people if re.search(r'_face\d+$', e['id']))
def person(w, e, p, m, key, j, inlib):
    pid = e['id']
    kind = 'Own' if pid == 'own' else 'Library' if inlib else 'NoHead' if p.get('rawworn') else 'HandMade' if not e.get('gen') else 'People' if e.get('kind') == 'people' else 'Cast'
    st = 2 if e.get('tested') else 1 if e.get('playerConfirmed') or (w, pid) == ('jason', 'hitman') else 0
    f = [n for n, on in (('Clothes', p.get('cw') or p.get('pieces')), ('Confirmed', p.get('confirmed')), ('Community', p.get('community')), ('WholeSave', p.get('cw')),
         ('Recipe', L.recipe_of(p)), ('KeepsNothing', pid == 'own' or p.get('src') in ('own', 'story')), ('RawWorn', p.get('rawworn')),
         ('FaceOnly', e.get('faceOnly') or e.get('kind') == 'people'), ('SkinUnsure', e.get('skinUnsure')), ('OwnSkinChoice', L.own_skin_strips(p))) if on]
    v = re.search(r'_(face|hair)(\d+)$', pid)
    face = int(v.group(2)) if v and v.group(1) == 'face' else 1 if faces_of[(w, m or j)] and not inlib else 0
    hair = int(v.group(2)) if v and v.group(1) == 'hair' else 0
    first = len(wear_rows)
    for name, es, missing in outfits.get((w, pid), []):
        wear_rows.append('{%s,%d,%d,%d}' % (q(name), len(wear_pool), len(es), missing))
        wear_pool.extend('{%d,%d,%d}' % (at[k] << 8 | state.setdefault(s, len(state)), SLOTS.index(sl), AREA.index(a)) for k, s, sl, a in es)
    if pid != 'own': p = {**p, **{g: [x for x in p.get(g) or [] if x[0] not in NAKED] for g in ('face', 'hair', 'body', 'outfit', 'worn', 'pieces')}}
    if two := SECOND_BODY.pop((w, pid), None):
        assert sum(x[0] in two for x in p['body']) == 2, pid
        p = {**p, **{g: [x for x in p.get(g) or [] if x[0] not in two] for g in ('body', 'outfit', 'worn', 'pieces')}}
    slots = L.LOOK_PIECES.get((w, pid), {}).get('slots', ())
    out.append('{%s,%s,%s,0x%016xull,0x%08x,Who::%s,PersonKind::%s,%d,%d,%d,%s,%s,%s,%s,%s,%s,%s,%d,%d,%d}' % (
        q(pid), q(shown_name(w, e['name'])), q(m), key, j, w.title(), kind, st, face, hair, '|'.join('kP' + x for x in f) or '0',
        ref(p['face']), ref(p['hair']), ref(p['body']), ref(p.get('outfit') or [] if p.get('cw') else []), ref(p.get('worn') or []), ref(p.get('pieces') or []),
        SLOTS.index(slots[0]) if slots else 0, first, len(wear_rows) - first))
for w in WHO: person(w, *own[w], '', 0, 0, False)
for x in people: person(*x)
assert not SECOND_BODY
rec = nk.RECORDS; rp = L.RECIPE_PIECES[('jason', 'hitman')]
recipe = ['{0x%s,%s}' % (s, ref(base_kits(rec[s]))) for s in (nk.BASE, nk.COPY, nk.STORY, nk.ACTIVE)]
pieces = ref([tuple(x) for x in rp['kits']]); pslots = ','.join(str(SLOTS.index(x)) for x in rp['slots'].values())
assert len(state) < 256 and len(uni) < 1 << 24 and {k for k, *_ in L.DROP_OWN_KEEP} == {'lucia'}


def table(decl, xs, per):
    return decl + ' = {\n' + ''.join(','.join(xs[i:i + per]) + ',\n' for i in range(0, len(xs), per)) + '};\n'


t = '''// Made by swap/tools/make_people.py. Do not edit.
// Based on Save Garage by NotHGM (https://github.com/NotHGM/save-garage), version %s, GPL-3.0 with the terms in swap/NOTICE.
// Model names found with VANTA 11.20's people list (GPL-3.0). This is a changed version, not the official Save Garage.
''' % '1.69.1'
t += 'enum KitFlag : uint32_t { ' + ', '.join('k%s = 1u << %d' % (n, i) for i, n in enumerate(FLAGS)) + ' };\n'
t += table('constexpr uint32_t kSlots[]', ['0x' + (x or '0') for x in SLOTS], 12)
t += '// areas: ' + ' '.join('%d=%s' % x for x in enumerate(AREA)) + '\n'
t += table('constexpr uint32_t kAreaSlots[]', ['0x%x' % sum(1 << SLOTS.index(s) for s in NO.AREAS.get(a, ())) for a in AREA], 12)
t += table('constexpr uint32_t kStates[]', ['0x' + s for s in state], 12)
t += table('constexpr KitRow kKits[]', ['{0x%08x,0x%x,%s}' % (r[0], r[1], ','.join(map(str, r[2:]))) for r in rows], 4)
t += table('constexpr uint32_t kPool[]', ['0x%x' % x for x in pool], 20)
t += table('constexpr WearPiece kWearPieces[]', wear_pool, 10) + table('constexpr WearRow kWears[]', wear_rows, 6)
t += table('constexpr Person kPeople[]', out, 1)
t += table('constexpr RecipeRow kRecipe[]', recipe, 4) + 'constexpr ListRef kRecipePieces = %s;\nconstexpr uint8_t kRecipePieceSlots[] = {%s};\n' % (pieces, pslots)
t += table('constexpr uint32_t kOutfitSlots[]', ['0x%08x' % x for x in sorted(L.OUTFIT_SLOTS)], 6)
t += table('constexpr Faceless kFaceless[]', ['{%s,Who::%s}' % (q(n), w.title()) for w, n in faceless], 4)
open(OUT, 'w', encoding='utf-8', newline='\n').write(t)
print('people', len(people), dict(collections.Counter(x[0] for x in people)), 'kits', len(uni), 'pool', len(pool), 'states', len(state), 'bytes', len(t.encode()))
print('left out (child):', dropped); print('clothes only:', len(faceless))
nokey = [(w, e['id']) for w, e, p, m, key, j, il in people if not key]
print('no 64-bit model key:', nokey, 'key but no name:', sum(1 for x in people if x[4] and not x[3]))
