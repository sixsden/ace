"""Builds Ace's item index: one row per known item, with a plain name, a tab, a kind and an honest save label.

Step 1  the pieces, names and groups the older sources give (the same rules as in version 2 of the file), and the labels
Step 2  the game's own definitions sort, name and correct them (sorting.py), then better names, missing versions and the scan
Reads   sources/vanta-catalog.jsonl, sources/catalog-draft.json, ref/save-garage/engine, ref/vanta-1120 (child model list, people names,
        drawing data), ref/vicehook/src/stockpeds.h, swap/src/people_data.inc, evidence/ (evidence/scan/ is where the in-game scan plugs in: scan.py)
Writes  generated/ace-items.bin          what the plugin loads (read by items.cpp)
        generated/ace-items.tsv          the same rows as text, written from the source rows and not from the .bin
        generated/waiting-for-scan.tsv   ids somebody has seen that cannot be offered yet, with where each comes from and why it waits
        generated/left-out.tsv           pieces of children, or in doubt: never listed
        generated/left-out-body.tsv      the bare body itself (bare.py): never listed either
        generated/queries.tsv            searches with the right answers, for the test
        generated/counts.json            the counts in README.md
Run     python -I -B catalog/build_items.py [--out folder] [--scan folder]        (rules for the labels: README.md)"""
import collections, csv, json, pathlib, re, struct, sys, time, unicodedata, zlib
sys.dont_write_bytecode = True
sys.stdout.reconfigure(encoding='utf-8')
T0 = time.time()
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from root import ACE  # noqa: E402
option = lambda name, default: pathlib.Path(sys.argv[sys.argv.index(name) + 1]) if name in sys.argv else default
OUT, SCAN = option('--out', HERE / 'generated'), option('--scan', HERE / 'evidence/scan')
SG = ACE / 'ref/save-garage/engine'
sys.path.insert(0, str(SG))
import barberdata as BD, charlooks as CL, charlooksadd as CA, charlooksdata as CD, charlooksnpc as CN  # noqa: E402
import equip as EQ, garmentdrops as GD, gamewardrobeitems as GW, npclibrary as NL, npcpiecedata as PD  # noqa: E402
import charlookshash as CH, npcpieces as NP, outfitdata as OD  # noqa: E402
import access, bare, children, drawings, scan, search, sorting  # noqa: E402
C, DD = collections.Counter, collections.defaultdict
BASE = '44e21c90'
h8 = lambda x: '%08x' % x if isinstance(x, int) else x.lower()

# ---------------------------------------------------------------- kinds: source category -> tab, list name, one of them
TABS = ('Clothing', 'Hair', 'Tattoos', 'Body', 'Nails', 'Other')
KINDS = {
    'T-Shirts & Tops': (0, 'T-shirts and tops', 'Top'), 'Shirts': (0, 'Shirts', 'Shirt'), 'Sweatshirts': (0, 'Sweatshirts', 'Sweatshirt'),
    'Hoodies': (0, 'Hoodies', 'Hoodie'), 'Jackets & Coats': (0, 'Jackets and coats', 'Jacket'), 'Vests & Gilets': (0, 'Vests', 'Vest'),
    'Dresses & Jumpsuits': (0, 'Dresses and jumpsuits', 'Dress'), 'Coveralls & Unitards': (0, 'Coveralls', 'Coverall'),
    'Pants': (0, 'Pants', 'Pants'), 'Shorts': (0, 'Shorts', 'Shorts'), 'Skirts': (0, 'Skirts', 'Skirt'), 'Leggings': (0, 'Leggings', 'Leggings'),
    'Bras & Bikini Tops': (0, 'Bras and bikini tops', 'Bra or bikini top'),
    'Bikini Bottoms & Leggings': (0, 'Underwear and bikini bottoms', 'Underwear or bikini bottom'),
    'Bodysuits & Swimsuits': (0, 'Swimsuits and bodysuits', 'Swimsuit'), 'Shoes': (0, 'Shoes', 'Shoes'), 'Socks': (0, 'Socks', 'Socks'),
    'Hats & Caps': (0, 'Hats and caps', 'Hat'), 'Helmets': (0, 'Helmets', 'Helmet'), 'Masks': (0, 'Masks', 'Mask'), 'Glasses': (0, 'Glasses', 'Glasses'),
    'Headphones & Earbuds': (0, 'Headphones', 'Headphones'), 'Necklaces & Chains': (0, 'Necklaces and chains', 'Necklace'),
    'Watches': (0, 'Watches', 'Watch'), 'Bracelets': (0, 'Bracelets', 'Bracelet'), 'Rings': (0, 'Rings', 'Ring'), 'Gloves': (0, 'Gloves', 'Gloves'),
    'Bags': (0, 'Bags', 'Bag'), 'Body Armor': (0, 'Body armor', 'Body armor'), 'Outfits & Uniforms': (0, 'Outfits and uniforms', 'Outfit piece'),
    'Accessories (unsorted)': (0, 'Accessories', 'Accessory'),
    'Hairstyles': (1, 'Hairstyles', 'Hairstyle'), 'Hair Color': (1, 'Hair colors', 'Hair color'), 'Facial Hair': (1, 'Beards', 'Beard'),
    'Facial Hair & Brow Color': (1, 'Beard and brow colors', 'Beard or brow color'), 'Eyebrows': (1, 'Eyebrows', 'Eyebrows'),
    'Body Hair': (1, 'Body hair', 'Body hair'),
    'Shop tattoos': (2, 'Shop tattoos', 'Tattoo'), 'Tattoos': (2, 'Other tattoos', 'Tattoo'),
    'Head': (3, 'Heads', 'Head'), 'Eyes': (3, 'Eyes', 'Eyes'), 'Skin tone': (3, 'Skin tones', 'Skin tone'), 'Skin details': (3, 'Skin details', 'Skin detail'),
    'Body shape': (3, 'Body shape', 'Body shape'), 'Body': (3, 'Body parts', 'Body part'), 'Makeup': (3, 'Make-up', 'Make-up'),
    'Body Hair Color': (3, 'Body hair colors', 'Body hair color'),      # not on the hair page: as a hair color it would take the character's own hair color away
    'Eyelashes': (3, 'Eyelashes', 'Eyelashes'), 'Teeth': (3, 'Teeth', 'Teeth'), 'Grills': (3, 'Grills', 'Grill'),
    'Piercings & Earrings': (3, 'Piercings and earrings', 'Piercing'),
    'Nails': (4, 'Fingernails', 'Fingernails'), 'Toenails': (4, 'Toenails', 'Toenails'),
    'Other': (5, 'Other pieces', 'Other piece'), 'Car parts': (5, 'Car parts', 'Car part'), 'Unclassified': (5, 'Unsorted', 'Unsorted piece'),
    'Animal': (5, 'Animal parts', 'Animal part')}
HIDDEN = {'Animal'}      # in no list and no search, unless somebody asks for the animals
LIST_KIND = {v[1]: k for k, v in KINDS.items()} | {'Nails': 'Nails'}      # the older lists have one group for both
KIND_NO = {k: i for i, k in enumerate(KINDS)}
ROLE = {'overlay': 'Skin details', 'decal': 'Skin details', 'bodydecal': 'Skin details', 'skinset': 'Skin details', 'tattoo': 'Tattoos',
        'complexion': 'Skin tone', 'hair': 'Hairstyles', 'haircolour': 'Hair Color', 'lashes': 'Eyelashes', 'eyecaps': 'Eyes', 'eyes': 'Eyes',
        'feet': 'Body', 'hands': 'Body', 'build': 'Body', 'shape': 'Body shape', 'head': 'Head', 'brows': 'Eyebrows', 'teeth': 'Teeth', 'beard': 'Facial Hair'}
WHERE = {'Makeup': 'Makeup', 'makeuplipstick': 'Makeup', 'headphones': 'Headphones & Earbuds', 'patches': 'Other', 'lights': 'Other',
         'Nipple Areola': 'Skin details', 'Nipple Orifices "Tip"': 'Skin details'}

# ---------------------------------------------------------------- labels and the reasons behind them
SAVES, SHOULD, PLACE, UNTESTED, CANT = range(5)
LABELS = ('Saves', 'Should save', 'Saves, uses 1 of 23 places', 'Untested', "Can't be saved")
NO, YES, MAYBE = range(3)      # does it need one of the 23 places
REASONS = {
    'game_test_free': (SAVES, 'Tested in the game: still worn after saving and restarting.'),
    'seen_in_save': (SAVES, 'Seen in a save the game wrote, or kept by a PS5 after loading.'),
    'stayed_twice': (SAVES, 'It stayed through at least two reloads without a storage place.'),
    'stayed_once': (SAVES, 'It stayed through a reload without a storage place, and so did every piece like it.'),
    'own_piece_stayed': (SAVES, "This character's own piece. It stayed through a reload without a storage place."),      # hash/ asks for own_piece*: free for its owner only
    'own_piece_tested': (SAVES, "This character's own piece. Tested in the game: still worn after saving and restarting."),      # own_piece*, as above
    'game_test_place': (PLACE, 'Tested in the game: with a storage place it was still there after saving and restarting.'),
    'stayed_in_place': (PLACE, 'It stayed in a real save while it had a storage place.'),
    # "Should save": every piece of the group that could be checked stayed, but nobody watched this one
    'item_list': (SHOULD, 'Pieces of this kind stay in the save. This one was not tested yet.'),
    'own_piece': (SHOULD, "This character's own pieces stay in the save. This one was not tested yet."),
    'always_loaded': (SHOULD, 'Pieces the game always keeps ready stay in the save. This one was not tested yet.'),
    'needs_place': (UNTESTED, 'It needs a storage place. Most pieces like it stayed in one. This one was not tested yet.'),
    'needs_place_masks': (UNTESTED, 'It needs a storage place, and it may look wrong after a reload. Not tested yet.'),
    'gone_without_place': (UNTESTED, 'Without a storage place it was gone after a reload. With one it was not tested yet.'),
    'was_lost': (UNTESTED, 'It was lost once in a reload, even with a storage place.'),
    'off_after_load': (UNTESTED, 'Tested once in the game: it was stored, but off after a restart. Then put it on again by hand.'),
    'own_outfit': (UNTESTED, "It is in one of this character's own outfits. It may need a storage place all the same. Not tested yet."),      # see OUTFIT_ONLY
    'mark_not_loaded': (UNTESTED, "The game may not keep it in a storage place, and it may be gone after a restart. Not tested yet."),      # marked a752f342: "always there", and the game stores no copy of such a piece. But these were not there by themselves: 994 came only with a person in the scan
    'loaded_once': (UNTESTED, 'The game had it ready when we looked. It may not need a storage place. Not tested yet.'),
    'list_not_loaded': (UNTESTED, "It is in the game's own item list, but the game did not accept it when we looked."),
    'list_kind_unseen': (UNTESTED, "It is in the game's own item list, but no piece of this kind was seen in a save yet."),
    'salon_polish': (UNTESTED, "Salon polish. Ace doesn't write the salon's own note into the save. One polish stayed after a restart all the same, the others were not tested."),
    'shop_name_only': (UNTESTED, 'This is only the shop entry. The game wears another piece for it, so this one may not work.'),
    'ps5_removed': (UNTESTED, 'A PS5 took it out of the wardrobe. Wearing it was not tested yet.'),
    'only_in_save': (UNTESTED, 'Known only from a saved game. It may have been made with an editor. Not tested yet.'),
    'hides_outfit': (UNTESTED, 'It can make a whole outfit disappear.'),
    'body_hair': (UNTESTED, 'Ace puts it on as a piece of the outfit. Not tested yet.'),
    'no_record': (UNTESTED, "Seen on a person, but we have no data for it."),
    'not_found': (CANT, "We found it in neither the game's files nor the running game. It may not exist."),
    'car_part': (CANT, 'This is a car part. It cannot be worn.')}
REASON_NO = {k: i for i, k in enumerate(REASONS)}
# tested in the real game
GAME_TEST = {'91ad10a3': 'game_test_place', '00eaf759': 'game_test_place', 'daf10136': 'game_test_free', '67d2d61f': 'gone_without_place'}
# saved once, the game started again without Ace, all of this was on. Each one was looked up in that save first
GAME_TEST |= dict.fromkeys(('8af697f2', 'b70bb068', 'b5d23a86', '59ba7f9e',      # the face of s_f_y_aa_dancernine1nine_00: head, eyes, lashes, brows
                            '806b7d17', '2d338191', 'd70d5a5d', 'e267b179', '54798ef3', 'f66a1dc0', '984bb406', '50b569b4', 'ec17d8c8', '91b55e7a', 'b5d42292', '1b4b890a',
                            '20d3a366'), 'game_test_place')
GAME_TEST |= {'09002d44': 'game_test_free', 'cb2d9dcc': 'game_test_free', '02b84ee7': 'own_piece_tested'}      # these had no place in that save
# Stored in place 2 and complete, and the only one that was off. It is also the only stored one of that save with the mark a752f342, and the only tattoo there with a
# template. One piece is no rule: the other 1,214 with the mark keep "may be gone after a restart. Not tested yet"
GAME_TEST |= {'00635cf8': 'off_after_load'}
# the racer jacket, saved in a storage place, twice on after a restart without Ace. What can show through it: kShirtShows in app/src/hash_check.cpp
GAME_TEST |= {'4c919e47': 'game_test_place'}

# ---------------------------------------------------------------- sources
rows = [json.loads(x) for x in open(ACE / 'sources/vanta-catalog.jsonl', encoding='utf-8')]
draft = {i['id']: i for i in json.load(open(ACE / 'sources/catalog-draft.json', encoding='utf-8'))['items']}
assert len({r['id'] for r in rows}) == len(rows)
SOURCE_ROWS = len(rows)


def read_table(name):
    head, *lines = (HERE / 'evidence' / name).read_text(encoding='utf-8').splitlines()
    head = head.split('\t')
    return [dict(zip(head, line.split('\t'))) for line in lines]


SAVE_ONLY = json.loads((HERE / 'evidence/save-definitions.json').read_text(encoding='utf-8'))
SEEN, seen_definitions = scan.read(SCAN)
P = drawings.load(CL, SAVE_ONLY)
for k, p in seen_definitions.items():
    P.setdefault(k, p)
CHILDREN, _ = children.child_pieces(P, CL, CD, CH)
child_listed = [r['id'] for r in rows if r['id'] in CHILDREN]
child_rows = [r for r in rows if r['id'] in CHILDREN]
BARE = {k: why for k, why in {**bare.bare_layers(P), **bare.PROTECTED}.items() if k not in CHILDREN}
bare_listed = [r['id'] for r in rows if r['id'] in BARE]
rows = [r for r in rows if r['id'] not in CHILDREN and r['id'] not in BARE]
for r in rows:
    if r['category'] == 'Chest Hair':      # one group with the other body hair
        r['category'] = 'Body Hair'
IDS = {r['id'] for r in rows}
OLDER = set(IDS)
refused_new, added = {}, C()      # a piece in no list before needs a full definition that says it is made for grown people
for k in sorted((set(SAVE_ONLY) | set(SEEN)) - IDS - set(BARE)):
    whole = P.get(k) if k in SAVE_ONLY or SEEN[k].complete else None
    if why := children.refuse_new(k, whole, CHILDREN):
        refused_new[k] = why
        continue
    src = 'game scan' if k in SEEN else 'save'
    added[src] += 1
    rows.append({'id': k, 'name': None, 'name_src': None, 'category': 'Unclassified', 'kind': -1, 'who': [], 'states': [], 'slot': None, 'src': [src], 'owners': [], 'n_owners': 0,
                 'runtime_field': any(s['masks'] for s in P[k]['st']), 'live': None, 'checks': None, 'save': 'unknown', 'in_item_db': False, 'save_class': None})
    IDS.add(k)
scans = [set(re.findall(r'^[0-9a-f]{8}$', p.read_text(), re.M)) for p in sorted((HERE / 'evidence').glob('ace-scan-*.txt'))]
assert scans, 'no scan in catalog/evidence (README.md: not in the repository)'
LOADED = set.intersection(*scans)
evidence = json.load(open(HERE / 'evidence/save-pairs.json', encoding='utf-8'))
pairs, STORED = evidence['pieces'], set(evidence['stored'])
GAME_ITEMS = {h8(x) for x in GW.GAME_ITEMS}
DROPPED = {h8(x) for x in GD.DROPPED}
HIDES = {h8(k) for v in EQ.HIDES.values() for k in v}
SHOP_ONLY = {h for h, _ in list(BD.BEARDS) + list(BD.BEARD_COLOURS)}      # the worn beard is another piece (barber.BEARD_WORN)


def entry(h):
    v = CL.CUSTOM_CACHE.get(h)
    return v.decode() if isinstance(v, bytes) else v


def tagged(e):
    """The mark A752F342 = B2F35C25 in the piece's own tags (not in a state's)."""
    t = e[e.rfind('"$0x12f85293":'):]
    t = t[:t.find('"$0x9a289423"')]
    m = re.search(r'"0xa752f342"((?:,"\$0x063fa3f2":\{"\$data":"0x[0-9a-f]{8}"\})+)', t)
    return bool(m) and 'b2f35c25' in m[1]


MESH = re.compile(r'"\$0x41acf8eb":\{"\$data":"0x([0-9a-f]{16})"')
STATE = re.compile(r'"\$0x3eaddcd7":\{"\$data":"0x([0-9a-f]{8})"')
own = {w: set(CD.OWN[w]) for w in ('jason', 'lucia')}
OWN_LOOK = own['jason'] | own['lucia']      # the character's own look. The outfits of the game add clothes to it below
UNDERWEAR = {'f5434f36', '39d4343a', '6afb626b'}      # Ace puts these on when nothing else covers. They showed every time
for o in OD.OUTFITS:
    if o['src'] in ('game', 'both'):
        own[o['who']].update(k for k, _ in o['kits'])
own_role = {k: r for w in CD.OWN for k, r in CD.OWN[w].items()}
sliders = {k: (s['name'], i + 1, len(s['opts'])) for s in json.load(open(SG / 'bodysliders.json', encoding='utf-8'))['sliders'] for i, (_, k) in enumerate(s['opts'])}

# ---------------------------------------------------------------- people and models
key64 = CA.murmur3_64
VT = ACE / 'ref/vanta-1120/source/src'
adult = (VT / 'people_adult.inc').read_text(encoding='utf-8')
CHILD = {int(x, 16) for x in re.findall(r'0x([0-9A-F]{16})', adult[adult.index('CHILD_MODELS['):])}
model_name = {int(a, 16): b for a, b in re.findall(r'0x([0-9A-F]{16})ull,(?:[ \t]*// (\S+))?', (ACE / 'ref/vicehook/src/stockpeds.h').read_text(encoding='utf-8')) if b}
listed = {}
for line in open(ACE / 'ref/vanta-1120/plugins/vanta_people.txt', encoding='utf-8'):
    if line.strip() and line[0] != '#':
        n, _, lab = line.strip().partition(' = ')
        listed[n] = lab
for n in [*listed, *(p['model'] for p in CL.PRESETS.values() if p.get('model')), 's_m_x_pg_policeambient_00']:
    if not n.startswith('0x'):
        model_name.setdefault(key64(n), n)


def joaat(s):
    h = 0
    for c in s.lower().encode():
        h = (h + c) * 1025 & 0xffffffff
        h ^= h >> 6
    h = h * 9 & 0xffffffff
    h ^= h >> 11
    return h * 32769 & 0xffffffff


assert joaat('male') == 0x1c2b2213
by_joaat = {joaat(n): n for n in model_name.values()}
CHILD_ITEMS = {k for k, why in CHILDREN.items() if why.startswith('Z-ROX')}


def key_of(m):
    """64-bit model key from a name or a hash in text; None when only a 32-bit hash of an unknown name is left."""
    if not m.startswith('0x'):
        return key64(m)
    v = int(m, 16)
    return v if len(m) == 18 else key64(by_joaat[v]) if v in by_joaat else None


# A person with a child's head is a child too, also when VANTA's list of models does not have him: the rule of swap/tools/make_people.py
child_names = set()
for (w, i), p in CL.PRESETS.items():
    if p.get('model') and any(k in CHILD_ITEMS and (CD.OWN[w].get(k) or CL.ROLES.get(k)) == 'head' for k, _ in p.get('face') or []):
        CHILD.add(key_of(p['model']))
        child_names.add(p['name'])
person = {}      # model key -> how to call the person
for (w, i), p in CL.PRESETS.items():
    if p.get('model') and i != 'own' and p.get('src') != 'story' and i not in CN.HAIR and i not in CN.FACE and key_of(p['model']):
        person.setdefault(key_of(p['model']), re.sub(r'( #\d+)?( \([0-9a-f]{8}\))?$', '', p['name']))      # 'Local Beach Pop (F) #2 (979fc93b)': the number and the code tell a player nothing
person[key64('player_story000_00')], person[key64('player_story000_01')] = 'Lucia', 'Jason'
AGE = {'o': 'old'}      # the game's 'y' is a grown person. "Young" beside a name reads like a child, and Ace has none
grown = lambda n: n.replace(', young)', ')')


def people_words(n):
    """A readable name for a model nobody named: 'g_m_y_pttyoungins_01' -> 'Pttyoungins (M)'."""
    n = re.sub(r'(_\d\d)?(_hair\d+)?$', '', n)
    m = re.match(r'^[a-z]{1,3}_([mf])_([a-z])_(?:([a-z]{2})_)?(.+)$', n)
    if m:
        words = [x for x in m[4].split('_') if x not in ('mixed', 'mid', 'high', 'low')] or [m[4]]
        return '%s (%s%s)' % (' '.join(words).capitalize(), m[1].upper(), ', ' + AGE[m[2]] if m[2] in AGE else '')
    return ' '.join(x.capitalize() for x in re.sub(r'^(cs|css|hc|ie|u|con|crm|ig)_', '', n).split('_'))


def call(k):
    if k not in person:
        n = model_name.get(k)
        person[k] = (listed.get(n) or people_words(n)) if n else 'Unnamed person %04X' % (k >> 48)
    return grown(person[k])


# carriers: item -> {model key: outfit}. Outfits: '' = ask the game for the model's list, '*' = first in that list, or a known hash.
OUTFIT_TEXT = {'': 'not known', '*': "first in the model's own list"}
carriers, only_named = DD(dict), DD(set)
kid, child_on = C(), DD(set)      # child_on: who wears a piece that is left out. Such a person is never loaded for anything


def carry(item, key, outfit='', name=None):
    if item in CHILDREN and key is not None:
        child_on[item].add(key)
    if item not in IDS:
        return
    if key is None:
        if name:
            only_named[item].add(grown(name))       # the wearer has a name, but the 64-bit key needed to load it is not known
        return
    if key in CHILD:
        kid[item] += 1
        return
    if outfit or key not in carriers[item]:
        carriers[item][key] = outfit


for r in rows + child_rows:
    for o in r['owners']:
        carry(r['id'], int(o, 16))
of_person = {}
for (w, i), p in CL.PRESETS.items():
    if not p.get('model') or i == 'own':
        continue
    k = key_of(p['model'])
    of_person[(p['name'], w)] = (k, p['name'])
    first = p.get('src') == 'gen' and p.get('kind') == 'cast' and i not in CN.HAIR and i not in CN.FACE
    story = i[6:] if p.get('src') == 'story' else ''
    for part in ('face', 'hair', 'body', 'outfit'):
        for kit, _ in p.get(part) or []:
            carry(kit, k, story or ('*' if first and part == 'outfit' else ''), p['name'])
for kit, (_, _, by) in PD.PIECES.items():
    for i in by:
        k = of_person.get(PD.PEOPLE[i][:2])
        carry(kit, *((k[0], '', k[1]) if k else (None, '', PD.PEOPLE[i][0])))
for _, _, _, m, items in NL.LOOKS:
    for kit in items.split():
        carry(kit.split('.')[0], key_of(m))
# the only outfits known by their hash. VISE docs/luau-cookbook.md (tested in the game there) and SaveGarage charlooks.py.
KNOWN = (('s_m_x_pg_policeambient_00', 'dc7e739b', '03b49e0f 4efa7dce b324b7e8 b7591832 9774a3ab 04e13c86'),
         ('cs_hitman', '%08x' % joaat('coa_raid_00'), 'c726c0cf 708d30f7 bc9e8ce4 e9b04016 e6303fc8 0e88fd75 fcba3b82'))
for m, o, kits in KNOWN:
    for kit in kits.split():
        carry(kit, key64(m), o)
NAMED_BY = {k: set(v) for k, v in carriers.items()}      # who wears it by the older lists. Only they are in a name and in the search, so the scan renames and moves nothing the player knows
people_of = lambda h: NAMED_BY.get(h, ()) if h in OLDER else carriers.get(h, ())
# The scan names up to 1,700 people for one piece. Ace tries 24 (actions/src/under.cpp), so 24 new ones are enough: first whom it may ask for, then who brings the
# fewest other pieces along. The game has room for 35,000 loaded pieces, and 29,778 were there when the scan began.
ACCESS = access.Access(CHILDREN)
ENOUGH = 24
WARDROBE = C(m for v in SEEN.values() for m, _, _ in v.wearers)
for k, v in SEEN.items():      # the people whose wardrobe holds the piece in the running game, and an outfit that loads this wardrobe
    if k in CHILDREN:      # three hairstyles of a "kids" group, on guards and valets: the piece stays out, but it says nothing about who wears it. indexer/models.py reads left-out.tsv as if it did
        continue
    known = {m for m, _, _ in v.wearers if m in carriers.get(k, ())}
    new = sorted((w for w in v.wearers if w[0] not in known), key=lambda w: (w[0] not in ACCESS.models, WARDROBE[w[0]], w[0]))
    for m, n, o in [w for w in v.wearers if w[0] in known] + new[:ENOUGH]:
        if n:
            model_name.setdefault(m, n)
        if len(carriers.get(k, {}).get(m, '')) != 8:      # an outfit tested in the game stays
            carry(k, m, o)
OUTFIT_NAME = {'dc7e739b': 'outfit_02', KNOWN[1][1]: 'coa_raid_00'}
assert joaat('outfit_02') == 0xdc7e739b

# ---------------------------------------------------------------- kinds for what the sources left unclassified
where = lambda r: draft.get(r['id'], {}).get('draw_cat')
mesh = {}          # item -> the 3D model it draws (first state with one)
for r in rows:
    m = MESH.search(entry(r['id']) or '')
    if m and int(m[1], 16):
        mesh[r['id']] = m[1]
garment = DD(C)    # 3D model -> garment model names of the items that draw it ('hatcapcasual_mr1_012')
for h, m in mesh.items():
    if draft.get(h, {}).get('model'):
        garment[m][draft[h]['model']] += 1
garment_of = lambda h: garment[mesh[h]].most_common(1)[0][0] if mesh.get(h) in garment else None
vote = {'draw': DD(C), 'slot': DD(C), 'mesh': DD(C)}
for r in rows:
    if r['category'] != 'Unclassified':
        vote['mesh'][mesh.get(r['id'])][r['category']] += 1
        vote['draw'][where(r)][r['category']] += 1
        vote['slot'][r['slot']][r['category']] += 1
CAR = {r['id'] for r in rows if r['category'] == 'Unclassified' and r['in_item_db'] and r['id'] not in GAME_ITEMS and draft[r['id']]['src'] == ['sg.gamenames']}
sorted_by = C()
# The 3D model's own word wins over a source that put flip-flops among the bracelets and toenails among the eyebrows.
TOE_POLISH = {h for h, d in draft.items() if d.get('kind') == 'toenail_polish'}      # a source calls them eyebrows
MODEL_KIND = (('toenails', 'Nails'), ('piercings', 'Piercings & Earrings'), ('bodypiercings', 'Piercings & Earrings'), ('shoes', 'Shoes'),
              ('specs', 'Glasses'), ('shades', 'Glasses'), ('gloves', 'Gloves'), ('neckwear', 'Accessories (unsorted)'))


def kind_of(r):
    k, h = r['category'], r['id']
    if h in CAR:
        return 'Car parts'
    if k == 'Body' and (h in sliders or CL.ROLES.get(h) == 'shape'):
        return 'Body shape'
    if h in TOE_POLISH:
        return 'Nails'
    if k == 'Bags' and draft.get(h, {}).get('cat') == 'gloves':
        return 'Gloves'
    for word, better in MODEL_KIND:
        if str(draft.get(h, {}).get('model') or garment_of(h)).startswith(word) and k not in ('Unclassified', better):
            sorted_by['the 3D model says otherwise'] += 1
            return better
    if k == 'Masks' and r['src'] == ['type_hint'] and where(r) == 'heads':      # only guessed from its type; the game calls it a head
        return 'Head'
    if k == 'Tattoos' and r['in_item_db']:
        return 'Shop tattoos'
    if k != 'Unclassified':
        return k
    role = own_role.get(h) or CL.ROLES.get(h)
    if role in ROLE:
        sorted_by['role in a look'] += 1
        return ROLE[role]
    if where(r) in WHERE:
        sorted_by['named category'] += 1
        return WHERE[where(r)]
    for how, key in (('draw', where(r)), ('slot', r['slot']), ('mesh', mesh.get(h))):
        v = vote[how].get(key)
        if v and key != '00000000' and key and sum(v.values()) >= (3 if how == 'mesh' else 5) and v.most_common(1)[0][1] >= .95 * sum(v.values()):
            sorted_by['same %s as known pieces' % {'draw': 'category', 'slot': 'slot', 'mesh': '3D model'}[how]] += 1
            return v.most_common(1)[0][0]
    return k


# ---------------------------------------------------------------- one record per item
TYPE = DD(C)       # garment model word -> how SaveGarage's own labels call it ('pantsdress' -> 'Dress pants')
for r in rows:
    m, n = draft.get(r['id'], {}).get('model'), r['name']
    if m and n and ' (worn by ' in n and str(r['name_src']).startswith('draft:sg'):
        TYPE[m.split('_')[0]][n.split(' (worn by ')[0]] += 1


def type_words(t, kind):
    n = TYPE[t].most_common(1)[0][0] if TYPE.get(t) else NP.type_name(t)
    return KINDS[kind][2] if n in ('Top', 'Item', 'Accessory', 'Bottoms') else n


INTERNAL = re.compile(r'^([a-z]+) [fm][a-z]\d (\d{3}) / (.+)$')
# working names of the sources that tell a player nothing; '... Fr1 000 ...' is a file name in capitals
PLACEHOLDER = re.compile(r'^(Kit Piece \d+( - .*)?|Alternate item [0-9A-F]{8}|Piece \d+ - no name in the game|garment_\w+|Tattoo / [0-9a-f]{8}|.* [FM]r1 \d{3} .*)$')
SEEN_ON = re.compile(r'^(?:unknown|other) / ([a-z ]+?)(?: old)?(?: \(.+\))?$')      # 'unknown / mandy (top)'
PACK = re.compile(r'(?: -|,) pack [0-9A-F]{8}$')
names_by_words = {n.replace('_', ' '): n for n in model_name.values()}
GAME_NAME, DESCRIBED, WEARER, SHAPE, CODE = range(5)
version = C()


def wearer(h):
    ks = sorted({call(k) for k in people_of(h)} - {'Lucia', 'Jason'} | only_named.get(h, set()),
                key=lambda n: (n.startswith('Unnamed'), '(' in n, n))
    return '' if not ks else ks[0] if len(ks) == 1 else '%s and %d other%s' % (ks[0], len(ks) - 1, 's' if len(ks) > 2 else '')


def name_of(r, kind):
    h, n, src = r['id'], r['name'], str(r['name_src'])
    if h in sliders:
        return '%s, step %d of %d' % sliders[h], DESCRIBED
    m = n and INTERNAL.match(n)
    if m:
        who = re.sub(r' hair\d+$', '', m[3])
        k = key64(names_by_words[who]) if who in names_by_words else None
        who = call(k) if k else None if who.startswith('ped ') else ' '.join(x.capitalize() for x in who.split())
        return type_words(m[1], kind) + (' (worn by %s)' % who if who else ''), DESCRIBED
    if n and any(' (worn by ' + x in n for x in child_names):
        n = n.split(' (worn by ')[0] + (' (worn by %s)' % wearer(h) if wearer(h) else '')
    d, one = draft.get(h, {}), KINDS[kind][2]
    m = n and SEEN_ON.match(n)
    if m:
        return '%s (worn by %s)' % (one, m[1].title()), DESCRIBED
    if n and not PLACEHOLDER.match(n):
        return PACK.sub('', ' '.join(n.split())), GAME_NAME if src in ('shop', 'draft:game') else DESCRIBED
    g = n[8:] if n and n.startswith('garment_') else d.get('model') or garment_of(h)
    if g:
        one = type_words(g.split('_')[0], kind)
    elif str(d.get('draw_cat')).startswith('Tattoo, ') and KINDS[kind][0] == 2:
        one = 'Tattoo, ' + d['draw_cat'][8:].split(' #')[0].lower()
    w = wearer(h)
    if w:
        return '%s (worn by %s)' % (one, w), WEARER
    if g and re.search(r'_\d+$', g):
        version[g] += 1
        return '%s %d, type %d' % (one, int(g.split('_')[-1]) + 1, version[g]), SHAPE
    return '%s %s' % (one, h.upper()), CODE


more_states = DD(list)      # worn in saves and outfits, but missing in the older lists
for x in read_table('missing-states.tsv'):
    more_states[x['id']].append(x['state'])
WHO = {'jason': 1, 'lucia': 2}
items, body_by_mesh = [], 0
for r in sorted(rows, key=lambda r: r['id']):
    h, d, e = r['id'], draft.get(r['id'], {}), entry(r['id'])
    kind = kind_of(r)
    who = sum({WHO[w.rstrip('?')] for w in r['who']})
    fit = 0 if not who else 1 if any(w.endswith('?') for w in r['who']) else 2      # 0 not known, 1 a sex tag only, 2 made for that body
    if not who and d.get('sex_tag'):
        who, fit = {'F': 2, 'M': 1, 'FM': 3}[d['sex_tag']], 1
    body = {g.split('_')[1] for g in garment[mesh[h]] if '_' in g} if mesh.get(h) in garment else set()
    if fit < 2 and body in ({'mr1'}, {'fr1'}) and (who or 3) & (1 if body == {'mr1'} else 2):
        who, fit = 1 if body == {'mr1'} else 2, 2        # it draws the same 3D model as pieces made for that body
        body_by_mesh += 1
    states = list(r['states'])
    states += [s for s in dict.fromkeys(STATE.findall(e or '')) if s not in states]
    own_def = P[h] if h in P and P[h]['src'] in ('save', 'game scan') else None      # no older list has this definition
    states += [s for s in dict.fromkeys('%08x' % s['id'] for s in own_def['st']) if s not in states] if own_def else []
    states += [s for s in SEEN[h].states if s not in states] if h in SEEN else []
    states += [s for s in more_states[h] if s not in states]
    name, nsrc = name_of(r, kind)
    name = grown(name)
    items.append({'id': h, 'name': name, 'nsrc': nsrc, 'kind': kind, 'who': who, 'fit': fit, 'states': states or [BASE], 'state_known': bool(states), 'loaded': h in LOADED,
                  'slot': r['slot'] or '00000000', 'carriers': carriers.get(h, {}), 'r': r, 'def': e is not None or own_def is not None, 'masks': r['runtime_field'],
                  'tag': bool(e) and tagged(e) or own_def is not None and 0xb2f35c25 in own_def['tags'].get(0xa752f342, ())})

# ---------------------------------------------------------------- labels
in_place, no_place, lost_in_place, lost_no_place = DD(int), DD(set), set(), set()
for k, v in pairs.items():
    for run, x in v.items():
        if x['place']:
            in_place[k] += x['kept'] > 0
            if x['lost']:
                lost_in_place.add(k)
        elif x['lost']:
            lost_no_place.add(k)
        else:
            no_place[k].add(run[0])
seen_kinds = {i['kind'] for i in items if i['r']['save'] == 'saves' or i['r']['in_item_db'] and i['id'] in pairs and any(x['kept'] for x in pairs[i['id']].values())}


def judge(i):
    """The first rule that fits, strongest evidence first. Returns the reason and whether a place is needed."""
    h, r = i['id'], i['r']
    kept_place = in_place[h] and h not in lost_in_place
    # "Saves" follows a test of the piece itself. What its group did only goes into the reason.
    stayed = len(no_place[h]) if h not in lost_no_place else 0
    alone = lambda group: ('stayed_twice' if stayed >= 2 else 'stayed_once' if stayed else group, NO)
    need = NO if i['tag'] or r['in_item_db'] else YES if i['def'] or i['masks'] else MAYBE
    if h in GAME_TEST:
        if GAME_TEST[h] == 'own_piece_tested':
            assert h in own['jason'] or h in own['lucia'], h
            i['who'], i['fit'], i['own'] = (h in own['jason']) + 2 * (h in own['lucia']), 2, True
        # off_after_load: MAYBE as before the test. YES would say that a place is enough
        return GAME_TEST[h], {'game_test_free': NO, 'own_piece_tested': NO, 'off_after_load': MAYBE}.get(GAME_TEST[h], YES)
    if h in CAR:
        return 'car_part', NO
    if h in HIDES:
        return 'hides_outfit', need
    if h in lost_in_place:
        return 'was_lost', MAYBE if need == NO and h not in LOADED else need     # nothing else holds it: "needs no place" would be a promise
    if h in DROPPED:
        return 'ps5_removed', need
    if r['in_item_db']:
        if h not in LOADED:
            return 'list_not_loaded', NO
        if r['save'] == 'saves':
            return 'seen_in_save', NO
        if i['kind'] == 'Makeup' or h in SHOP_ONLY:
            return 'shop_name_only', NO
        return alone('item_list' if i['kind'] in seen_kinds and h not in TOE_POLISH else 'list_kind_unseen')      # only polish of fingers was seen
    if h in LOADED and i['kind'] != 'Skin tone' and (h in own['jason'] or h in own['lucia']):      # a skin tone is only a color, made for no body: a woman wears Jason's
        i['who'], i['fit'], i['own'] = (h in own['jason']) + 2 * (h in own['lucia']), 2, True       # true for its owner only
        # Being in one of the game's outfits does not keep a piece loaded: 3efa68a5 was there in the scan, because somebody nearby wore it, and
        # a real test had it off the character within a second. So clothes that others wear too count as own only once they stayed.
        # That piece has the mark as well: the game takes no copy of it, so a storage place is no help either
        if not stayed and h not in OWN_LOOK | UNDERWEAR and i['carriers'] and not any('player_' in model_name.get(m, '') for m in i['carriers']):
            return ('mark_not_loaded' if i['tag'] else 'own_outfit'), MAYBE
        reason, place = alone('own_piece')
        return ('own_piece_stayed' if stayed else reason), place
    if i['tag']:
        return alone('always_loaded') if h in LOADED else ('mark_not_loaded', MAYBE)      # hash/ then tries to store it, sees that the game kept nothing, and says so
    if h in LOADED and stayed >= 2 and not in_place[h]:
        return 'stayed_twice', NO
    if kept_place:
        return 'stayed_in_place', YES
    if h in lost_no_place:
        return 'gone_without_place', YES
    if r['src'] == ['save']:
        return 'only_in_save', YES
    if i['masks']:
        return 'needs_place_masks', YES
    if h in LOADED:
        return 'loaded_once', MAYBE
    if i['def']:
        return 'needs_place', YES
    return ('no_record' if set(r['src']) & {'people_pieces', 'savegarage_npc', 'reference', 'live_menu'} else 'not_found'), MAYBE


for i in items:
    i['reason'], i['place'] = judge(i)
    i['label'] = REASONS[i['reason']][0]

# ---------------------------------------------------------------- no name twice in one character's list
FOLD = {}          # code point 0xC0..0x17F -> plain letters; the reader gets the same table
for c in range(0xC0, 0x180):
    s = {'æ': 'ae', 'œ': 'oe', 'ø': 'o', 'ß': 'ss', 'đ': 'd', 'ð': 'd', 'þ': 'th', 'ł': 'l', 'ı': 'i', 'ħ': 'h', 'ŧ': 't', 'ŋ': 'n', 'ĸ': 'k'}.get(chr(c).lower())
    s = s or re.sub('[^a-z0-9]', '', unicodedata.normalize('NFKD', chr(c)).lower())
    FOLD[c] = s[:2]


def fold(s):
    return ''.join(c.lower() if c < '\x80' else FOLD.get(ord(c), ' ') or ' ' for c in s)


def clashes():
    g = DD(list)
    for i in items:
        g[fold(i['name'])].append(i)
    for v in g.values():
        if any(sum(bool((i['who'] or 3) & w) for i in v) > 1 for w in (1, 2)):
            yield sorted(v, key=lambda i: i['id'])


keeps = lambda i, v: i['id'] in OLDER and sum(x['id'] in OLDER for x in v) == 1      # the only one of them the player knows: the new ones get the longer names
before = sum(len(v) for v in clashes())
renamed = C()
EXTRA = (('kind', lambda i: KINDS[i['kind']][2].lower()), ('color', lambda i: str(draft.get(i['id'], {}).get('colour') or '')),
         ('wearer', lambda i: '' if 'worn by' in i['name'] else (lambda w: w and 'worn by ' + w)(wearer(i['id']))))
for what, get in EXTRA:
    for v in list(clashes()):
        extra = [get(i) for i in v]
        if len(set(extra)) > 1:
            for i, x in zip(v, extra):
                if x and not keeps(i, v) and fold(x) not in fold(i['name']) and len(i['name'] + x) < 70:
                    i['name'] += ' (%s)' % x if what != 'color' else ' - ' + x
                    renamed[what] += 1
used = {fold(i['name']) for i in items}
for v in list(clashes()):
    n = 0
    for i in v:
        if keeps(i, v):
            continue
        n += 1
        while fold('%s #%d' % (i['name'], n)) in used:
            n += 1
        i['name'] = '%s #%d' % (i['name'], n)
        used.add(fold(i['name']))
        renamed['number'] += 1
assert not list(clashes())

# ================================================================ step 2: what the game's own definitions say
KIND_TEXT = lambda i: KINDS[i['kind']][1]
WHO_TEXT, FIT_TEXT, SRC_TEXT = ('unknown', 'jason', 'lucia', 'both'), ('unknown', 'tag', 'made for'), ('game', 'described', 'wearer', 'shape', 'code')
step1 = [{'id': i['id'], 'kind': KIND_TEXT(i), 'who': WHO_TEXT[i['who']], 'fit': FIT_TEXT[i['fit']], 'name': i['name'], 'name_from': SRC_TEXT[i['nsrc']]} for i in items]
seen_on = DD(set)      # whose kind of body the grown people have who wear a piece in the game. Save Garage's page of a look says only who can put it on: Mister Mangrove is on Lucia's, with a man's body in every piece
MEN, WOMEN = sorting.MALE, sorting.FEMALE
body_of = lambda k: {'jason'} if (t := set(P.get(k, {'tags': {}})['tags'].get(sorting.PED, ()))) & MEN and not t & WOMEN else {'lucia'} if t & WOMEN and not t & MEN else set()
kind_of_model = {}
for (w, i), p in CL.PRESETS.items():
    if i == 'own' or p['name'] in child_names:
        continue
    kinds = set().union(*(body_of(k) for part in ('face', 'body', 'outfit') for k, *_ in p.get(part) or [] if k in P and sorting.CAT.get(P[k]['cat']) == 'heads')) or {w}
    if p.get('model') and len(kinds) == 1:
        kind_of_model.setdefault(key_of(p['model']), next(iter(kinds)))
    for part in ('face', 'hair', 'body', 'outfit', 'npcOutfit', 'worn', 'pieces'):
        for kit, *_ in p.get(part) or []:
            seen_on[kit] |= kinds
for h, ks in carriers.items():
    for k in ks:
        if m := re.search(r'_([mf])_', model_name.get(k, '')):
            seen_on[h].add('jason' if m[1] == 'm' else 'lucia')
        elif k in kind_of_model:
            seen_on[h].add(kind_of_model[k])
found, DEF, rule_stat = sorting.sort(step1, P, draft, CHILDREN, seen_on)
better = {x['id']: x for x in read_table('better-names.tsv')}
player_words = {x['id']: x['words'] for x in read_table('extra-words.tsv')}
WORKING = re.compile(r'(?i)cosmetic|template|type:|look:|garment|legacy|story000|ws00|sweights|[fm][ro]\d\b|/|_|\b(?=\w*\d)[0-9A-F]{8}\b')      # a table name with one of these tells a player nothing
SPLIT = {'Dutchbraid': 'Dutch Braid', 'Frenchbraid': 'French Braid', 'Boxbraid': 'Box Braid', 'Headbandbraid': 'Headband Braid', 'Halfbun': 'Half Bun', 'Topknot': 'Top Knot', 'Flattop': 'Flat Top', 'Hightop': 'High Top', 'Combover': 'Comb-over',
         'Fingerwave': 'Finger Wave', 'Soulpatch': 'Soul Patch', 'Buzzcut': 'Buzz Cut', 'Shawlcollar': 'Shawl Collar', 'Earlobesmulti': 'Earlobe', 'Earlobeshoop': 'Earlobe Hoop', 'Earlobesstud': 'Earlobe Stud', 'Nolapel': 'No-lapel', 'Eartuck': 'Ear Tuck',
         'Heatresistant': 'Heat-resistant', 'Browrthoop': 'Right Brow Hoop', 'Invupearrtbar': 'Right Upper Ear Bar', 'Invnosestud': 'Nose Stud', 'Afropuff': 'Afro Puff'}

# the words the name tables use for a model word: 'shirtcuban' -> 'Cuban Shirt', from names whose number is the model's number
table_word = DD(C)
for d in draft.values():
    m, n = re.match(r'([a-z]+)_([fm]r1)_(\d{3})', d.get('model') or ''), re.match(r'^(.+?) (\d+)(?: - .+)?$', d.get('name') or '')
    if m and n and d.get('name_src') == 'vanta' and int(m[3]) + 1 == int(n[2]) and not WORKING.search(n[1]):
        table_word[m[1]][n[1]] += 1
# Groups an older source got wrong: here the game's own category decides (looked at one by one)
OWN_CATEGORY = {'beard': 'Beards', 'heads': 'Heads', 'hair': 'Hairstyles', 'lashes': 'Eyelashes', 'rings': 'Rings', 'bracelets': 'Bracelets', 'neckwear': 'Accessories', 'armorarm': 'Body armor', 'patches': 'Other pieces', 'headphones': 'Headphones'}
WRONG_WORD = re.compile(r'^(Hoop piercing|Body piercing|Flip-flops|Eyebrows|Hair color|Other piece|Diamond bracelet)(?= \(worn by | \d|$)')
WRONG_NAME = {'893597b3': 'Tactical goggles', 'dbde4a3f': 'Dirt Bike helmet (costume)'}      # sources call them headphones and a jacket; the game's category is goggles and helmets
SCHEME = re.compile(r'garment_s\d+_([a-z]+)_([fm]r1)_(\d{3})_(\d+)$')
renamed2 = C()


def file_name(i):
    """(model word, body, model number, version) from the piece's file name. Only when its hash is the piece's id, and only for clothes and piercings:
    of the 873 ids that fit, four are an animal's body, a head and an overlay by the game's own type. Those four fit by chance."""
    h, s = i['id'], better.get(i['id'], {}).get('scheme')
    if not s or KINDS[i['kind']][0] != 0 and i['kind'] != 'Piercings & Earrings':
        return None
    stem, no = s.rsplit('_', 1)
    assert joaat('%s_%03d' % (stem, int(no))) == int(h, 16) or joaat(s) == int(h, 16), s
    m = SCHEME.match(s)
    return m[1], m[2], int(m[3]), int(m[4])


def better_name(i):
    """A name from the tables for a piece we had only a number for, or None."""
    x = better.get(i['id'])
    if not x or i['nsrc'] not in (CODE, SHAPE):
        return None
    if f := file_name(i):
        w = table_word[f[0]].most_common(1)[0][0] if table_word.get(f[0]) else type_words(f[0], i['kind'])
        renamed2['file name'] += 1
        return '%s %d - style %d' % (w, f[2] + 1, f[3]), SHAPE
    n = ' '.join(SPLIT.get(w, w) for w in x['table_name'].split())
    if not n or WORKING.search(n):
        return None
    if i['color'] and ' - ' not in n and not re.search(r'\b%s\b' % i['color'], n, re.I) and KINDS[i['kind']][0] != 1:
        n += ' - ' + i['color']
    renamed2['name table'] += 1
    return n, DESCRIBED


COLORS = ('', 'black', 'white', 'grey', 'silver', 'cream', 'beige', 'khaki', 'brown', 'olive', 'green', 'blue', 'navy', 'purple', 'pink', 'red', 'orange', 'yellow', 'gold', 'multicolored')
COLOR_IS = {'heather grey': 'grey', 'gray': 'grey', 'multi colored': 'multicolored', 'multi': 'multicolored', 'dark blue': 'blue', 'multicolor': 'multicolored', 'multicolour': 'multicolored'}
color_from = C()


def color_of(i):
    c = found[i['id']]['color']
    c = COLOR_IS.get(c, c)
    if c:
        assert c in COLORS, c
        color_from["the game's color tag"] += 1
        return c
    if i['nsrc'] not in (GAME_NAME, DESCRIBED) or ' - ' not in i['name'] or KINDS[i['kind']][0] == 1:
        return ''
    named = {COLOR_IS.get(w, w) for w in re.findall('[a-z]+', i['name'].split(' - ', 1)[1].lower())} & set(COLORS[1:])
    if len(named) == 1:      # "Black & White" has no color of its own for the filter
        color_from['the only color word in its name'] += 1
        return named.pop()
    return ''


# Save Garage has one group for every color of hair. The game's own category says which hair; most people who wear one of these wear a real hair color too.
HAIR_COLOR_OF = {'browscolor': ('Facial Hair & Brow Color', 'Brow color'), 'beardcolor': ('Facial Hair & Brow Color', 'Beard color'), 'chopscolor': ('Facial Hair & Brow Color', 'Sideburns color'),
                 'mustachecolor': ('Facial Hair & Brow Color', 'Mustache color'), 'lashescolor': ('Eyelashes', 'Eyelash color'), 'haircapscolor': ('Other', 'Hair cap color')}

for i in items:
    h, o = i['id'], found[i['id']]
    i['kind_was'], i['who_was'], i['name_was'] = i['kind'], i['who'], i['name']
    i['kind'], i['probably'] = LIST_KIND[o['kind']], o['conf'] == 'probably'
    who, sure, why = o['who']
    i['animal'], i['big'] = i['kind'] == 'Animal', sure == 'big body'
    if not i.get('own'):      # such a piece stays in the save of its owner only: that is who it is for
        i['who'], i['fit'] = {'unknown': 0, 'nobody': 0}.get(who, WHO_TEXT.index(who) if who in WHO_TEXT else 0), {'sure': 2, 'big body': 2, 'tag': 1, 'check': 1, '': 0}[sure]
    i['other'] = WHO.get(o['other'], 0)
    if (f := file_name(i)) and not i.get('own'):
        f_who = 1 if f[1] == 'mr1' else 2
        if DEF.body(h) in ('jason', 'lucia') and WHO[DEF.body(h)] != f_who:      # its file is made for one body, the game lists the other
            i['who'], i['fit'], i['other'] = 3, 1, f_who
        else:
            i['who'], i['fit'], i['other'] = f_who, 2, 0
    if i.get('own'):
        i['other'] = 0
    i['fit'] = i['fit'] if i['who'] else 0
    i['known_from'] = i['who_was'] if i['who'] == 3 and i['who_was'] in (1, 2) else 0
    i['level'] = DEF.P[h]['ints'][sorting.STRENGTH][0] if h in DEF.P and DEF.P[h]['ints'].get(sorting.STRENGTH) and re.search(r', level \d', o.get('name', '')) else None
    i['color'] = color_of(i)
    i['plain'] = o.get('name', '')
    if o.get('name') and o['name'] != i['name']:
        i['name'] = o['name']
        i['nsrc'] = WEARER if '(worn by ' in o['name'] else SHAPE
    if n := better_name(i):
        i['name'], i['nsrc'] = n
    # three groups where the piece's own category or file name is clearer than the old group
    if i['kind'] == 'Bikini Bottoms & Leggings' and (DEF.word(h) == 'swimsuit' or (file_name(i) or ' ')[0].startswith('swimsuit') or re.search(r'(?i)\bswimsuit\b', i['name'])):
        i['kind'] = 'Bodysuits & Swimsuits'
    elif i['kind'] == 'Grills' and DEF.word(h) == 'beltattachments':
        i['kind'] = 'Other'
    elif i['kind'] == 'Grills' and i['name'].endswith('piercing'):
        i['kind'], i['probably'] = 'Piercings & Earrings', True
    elif i['kind'] == 'Unclassified' and i['nsrc'] == DESCRIBED and re.search(r'\bPiercing \d+$', i['name']):      # only the name table says so. Not its three "Balcony Bra": one is in every look of Lucia's and is not seen, and actions/ takes a bra for cover
        i['kind'], i['probably'] = 'Piercings & Earrings', True
    if i['kind'] == 'Hair Color' and DEF.word(h) in HAIR_COLOR_OF:
        i['kind'], word = HAIR_COLOR_OF[DEF.word(h)]
        if i['nsrc'] != GAME_NAME:
            i['name'] = re.sub('^Hair (cap )?color', word, i['name'])
        renamed2['color of other hair'] += 1
    elif i['kind'] == 'Body Hair' and ((DEF.word(h) or '').endswith('color') or re.search(r'\bcolor\b', i['name'])):
        i['kind'] = 'Body Hair Color'
    better_kind = OWN_CATEGORY.get(DEF.word(h))
    if better_kind and not i['animal'] and KINDS[i['kind']][1] != better_kind:
        i['kind'], i['probably'] = LIST_KIND[better_kind], False
        renamed2['group by its own category'] += 1
    if i['kind'] in ('Pants', 'Shorts', 'Bikini Bottoms & Leggings') and re.search(r'(?i)\bleggings\b', i['name'].split(' (worn by ')[0]):
        i['kind'], i['name'] = 'Leggings', i['name'].replace(' (shorts)', '')
        renamed2['leggings by their name'] += 1
    if (m := WRONG_WORD.match(i['name'])) and i['nsrc'] != GAME_NAME and (word := DEF.word(h) and sorting.plain_name(DEF, {}, h, KINDS[i['kind']][1])[0]) and \
            (better_kind == KINDS[i['kind']][1] or m[1] == 'Diamond bracelet' and i['kind'] == 'Piercings & Earrings') and m[1].split()[-1].lower().rstrip('s') not in word.lower():
        i['name'] = word + (re.search(r' \(worn by .*', i['name']) or [''])[0]
    i['name'] = WRONG_NAME.get(h, i['name'])
    if i['nsrc'] != GAME_NAME:      # one spelling, the one of the game's own names
        i['name'] = i['name'].replace('grey', 'gray').replace('Grey', 'Gray').replace('colour', 'color')
    i['name'] = re.sub(r'^Item (?=\(worn by )', KINDS[i['kind']][2] + ' ', i['name'])      # a source's word for "no idea": the group says more
    i['name'] = re.sub(r'( #\d+)? \([0-9a-f]{8}\)(?=\))| \(worn in state [0-9a-f]{8}\)', '', i['name'])

# the nails: which are for the toes, for whom, the color, and names that say it (evidence/nails/nails.tsv, made from the game's own definitions)
NAILS = {r['id']: r for r in csv.DictReader(open(HERE / 'evidence/nails/nails.tsv', encoding='utf-8'), delimiter='\t')}
assert not [i['id'] for i in items if (i['kind'] == 'Nails') != (i['id'] in NAILS)], 'a nail piece came or went: run make_nails.py again'
for i in items:
    if n := NAILS.get(i['id']):
        i['kind'], i['probably'], i['color'] = 'Toenails' if n['part'] == 'Toes' else 'Nails', False, n['color']
        i['who'], i['fit'], i['other'], i['known_from'] = 1 if n['who'] == 'jason' else 2, 1 if n['on_page'] == 'folded' else 2, 0, 0      # folded: drawn like another one, the menu leaves it out (connect_lists.cpp)
        if n['salon'] and i['reason'] in ('item_list', 'list_kind_unseen'):      # saves show such polish without the salon's row only in looks that were not worn
            i['reason'] = 'salon_polish'
            i['label'] = REASONS['salon_polish'][0]
        if i['name'] != n['name']:
            i['name'], i['nsrc'] = n['name'], i['nsrc'] if i['nsrc'] == GAME_NAME else SHAPE

for i in items:      # decided: body hair goes on as a piece of the outfit. Six were seen staying, but not put on that way
    if i['kind'] == 'Body Hair' and not i.get('own'):
        i['reason'], i['label'] = 'body_hair', REASONS['body_hair'][0]

# no name twice in one character's list. A name that was there before stays as it is when it can
BITS = lambda i: 4 if i['animal'] else i['who'] or 3


def twins():
    g = DD(list)
    for i in items:
        g[fold(i['name'])].append(i)
    for v in g.values():
        if len(v) > 1 and any(sum(bool(BITS(i) & b) for i in v) > 1 for b in (1, 2, 4)):
            yield sorted(v, key=lambda i: i['id'])


new_name = {i['id'] for i in items if i['name'] != i['name_was']}
from_scan = lambda i: i['id'] in P and P[i['id']]['src'] == 'game scan'


LONG = 60      # a list row has room for about this many letters


def no_twins():
    while clash := list(twins()):
        taken = {fold(i['name']) for i in items}
        for v in clash:
            n = 0
            for i in v:
                if i['id'] not in new_name and sum(x['id'] not in new_name for x in v) == 1 or not from_scan(i) and sum(not from_scan(x) for x in v) == 1:
                    continue
                n += 1
                form = '%s, version %d' if len(i['name']) <= LONG - 12 else '%s #%d'
                while fold(form % (i['name'], n)) in taken:
                    n += 1
                i['name'] = form % (i['name'], n)
                taken.add(fold(i['name']))
                new_name.add(i['id'])
                renamed2['version number'] += 1


# The people who wear a piece are in its carriers, so a long name can do without them: first the "and 3 others" goes, then "(F, old)", then the person. A Nudist stays in the name: actions/ reads there that such a piece covers nobody. The game's own names stay whole.
WORN = re.compile(r' \((?:worn by|as on) (?:[^()]|\([^()]*\))*\)')


def shorten(i):
    was = i['name']
    i['name'] = re.sub(r' and \d+ others?(?=\))', '', was)
    if len(i['name']) > LONG:
        i['name'] = re.sub(r'( \((?:worn by|as on) [^()]*[^() ]) \([^()]*\)', r'\1', i['name'])
    if len(i['name']) > LONG and 'Nudist' not in i['name']:
        i['name'] = WORN.sub('', i['name'])
        if i['nsrc'] == WEARER:
            i['nsrc'] = SHAPE if re.search(r' - (shape|design|type) \d', i['name']) else DESCRIBED
    return i['name'] != was


no_twins()
while short := [i for i in items if len(i['name']) > LONG and i['nsrc'] != GAME_NAME and shorten(i)]:
    for i in short:
        i['name'] = re.sub(r'(, version \d+| #\d+)+$', '', i['name'])
        new_name.add(i['id'])
    renamed2['shortened'] += len(short)
    no_twins()

# The menu has the wearer on a line of its own, also when only the scan knows him. So "Leg hair - shape 2" on Nate Bozer and "Leg hair - shape 2 (worn by Nate Bozer)" would look the same: the first gets a number
worn_line = DD(list)
for i in items:
    if m := re.search(r' \((?:worn by|as on) (.*?)(?: and (\d+) others?)?\)$', i['name']):
        worn_line[fold(i['name'][:m.start()])].append((i, m[1], int(m[2] or 0) + 1))
for i in items:
    people = {call(k) for k in i['carriers']}
    if set(i['carriers']) != NAMED_BY.get(i['id'], set()) and any(BITS(i) & BITS(o) and n == len(people) and w in people for o, w, n in worn_line.get(fold(i['name']), ())):
        n, taken = 1, {fold(x['name']) for x in items}
        while fold('%s, version %d' % (i['name'], n)) in taken:
            n += 1
        i['name'] = '%s, version %d' % (i['name'], n)
        renamed2['same wearer'] += 1

for i in items:      # the overlay draws Latin letters only
    assert all(ord(c) < 0x180 or c in '’‘“”–—…' for c in i['name']) and i['name'].strip() == i['name'] != '', i['name']

# ---------------------------------------------------------------- pieces that are one model: the same shape, design or file, or the game's own name before the color
model_shape = {}
for h, m in mesh.items():
    if draft.get(h, {}).get('model') and int(m, 16) not in DEF.empty:
        model_shape.setdefault(draft[h]['model'], int(m, 16))


def family_of(i):
    h, shapes = i['id'], DEF.shapes(i['id'])
    if n := NAILS.get(h):      # one card for a design in all its lengths, and one for the plain colors of a shape
        return 'nails', n['who'], n['card'], '' if n['salon'] and i['nsrc'] == GAME_NAME else n['shape']
    if KINDS[i['kind']][0] == 2 or i['kind'] in ('Makeup', 'Skin details'):
        d = DEF.tag(h, sorting.DESIGN) or DEF.tag(h, sorting.MARK)
        return ('design', d[0], DEF.place.get(h)) if d else None
    if shapes:
        return 'shape', shapes[0]
    if f := file_name(i):
        name = '%s_%s_%03d' % f[:3]
        return ('shape', model_shape[name]) if name in model_shape else ('file', name)
    if i['nsrc'] == GAME_NAME and ' - ' in i['name']:
        return 'name', fold(i['name'].split(' - ', 1)[0]), i['who']
    return None


group = DD(list)
for i in items:
    if k := family_of(i):
        group[(i['kind'], *map(str, k))].append(i)
family_no = 0
for i in items:
    i['family'] = 0
families = [v for k, v in sorted(group.items()) if len(v) > 1]
for n, v in enumerate(families, 1):
    for i in v:
        i['family'] = n

# ---------------------------------------------------------------- can Ace bring it into the game today
TESTED = {(kit, key64(m)) for m, _, kits in KNOWN for kit in kits.split()}
CARRIER_ORDER = lambda h, t: (t[1] in ('', '*'), t[1] == '', (h, t[0]) not in TESTED, WARDROBE[t[0]], t[0])      # best known outfit first, then who brings the fewest other pieces along
for i in items:
    i['cs'] = sorted(i['carriers'].items(), key=lambda t: CARRIER_ORDER(i['id'], t))
    # what the loaded save had stored was loaded because of that save: that is no way for Ace to bring it in
    i['by_save'] = i['loaded'] and i['id'] in STORED and not i['tag'] and not i['r']['in_item_db'] and not i.get('own')
    i['access'] = ACCESS.of(i['id'], i['loaded'] and not i['by_save'], [k for k, _ in i['cs']], i['kind'] == 'Head')

# ---------------------------------------------------------------- the order the menu shows, and the words for the search
natural = lambda s: [(0, int(x), '') if x.isdigit() else (1, 0, x) for x in re.findall(r'\d+|\D+', fold(s))]
items.sort(key=lambda i: int(i['id'], 16))
shown = sorted(range(len(items)), key=lambda n: (KINDS[items[n]['kind']][0], KIND_NO[items[n]['kind']], items[n]['probably'], items[n]['nsrc'] == CODE, items[n]['level'] == 0, natural(items[n]['name']), items[n]['id']))


for i in items:
    i['people'] = sorted({call(k) for k in people_of(i['id'])} | only_named.get(i['id'], set()))
    plain_quote = lambda t: t.replace('’', "'")
    own_name, worn = WORN.sub('', i['name']), ' / '.join(WORN.findall(i['name'])).replace(' (worn by', '').replace(' (as on', '')
    i['words'] = search.words_of(fold, own=plain_quote(own_name.replace(i['id'].upper(), '')) + ' / ' + player_words.get(i['id'], ''),
                                 group=' / '.join([KINDS[i['kind']][1], KINDS[i['kind']][2], i['color'], NAILS.get(i['id'], {}).get('family', ''), plain_quote(re.sub(r'\d+', '', WORN.sub('', i['plain'])))]),
                                 people=plain_quote(' / '.join([worn, *i['people']])), kind=KINDS[i['kind']][1])
index = DD(list)      # word -> [(place in the order to show, where the word is from)]
for rank, n in enumerate(shown):
    for w, field in items[n]['words'].items():
        index[w].append((rank, field))

# ---------------------------------------------------------------- the binary file (layout: items.cpp)
VERSION = 4
pool, pool_at = bytearray(b'\0'), {'': 0}


def text(s):
    if s not in pool_at:
        pool_at[s] = len(pool)
        pool.extend(s.encode('utf-8') + b'\0')
    return pool_at[s]


models = sorted({k for i in items for k in i['carriers']})
model_no = {k: n for n, k in enumerate(models)}
outfits = ['', '*'] + sorted({o for i in items for o in i['carriers'].values()} - {'', '*'})
outfit_no = {o: n for n, o in enumerate(outfits)}
assert len(models) < 65536 and len(outfits) < 65536
rec, states, carry_out, state_at, carry_at = bytearray(), [], [], {}, {}


def share(out, at, xs):
    """Where the list xs starts in out. Equal lists are stored once."""
    xs = tuple(xs)
    if xs not in at:
        at[xs] = len(out)
        out.extend(xs)
    return at[xs]


for i in items:
    cs = i['cs']
    rec += struct.pack('<IIIIIHBBBBBBBBHIBBBB', int(i['id'], 16), text(i['name']), share(states, state_at, i['states']), share(carry_out, carry_at, [(model_no[k], outfit_no[o]) for k, o in cs]), int(i['slot'], 16), len(cs), len(i['states']),
                       KIND_NO[i['kind']], i['who'], i['fit'], i['label'], REASON_NO[i['reason']], i['place'], i['nsrc'], i['state_known'] + 2 * i['loaded'] + 4 * i['probably'] + 8 * i['big'] + 16 * i['animal'],
                       i['family'], COLORS.index(i['color']), i['access'], i['known_from'], i['other'])
assert len(rec) == 40 * len(items)
kind_rows, at = bytearray(), 0
for k, (tab, many, one) in KINDS.items():
    n = sum(i['kind'] == k for i in items)
    kind_rows += struct.pack('<IIIIII', text(many), text(one), tab, at, n, k in HIDDEN)
    at += n
vocab = sorted(index)
vocab_text, vocab_rows, posts = bytearray(b'\n'), bytearray(), bytearray()
for w in vocab:
    vocab_rows += struct.pack('<III', len(vocab_text), len(posts), len(index[w]))
    vocab_text += w.encode() + b'\n'
    last = -1
    for rank, field in index[w]:
        d = (rank - last - 1) << 2 | field
        last = rank
        while d > 127:
            posts.append(d & 127 | 128)
            d >>= 7
        posts.append(d)
u32 = lambda xs: struct.pack('<%dI' % len(xs), *(int(x, 16) if isinstance(x, str) else x for x in xs))
sections = [      # (bytes, rows)
    (bytes(rec), len(items)), (u32(shown), len(shown)), (u32(states), len(states)), (b''.join(struct.pack('<HH', *c) for c in carry_out), len(carry_out)),
    (b''.join(struct.pack('<QII', k, text(model_name.get(k, '')), text(call(k))) for k in models), len(models)),
    (b''.join(struct.pack('<III', 0 if len(o) < 8 else int(o, 16), {'': 0, '*': 1}.get(o, 2), text(OUTFIT_TEXT.get(o) or OUTFIT_NAME.get(o, ''))) for o in outfits), len(outfits)),
    (bytes(kind_rows), len(KINDS)), (u32([text(t) for t in TABS]), len(TABS)), (u32([text(t) for t in LABELS]), len(LABELS)),
    (b''.join(struct.pack('<III', text(k), text(t), lab) for k, (lab, t) in REASONS.items()), len(REASONS)),
    (bytes(vocab_rows), len(vocab)), (bytes(vocab_text), len(vocab_text)), (bytes(posts), len(posts)),
    (b''.join(FOLD[c].encode().ljust(2, b'\0') for c in range(0xC0, 0x180)), 0x180 - 0xC0)]
rank_of = {n: rank for rank, n in enumerate(shown)}
number_of = {i['id']: n for n, i in enumerate(items)}
family_rows, family_items = [(0, 0)], []
for v in families:
    family_rows.append((len(family_items), len(v)))
    family_items += sorted((number_of[i['id']] for i in v), key=rank_of.get)
sections += [(u32([text(c) for c in COLORS]), len(COLORS)), (u32([text(c) for c in access.TEXTS]), len(access.TEXTS)),
             (b''.join(struct.pack('<II', *r) for r in family_rows), len(family_rows)), (u32(family_items), len(family_items))]
sections.append((bytes(pool), len(pool)))
HEAD = 24 + 8 * len(sections)
table, body = b'', bytearray()
for data, n in sections:
    body += b'\0' * (-(HEAD + len(body)) % 8)
    table += struct.pack('<II', HEAD + len(body), n)
    body += data
blob = b'ACEITEMS' + struct.pack('<IIII', VERSION, HEAD + len(body), zlib.crc32(table + body), len(sections)) + table + body
OUT.mkdir(parents=True, exist_ok=True)
(OUT / 'ace-items.bin').write_bytes(blob)
(OUT / 'nail-colors.inc').write_text('// made by catalog/build_items.py from evidence/nails/nails.tsv: a nail piece, and the color measured for its palette and number\n' + ''.join('{0x%s, 0x%s},\n' % (k, n['rgb']) for k, n in sorted(NAILS.items()) if n['measured']), encoding='utf-8', newline='\n')

# ---------------------------------------------------------------- the same rows as text, and searches with their answers
PLACE_TEXT = ('no', 'yes', 'maybe')
with open(OUT / 'ace-items.tsv', 'w', encoding='utf-8', newline='\n') as f:
    f.write('id\tname\ttab\tkind\twho\tfit\tlabel\treason\tplace\tname_from\tslot\tstates\tloaded\tcarriers\tcolor\tfamily\tprobably\tbody\tanimal\taccess\tknown_from\tnot_listed_for\n')
    for i in items:
        tab, many, _ = KINDS[i['kind']]
        f.write('\t'.join([i['id'], i['name'], TABS[tab], many, WHO_TEXT[i['who']], FIT_TEXT[i['fit']], LABELS[i['label']], i['reason'], PLACE_TEXT[i['place']], SRC_TEXT[i['nsrc']],
                           i['slot'], ('' if i['state_known'] else '?') + ','.join(i['states']), 'loaded' if i['loaded'] else '',
                           ','.join('%016x:%s:%s:%s' % (k, model_name.get(k, ''), o if len(o) == 8 else o and 'first', call(k)) for k, o in i['cs']),
                           i['color'], str(i['family'] or ''), 'probably' if i['probably'] else '', 'big' if i['big'] else '', 'animal' if i['animal'] else '', access.CODES[i['access']],
                           WHO_TEXT[i['known_from']] if i['known_from'] else '', WHO_TEXT[i['other']] if i['other'] else '']) + '\n')
QUERIES = ['', 'nail polish', 'red polish', 'toe nails', 'biker jacket', 'BIKER', 'mandy', 'mandy shoes', 'mendez', 'méndez', 'Andrés pants', 't-shirt', 'tshirt', "dre'quan", 'drequan sneakers', 'gold chain',
           'ped', 'nine1nine', 'tattoo back', 'zzzz', 'a', '91ad10a3', '0x91AD10A3', '00eaf759 tank', 'worn by', 'hat red', '247 chug', 'step 3', '  shirt   blue ', '…', 'x' * 70,
           'neck tattoo', 'face tattoo', 'wing tattoo', 'dirt', 'bikini', 'scar', 'cross pants', 'police uniform', 'ear', 'long nails', 'high heels', 'red lipstick', 'belly piercing', 'gold teeth', 'bulletproof vest', 'stockings', 'grey sweatpants', 'fur coat', 'purple hair', 'trainers', 'zzzz hats', 'hats zzzz', 'jaket', 'grey hodie', 'jakcet red', 'scar', 'bald', 'nurse', 'tie', 'chest hair', 'beard', 'unsorted', 'rims', 'spider hoodie', 'left leg flower', 'red dress', 'animal', 'body hair', 'a b c d e f g h i j k l m n o p q r']
FILTERS = ((-1, -1, 0, -1, -1, 0, 0), (0, -1, 1, -1, -1, 0, 0), (0, 15, 2, -1, -1, 0, 0), (-1, -1, 2, 0, -1, 0, 0), (3, -1, 0, 3, -1, 0, 0), (-1, -1, 1, 2, -1, 0, 0), (0, -1, 1, 1, -1, 0, 0),
           (-1, -1, 0, -1, 1, 0, 0), (0, -1, 2, -1, 11, 3, 0), (-1, -1, 1, -1, -1, 8, 0), (4, -1, 0, -1, -1, 0, 1), (4, KIND_NO['Animal'], 0, -1, -1, 0, 0))
asker = search.Search(index, [items[n]['id'] for n in shown], [items[n]['access'] <= access.CAN_ASK for n in shown], fold)
with open(OUT / 'queries.tsv', 'w', encoding='utf-8', newline='\n') as f:
    for q in QUERIES:
        for closest, whole in ((0, 0), (1, 0), (0, 1)):
            for tab, kind, who, label, color, ways, animals in FILTERS[:3] if closest or whole else FILTERS:
                def fits(i):
                    return (tab < 0 or KINDS[i['kind']][0] == tab) and (kind < 0 or KIND_NO[i['kind']] == kind) and (not who or not i['who'] or i['who'] & who) and \
                        (label < 0 or i['label'] == label) and (color < 0 or COLORS.index(i['color']) == color) and (not ways or ways >> i['access'] & 1) and (animals or i['kind'] not in HIDDEN)
                hits = asker.ask(q, [fits(items[n]) for n in shown], closest, whole)
                f.write('\t'.join([q, str(tab), str(kind), str(who), str(label), str(color), str(ways), str(animals), str(closest), str(whole), str(len(hits)), '%08x' % zlib.crc32(' '.join(hits).encode())]) + '\n')

# ---------------------------------------------------------------- counts
lab = lambda i: LABELS[i['label']]
order = lambda c, keys: {k: c[k] for k in keys if c[k]}
people = {'jason': 1, 'lucia': 2}
# ids somebody has seen and that are not in the list: they wait for the scan
waiting = {}
for x in read_table('missing-ids.tsv'):
    if x['id'] not in IDS and x['id'] not in CHILDREN and x['id'] not in BARE:
        waiting[x['id']] = [x['why'], x['who'], x['where'], x['seen_as'], refused_new.get(x['id'], 'no definition, so it cannot be checked')]
for k, why in refused_new.items():
    if k not in CHILDREN and not children.by_definition(P[k] if k in P else {'tags': {}, 'cat': 0}):
        waiting.setdefault(k, ['in the scan' if k in SEEN else 'defined_in_save', '', '', '', why])
with open(OUT / 'left-out.tsv', 'w', encoding='utf-8', newline='\n') as f:      # never listed. hash/ refuses the same ones
    f.write('id\twhy\tcarriers\n' + ''.join('%s\t%s\t%s\n' % (k, CHILDREN[k], ','.join('%016x:' % m for m in sorted(child_on[k]))) for k in sorted(CHILDREN)))
with open(OUT / 'left-out-body.tsv', 'w', encoding='utf-8', newline='\n') as f:      # never listed, but nobody's child: hash/ does not refuse these
    f.write('id\twhy\tsource\n' + ''.join('%s\t%s\t%s\n' % (k, BARE[k], P[k]['src'] if k in P else 'no definition') for k in sorted(BARE)))
assert not set(waiting) & (IDS | set(CHILDREN) | set(BARE)) and not set(BARE) & (IDS | set(CHILDREN))
assert set(P) <= IDS | set(CHILDREN) | set(BARE) | set(waiting), 'a definition is in no file: %s' % sorted(set(P) - IDS - set(CHILDREN) - set(BARE) - set(waiting))[:5]
with open(OUT / 'waiting-for-scan.tsv', 'w', encoding='utf-8', newline='\n') as f:
    f.write('id\tseen_in\twho\twhere\tseen_as\twhy_not_offered\n')
    for k in sorted(waiting):
        f.write('\t'.join([k, *waiting[k]]) + '\n')
S = {'items': len(items), 'file bytes': len(blob), 'scans used': len(scans),
     'by label': order(C(map(lab, items)), LABELS), 'by reason': {'%s | %s' % (LABELS[v[0]], k): n for k, v in REASONS.items() if (n := sum(i['reason'] == k for i in items))},
     'by tab and label': {t: order(C(lab(i) for i in items if KINDS[i['kind']][0] == n), LABELS) for n, t in enumerate(TABS)},
     'by tab': {t: sum(KINDS[i['kind']][0] == n for i in items) for n, t in enumerate(TABS)},
     'by kind': {v[1]: sum(i['kind'] == k for i in items) for k, v in KINDS.items()},
     'by character': order(C('%s (%s)' % (WHO_TEXT[i['who']], FIT_TEXT[i['fit']]) if i['who'] else 'unknown' for i in items),
                           [*('%s (%s)' % (w, f) for w in WHO_TEXT[1:] for f in FIT_TEXT[:0:-1]), 'unknown']),
     'by character and label': {w: order(C(lab(i) for i in items if i['who'] == n), LABELS) for n, w in enumerate(WHO_TEXT)},
     'name from': {t: sum(i['nsrc'] == n for i in items) for n, t in enumerate(SRC_TEXT)},
     'code names by tab': {t: sum(i['nsrc'] == CODE and KINDS[i['kind']][0] == n for i in items) for n, t in enumerate(TABS)},
     'group known only probably': {KINDS[k][1]: n for k, n in C(i['kind'] for i in items if i['probably']).most_common()},
     'groups by character': {v[1]: {WHO_TEXT[w] if w else 'animals' if k in HIDDEN else 'unknown': n for w in (1, 2, 3, 0) if (n := sum(i['kind'] == k and i['who'] == w for i in items))} for k, v in KINDS.items()},
     'made for a bigger body': sum(i['big'] for i in items), 'animals': sum(i['animal'] for i in items),
     'color': {c or 'not known': n for n, c in sorted(((sum(i['color'] == c for i in items), c) for c in COLORS), reverse=True)}, 'color from': dict(color_from),
     'models with more than one piece': len(families), 'pieces of these models': sum(map(len, families)),
     'loaded only because the save of the scan had it stored': sum(i['by_save'] for i in items),
     'can Ace bring it in today': {access.CODES[n]: sum(i['access'] == n for i in items) for n in range(4)},
     'can Ace bring it in today, by tab': {t: {access.CODES[m]: sum(i['access'] == m and KINDS[i['kind']][0] == n for i in items if i['kind'] not in HIDDEN) for m in range(4)} for n, t in enumerate(TABS)},
     'people Ace never asks for because of a child piece': sorted({p.name for p in ACCESS.never}),
     'pieces of children': {'known': len(CHILDREN), 'why': dict(C(CHILDREN.values())), 'left out of this list': len(child_listed)},
     'bare body, left out': {'known': len(BARE), 'why': dict(C(BARE.values())), 'were in the older lists': len(bare_listed)},
     'fits both now, known from one of them before': sum(bool(i['known_from']) for i in items), 'worn by somebody whose kind of body the game does not list': sum(bool(i['other']) for i in items),
     'pieces added': dict(added), 'new pieces not listed': dict(C(refused_new.values())), 'waiting for the scan': dict(C(v[0] for v in waiting.values())), 'pieces in the scan': len(SEEN),
     'definitions': dict(C(p['src'] for p in P.values())), 'rows in the source': SOURCE_ROWS, 'versions added from saves and outfits': sum(map(len, more_states.values())),
     'group changed in step 2': {'%s -> %s' % (KINDS[a][1], KINDS[b][1]): n for (a, b), n in C((i['kind_was'], i['kind']) for i in items if i['kind'] != i['kind_was']).most_common(60)},
     'names changed in step 2': sum(i['name'] != i['name_was'] for i in items), 'names from': dict(renamed2),
     'needs a place': {t: sum(i['place'] == n for i in items) for n, t in enumerate(PLACE_TEXT)},
     'unsorted': sum(i['kind'] == 'Unclassified' for i in items), 'sorted here': dict(sorted_by), 'unclassified in the source': sum(r['category'] == 'Unclassified' for r in rows),
     'body known from the 3D model': body_by_mesh, 'no known model': sum(not i['carriers'] for i in items),
     'no known way to load it (no known model, not loaded in the scan)': sum(not i['carriers'] and not i['loaded'] for i in items),
     'a wearer is known by name only': sum(not i['carriers'] and i['id'] in only_named for i in items),
     'outfit hash known': sum(any(len(o) == 8 for o in i['carriers'].values()) for i in items), "outfit is the first in the model's list": sum('*' in i['carriers'].values() for i in items),
     'no known state (base used)': sum(not i['state_known'] for i in items), 'models': len(models), 'child models left out as carriers': len(kid), 'people left out as children': sorted(child_names),
     'names that clashed': before, 'names made different by': dict(renamed), 'longest name': max(len(i['name']) for i in items), 'names over 60 letters': sum(len(i['name']) > LONG for i in items), 'words in the search': len(vocab),
     'game tests': {k: [next(i['name'] for i in items if i['id'] == k), next(lab(i) for i in items if i['id'] == k), v] for k, v in GAME_TEST.items()}}
(OUT / 'counts.json').write_text(json.dumps(S, indent=1, ensure_ascii=False), encoding='utf-8')
print(json.dumps(S, indent=1, ensure_ascii=False))
print('section bytes', [len(d) for d, _ in sections])
print('%.1f s' % (time.time() - T0))
import second_names  # noqa: E402
second_names.write()
import lookalikes  # noqa: E402
lookalikes.write()
