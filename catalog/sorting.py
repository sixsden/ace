"""Sorts and names pieces from the game's own definitions (drawings.py), with the game's own words (gamewords.py).

sort(rows, P, draft) -> {id: result}. `rows` are the pieces as the older sources name them (build_items.py, step 1), P the definitions.
Measured against 57,000 pieces with a known group. A rule counts as sure when it was right for 98 % or more."""
import collections, re
from gamewords import B, CAT, COL, FAB, G, GC, GR, MARKS, NICE, NOUN, SEEN_TATTOO, SKIP, THING, VAL, ZONE, joaat as J, tattoo_place
from root import ACE
C, DD = collections.Counter, collections.defaultdict
TYPE, SUB, PED, COLOUR, STYLE, STYLE2, DESIGN, MARK = 0x2d497cdb, J('cosmetictype'), J('pedtype'), 0xe60617ae, J('style'), 0x2a8cdb1d, 0xd9f1087b, 0x37192355
HAIR_COLOUR, STRENGTH, LENGTH, HEAD_BODY = 0xb28c2b3f, 0x0a3d7e4e, 0xfe330559, 0xfa177698
KID, INFANT, ANIMAL = J('kid'), J('infant'), J('animal')
MA, FE, MX, FX, MB, FB = (J(x) for x in ('male', 'female', 'male_xxl', 'female_xxl', 'male_bodybuilder', 'female_bodybuilder'))
MALE, FEMALE = {MA, MX, MB}, {FE, FX, FB}
ANIMALS = {J(x) for x in ('animalbodypart', 'animalgroom', 'animalgarment', 'animalcosmetic')}
CHILD_WORDS = {'bodylowersi', 'bodyuppersi', 'bodylowersk', 'bodyuppersk'}
SAME = {'Chest hair': 'Body hair', 'Shop tattoos': 'Other tattoos', 'Swimsuits and bodysuits': 'Underwear and bikini bottoms'}
norm = lambda k: SAME.get(k, k)
SHAPE_CATS = {int(a, 16) for a in re.findall(r'\{0x([0-9a-f]{8})u, "[^"]+", "gc', (ACE / 'ref/vanta-1120/source/src/core/save_look_data.inc').read_text(encoding='utf-8'))}
GAME = {a.lower(): int(b, 16) for a, b in re.findall(r'\{0x([0-9A-F]{8})u, 0x([0-9A-F]{8})u\}', (ACE / 'ref/vanta-1120/source/src/people_slots.inc').read_text())}


class Definitions:
    """The definitions, and what several of them together say: the category of a piece without one, and which shapes mean "nothing to draw"."""

    def __init__(self, P, kind_of):
        self.P = P
        by_design = {k: DD(C) for k in (DESIGN, MARK)}
        for i, p in P.items():
            if p['cat']:
                for k in by_design:
                    for d in self.tag(i, k):
                        by_design[k][d][p['cat']] += 1
        self.place, self.how_place = {}, {}
        for i, p in P.items():
            c, h = p['cat'], 'own category'
            if not c and i in GAME:
                c, h = GAME[i], 'place read in the running game'
            if not c:
                n = C()
                for k in by_design:
                    for d in self.tag(i, k):
                        n.update(by_design[k].get(d, {}))
                c, h = n.most_common(1)[0][0] if n and n.most_common(1)[0][1] >= .9 * sum(n.values()) else 0, 'same design as pieces with a category'
            if not c and self.tag(i, SUB) == [0x83cc4207]:
                c, h = 0x83cc4207, 'own type tag'
            if c:
                self.place[i], self.how_place[i] = c, h
        shape_kinds = DD(C)
        for i, p in P.items():
            for s in p['st']:
                if s['shape']:
                    shape_kinds[s['shape']][kind_of(i)] += 1
        self.empty = {s for s, c in shape_kinds.items() if sum(c.values()) > 300 and c.most_common(1)[0][1] < .7 * sum(c.values())}      # shared by everything

    def tag(self, i, k):
        return self.P[i]['tags'].get(k, []) if i in self.P else []

    def words(self, i, k):
        return [VAL[v] for v in self.tag(i, k) if v in VAL]

    def word(self, i):
        return CAT.get(self.place.get(i))

    def shapes(self, i):
        return list(dict.fromkeys(s['shape'] for s in self.P[i]['st'] if s['shape'] and s['shape'] not in self.empty)) if i in self.P else []

    def body(self, i):
        """Whose body, from the tag that lists the body types a piece is made for."""
        t = set(self.tag(i, PED))
        if not t:
            return None
        if t <= {ANIMAL, J('animal_small')}:
            return 'nobody'
        a, b = bool(t & MALE), bool(t & FEMALE)
        if t & {MA, FE}:
            return 'both' if a and b else 'jason' if a else 'lucia'
        return 'big man' if a and not b else 'big woman' if b and not a else 'big'

    def rule(self, i):
        """(rule, group) from the game's own fields. Nothing is learned, so no known answer can leak into it."""
        if i not in self.P:
            return None, None
        ty, su, w = set(self.tag(i, TYPE)), self.tag(i, SUB), self.word(i)
        if ty & ANIMALS:
            return 'animal type', 'Animal parts'
        if self.place.get(i) in SHAPE_CATS or J('bodyshape') in ty:
            return 'body shape type', 'Body shape'
        if J('skintone') in ty or su == [J('skintone')]:
            return 'skin tone type', 'Skin tones'
        if su == [J('tattoo')]:
            return 'tattoo type', 'Other tattoos'
        if su == [J('makeup')]:
            return 'make-up type', 'Make-up'
        if su == [J('skinlayer')]:
            return 'skin layer type', 'Make-up' if w == 'complexion_blush_head' else 'Skin details'
        if su == [0x83cc4207]:
            return 'dirt settings type', 'Skin details'
        if su == [0x846eecf4]:
            return 'overlay type 846eecf4', 'Skin details'
        if w and w.startswith('gore'):
            return 'gore category', 'Other pieces'
        for t, m in ((J('garment'), G), (J('bodypart'), B), (J('groom'), GR), (0xd0e32028, GC)):
            if t in ty and w in m:
                return 'category "%s"' % w, m[w]
        return None, None


SURE = {'tattoo type', 'make-up type', 'skin layer type', 'animal type', 'body shape type', 'skin tone type', 'dirt settings type'}


def rate(D, stat, i):
    """group, confidence, evidence. sure = the rule was right for 98 % or more of the pieces known before."""
    r, k = D.rule(i)
    if not k:
        return None, '', ''
    ev = '%s; place: %s' % (r, D.how_place.get(i, 'none'))
    known, share = stat.get(r, (0, 0))
    if r in SURE:
        return k, 'sure', ev
    if r == 'gore category':
        return k, 'probably', ev + '; word "%s", the style tag fits it' % D.word(i)
    if known >= 20 and share >= 98:
        return k, 'sure', ev
    if r.startswith('category') and share >= 98:
        return k, 'probably', ev + '; only %d known pieces to check with' % known
    return k, 'probably' if share >= 80 or known < 5 or k == 'Body hair' else '', ev


ANIMAL_WORD = {'fullbody': 'body', 'heads': 'head', 'furhead': 'fur, head', 'furbody': 'fur, body', 'feather': 'feathers', 'collars': 'collar', 'animal_costume': 'costume', 'fish_gill': 'fish gills', 'feather_head': 'feathers, head',
               'feather_tail': 'feathers, tail', 'feather_neck': 'feathers, neck'} | {w: w for w in ('eyes', 'teeth', 'tail', 'horns', 'antlers', 'tongue', 'hats', 'hair')}
SLEEVED = ('crewneck', 'polo', 'shirt', 'vneck', 'henley', 'zip', 'pullover', 'crop', 'casual', 'generic')
RENAMES = ('pants', 'shoes', 'boots', 'jacket', 'shirt', 't-shirt', 'hat', 'fitted hat', 'face or head wrap', 'mask', 'underwear', 'tie or neckwear', 'dress', 'coverall', 'belt piece', 'necklace', 'shorts', 'hairstyle', 'coat', 'bodice')


def plain_name(D, hair_names, i, k):
    """The name without its number, and what the number counts."""
    w, col = D.word(i), D.words(i, COLOUR)
    col = COL.get(col[0], col[0].capitalize()) if col else ''
    if k == 'Animal parts':
        return 'Animal ' + ANIMAL_WORD.get(w, 'part'), 'shape'
    if k == 'Other tattoos':
        z = SEEN_TATTOO.get(i) or (tattoo_place(w) if w and w.startswith('tattoo') else None)
        return 'Tattoo' + (', ' + z if z else ', place not known'), 'design'
    if k in ('Skin details', 'Make-up') and D.tag(i, SUB):
        if w and '_' in w:
            a, z = w.rsplit('_', 1)
            return '%s, %s' % (MARKS[a], ZONE.get(z, z)), 'mark'
        if D.tag(i, SUB) == [0x846eecf4]:
            return 'Probably dirt or stains', 'design'
        if D.tag(i, SUB) == [0x83cc4207]:
            return 'Dirt setting', 'none'
        if D.tag(i, SUB) == [J('skinlayer')]:
            return 'Skin mark', 'mark'
        return NOUN.get(w, 'make-up').capitalize(), 'design'
    if k in ('Hair colors', 'Beard and brow colors', 'Body hair') and w and w.endswith('color'):
        v = [hair_names[x].most_common(1)[0][0] for x in D.tag(i, HAIR_COLOUR)[1:] if x in hair_names]
        return NOUN[w].capitalize() + (', ' + v[0] if v else ''), 'none'
    n = NOUN.get(w)
    if not n:
        return None, None
    detail, style = '', ''
    for x in D.words(i, STYLE2) + D.words(i, STYLE):
        a, _, b = x.partition('_')
        if x == 'short_sleeve':
            detail = 'short sleeves'
            continue
        if b in ('short', 'long', 'mini', 'mid', 'thigh', 'calf', 'high', 'low') and not detail:
            detail = ('%s sleeves' % b if a in SLEEVED and b in ('short', 'long') else '') or \
                     {'lw': 'low waist', 'mw': 'mid waist', 'hw': 'high waist'}.get(a, {'thigh': 'thigh high', 'calf': 'calf high', 'mid': 'mid length'}.get(b, b))
            x = a if a not in ('lw', 'mw', 'hw', 'shirt', 'skirt', 'boots', 'dress', 'shorts') else ''
        if not style and x and x not in SKIP and '_' not in x and x.rstrip('s') not in n and n.split()[0].rstrip('s') not in x and len(x) < 14:
            style = NICE.get(x, x)
    if style in THING and n in RENAMES and not (n == 'shorts' and style in ('jeans', 'chinos')):
        n, style = style, ''
    if w in ('hair', 'beard'):
        ln = D.words(i, LENGTH)
        style = ' '.join(x for x in ((ln[0] if ln else ''), style) if x)
        col = ''
    if n in ('head', 'eyes', 'teeth', 'upper body', 'lower body', 'body part'):
        style = ''
        g = set(D.tag(i, HEAD_BODY)) if n == 'head' else set()
        n = "man's head" if g and g <= MALE else "woman's head" if g and g <= FEMALE else n
    fab = ([FAB[x] for x in D.words(i, 0xac83b156) + D.words(i, 0xc38b05c5) if x in FAB] or [''])[0]
    t = ' '.join(x for x in (col, style if style != fab else '', fab if n.split(',')[0] != 'eyes' and fab not in style else '', n) if x)
    return t[0].upper() + t[1:] + (', ' + detail if detail else ''), 'shape'


def sort(rows, P, draft, child, seen_on):
    """seen_on: {piece: {'jason', 'lucia'}}, whose kind of body the grown people have who wear it in the game."""
    R = {r['id']: r for r in rows}
    D = Definitions(P, lambda i: R[i]['kind'] if i in R else '-')
    agree = DD(list)
    for i in P:
        if i in R and R[i]['kind'] not in ('Unsorted', 'Car parts') and i not in child:
            r, k = D.rule(i)
            if k:
                agree[r].append(k == norm(R[i]['kind']))
    stat = {r: (len(l), round(100 * sum(l) / len(l), 1)) for r, l in agree.items()}

    fit = DD(set)      # a model name with fr1 / mr1, from sources that do not use the tag
    for i, d in draft.items():
        if m := re.search(r'_([fm]r1)(_|$)', d.get('model') or ''):
            fit[i].add(m[1][0])
    shape_body = DD(set)
    for i in fit:
        for x in D.shapes(i):
            shape_body[x] |= fit[i]

    other = {}      # piece -> the character whose kind of body the game does not list for it, though it is worn there

    def who(i):
        """who, how sure, why"""
        r = R[i]
        old = (r['who'], {'made for': 'sure', 'tag': 'tag'}.get(r['fit'], ''), 'as before')
        b = D.body(i)
        if set(D.tag(i, TYPE)) & ANIMALS:
            return 'nobody', 'sure', 'the game lists it for animals only'
        if b in ('jason', 'lucia'):
            if r['fit'] == 'made for' and r['who'] not in (b, 'both'):      # an older source says the other one. Only when the game itself uses it there both can have it
                shape = set().union(*(shape_body.get(x, set()) for x in D.shapes(i)))
                if r['who'] in seen_on.get(i, ()) or shape == {r['who'] == 'jason' and 'm' or 'f'}:
                    other[i] = r['who']
                    return 'both', 'tag', 'the game lists only %s bodies, but somebody of the other kind wears it or its 3D model' % ('male' if b == 'jason' else 'female')
            return b, 'sure', 'the game lists only %s bodies' % ('male' if b == 'jason' else 'female')
        if b in ('big man', 'big woman'):
            return ('jason' if b == 'big man' else 'lucia'), 'big body', 'the game lists it only for %s and %s' % (('male_xxl', 'male_bodybuilder') if b == 'big man' else ('female_xxl', 'female_bodybuilder'))
        if b == 'both':
            s = D.shapes(i)
            if not s:
                return 'both', 'sure', 'no shape of its own, and the game lists male and female bodies'
            f = fit.get(i) or set().union(*(shape_body.get(x, set()) for x in s))
            if len(f) == 1:
                return ('jason' if 'm' in f else 'lucia'), 'sure', 'listed for both, but the shape is a %sr1 one' % next(iter(f))
            if r['fit'] == 'made for':
                return old
            return 'both', 'tag', 'the game lists male and female bodies; the shape was not seen'
        return old

    hair_names = DD(C)      # a hair, beard or brow colour that shares its colour number with a named one
    for i in P:
        if i in R and R[i]['name_from'] == 'game' and 'olor' in R[i]['kind']:
            for v in D.tag(i, HAIR_COLOUR)[1:]:
                hair_names[v][re.sub(r' \(.*| #\d+$', '', R[i]['name'])] += 1

    out = {}
    for i, r in R.items():
        if i in child:
            continue
        k, conf, ev = rate(D, stat, i)
        o = out[i] = {'rule_kind': k, 'conf': conf, 'ev': ev, 'who': who(i), 'change': ''}
        old = 'Body hair' if r['kind'] == 'Chest hair' else r['kind']
        if r['kind'] == 'Unsorted':
            if k and not conf and D.word(i) in G:      # the game's own category, but older lists put its pieces in more than one group
                o['conf'] = conf = 'probably'
            o['kind'] = k if k and conf else 'Unsorted'
            o['change'] = 'sorted' if conf == 'sure' else 'probably' if k and conf else 'still unsorted'
        elif k and norm(old) != k and (k in ('Animal parts', 'Body hair', 'Other tattoos', 'Make-up', 'Skin details') and D.rule(i)[0] != 'overlay type 846eecf4' or D.rule(i)[0] == 'gore category'):
            o['kind'], o['change'] = k, 'corrected'
        else:
            o['kind'] = old
            o['conf'] = 'agrees' if k and norm(old) == k else 'old label'

    base = {}
    for i, o in out.items():
        r = R[i]
        if i not in P or not (r['name_from'] == 'code' or o['change'] in ('sorted', 'probably', 'corrected') and r['name_from'] != 'game' or
                              r['kind'] == 'Other tattoos' and r['name_from'] in ('wearer', 'shape')):      # those had Save Garage's words for the place
            continue
        k = o['rule_kind'] or o['kind']
        if k == 'Unsorted' and D.word(i) not in NOUN:
            continue
        t, by = plain_name(D, hair_names, i, k)
        if t:
            base[i] = t, by, tuple({'shape': D.shapes(i), 'design': D.tag(i, DESIGN), 'mark': D.tag(i, MARK), 'none': []}[by][:1])

    # numbers: a family (shape, design, mark) gets one number inside its group of names; the biggest family is 1
    group = lambda i, t, by: D.word(i) if by == 'shape' else t if by == 'mark' else ''
    count = C()
    for i, (t, by, key) in base.items():
        if key:
            count[by, group(i, t, by), key] += P[i].get('src') != 'game scan'      # what only the scan knows is counted last: no number the player knows moves
    run, number = C(), {}
    for (by, t, key), n in sorted(count.items(), key=lambda x: (x[0][0], x[0][1] or '', -x[1], x[0][2])):
        run[by, t] += 1
        number[by, t, key] = run[by, t]
    like, wearer = DD(list), {}
    for i in P:
        if i in R:
            if R[i]['name_from'] in ('game', 'described') and i not in child:
                for x in D.shapes(i)[:1]:
                    like[x].append(i)
            if m := re.search(r'worn by (.*?)( and \d+ others?)?\)( #\d+)?$', R[i]['name']):
                for d in D.tag(i, DESIGN):
                    wearer.setdefault(d, m[1])
    for i, (t, by, key) in base.items():
        name, n = t, number.get((by, group(i, t, by), key))
        if n:
            name += {'shape': ' - shape %d', 'design': ' - design %d', 'mark': ' - type %d'}[by] % n
        s = P[i]['ints'].get(STRENGTH)
        if by == 'design' and s:
            name += ', level %d' % round(100 * s[0] / 255)      # most likely how strong it shows, but nobody has tested that: the name gives only the number
        if m := re.search(r'\(worn by .*\)', R[i]['name']):
            name += ' ' + m[0]
        elif by == 'design' and wearer.get(key[0] if key else 0):
            x = ' (as on %s)' % wearer[key[0]]
            if len(name + x) < 78:
                name += x
        out[i]['name'] = name
        l = [x for x in (like[key[0]] if by == 'shape' and key else []) if x != i]
        if l:
            out[i]['like'] = R[min(l, key=lambda x: (R[x]['name_from'] != 'game', x))]['name']
    for i, o in out.items():
        o['other'] = other.get(i)
        c = D.words(i, COLOUR)
        o['color'] = c[0].replace('_', ' ') if c else ''
    return out, D, stat
