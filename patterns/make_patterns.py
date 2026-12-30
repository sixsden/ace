"""The list of patterns and colors for the pattern page. Writes generated/ (README.md says what is in it).

    python -I -B make_patterns.py [folder with catalog/ and indexer/]      default: frozen/ beside this file, else the main folder

Reads  <folder>/catalog/generated/ace-items.tsv   the pieces Ace offers. No child's piece is in it
       <folder>/catalog/evidence/words            the game's own words
       <folder>/indexer/read_index.py             how a scan is read
       scan/ace-index                the scan of the running game: pattern, palette and numbers of each piece
       ref/save-garage/engine                     full copies of the pieces that were not in the scan (GPL-3.0, Save Garage by NotHGM)
       evidence/tries.tsv                         what was seen in the real game
The same input gives the same files."""
import collections, colorsys, csv, json, pathlib, re, struct, sys, zlib
sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
ACE = next(p for p in HERE.parents if (p / 'ref/save-garage/engine').is_dir())
C, DD = collections.Counter, collections.defaultdict
hex8 = lambda v: '%08x' % v

STAND_IN, BLANK = 0xd2288f458ac8c7e2, 0x2e67967223889f9d      # pictures: "nothing here yet" and the plain base most patterned pieces have
PRINT, FABRIC1, FABRIC2, SORT, LOOKTAG, COLOR, MARK = 0xd9f1087b, 0xac83b156, 0xc38b05c5, 0x0d59b0ca, 0x002f77d9, 0xe60617ae, 0xa752f342
COLOR_TABLES = {0x05317603: 'strong', 0x3b8b3457: 'pale', 0x2071bb12: 'leather and metal', 0x1a5e6fbf: 'bright'}      # palettes whose first number names a color
MOVED = {'Hats and caps', 'Glasses', 'Headphones', 'Masks', 'Helmets'}      # the game moves these between places itself
# Of those the maker refuses these (maker/src/menu.cpp refuse() by kind and layer, copier.cpp plan() by layer). Helmets of another layer may be changed. session_test "list" compares both
NEVER = {'Hats and caps', 'Glasses', 'Headphones', 'Masks'}
NEVER_LAYER = {0x9925c067, 0xb8f8d0ae, 0xd49a5421, 0xaa762282, 0x7a4cdfc3, 0xbcc9a791, 0xbf718b3a, 0x7505ef42}
MIN_SHARED, MIN_PART = 2, 0.10      # when two drawings count as alike (check_rule.py says how good that is)

COLORS = ['black', 'white', 'gray', 'silver', 'cream', 'beige', 'khaki', 'brown', 'gold', 'yellow', 'orange', 'red', 'pink', 'purple', 'navy', 'blue', 'teal', 'green', 'olive', 'many colors']
SWATCH = dict(zip(COLORS, (0x1c1c1e, 0xf2f2f0, 0x8b8d90, 0xc3c6c9, 0xf1e6cc, 0xdccbad, 0xb5a27c, 0x6b4a32, 0xc9a040, 0xecc93a, 0xe07b2c, 0xb32228, 0xe08aae, 0x7446a0, 0x232f52, 0x3c6fb5, 0x2f8f8d, 0x3f7f45, 0x6c6b3a, 0x9a9a9a)))
TAG_COLOR = {'black': 'black', 'white': 'white', 'grey': 'gray', 'heather_grey': 'gray', 'silver': 'silver', 'cream': 'cream', 'beige': 'beige', 'khaki': 'khaki', 'brown': 'brown', 'gold': 'gold', 'yellow': 'yellow', 'orange': 'orange',
             'red': 'red', 'pink': 'pink', 'purple': 'purple', 'navy': 'navy', 'dark_blue': 'navy', 'blue': 'blue', 'green': 'green', 'olive': 'olive', 'multi_colored': 'many colors'}
WORD_COLOR = {'black': 'black', 'onyx': 'black', 'obsidian': 'black', 'white': 'white', 'gray': 'gray', 'grey': 'gray', 'charcoal': 'gray', 'anthracite': 'gray', 'slate': 'gray', 'ash': 'gray', 'gunmetal': 'gray', 'silver': 'silver', 'platinum': 'silver',
              'pewter': 'silver', 'titanium': 'silver', 'chrome': 'silver', 'cream': 'cream', 'ivory': 'cream', 'ecru': 'cream', 'oyster': 'cream', 'champagne': 'cream', 'beige': 'beige', 'sand': 'beige', 'sandstone': 'beige', 'stone': 'beige', 'tan': 'beige',
              'camel': 'beige', 'khaki': 'khaki', 'brown': 'brown', 'taupe': 'brown', 'walnut': 'brown', 'chestnut': 'brown', 'chocolate': 'brown', 'cocoa': 'brown', 'almond': 'beige', 'cinnamon': 'brown', 'cedar': 'brown', 'russet': 'brown', 'bronze': 'brown',
              'gold': 'gold', 'golden': 'gold', 'yellow': 'yellow', 'mustard': 'yellow', 'ocher': 'yellow', 'orange': 'orange', 'apricot': 'orange', 'tangerine': 'orange', 'terracotta': 'orange', 'coral': 'orange', 'amber': 'orange', 'rust': 'orange',
              'red': 'red', 'scarlet': 'red', 'ruby': 'red', 'burgundy': 'red', 'maroon': 'red', 'cherry': 'red', 'cranberry': 'red', 'oxblood': 'red', 'marsala': 'red', 'pink': 'pink', 'fuchsia': 'pink', 'magenta': 'pink', 'rose': 'pink', 'salmon': 'pink', 'peach': 'orange',
              'raspberry': 'pink', 'purple': 'purple', 'violet': 'purple', 'lilac': 'purple', 'lavender': 'purple', 'plum': 'purple', 'mauve': 'purple', 'grape': 'purple', 'eggplant': 'purple', 'navy': 'navy', 'midnight': 'navy', 'indigo': 'blue', 'blue': 'blue',
              'cornflower': 'blue', 'sapphire': 'blue', 'cyan': 'teal', 'teal': 'teal', 'aqua': 'teal', 'aquamarine': 'teal', 'turquoise': 'teal', 'seafoam': 'teal', 'green': 'green', 'emerald': 'green', 'mint': 'green', 'lime': 'green', 'moss': 'green', 'forest': 'green',
              'sage': 'green', 'fern': 'green', 'chartreuse': 'green', 'olive': 'olive', 'multicolor': 'many colors', 'rainbow': 'many colors', 'tricolor': 'many colors'}
LOOKS = ['not known', 'plain', 'camo', 'plaid', 'checkered', 'striped', 'flowers and leaves', 'animal print', 'paisley', 'dots', 'tie-dye', 'fading colors', 'shapes', 'glitter', 'flag', 'picture or writing', 'speckled', 'washed or worn', 'patterned', 'several colors']
LOOK_WORDS = [      # the first group that has a word of the name decides
    ('camo', 'camo camouflage'), ('plaid', 'plaid tartan gingham windowpane checked'), ('checkered', 'checkered'), ('striped', 'striped stripe stripes pinstripe pinstriped seersucker'), ('paisley', 'paisley'),
    ('animal print', 'leopard tiger zebra cheetah cow snakeskin snake crocodile gator alligator'), ('flowers and leaves', 'floral botanical roses flowers blossom palm palms tropical leaf leaves ditsy hula hawaiian'), ('dots', 'polka dot dotty'),
    ('fading colors', 'ombre gradient'), ('shapes', 'geometric geo abstract chevron colorblock block blocks grid tiled tiles tile brushstroke swirl scales'), ('glitter', 'glitter sequin rhinestone diamante iridescent metallic foil studded'), ('flag', 'flag americana'),
    ('picture or writing', 'graphic text script skull skulls graffiti newspaper monogrammed'), ('speckled', 'speckled flecked marbled marble melange'), ('patterned', 'print pattern patterned jacquard ornate nautical')]
WORN_WORDS = set('stained dirty worn weathered distressed bleached bleach faded wash acid ripped cracked shabby overdye stonewash disheveled muddy'.split())
LOGO_WORDS = set('logo script text graphic tab'.split())
SORTS = {0x4959e91b: 'striped', 0x17ea356c: 'patterned', 0xa85b3bda: 'washed or worn'}      # the game's own tag for the sort of cloth. Its other two (branded, graphic) are about the print on top
FABRICS = ['', 'denim', 'canvas', 'cotton', 'silk', 'satin', 'linen', 'leather', 'suede', 'nylon', 'polyester', 'spandex', 'terry cloth', 'velvet', 'lace', 'chiffon', 'crochet', 'flannel', 'rubber', 'latex', 'neoprene', 'kevlar', 'ripstop', 'sequins', 'raffia', 'jacquard', 'fishnet']
FABRIC_TAG = {'denim': 'denim', 'canvas': 'canvas', 'cotton_heavy': 'cotton', 'cotton_light': 'cotton', 'silk': 'silk', 'satin': 'satin', 'linen': 'linen', 'leather': 'leather', 'suede': 'suede', 'nylon': 'nylon', 'polyester_light': 'polyester', 'spandex': 'spandex',
              'terry_cloth': 'terry cloth', 'velvet': 'velvet', 'lace': 'lace', 'chiffon': 'chiffon', 'crochet': 'crochet', 'flannel': 'flannel', 'rubber': 'rubber', 'latex': 'latex', 'neoprene': 'neoprene', 'kevlar': 'kevlar', 'ripstop': 'ripstop',
              'sequin': 'sequins', 'raffia': 'raffia', 'jacquard': 'jacquard', 'fishnet': 'fishnet', 'acid_wash': 'denim'}
FABRIC_WORD = {x: x for x in 'denim canvas silk satin linen leather suede nylon velvet lace crochet flannel neoprene ripstop raffia jacquard'.split()} | {'sequin': 'sequins'}
FROM = ['not known', 'shop name', "the game's own tag", 'seen in the game', 'measured']
SEEN = {'f5dc2c7d': ('Purple & orange camo', 'camo', ('purple', 'orange', 'navy')), '0e666096': ('Purple & black camo', 'camo', ('purple', 'black')), '826b2ca0': ('Khaki camo', 'camo', ('khaki',)), '2c5d1ddb': ('Brown camo', 'camo', ('brown',)),
        'a27d45e6': ('Light stone', 'plain', ('beige',)), 'ff4d310d': ('Nearly white', 'plain', ('white',))}
SHORT = {'T-shirts and tops': 'tops', 'Hats and caps': 'hats', 'Bras and bikini tops': 'bikini tops', 'Underwear and bikini bottoms': 'bikini bottoms', 'Jackets and coats': 'jackets', 'Dresses and jumpsuits': 'dresses', 'Swimsuits and bodysuits': 'swimsuits',
         'Necklaces and chains': 'necklaces', 'Outfits and uniforms': 'uniforms', 'Piercings and earrings': 'piercings'}
WHO = ['unknown', 'jason', 'lucia', 'both']
NO_WHY = ['', 'no drawing', 'nobody to get it from', 'the game keeps no copy of it', 'it has a pattern', 'underwear takes only what the game puts on underwear', 'not known', 'the game moves it between storage places itself', 'the pattern may be see-through']      # why a piece can't be changed. 4 is for plain colors only, 5 and 8 for one pattern and not the piece, 6 for the reader
MOVES, OWN_PICTURE, HIDES, HAS_PRINT, COVERS, MUST_COVER = 1, 2, 4, 8, 16, 32
UNDERWEAR = {'Underwear and bikini bottoms', 'Bras and bikini tops', 'Swimsuits and bodysuits'}      # these have to cover: no guesses here
SEE_THROUGH = {'lace', 'chiffon', 'fishnet', 'crochet'}, set('lace mesh sheer fishnet net netted netting crochet chiffon transparent opaline tulle organza gauze broderie eyelet'.split())      # fabrics, words of a shop name
# Underwear is of the three kinds above. These are swimwear and underwear by their name, in another kind: they get no see-through pattern either
SWIM = re.compile(r'\b(swim|swimsuit|swimwear|bikini|(?:board ?|swim )shorts|trunks|bra|bralette|thong|panties|briefs?|boxers?|lingerie|underwear|bodysuit|corset|bustier|bodice|garter|speedo)\b', re.I)
NO_CLOTH = {'Shoes', 'Hats and caps', 'Glasses', 'Gloves', 'Bags', 'Headphones', 'Masks', 'Helmets', 'Necklaces and chains', 'Bracelets', 'Watches', 'Rings', 'Piercings and earrings', 'Grills', 'Body armor'}
garment_name = lambda r: re.sub(r'\s*\((?:worn by|as on) .*', '', r['name'])      # "Cap (worn by Tourist Swim)" is no swimwear
says_thin = lambda r: r['tab'] == 'Clothing' and r['kind'] not in NO_CLOTH and bool(set(re.findall('[a-z]+', re.sub(r'\blaced?[ -]up\b', '', garment_name(r).lower()))) & SEE_THROUGH[1])
LEVELS = ['not possible', 'known not to work', 'untested', 'likely', 'the game has it', 'proven', 'it has it now']


def joaat(s):
    h = 0
    for c in s.encode():
        h = (h + c) * 1025 & 0xffffffff
        h ^= h >> 6
    h = h * 9 & 0xffffffff
    h ^= h >> 11
    return h * 32769 & 0xffffffff


TAG_COLOR, FABRIC_TAG = ({joaat(k): v for k, v in t.items()} for t in (TAG_COLOR, FABRIC_TAG))
tag = lambda p, key: [x for k, v in p['tags'] if k == key for x in v]


def base_folder(argv):
    if argv:
        return pathlib.Path(argv[0]).resolve()
    return HERE / 'frozen' if (HERE / 'frozen/catalog').is_dir() else ACE


def load(base, scan=ACE / 'scan/ace-index'):
    """({piece: definition with its templates followed}, {piece: its line of ace-items.tsv}). Only pieces Ace offers, and no animal's."""
    sys.path[:0] = [str(base / 'indexer'), str(ACE / 'ref/save-garage/engine')]
    import read_index as RI, charlooks as L
    with open(base / 'catalog/generated/ace-items.tsv', encoding='utf-8', newline='') as f:
        T = {r['id']: r for r in csv.DictReader(f, delimiter='\t', quoting=csv.QUOTE_NONE)}
    T = {k: r for k, r in T.items() if r['kind'] not in ('Animal parts', 'Car parts') and not r['animal']}
    raw = RI.read_folder(scan)
    P = {}
    for n, p in raw['pieces'].items():
        k = hex8(n)
        if k in T:
            chain, whole = RI.chain_of(p, raw['pieces'])
            assert whole and not RI.for_child(chain) and n not in raw['kids'], k
            P[k] = RI.flatten(chain) | {'src': 'scan'}
    for k, v in L.CUSTOM_CACHE.items():
        if k in T and k not in P:
            P[k] = RI.read_drawing(v.decode() if isinstance(v, (bytes, bytearray)) else v) | {'src': 'copy'}
    return P, T


def drawing(p):
    """Shape and pictures of the first version that draws something. Two pieces with the same four, pattern and palette are drawn the same (but for prints)."""
    return next((tuple(s['files']) for s in p['states'] if s['files'][0] and s['files'][1] != STAND_IN), None)


def average(p):
    return next((s['color'] & 0xffffff for s in p['states'] if s['color']), None)


def shop_words(r):
    """What the shop name says after the dash, without its number."""
    if r['name_from'] != 'game' or ' - ' not in r['name']:
        return ''
    return re.sub(r'\s*#\d+$', '', r['name'].split(' - ', 1)[1]).strip()


def tries():
    rows = []
    with open(HERE / 'evidence/tries.tsv', encoding='utf-8', newline='') as f:
        for r in csv.DictReader(f, delimiter='\t'):
            num = lambda x: 0 if x == '-' else int(x, 16)
            rows.append(dict(piece=int(r['piece'], 16), pattern=num(r['pattern']), palette=num(r['palette']), numbers=tuple(map(int, r['numbers'].split(','))) if r['numbers'] != '-' else (0, 0, 0),
                             average=r['average'] != '-', yes=r['answer'] == 'yes', unclear=r['answer'] not in ('yes', 'no'), kept=r['kept'] == 'yes', when=r['when'], what=r['what']))
    return rows


# ---------------------------------------------------------------- drawings that take the same patterns
def group_up(P, T):
    """groups {drawing: {kind, pats {pattern: pieces}, colorings {(palette, a, b, c): pieces}}} of clothing in the scan, and {piece: drawing}."""
    G, at = {}, {}
    for k in sorted(P):
        if T[k]['tab'] != 'Clothing':
            continue
        d = drawing(P[k])
        if not d:
            continue
        at[k] = d
        g = G.setdefault(d, dict(kinds=C(), pats=DD(list), colorings=DD(list)))
        g['kinds'][T[k]['kind']] += 1
        if P[k]['number']:
            g['pats'][P[k]['number']].append(k)
        elif P[k]['palette'] and P[k]['src'] == 'scan':       # old copies often have other numbers than the game
            g['colorings'][(P[k]['palette'], *P[k]['colours'])].append(k)
    for g in G.values():
        g['kind'] = min(g['kinds'], key=lambda x: (-g['kinds'][x], x))
    return G, at


def alike(own, kind, sets, kinds, users, skip=()):
    """Drawings of the same kind of clothing that share enough patterns with `own`: [(drawing, patterns shared)]."""
    n = C(d for q in own for d in users.get(q, ()) if d not in skip)
    return sorted((d, c) for d, c in n.items() if kinds[d] == kind and c >= MIN_SHARED and c >= MIN_PART * min(len(own), len(sets[d])))


def neighbours(G):
    sets = {d: set(g['pats']) for d, g in G.items() if g['pats']}
    kinds = {d: G[d]['kind'] for d in G}
    users = DD(set)
    for d, s in sets.items():
        for q in s:
            users[q].add(d)
    return {d: alike(s, kinds[d], sets, kinds, users, {d}) for d, s in sets.items()}


# ---------------------------------------------------------------- what a pattern looks like
def describe(n, rows, T):
    """rows: [(piece, definition)] with this pattern."""
    names = C(w for k, _ in rows if (w := shop_words(T[k])))
    low = [re.findall("[a-z]+", d.lower()) for d in names.elements()]
    prints = any(tag(p, PRINT) for _, p in rows)
    look, look_from = 'not known', 0
    if low:
        votes, of = C(), {}
        for title, words in zip(names.elements(), low):
            w = {x for x in words if not (prints and x in LOGO_WORDS)}
            hit = next((l for l, group in LOOK_WORDS if w & set(group.split())), None)
            if 'dye' in w and 'tie' in w: hit = 'tie-dye'
            many = len({WORD_COLOR[x] for x in words if x in WORD_COLOR}) > 1
            of[title] = hit or ('washed or worn' if w & WORN_WORDS else 'several colors' if many else 'plain'); votes[of[title]] += 1
        look, look_from = min(votes, key=lambda x: (-votes[x], LOOKS.index(x))), 1
        names = C({t: c for t, c in names.items() if of[t] == look})      # name and colors come from a shop name that says this look
    sorts = C(SORTS[x] for _, p in rows if not tag(p, PRINT) for x in tag(p, SORT) if x in SORTS)      # with a print on top the tag may mean the print
    if sorts and look in ('not known', 'plain') and 2 * sum(sorts.values()) >= len(rows):       # "plain" is only the silence of a shop name: the tag knows better
        look, look_from = min(sorts, key=lambda x: (-sorts[x], x)), 2
    fabrics = C(f for _, p in rows for f in {FABRIC_TAG[x] for key in (FABRIC1, FABRIC2) for x in tag(p, key) if x in FABRIC_TAG})
    fabric = ''
    if fabrics:
        f, c = min(fabrics.items(), key=lambda t: (-t[1], t[0]))
        if 2 * c > len(rows): fabric = f
    said = C(FABRIC_WORD[x] for w in low for x in w if x in FABRIC_WORD)
    if said: fabric = min(said, key=lambda x: (-said[x], x))
    colors, colors_from = [], 0
    if low:
        for w in re.findall('[a-z]+', min(names, key=lambda x: (-names[x], x)).lower()):
            c = WORD_COLOR.get(w)
            if c and c not in colors: colors.append(c); colors_from = 1
    if not colors:
        tags = C(TAG_COLOR[x] for _, p in rows for x in tag(p, COLOR)[:1] if x in TAG_COLOR)
        if tags: colors, colors_from = [min(tags, key=lambda x: (-tags[x], COLORS.index(x)))], 2
    seen = sorted(a for _, p in rows if (a := average(p)) is not None)
    measured = None
    if seen: measured = sum(sorted(a >> s & 255 for a in seen)[len(seen) // 2] << s for s in (0, 8, 16))
    if colors_from == 2 and measured is not None and contradicts(measured, colors[0]):       # jeans are tagged blue and measured gray
        colors, colors_from = [nearest(measured)], 4
    base = min(names, key=lambda x: (-names[x], x)) if names else ''
    if prints and base: base = re.sub(r'\s+', ' ', ' '.join(w for w in base.split() if w.lower() not in LOGO_WORDS)).strip(' &')
    base = ' '.join(w if w.isupper() and len(w) > 1 else w.lower() for w in base.split())
    if not base:
        base = ' '.join(x for x in ((colors or [''])[0], {'striped': 'striped', 'patterned': 'patterned', 'washed or worn': 'worn'}.get(look, ''), fabric) if x) or 'color not known'
    if hex8(n) in SEEN:
        base, look, colors = SEEN[hex8(n)]; colors, look_from, colors_from = list(colors), 3, 3
    thin = bool(fabrics.keys() & SEE_THROUGH[0]) or any(x in SEE_THROUGH[1] for w in low for x in w) or any(says_thin(T[k]) for k, _ in rows)      # one piece is enough
    return dict(thin=thin, base=base[0].upper() + base[1:], look=look, look_from=look_from, fabric=fabric, colors=colors[:3], colors_from=colors_from, measured=measured)


def contradicts(rgb, word):
    """The measured color can't be what the word says: gray for blue, green for pink. Close ones pass."""
    v = [rgb >> s & 255 for s in (16, 8, 0)]
    h, l, _ = colorsys.rgb_to_hls(*(x / 255 for x in v)); h *= 360
    if word in ('black', 'white', 'gray', 'silver', 'cream', 'many colors'): return False
    if max(v) - min(v) < 22: return not (word in ('navy', 'brown', 'khaki', 'beige') or word == 'olive' and l < .35)
    return not {'red': h < 25 or h > 300, 'pink': h < 25 or h > 290, 'orange': 8 <= h < 50, 'gold': 15 <= h < 75, 'yellow': 35 <= h < 75, 'olive': 35 <= h < 160, 'green': 50 <= h < 190, 'teal': 140 <= h < 230, 'blue': 165 <= h < 265, 'navy': 165 <= h < 275,
                'purple': 240 <= h < 335, 'khaki': 10 <= h < 75, 'beige': 0 <= h < 75, 'brown': h < 60 or h > 340}[word]


def nearest(rgb):
    return min(COLORS[:-1], key=lambda c: sum((((rgb >> s & 255) - (SWATCH[c] >> s & 255)) ** 2) for s in (0, 8, 16)))


def example(rows, T, who):
    """A real piece this character can put on to see the pattern: one the game has ready first, then one Ace can ask for."""
    good = [k for k, _ in rows if T[k]['access'] in ('loaded', 'can ask') and T[k]['who'] in (who, 'both') and T[k]['reason'] != 'hides_outfit']
    return min(good, key=lambda k: (T[k]['tab'] != 'Clothing', T[k]['access'] != 'loaded', T[k]['kind'] in MOVED, T[k]['name_from'] != 'game', k), default='')


# ---------------------------------------------------------------- palettes: which number is which color
def number_table(P, T, G, at):
    """[(palette, number, word, how sure 1..3, measured color or None, pieces, drawings)] from plain pieces of the scan. How sure: 3 good, 2 fair, 1 weak."""
    seen = DD(list)
    for k in sorted(P):
        p = P[k]
        if p['src'] == 'scan' and not p['number'] and p['palette'] in COLOR_TABLES and (d := drawing(p)):
            word = next((TAG_COLOR[x] for x in tag(p, COLOR) if x in TAG_COLOR and TAG_COLOR[x] != 'many colors'), '')
            seen[(p['palette'], p['colours'][0])].append((word, average(p) if len(set(p['colours'])) == 1 else None, d[0]))
    out = []
    for (pal, n), rows in sorted(seen.items(), key=lambda t: (list(COLOR_TABLES).index(t[0][0]), t[0][1])):
        w = C(r[0] for r in rows if r[0])
        if not w: continue
        top = min(w, key=lambda x: (-w[x], COLORS.index(x)))
        share, shapes, m = w[top] / sum(w.values()), len({r[2] for r in rows if r[0] == top}), [r[1] for r in rows if r[1] is not None]
        sure = 3 if w[top] >= 5 and share >= .9 and shapes >= 2 else 2 if w[top] >= 2 and share >= .7 else 1
        out.append((pal, n, top, sure, sum(round(sum(a >> s & 255 for a in m) / len(m)) << s for s in (0, 8, 16)) if m else None, w[top], shapes))
    return out


# ---------------------------------------------------------------- everything together
def build(P, T):
    G, at = group_up(P, T)
    near = neighbours(G)
    order = sorted(G, key=lambda d: (G[d]['kind'], d))
    gi = {d: i for i, d in enumerate(order)}
    rows = DD(list)
    for k in sorted(P):
        if P[k]['number']: rows[P[k]['number']].append((k, P[k]))
    A = {n: describe(n, v, T) | dict(id=n, rows=v) for n, v in rows.items()}
    kinds = sorted({T[k]['kind'] for v in rows.values() for k, _ in v} | {g['kind'] for g in G.values()})
    assert len(kinds) <= 64
    for a in A.values():
        c = C(T[k]['kind'] for k, _ in a['rows'])
        a['kinds'] = sorted(c, key=lambda x: (-c[x], x))
        a['clothing'] = any(T[k]['tab'] == 'Clothing' for k, _ in a['rows'])
        a['shapes'] = len({d[0] for k, p in a['rows'] if (d := drawing(p))})
        a['jason'], a['lucia'] = example(a['rows'], T, 'jason'), example(a['rows'], T, 'lucia')
    order_p = sorted(A.values(), key=lambda a: (not a['clothing'], -len(a['rows']), a['id']))
    count, given = C(), C()
    title = lambda a: '%s, %s' % (a['base'], SHORT.get(a['kinds'][0], a['kinds'][0].lower()))
    for a in order_p: count[title(a).lower()] += 1
    for a in order_p:
        t = title(a); given[t.lower()] += 1
        a['name'] = t if count[t.lower()] == 1 else '%s %d' % (t, given[t.lower()])
    assert len({a['name'].lower() for a in order_p}) == len(order_p), 'two patterns with one name'
    pi = {a['id']: i for i, a in enumerate(order_p)}

    pieces = []
    swim = {at[k] for k in at if T[k]['kind'] not in NO_CLOTH and SWIM.search(garment_name(T[k]))}      # and whatever is drawn like one of them
    for k in sorted(T):
        r = T[k]
        if r['tab'] != 'Clothing': continue
        p = P.get(k); d = at.get(k)
        no = 7 if r['kind'] in NEVER or p and p['category'] in NEVER_LAYER else 1 if not p or not d else 3 if tag(p, MARK) or MARK in [x for x, _ in p['tags']] else 2 if r['access'] not in ('loaded', 'can ask') else 0
        flags = (MOVES if r['kind'] in MOVED else 0) | (d is not None and d[1] != BLANK and OWN_PICTURE) | (bool(p) and any(s['own'] for s in p['states']) and HIDES) | (bool(p) and bool(tag(p, PRINT)) and HAS_PRINT) | (COVERS if r['kind'] in UNDERWEAR else 0) | (MUST_COVER if r['kind'] in UNDERWEAR or r['kind'] not in NO_CLOTH and (d in swim or SWIM.search(garment_name(r))) else 0)
        pieces.append(dict(id=int(k, 16), group=gi[d] if d else 0xffff, pattern=p['number'] if p else 0, who=WHO.index(r['who']), no=no, flags=int(flags), palette=p['palette'] if p and p['src'] == 'scan' else 0, numbers=tuple(p['colours']) if p and p['src'] == 'scan' else (0, 0, 0)))
    return dict(G=G, at=at, near=near, order=order, gi=gi, patterns=order_p, pi=pi, kinds=kinds, pieces=pieces, table=number_table(P, T, G, at), tries=tries())


# ---------------------------------------------------------------- the file (patterns.cpp reads it; README.md, "The file")
MAGIC, VERSION = b'ACEPATT1', 2


def pack(B):
    text, where = bytearray(b'\0'), {'': 0}
    def s(t):
        if t not in where: where[t] = len(text); text.extend(t.encode('utf-8') + b'\0')
        return where[t]
    ki = {k: i for i, k in enumerate(B['kinds'])}
    pats, groups, own, near, colorings, pieces, table, tested = (bytearray() for _ in range(8))
    for a in B['patterns']:
        rgb, measured = (a['measured'], 1) if a['measured'] is not None else (SWATCH[a['colors'][0]] if a['colors'] else 0, 0)
        col = [COLORS.index(c) for c in a['colors']] + [255] * (3 - len(a['colors']))
        flags = measured | a['clothing'] << 1 | a['thin'] << 2
        pats += struct.pack('<IIIIIQHH8BI', a['id'], s(a['name']), int(a['jason'] or '0', 16), int(a['lucia'] or '0', 16), rgb, sum(1 << ki[k] for k in a['kinds']), min(a['shapes'], 65535), min(len(a['rows']), 65535),
                            LOOKS.index(a['look']), a['look_from'], FABRICS.index(a['fabric']), a['colors_from'], *col, flags, ki[a['kinds'][0]])
    n_own = n_near = n_col = 0
    for d in B['order']:
        g = B['G'][d]
        o = sorted(B['pi'][x] for x in g['pats']); nb = [B['gi'][x] for x, _ in B['near'].get(d, ())]; cs = sorted(g['colorings'])
        groups += struct.pack('<IIIHHHH', n_own, n_near, n_col, len(o), len(nb), len(cs), ki[g['kind']])
        own += struct.pack('<%dH' % len(o), *o); near += struct.pack('<%dH' % len(nb), *nb)
        for pal, a, b, c in cs: colorings += struct.pack('<I4B', pal, a, b, c, 0)
        n_own += len(o); n_near += len(nb); n_col += len(cs)
    for p in B['pieces']:
        pieces += struct.pack('<IIHH8B', p['id'], p['palette'], p['group'], B['pi'].get(p['pattern'], 0xffff), *p['numbers'], p['who'], p['no'], p['flags'], 0, 0)
    for pal, n, word, sure, m, c, shapes in B['table']:
        table += struct.pack('<IIBBBBHH', pal, m if m is not None else SWATCH[word], n, COLORS.index(word), sure, m is not None, min(c, 65535), min(shapes, 65535))
    for t in B['tries']:
        tested += struct.pack('<IIIII4BI', t['piece'], t['pattern'], t['palette'], s(t['when']), s(t['what']), *t['numbers'], t['yes'] | t['kept'] << 1 | t['average'] << 2 | t['unclear'] << 3, 0)
    words = bytearray()
    for l in (B['kinds'], COLORS, LOOKS, FABRICS): words += struct.pack('<I', len(l)) + b''.join(struct.pack('<I', s(x)) for x in l)
    body, head = bytearray(), bytearray()
    for part, size in ((pats, 44), (groups, 20), (own, 2), (near, 2), (colorings, 8), (pieces, 20), (table, 16), (tested, 28), (words, 4), (text, 1)):
        assert len(part) % size == 0, size
        while len(body) % 8: body += b'\0'
        head += struct.pack('<II', len(body), len(part) // size)
        body += part
    return MAGIC + struct.pack('<III', VERSION, len(body), zlib.crc32(bytes(head + body))) + struct.pack('<I', 10) + bytes(head) + bytes(body)


def level(B, piece, pattern):
    """What Ace says about this pattern on this piece: (level, drawings of the same kind that have it). patterns.cpp does the same; the tests compare them."""
    p = piece
    if p['no']: return 0, 0
    if p['pattern'] == pattern: return 6, 0
    if p['flags'] & (COVERS | MUST_COVER) and B['patterns'][B['pi'][pattern]]['thin']: return 0, 0
    d = B['order'][p['group']]
    test = [t for t in B['tries'] if t['pattern'] == pattern and not t['palette'] and not t['average'] and not t['unclear']]
    if any(t['yes'] and t['piece'] == p['id'] for t in test): return 5, 0
    if 'by_id' not in B: B['by_id'] = {q['id']: q for q in B['pieces']}
    by_id = B['by_id']
    same = lambda q: q['group'] == p['group'] and q['palette'] == p['palette'] and (not q['palette'] or q['numbers'] == p['numbers'])
    if any(not t['yes'] and same(by_id[t['piece']]) for t in test): return 1, 0
    if pattern in B['G'][d]['pats']: return 4, 0
    n = sum(pattern in B['G'][x]['pats'] for x, _ in B['near'].get(d, ()))
    if p['flags'] & COVERS and not n: return 0, 0
    if n or any(t['yes'] and same(by_id[t['piece']]) for t in test): return 3, n
    return 2, 0


def dot_names(table):
    """A name for every row of the color table: Purple, Purple 2, Pale purple ... No two are the same. patterns.cpp does the same."""
    seen, out = C(), []
    for pal, _, word, *_ in table:
        seen[pal, word] += 1; n = ' %d' % seen[pal, word] if seen[pal, word] > 1 else ''
        w = {'pale': 'pale ', 'bright': 'bright '}.get(COLOR_TABLES[pal], '') + word
        out.append(w[0].upper() + w[1:] + n + (', leather or metal' if COLOR_TABLES[pal] == 'leather and metal' else ''))
    return out


def color_levels(B, p):
    """[(palette, a, b, c, level, row of the table)]: the plain colors for this piece, all of them for a piece without a pattern whose drawing the game colors by numbers.
    patterns.cpp does the same."""
    if p['no'] or p['pattern']: return []
    have = sorted(B['G'][B['order'][p['group']]]['colorings'])
    use = [t for t in COLOR_TABLES if t == p['palette'] or any(c[0] == t for c in have)]
    good = {(t[0], t[1]) for t in B['table'] if t[3] >= 2}
    out = []
    for i, (pal, n, _, sure, _, _, _) in enumerate(B['table']):
        if pal not in use: continue
        same = [c for c in have if c[0] == pal and c[1] == n]
        tried = [t for t in B['tries'] if t['piece'] == p['id'] and t['palette'] == pal and t['numbers'][0] == n and t['yes'] and not t['pattern']]
        if p['palette'] == pal and p['numbers'][0] == n: out.append((pal, *p['numbers'], 6, i))
        elif tried: out.append((pal, *tried[0]['numbers'], 5, i))
        elif same: out.append((*same[0], 4, i))
        else: out.append((pal, n, n, n, 3 if (pal, n) in good and len({c[1] for c in have if c[0] == pal}) >= 2 else 2, i))
    return out


def stats(B):
    """How many patterns for how many pieces."""
    clothing = sum(a['clothing'] for a in B['patterns']); out = {}
    offer = DD(set)
    for i, d in enumerate(B['order']):
        have = {B['pi'][x] for x in B['G'][d]['pats']}
        offer[i] = (have, {B['pi'][x] for e, _ in B['near'].get(d, ()) for x in B['G'][e]['pats']} - have)
    for who in ('jason', 'lucia', 'both', 'unknown'):
        for moved in (False, True):
            rows = [p for p in B['pieces'] if WHO[p['who']] == who and bool(p['flags'] & MOVES) == moved]
            ok = [p for p in rows if not p['no']]
            if not rows: continue
            game, likely = [], []; colors = [color_levels(B, p) for p in ok if not p['pattern']]
            for p in ok:
                own = B['pi'].get(p['pattern'], -1); have, more = offer[p['group']]
                may = lambda xs: sum(not (p['flags'] & (COVERS | MUST_COVER) and B['patterns'][x]['thin']) for x in xs)
                game.append(may(have - {own})); likely.append(may(more))
            some = sorted(a + b for a, b in zip(game, likely) if a + b)
            out['%s, %s' % (who, 'hats, glasses, masks, headphones, helmets' if moved else 'clothing')] = dict(
                pieces=len(rows), can_take_a_pattern=len(ok), why_not={NO_WHY[i]: sum(p['no'] == i for p in rows) for i in (1, 2, 3, 7)}, with_a_pattern_now=sum(p['pattern'] != 0 for p in ok),
                game_has_another=sum(g > 0 for g in game), game_or_likely=len(some), median_game_or_likely=some[len(some) // 2] if some else 0, most=some[-1] if some else 0, plain_pieces=sum(not p['pattern'] for p in ok), plain_with_colors=sum(any(c[4] in (3, 4, 5) for c in cl) for cl in colors), median_colors=sorted(n)[len(n) // 2] if (n := [m for cl in colors if (m := sum(c[4] in (3, 4, 5) for c in cl))]) else 0,
                only_untested=sum(not a + b and not p['flags'] & COVERS for a, b, p in zip(game, likely, ok)), underwear_nothing_offered=sum(not a + b and bool(p['flags'] & COVERS) for a, b, p in zip(game, likely, ok)), patterns_in_all=clothing)
    return out


def write(B, out):
    out.mkdir(exist_ok=True)
    data = pack(B)
    (out / 'ace-patterns.bin').write_bytes(data)
    with open(out / 'patterns.tsv', 'w', encoding='utf-8', newline='\n') as f:
        f.write('id\tname\tlook\tlook_from\tcolors\tcolors_from\tmeasured\tfabric\tkinds\tshapes\tpieces\tclothing\tsee_through\texample_jason\texample_lucia\n')
        for a in B['patterns']:
            f.write('\t'.join((hex8(a['id']), a['name'], a['look'], FROM[a['look_from']], ', '.join(a['colors']), FROM[a['colors_from']], '' if a['measured'] is None else '%06x' % a['measured'], a['fabric'], ', '.join(a['kinds']), str(a['shapes']), str(len(a['rows'])),
                               'yes' if a['clothing'] else '', 'maybe' if a['thin'] else '', a['jason'], a['lucia'])) + '\n')
    with open(out / 'colors.tsv', 'w', encoding='utf-8', newline='\n') as f:
        f.write('name\tpalette\ttable\tnumber\tcolor\tsure\tmeasured\tpieces\tshapes\n')
        for name, (pal, n, word, sure, m, c, shapes) in zip(dot_names(B['table']), B['table']): f.write(name + '\t%08x\t%s\t%d\t%s\t%s\t%s\t%d\t%d\n' % (pal, COLOR_TABLES[pal], n, word, ('', 'weak', 'fair', 'good')[sure], '' if m is None else '%06x' % m, c, shapes))
    pats = B['patterns']; cl = [a for a in pats if a['clothing']]
    counts = dict(patterns_in_the_game=15704, on_a_known_piece=len(pats), on_clothing=len(cl), left_out_no_known_piece=15704 - len(pats),
                  look={l: sum(a['look'] == l for a in cl) for l in LOOKS}, look_from={FROM[i]: sum(a['look_from'] == i for a in cl) for i in range(5)}, color_from={FROM[i]: sum(a['colors_from'] == i for a in cl) for i in range(5)}, color_known=sum(bool(a['colors']) for a in cl), color_measured=sum(a['measured'] is not None for a in cl),
                  may_be_see_through=sum(a['thin'] for a in cl), fabric_known=sum(bool(a['fabric']) for a in cl), example_for_jason=sum(bool(a['jason']) for a in cl), example_for_lucia=sum(bool(a['lucia']) for a in cl), example_for_nobody=sum(not a['jason'] and not a['lucia'] for a in cl),
                  drawings=len(B['order']), drawings_with_patterns=sum(bool(g['pats']) for g in B['G'].values()), colors=len(B['table']), offers=stats(B))
    (out / 'counts.json').write_text(json.dumps(counts, indent=1) + '\n', encoding='utf-8', newline='\n')
    return counts, len(data)


if __name__ == '__main__':
    base = base_folder(sys.argv[1:])
    B = build(*load(base))
    counts, size = write(B, HERE / 'generated')
    print(json.dumps(counts, indent=1)); print('ace-patterns.bin', size, 'bytes, from', base)
