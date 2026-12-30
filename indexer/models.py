"""Which models the indexer may ask the game for, and why not the others. Reads local lists only.

    python -I -B indexer/models.py          writes indexer/models-left-out.txt and prints the counts

The rule: a model is asked for only when nothing speaks for a child and something speaks for a grown person. In doubt it stays out,
with the reason in the list. A person can look at those: a line with the name in indexer/looked-at.txt lets Ace ask for it, except for children."""
import collections, csv, json, pathlib, re, sys
sys.dont_write_bytecode = True
ACE = pathlib.Path(__file__).resolve().parents[1]
HERE, SG, VT = ACE / 'indexer', ACE / 'ref/save-garage/engine', ACE / 'ref/vanta-1120/source/src'
sys.path.insert(0, str(SG))
import charlooks as CL, charlooksadd as CA, charlooksdata as CD  # noqa: E402
rd = lambda p: (ACE / p).read_text(encoding='utf-8')
C, DD = collections.Counter, collections.defaultdict
key64 = CA.murmur3_64

# ---- what is known about pieces
CHILD_ITEMS = set(re.findall(r'0x([0-9a-f]{8})', re.search(r'\bCHILD_ITEMS\s*\[[^\]]*\]\s*=\s*\{(.*?)\};', rd('ref/vanta-1120/source/src/zrox_tables.hpp'), re.S)[1].lower()))
ITEMS = {r['id']: r for r in csv.DictReader(open(ACE / 'catalog/generated/ace-items.tsv', encoding='utf-8'), delimiter='\t', quoting=csv.QUOTE_NONE)}
DRAW = {}
for line in open(ACE / 'sources/rpf_drawings.txt', encoding='utf-8'):
    p = line.rstrip('\n').split(' ', 2)
    if len(p) > 2: DRAW[p[1].lower()] = p[2]
for source in (CL.ALL_CACHE, CL.CUSTOM_CACHE):
    for k, v in source.items(): DRAW[k] = v.decode() if isinstance(v, bytes) else v
# The game's own words on a piece: tag "pedtype" (3a57a0fc) says for whom it is, "kid" and "infant" among them
PEDTYPE, KID, INFANT = '3a57a0fc', 'df3d37b1', '63c8ca33'
ADULT_ONLY = {'ec8426cf', '69bf94f9', '581034ce', '5c0bdd1f'}  # values no child piece has: a piece with one of them and "kid" fits everybody
def pedtypes(text):
    t = text[text.rfind('"$0x12f85293":'):]
    out = set()
    for vs in re.findall(r'"\$key":"0x' + PEDTYPE + r'"((?:,"\$0x063fa3f2":\{"\$data":"0x[0-9a-f]{8}"\})+)', t[:t.find('"$0x9a289423"')]): out.update(re.findall(r'0x([0-9a-f]{8})"\}', vs))
    return out
TYPES = {k: pedtypes(v) for k, v in DRAW.items()}
for_child = lambda t: bool(t & {KID, INFANT}) and not t & ADULT_ONLY
KID_PIECES = CHILD_ITEMS | {k for k, t in TYPES.items() if for_child(t)}
# An empty placeholder: tagged "infant", but without shape, texture or template, and in the wardrobes of bus drivers and builders alike
# (seen in the game). It is never listed, but it says nothing about who uses the wardrobe. By name only, not by a rule
BLANK = {'10db4714'}
for k in BLANK:
    files = re.findall(r'"\$0x(?:41acf8eb|ead733fc|d689b17f|9d1000d8)":\{"\$data":"0x([0-9a-f]{16})"\}', DRAW[k])
    assert k in KID_PIECES - CHILD_ITEMS and files and not any(int(f, 16) for f in files) and '"$0x080eec39":{"$data":"0x00000000"}' in DRAW[k], k + ' is not empty'

# ---- what is known about models
STOCK = {int(a, 16): b for a, b in re.findall(r'0x([0-9A-F]{16})ull,(?:[ \t]*// (\S+))?', rd('ref/vicehook/src/stockpeds.h'))}
adult = rd('ref/vanta-1120/source/src/people_adult.inc')
cut = adult.index('CHILD_MODELS[')
keys = lambda t: {int(x, 16) for x in re.findall(r'0x([0-9A-F]{16})', t)}
ADULT_MODELS, CHILD = keys(adult[:cut]), keys(adult[cut:])
PEOPLE = {int(k, 16) for k in re.findall(r'^\{"[^"]*","[^"]*","[^"]*",0x([0-9a-f]{16})ull', rd('swap/src/people_data.inc'), re.M)}
for a, b in re.findall(r'0x([0-9A-F]{16})ULL,\s*// (\w+)', adult): STOCK[int(a, 16)] = STOCK.get(int(a, 16)) or b  # adds the children the game's list lacks: never asked for
names = set(re.findall(r'^([a-z]\w+)', rd('ref/vanta-1120/plugins/vanta_people.txt'), re.M)) | {p['model'] for p in CL.PRESETS.values() if p.get('model')}
for f in ('npclibrary.py', 'charlooks.py', 'charlooksadd.py'): names |= set(re.findall(r'\b[a-z]\w+_\w+\b', (SG / f).read_text(encoding='utf-8', errors='replace')))
for n in names:  # a name some other list knows
    if not n.startswith('0x') and key64(n) in STOCK: STOCK[key64(n)] = STOCK[key64(n)] or n
WHY_CHILD = {k: 'on the list of child models' for k in CHILD}
for (w, _), p in CL.PRESETS.items():  # a person with a child's head is a child, also when no list says so
    if p.get('model') and any(k in CHILD_ITEMS and (CD.OWN[w].get(k) or CL.ROLES.get(k)) == 'head' for k, _ in p.get('face') or []):
        m = p['model']
        if not m.startswith('0x'): WHY_CHILD.setdefault(key64(m), "has a child's head")
        elif len(m) == 18: WHY_CHILD.setdefault(int(m, 16), "has a child's head")
WEAR = DD(set)
for line in open(ACE / 'sources/vanta-catalog.jsonl', encoding='utf-8'):
    r = json.loads(line)
    for o in r['owners']: WEAR[int(o, 16)].add(r['id'])
LEFT_OUT = list(csv.DictReader(open(ACE / 'catalog/generated/left-out.tsv', encoding='utf-8'), delimiter='\t', quoting=csv.QUOTE_NONE)) # children's pieces: no longer in the list, but who wears one is held back
for r in [*ITEMS.values(), *LEFT_OUT]:
    for k in re.findall(r'(?:^|,)([0-9a-f]{16}):', r['carriers'] or ''): WEAR[int(k, 16)].add(r['id'])

ANIMALS = {'crm', 'crb', 'crf', 'crr', 'cra', 'crc', 'cri'}
# a word anywhere in the name, or one that has to stand alone ("lil" is in Liliana, "son" in Jackson)
WORDS = ('kid', 'boy', 'girl', 'teen', 'youth', 'school', 'baby', 'child', 'junior', 'toddler', 'infant', 'cousin', 'niece', 'nephew', 'daughter', 'sister', 'brother',
         'little', 'young', 'pupil', 'student', 'scout', 'juvenile', 'orphan', 'camper', 'newborn', 'grandson')
ALONE = ('son', 'lil', 'jr', 'small', 'tiny', 'minor', 'tot', 'prom', 'college', 'campus')
# names with such a word that are clearly grown people. The word and the reason
CLEARED = [('kidnap', 'a kidnapping mission'), ('kidnp', 'a kidnapping mission'), ('sugarbaby', 'a grown woman with a sugar daddy'), ('promotergirl', 'works for a nightclub'),
           ('playboy', 'a kind of hotel guest'), ('flightschool', 'staff of a flying school'), ('camperrvpark', 'lives on a trailer park')]
def word_in(name):
    rest = name.lower()
    for w, _ in CLEARED: rest = rest.replace(w, '')
    return next((w for w in WORDS if w in rest), None) or next((w for w in ALONE if w in rest.split('_')), None)

# these say little about who wears them
SMALL = {'Hats and caps', 'Glasses', 'Necklaces and chains', 'Masks', 'Bracelets', 'Watches', 'Helmets', 'Rings', 'Gloves', 'Bags', 'Accessories', 'Headphones'}
looked = HERE / 'looked-at.txt'
LOOKED_AT = {int(w, 16) if re.fullmatch('[0-9a-f]{16}', w) else key64(w) for l in (looked.read_text(encoding='utf-8').splitlines() if looked.is_file() else []) if (w := l.split('#')[0].strip())}

def evidence(k):
    """Known pieces of the model that are made for a grown body: (clothes and shoes for Jason's or Lucia's own body, these and hats and
    the like, all pieces, doubtful pieces)."""
    own = body = doubt = 0
    for i in WEAR[k]:
        t, r = TYPES.get(i, set()), ITEMS.get(i)
        doubt += i in KID_PIECES
        fits = bool(r) and r['tab'] == 'Clothing' and r['fit'] == 'made for' and bool(t & {'1c2b2213', '6d155a1b'}) and not t & {KID, INFANT}
        own += fits; body += fits and r['kind'] not in SMALL
    return body, own, len(WEAR[k]), doubt

NOTHING_KNOWN = 'nothing says that this is a grown person: in none of our lists of people, and no known clothes'
LOAD, HELD, KIDS, NOT_PEOPLE, UNKNOWN = 'load', 'held', 'child', 'not people', 'unknown'
def judge(k, name):
    body, own, known, doubt = evidence(k)
    if k in WHY_CHILD: return KIDS, WHY_CHILD[k]
    head = name.split('_')[0]
    if head in ANIMALS: return NOT_PEOPLE, 'animal'
    if head == 'shops': return NOT_PEOPLE, 'shop dummy'
    if doubt: return HELD, f'{doubt} of its {known} known pieces are made for a child'
    if k in LOOKED_AT: return LOAD, 'a person has looked'
    if own >= 5 and body >= 3 and not name: return LOAD, f'no name, but {body} known clothes and shoes are made for a grown body, and none for a child'
    if not name: return HELD, f'no name, and only {body} known clothes and shoes made for a grown body'
    word = word_in(name)
    if word: return HELD, f'"{word}" is in the name'
    if head in ('cs', 'css', 'csc', 'ig', 'con') and k not in ADULT_MODELS and k not in PEOPLE:
        if body >= 3: return LOAD, f'story person, {body} known clothes and shoes are made for a grown body, and none for a child'
        return HELD, f'story person nobody has looked at, and only {body} known clothes and shoes made for a grown body'
    # "s" are people at work: police, fire brigade, shops. For the others a name like ie_ccrash_m_00 says nothing about the age
    if not body and head != 's' and k not in ADULT_MODELS and k not in PEOPLE: return UNKNOWN, NOTHING_KNOWN
    return LOAD, ''
def all_models():
    out = {}
    for k in {**STOCK, **{k: '' for k in WHY_CHILD}, **{k: '' for k in WEAR}}:
        name = STOCK.get(k, '')
        out[k] = (name, *(judge(k, name) if k in STOCK or k in WHY_CHILD else (HELD, "not in the game's own list of people")))
    return out

if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    M = all_models()
    show = lambda k: f'{k:016x} {M[k][0] or "(no name)"}'
    pick = lambda what: sorted((k for k in M if M[k][1] == what), key=lambda k: (M[k][0] == '', M[k][0], k))
    cleared = [k for k in pick(LOAD) if any(w in M[k][0].lower() for w, _ in CLEARED)]
    L = ['Models the Ace indexer does not ask the game for. Made by indexer/models.py, do not edit.', '',
         f'{len(M)} models are known. Asked for: {len(pick(LOAD))}. Children: {len(pick(KIDS))}. Held back: {len(pick(HELD))}. Nothing known: {len(pick(UNKNOWN))}. Not people: {len(pick(NOT_PEOPLE))}.',
         'If a grown person shares a wardrobe with a child or somebody held back, that wardrobe is not asked for either (the plugin looks when it runs).', '',
         '== Children: never', *(f'{show(k)}  -  {M[k][2]}' for k in pick(KIDS)), '',
         '== Held back, to be checked by a person', *(f'{show(k)}  -  {M[k][2]}' for k in pick(HELD)), '',
         f'== Not asked for: {NOTHING_KNOWN}. {len(pick(UNKNOWN))} models', '   They don\'t close a wardrobe that a grown person uses too. New pieces are most likely here. Put the names a person has looked at into indexer/looked-at.txt, one in a line, and build again.',
         *(show(k) for k in pick(UNKNOWN)), '',
         '== Asked for although the name has a word like "kid" or "boy" in it',
         *(f'{show(k)}  -  {next((r for w, r in CLEARED if w in M[k][0].lower()), M[k][2])}' for k in cleared), '',
         '== Asked for without a name, or a story person nobody has looked at', *(f'{show(k)}  -  {M[k][2]}' for k in pick(LOAD) if M[k][2]), '',
         f'== Not people: {len(pick(NOT_PEOPLE))}', *(f'{show(k)}  -  {M[k][2]}' for k in pick(NOT_PEOPLE)), '']
    (HERE / 'models-left-out.txt').write_text('\n'.join(L), encoding='utf-8', newline='\n')
    print(C(v[1] for v in M.values())); print('kid pieces', len(KID_PIECES), 'not in the known child list', len(KID_PIECES - CHILD_ITEMS), 'of them in Ace', sorted((KID_PIECES - CHILD_ITEMS) & set(ITEMS)))
