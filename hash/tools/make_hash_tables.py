# Builds hash/generated/ace-hash.bin: what is known about every piece, for the "Custom hash" section.
# Based on Save Garage by NotHGM (https://github.com/NotHGM/save-garage), GPL-3.0. The child pieces come from Z-ROX by KLVS and Z-ROX.
# Reads ref/ and Ace's list (catalog/generated/ace-items.tsv, so build that first) and asks SaveGarage's own functions, so no rule is written down twice.
#   python -I -B hash/tools/make_hash_tables.py
# The layout is described in hash/src/table.cpp. The game's drawing data itself is not copied: the running game has its own.
import collections, os, re, struct, sys, zlib
sys.dont_write_bytecode = True
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace('\\', '/') + '/'
LIST = ROOT + 'catalog/'
sys.path.insert(0, LIST)
from root import ACE  # the main folder, also when hash/ and catalog/ are copies somewhere below it
SG = ACE.as_posix() + '/ref/save-garage/'
OUT = ROOT + 'hash/generated/ace-hash.bin'
VERSION = 1
WHO = ('lucia', 'jason')
PARTS = ('head', 'hair', 'haircolour', 'brows', 'beard', 'overlay', 'skin', 'tattoo', 'piece')
WHATS = (None, 'head', 'eyes', 'hair', 'haircolour', 'brows', 'beard', 'beardColour', 'lashes', 'overlay', 'skin', 'tattoo', 'piece',
         'hands', 'feet', 'body', 'teeth', 'item')
GROUPS = (None, 'face', 'hair', 'body')
FLAGS = 'Known Cache FixedSlot Clothing Child HeadL HeadJ OwnL OwnJ ForL ForJ BodyL BodyJ Bare'.split()


def with_the_list(L, H):
    """Makes Save Garage's functions know Ace's list too. Returns ({piece of a child: why}, the people who are children, what the list has,
    {piece of the bare body: why}).
    - A definition that only the list knows (VANTA's drawing data, a saved game, the in-game scan) goes into Save Garage's own table, so its own
      rules read the versions and the place from it. No rule is written down twice.
    - A piece without any definition gets the versions the list knows.
    - What belongs to a child is asked in one place for the list and for this table: catalog/children.py.
    - Who a piece is for: Save Garage often knows a piece only from one look of one character. Where the list says, by the game's own body tag, that the
      other one can have it too, this table says so as well. Nobody loses a piece: who Save Garage names stays.
    - Two names of a place are corrected: 75eb5122 is joaat('tattoolegsleevelt'), the left leg. Save Garage calls it the right one. And 69dabb8b is not only
      the chest: one of its tattoos is on the stomach in the game (catalog/gamewords.py, SEEN).
    Nothing else changes: a piece Save Garage does not know is still "unknown" here, and is only put on when the player says so."""
    import csv, json, pathlib
    import bare, charlooksdata as C, children, drawings, scan
    evidence = pathlib.Path(LIST) / 'evidence'
    saves = json.loads((evidence / 'save-definitions.json').read_text(encoding='utf-8'))
    more = {k: text for k, (text, _) in drawings.more_texts(L, saves).items()}
    for k, text in scan.definition_texts(evidence / 'scan').items():
        if k not in L.CUSTOM_CACHE: more.setdefault(k, text)
    parsed = {k: drawings.parse(v.decode() if isinstance(v, bytes) else v) for k, v in [*L.CUSTOM_CACHE.items(), *more.items()]}
    child, people = children.child_pieces(parsed, L, C, H)
    bodies = bare.bare_layers(parsed) | bare.PROTECTED      # not listed, and refused as well: nothing Ace does may put them on
    with open(LIST + 'generated/ace-items.tsv', encoding='utf-8', newline='') as f:
        rows = {r['id']: r for r in csv.DictReader(f, delimiter='\t', quoting=csv.QUOTE_NONE)}
    assert len(rows) > 60000 and not set(rows) & set(child), 'the list and the child check do not agree: build the list first'
    plain = H.states_of
    H.states_of = lambda k: plain(k) or ([] if rows.get(k, {'states': '?'})['states'][0] == '?' else rows[k]['states'].split(','))
    L.CUSTOM_CACHE.update({k: v.encode() for k, v in more.items() if k in rows or k in child or k in bodies})
    known = H.known
    def known_with_list(who, k):
        kn, r = known(who, k), rows.get(k)
        if kn and kn['body'] and r and r['who'] != 'unknown':      # no body at all means "either" there
            kn = {**kn, 'body': sorted({*kn['body'], *(WHO if r['who'] == 'both' else (r['who'],))})}
        return kn
    H.known = known_with_list
    assert H.WHERE_LABELS['75eb5122'] == 'Tattoo, Right Leg' and '%08x' % children.joaat('tattoolegsleevelt') == '75eb5122'
    H.WHERE_LABELS['75eb5122'] = 'Tattoo, Left Leg'
    H.WHERE_LABELS['69dabb8b'] = 'Tattoo, Chest or Belly'
    return child, people, rows, bodies


american = lambda s: s.replace('colour', 'color').replace('Colour', 'Color')   # one spelling in the menu, the one of the game's own names
LAYER_PARTS = {'face': 10, 'hair': 11, 'body': 12, 'worn': 13}     # hash.hpp, Part
# Shop entries have no definition here. Where the game wears them: nails and grills seen in saves, make-up and the piercings by the shop's own slot
SHOP_LAYER = {'908ce235': 'b7f3eca1', '6d815602': 'c9469a2b', '6c67c3c3': 'b1b19590', 'd1845892': 'd45cc3ce'}
PIERCINGS, FACE_PIERCING, CHEST_HAIR = '5f8d7725', '1b2ae76c', '775184b7'
# People have these in their outfit, but in the saves Jason and Lucia have theirs in the look, where they stay when the clothes change
IN_THE_LOOK = {'a228cc57': 'body', '904bb7ce': 'body', '13cf4b00': 'body', '775184b7': 'body', 'b7f3eca1': 'body', 'c9469a2b': 'body', 'b1b19590': 'face'}
LOOK_KINDS = ('Skin details', 'Make-up', 'Heads', 'Eyes', 'Teeth', 'Eyelashes', 'Skin tones', 'Body shape', 'Body parts', 'Body hair', 'Body hair colors', 'Beard and brow colors',
              'Hair colors', 'Hairstyles', 'Beards', 'Eyebrows', 'Other tattoos', 'Shop tattoos')


def layers(L, H, rows):
    """{piece: (the game's category, where such pieces are worn, several at once)}. Everybody in the game wears one piece of a category at a time."""
    import json, pathlib
    import drawings, items, sorting
    saves = json.loads((pathlib.Path(LIST) / 'evidence/save-definitions.json').read_text(encoding='utf-8'))
    kind = lambda k: rows[k]['kind'] if k in rows else '-'
    place = {k: '%08x' % v for k, v in sorting.Definitions(drawings.load(L, saves), kind).place.items()}
    place = {**{k: v for k, v in L.SHAPE_LAYER.items()}, **place}
    import csv      # 26 nail pieces are known from the scan only. Without this Ace has to ask the running game where they go
    with open(LIST + 'evidence/nails/nails.tsv', encoding='utf-8', newline='') as f:
        for r in csv.DictReader(f, delimiter='\t', quoting=csv.QUOTE_NONE): place.setdefault(r['id'], 'c9469a2b' if r['part'] == 'Toes' else 'b7f3eca1')
    seen, kinds = collections.defaultdict(collections.Counter), collections.defaultdict(collections.Counter)
    for p in L.PRESETS.values():
        for g in ('face', 'hair', 'body', 'outfit'):
            for k in {place.get(x[0]) for x in p.get(g) or []} - {None}: seen[k]['worn' if g == 'outfit' else g] += 1
    for k in place: kinds[place[k]][kind(k)] += 1
    def home(c):
        if c in IN_THE_LOOK: return IN_THE_LOOK[c]
        k = next((x for x, _ in kinds[c].most_common() if x != '-'), '-')
        look = k in LOOK_KINDS or c in L.SHAPE_LAYER.values()
        n = collections.Counter({g: m for g, m in seen[c].items() if g != 'worn' or not look})
        return n.most_common(1)[0][0] if n else 'worn' if not look else 'body' if k.startswith('Body') or k.endswith('tattoos') else 'face'
    out = {k: (c, home(c), False) for k, c in place.items()}
    for k in rows:
        e = items.ITEMS.get(int(k, 16)) or {}
        if k in out: continue
        if e.get('s') in SHOP_LAYER: c = SHOP_LAYER[e['s']]
        elif e.get('s') == PIERCINGS and e['l'] == 4: c = FACE_PIERCING     # one in an outfit in every save
        elif e.get('s') == PIERCINGS: out[k] = (PIERCINGS, 'face', True); continue     # up to four in one look in the saves
        elif kind(k) == 'Body hair': c = CHEST_HAIR     # "Hairy Chest" and "Shaved Chest": both only have a name
        else: continue
        out[k] = (c, home(c), False)
    return out


def page_texts():
    """The names the page shows: parts, slots, what a piece is, and the versions of the body piercings."""
    js = open(SG + 'ui/app.js', encoding='utf-8').read()
    def block(name, a, b):
        i = js.index('const %s = %s' % (name, a)) + len('const %s = ' % name)
        return js[i:js.index(b, i)]
    pairs = lambda t: re.findall(r"(?:'([0-9a-f]{8})'|\b([a-zA-Z]+)): '((?:[^'\\]|\\.)*)'", t)
    parts = {a or b: n for a, b, n in pairs(block('AH_PART_NAME', '{', '};'))}
    whats = {a or b: n for a, b, n in pairs(block('AH_WHAT', '{', '};'))}
    slots = re.findall(r"\['([0-9a-f]{8})', '([^']*)'\]", block('AH_SLOTS', '[[', ']];') + ']')
    states = [(a, n) for a, _, n in pairs(block('AH_STATE_NAMES', '{', '}};')) if a]
    return parts, whats, slots, states


def main():
    sys.path[:0] = [SG + 'engine']
    import barber as BB, charlookshash as H, charlooks as L, charlooksdata as C, garmentdata, garmentnames, gamenames, gamewardrobeitems
    import hairdata, hashnames, items, npcoutfits as NO, npcpiecedata, spots, storyhair as SH
    hx = lambda x: '%08x' % (int(x, 16) if isinstance(x, str) else x)
    child, child_people, listed, bodies = with_the_list(L, H)
    assert child_people == {('jason', 'phil_jr')}, child_people       # the same person swap leaves out
    parts_text, whats_text, slots_text, piercings = page_texts()
    assert set(parts_text) == set(PARTS) == set(H.PARTS) and set(whats_text) == set(WHATS[1:]) and dict(slots_text) == H.SLOTS
    assert len(piercings) == 21 == len(H.states_of('809a989f')) and {s for s, _ in piercings} == set(H.states_of('809a989f'))

    uni = {hx(k) for s in (
        L.CUSTOM_CACHE, items.ITEMS, garmentdata.FOUND, H._index(), L.ROLES, C.OWN['lucia'], C.OWN['jason'], L.SHAPE_LAYER, L._PRESET_KITS, L.PIECE_KITS,
        H.BODY_PIERCINGS, L._HAIR, L._FACE, L._BEARD, hairdata.STYLES, hairdata.COLOURS, hairdata.NAMES, SH.STORY_STYLE_IDS, SH.COLOUR_NAMES,
        BB.NAMES, BB.ALL_STYLES, BB.ALL_COLOURS, BB.LOOK_HAIR, BB.BEARD_KITS, BB.BC_ITEMS, BB.BC_SUBS, BB.BROW_IDS, BB.LASH_IDS, BB.BD.ALL_BEARD_COLOURS,
        gamenames.ITEMS, gamewardrobeitems.NOT_OFFERED, garmentnames.LABELS, garmentnames.ALSO, npcpiecedata.PIECES, hashnames._table(), child, listed, bodies) for k in s}
    uni.discard('00000000')

    layer = layers(L, H, listed)
    spots.refile(L, {k: int(c, 16) for k, (c, _, _) in layer.items()})                                     # after that: only the group of a piece is Ace's own, not what it is or where it goes

    pool, texts = bytearray(b'\0'), {None: 0}
    def text(s):
        if s not in texts:
            assert '\0' not in s and s
            texts[s] = len(pool); pool.extend(s.encode() + b'\0')
        return texts[s]

    # slots: the 18 a player can pick first, then the others a garment of the item list can have of its own
    own_slots = {e['s'] for e in items.ITEMS.values() if e.get('l') == 4 and e.get('s')}
    slots = [''] + [s for s, _ in slots_text] + sorted(own_slots - set(H.SLOTS))
    assert len(slots) <= 32
    areas = [''] + sorted(set(NO.AREAS) | set(NO.SLOT_AREA.values()) | set(NO.LABEL_AREA.values()))
    slot_rows = [struct.pack('<IIBBH', int(s or '0', 16), text(H.SLOTS.get(s)), areas.index(NO.SLOT_AREA.get(s, '')), s in H.SLOTS, 0) for s in slots]
    area_rows = [struct.pack('<I', sum(1 << slots.index(s) for s in NO.AREAS.get(a, ()))) for a in areas]

    states, lists, list_rows = [], {(): 0}, [(0, 0)]
    wheres, where_rows = {None: 0}, [struct.pack('<IIIBBH', 0, 0, 0, 255, 0, 0)]
    codes, rows, count = set(), [], collections.Counter()
    fallback = {}                                       # the area of a piece on a slot that names none
    for k in sorted(uni):
        kn = {w: H.known(w, k) for w in WHO}
        a, b = kn['jason'], kn['lucia']
        assert (a is None) == (b is None)
        if a:
            assert b == {**a, 'parts': [p for p in a['parts'] if p != 'beard']}
        flags, e = set(), items.ITEMS.get(int(k, 16)) or {}
        def put(n, on):
            if on: flags.add(n)
        cached = k in L.CUSTOM_CACHE
        put('Known', a is not None); put('Cache', cached); put('Clothing', e.get('k') == 'clothing'); put('Child', k in child); put('Bare', k in bodies)
        put('FixedSlot', e.get('l') == 4 and e.get('s'))
        for w, x in (('lucia', 'L'), ('jason', 'J')):
            put('Head' + x, L.is_head(w, k)); put('Own' + x, k in C.OWN[w]); put('For' + x, items.WHO_CODE[w] in (e.get('c') or ''))
            put('Body' + x, a is not None and w in a['body'])
        st = tuple(H.states_of(k))
        if st not in lists:
            lists[st] = len(list_rows); list_rows.append((len(states), len(st))); states.extend(st)
        if cached:                                      # the same test H.is_version makes
            raw = L.CUSTOM_CACHE[k]
            codes |= {s for s in st if (b'"0x%s"' % s.encode()) in raw}
        w = H.where_of(k); wk = tuple(w.values()) if w else None
        if wk not in wheres:
            wheres[wk] = len(where_rows)
            where_rows.append(struct.pack('<IIIBBH', int(w['category'], 16), text(w['label']), int(w['slot'] or '0', 16), PARTS.index(w['part']) if w['part'] else 255, 0, 0))
        layer_row = 0
        if k in layer:
            c, part, many = layer[k]
            if layer[k] not in wheres:
                wheres[layer[k]] = len(where_rows)
                where_rows.append(struct.pack('<IIIBBH', int(c, 16), 0, 0, 255, LAYER_PARTS[part] | many << 7, GROUPS.index(spots.spot(int(c, 16)))))
            layer_row = wheres[layer[k]]
            count['layer, ' + part] += 1
        slot = slots.index(e['s']) if e.get('s') in slots else 0
        assert not ('FixedSlot' in flags and not slot)
        own_area = NO.covers(k) or ''
        # covers() looks at the slot first; a piece put on a slot without an area falls back to its kind. Ask with such a slot
        no_area = NO.covers(k, 'ffffffff') or ''
        assert own_area == (NO.SLOT_AREA.get(e['s']) or no_area if 'FixedSlot' in flags else no_area)
        fits = [sum(1 << i for i, p in enumerate(PARTS[:8]) if H.fits(w2, k, p, {})) for w2 in WHO]
        groups = [GROUPS.index(L.group_of(w2, k)) for w2 in WHO]
        name = H.name_of('lucia', k)
        assert name == H.name_of('jason', k)
        count['only in Ace\'s list'] += k in listed and a is None and not cached and not name
        rows.append(struct.pack('<IIHHHHBBBBBBH', int(k, 16), text(name or None), lists[st], wheres[wk], sum(1 << PARTS.index(p) for p in a['parts']) if a else 0,
                                sum(1 << FLAGS.index(f) for f in flags), WHATS.index(a['what']) if a else 0, slot, areas.index(no_area), groups[0] | groups[1] << 4,
                                fits[0], fits[1], layer_row))
        for f in flags: count[f] += 1
        count['Name'] += bool(name)
    codes = sorted(s for s in codes if s not in L.CUSTOM_CACHE)
    assert set(listed) <= uni and len(list_rows) < 65536 and len(where_rows) < 65536
    u32 = lambda xs: b''.join(struct.pack('<I', x) for x in xs)
    sections = [(b''.join(rows), len(rows)), (b''.join(struct.pack('<II', *x) for x in list_rows), len(list_rows)), (u32(int(s, 16) for s in states), len(states)),
                (b''.join(where_rows), len(where_rows)), (u32(int(s, 16) for s in codes), len(codes)), (b''.join(slot_rows), len(slot_rows)),
                (b''.join(area_rows), len(area_rows)), (b''.join(struct.pack('<II', int(s, 16), text(n)) for s, n in piercings), len(piercings)),
                (u32(text(american(parts_text[p])) for p in PARTS), len(PARTS)), (u32(text(american(whats_text[w])) if w else 0 for w in WHATS), len(WHATS))]
    sections.append((bytes(pool), len(pool)))
    at, table, body = 24 + 8 * len(sections), b'', b''
    for data, n in sections:
        pad = -(at + len(body)) % 8
        body += b'\0' * pad
        table += struct.pack('<II', at + len(body), n)
        body += data
    rest = table + body
    out = b'ACEHASHT' + struct.pack('<IIII', VERSION, 24 + len(rest), zlib.crc32(rest), len(sections)) + rest
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    open(OUT, 'wb').write(out)
    print('pieces', len(rows), 'version codes', len(codes), 'state lists', len(list_rows), 'places in the data', len(where_rows), 'child', len(child), 'bytes', len(out))
    print(dict(count))


if __name__ == '__main__':
    main()
