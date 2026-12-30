"""Which pieces belong to a child character, or may. Ace never lists one and never puts one on. When in doubt a piece is in here.

Used by build_items.py (what stays out of the list) and by hash/tools/make_hash_tables.py (what "Custom hash" refuses), so both always agree.
Based on Save Garage by NotHGM (GPL-3.0). Rule 1 comes from Z-ROX by KLVS and Z-ROX."""
import collections, re
from gamewords import CAT, joaat
from root import ACE
PED, GROUP = joaat('pedtype'), 0x2a8cdb1d
KID, INFANT, KIDS = joaat('kid'), joaat('infant'), joaat('kids')
ADULT_ONLY = {joaat(x) for x in ('male_xxl', 'female_xxl', 'male_bodybuilder', 'female_bodybuilder')}     # no piece of a child has one of these
CHILD_WORDS = {'bodylowersi', 'bodyuppersi', 'bodylowersk', 'bodyuppersk'}
MODELS = 16


def by_definition(p):
    """Why this definition is a child's, or ''. The plain words male and female do not make a piece an adult's: children have them too."""
    body = set(p['tags'].get(PED, ()))
    if body & {KID, INFANT} and not body & ADULT_ONLY:
        return 'its body tag names children and no body only grown people have'
    if set(p['tags'].get(GROUP, ())) & {KIDS, INFANT}:
        return 'its group tag is "kids"'
    if CAT.get(p['cat']) in CHILD_WORDS:
        return "its category is a child's body"
    return ''


def child_pieces(P, L, C, H):
    """{piece: why}, and the people Save Garage has who are children. P: every definition (drawings.py); L, C, H: Save Garage's charlooks, charlooksdata, charlookshash.
    1. Z-ROX's list, as swap/tools/make_people.py reads it. All of it, also the eyes an adult (cs_arnica) has too.
    2. What only the people swap leaves out as children have in Save Garage.
    3. What only child models wear in VANTA's list of wearers (ca9e0ac5).
    4. What its own definition calls a child's (by_definition).
    5. What draws the 3D model of one of these, when no piece with that model is known from an adult: the same head in another version, for example.
    A piece of 2 that VANTA knows from an adult model is not one (57984996, a plain T-shirt)."""
    read = lambda f: (ACE / 'ref/vanta-1120' / f).read_text(encoding='utf-8', errors='replace')
    listed = set(re.findall(r'0x([0-9a-f]{8})', re.search(r'\bCHILD_ITEMS\s*\[[^\]]*\]\s*=\s*\{(.*?)\};', read('source/src/zrox_tables.hpp'), re.S).group(1).lower()))
    a = read('source/src/people_adult.inc')
    models = set(re.findall(r'0x([0-9A-F]{16})', a[a.index('CHILD_MODELS['):].upper().replace('0X', '0x')))
    wearers = collections.defaultdict(set)
    for k, m in re.findall(r'\{0x([0-9A-F]{8})u, 0x([0-9A-F]{16})ull\}', read('trainer/src/wardrobe_catalog.inc')):
        wearers[k.lower()].add(m)
    assert len(listed) == 103 and len(models) == MODELS and len(wearers) > 7000
    raw = {**L.PRESETS, **L.library()}
    all_of = lambda p: {k for g in ('face', 'hair', 'body', 'outfit', 'npcOutfit', 'worn', 'pieces') for k, *_ in p.get(g) or []}
    child = {x for x, p in raw.items() if {k for k, _ in p['face'] if (C.OWN[x[0]].get(k) or L.ROLES.get(k)) == 'head'} & listed}
    adults = set(C.OWN['lucia']) | set(C.OWN['jason']) | {k for x, p in raw.items() if x not in child for k in all_of(p)} | {k for k, w in wearers.items() if w - models}
    out = {k: "Z-ROX's list of children" for k in listed}
    for k in {k for x in child for k in all_of(raw[x])} - adults:
        out.setdefault(k, 'only a child has it in Save Garage')
    for k, w in wearers.items():
        if w <= models:
            out.setdefault(k, "only children wear it in VANTA's list")
    for k, p in P.items():
        if why := by_definition(p):
            out.setdefault(k, why)

    draws, users = {}, collections.defaultdict(set)      # piece -> its 3D models, and the other way round
    for k, p in P.items():
        draws[k] = {s['shape'] for s in p['st'] if s['shape']}
        for m in draws[k]:
            users[m].add(k)
    grown = lambda k: k not in out and (k in adults or any(H.known(w, k) for w in ('lucia', 'jason')) or bool(set(P[k]['tags'].get(PED, ())) & ADULT_ONLY))
    todo = sorted(out)
    while todo:
        for m in sorted(draws.get(todo.pop(), ())):
            if not any(grown(k) for k in users[m]):
                for k in sorted(users[m] - set(out)):
                    out[k] = 'it draws the same 3D model as a piece of a child'
                    todo.append(k)
    return out, child


def refuse_new(k, p, children):
    """Why a piece nobody knew before may not be listed, or ''. It needs a full definition that says it is made for grown people."""
    if k in children:
        return children[k]
    if p is None:
        return 'no definition, so it cannot be checked'
    if why := by_definition(p):
        return why
    if not p['tags'].get(PED):
        return 'its definition does not say whose body it is for'
    if not p['st']:
        return 'its definition has no version'
    return ''
