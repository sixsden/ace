"""Which skin belongs to a head, and which body pieces are the same body in another skin. Makes generated/ from the data the project already has.

    python -I -B make_skin.py            makes generated/skin-heads.tsv, skin-bodies.tsv, skin_data.inc, counts.json
    python -I -B make_skin.py check      also holds people and heads back and counts how often the rule is right (2 minutes)

From    scan/ace-index   what Ace's own scan plugin wrote down in the running game: definitions, wardrobes, outfits
        catalog/generated/ace-items.tsv   what may be worn at all. Nothing that is not in it gets into the result
        ref/save-garage/engine/charlooksdata.py  Lucia's and Jason's own pieces. Save Garage by NotHGM, GPL-3.0

What the definitions say
    file 1  the 3D model                         the shape
    file 2  the skin picture (albedo)            the color: tag 0e56e910 names its group, the tone
    file 3  the relief (normal map)              muscles and folds: tag fb2426fc names it. It is the same for all tones
An outfit names other outfits: the head is in one, the body in another, and the outfit of a person names both. Taken apart here."""
import collections, csv, json, pathlib, random, sys
sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
ACE = HERE.parents[2]
sys.path[:0] = [str(HERE)]
import scanlib
C, DD = collections.Counter, collections.defaultdict
csv.field_size_limit(10 ** 9)
UPPER, LOWER, HEAD = 0x3817131d, 0x44925bfd, 0x378ad10c
TONE, BUILD, FACE = 0x0e56e910, 0xfb2426fc, 0x4bfd27dd
OUT = HERE / 'generated'

items = {int(r['id'], 16): r for r in csv.DictReader(open(scanlib.LIVE / 'catalog/generated/ace-items.tsv', encoding='utf-8'), delimiter='\t')}
P = scanlib.pieces()
F = scanlib.flat(P)
cat = lambda i: F[i]['category'] if i in F else 0
files = lambda i: F[i]['states'][0]['files']
tag = lambda i, k: next((v[0] for a, v in F[i]['tags'] if a == k and v), 0)

# ---- people: the outfits of the wardrobes Ace may ask for ---------------------------------------------------------------------
text = (scanlib.LIVE / 'catalog/access.py').read_text(encoding='utf-8')
NOT_LOOKED_AT = {int(x, 16) for x in text.split('NOT_LOOKED_AT = {')[1].split('}')[0].split(',')}
model_of, held = {}, 0
for line in open(scanlib.SCAN / 'models.txt', encoding='utf-8'):
    w = line.split()
    if w and w[0] == 'M' and w[-1] == '.':
        if int(w[2]) == 0 and int(w[1], 16) not in NOT_LOOKED_AT:
            model_of[int(w[3], 16)] = int(w[1], 16)
        else:
            held += 1
outfits, content = DD(dict), {}
for line in open(scanlib.SCAN / 'wardrobes.txt', encoding='utf-8'):
    w = line.split()
    if w and w[0] == 'O' and w[-1] == '.' and int(w[1], 16) in model_of:
        l = [int(x.partition('/')[0], 16) for x in w[3:-1]]
        outfits[int(w[1], 16)].setdefault(int(w[2], 16), l)
        content.setdefault(int(w[2], 16), l)
def expand(ward, o, seen=()):
    out = []
    for i in outfits[ward].get(o) or content.get(o, ()):
        if i in F: out.append(i)
        elif i in content and i not in seen: out += expand(ward, i, seen + (o,))
    return out
rows = []                                               # (person, head, upper, lower), once for each outfit
for ward in outfits:
    for o in outfits[ward]:
        e = set(expand(ward, o))
        h, u, l = ([i for i in e if cat(i) == c] for c in (HEAD, UPPER, LOWER))
        if len(h) == len(u) == len(l) == 1: rows.append((model_of[ward], h[0], u[0], l[0]))

# ---- bodies -------------------------------------------------------------------------------------------------------------------
bodies = [i for i in items if cat(i) in (UPPER, LOWER) and files(i)[0]]
tone_of_skin = {}
for i in F:
    if cat(i) in (UPPER, LOWER) and tag(i, TONE):
        assert tone_of_skin.setdefault(files(i)[1], tag(i, TONE)) == tag(i, TONE), 'one skin picture in two tones'
build_of = DD(C)                                        # the word for a relief, where a piece has none itself
for i in F:
    if cat(i) in (UPPER, LOWER) and tag(i, BUILD): build_of[files(i)[2]][tag(i, BUILD)] += 1
used = C(x for r in rows for x in r[2:])
sex = lambda i: items[i]['who']
rows = [r for r in rows if files(r[2])[1] in tone_of_skin and files(r[3])[1] in tone_of_skin]
split = sum(tone_of_skin[files(u)[1]] != tone_of_skin[files(l)[1]] for _, _, u, l in rows)
# A tone has sets of skin pictures: one for the upper and one for the lower body, worn together. The set worn most is number 0, the next 1.
# Counted for both halves at once: counted for each half alone, a picture that is Lucia's own or a rare one gives the halves different numbers.
# Number 3 is kept for the set that is only Lucia's or Jason's own
ns = {}
exec('OWN = ' + (ACE / 'ref/save-garage/engine/charlooksdata.py').read_text(encoding='utf-8').split('\nOWN = ', 1)[1].split('\n}\n', 1)[0] + '\n}', ns)
OWN = ns['OWN']
from choose import choose, in_tone, OWN_SET, NONE, ALREADY
own_skin = {}
for who, l in OWN.items():
    for k, role in l.items():
        i = int(k, 16)
        if role in ('hands', 'feet') and i in F and not tag(i, BUILD): own_skin[files(i)[1]] = who
picture = lambda i: files(i)[1]
pictures = DD(C)                                        # (body, tone) -> (picture of the upper, of the lower body): how many outfits
for _, _, u, l in rows: pictures[sex(u), tone_of_skin[picture(u)]][picture(u), picture(l)] += 1
set_no = {}                                             # (body, half, picture) -> number of the set
for who in ('lucia', 'jason'):
    for t in set(tone_of_skin.values()):
        halves = [C(), C()]                             # every picture of this body and tone, worn or not
        for i in bodies:
            if sex(i) == who and tone_of_skin.get(picture(i)) == t: halves[cat(i) == LOWER][picture(i)] += used[i]
        partner = lambda half, p: next((k[1 - half] for k, _ in pictures[who, t].most_common() if k[half] == p), None)
        sets = [(u, partner(0, u)) for u, _ in halves[0].most_common() if partner(0, u) and partner(1, partner(0, u)) == u]
        left = [[p for p, _ in halves[h].most_common() if all(s[h] != p for s in sets)] for h in (0, 1)]
        own_left = [[p for p in left[h] if p in own_skin] for h in (0, 1)]
        if len(own_left[0]) == len(own_left[1]) == 1: sets.append((own_left[0][0], own_left[1][0])) # nobody else wears them
        sets += [s for h in (0, 1) for s in ((p, None) if h == 0 else (None, p) for p in left[h]) if not any(s[h] == x[h] for x in sets)]
        free = (n for n in range(99) if n != OWN_SET)
        for s in sets:
            n = OWN_SET if s[0] in own_skin and s[1] in own_skin else next(free)
            for h in (0, 1):
                if s[h]: set_no[who, h, s[h]] = n
def set_of(i): return set_no.get((sex(i), int(cat(i) == LOWER), picture(i)), 9)  # 9: a piece without a tone
tones = [t for t, _ in C(tone_of_skin[files(r[2])[1]] for r in rows).most_common()]
number = {t: k + 1 for k, t in enumerate(tones)}        # 0: not known
def tone(i): return number.get(tone_of_skin.get(files(i)[1], 0), 0)
def build(i): return tag(i, BUILD) or (build_of[files(i)[2]].most_common(1)[0][0] if files(i)[2] in build_of else 0)
short = lambda values: {v: k + 1 for k, v in enumerate(sorted(values))}
shape_no, relief_no, build_no = short({files(i)[0] for i in bodies}), short({files(i)[2] for i in bodies}), short({build(i) for i in bodies} - {0})

# ---- heads --------------------------------------------------------------------------------------------------------------------
HOW = ('worn', 'same face', 'same skin picture', 'own')
class Heads:
    """The tone of a head: from the people who wear it, else from heads with the same face code, else the same skin picture."""
    def __init__(self, rows):
        self.worn, self.face, self.skin = DD(C), DD(C), DD(C)
        for _, h, u, _ in rows: self.worn[h][tone(u)] += 1
        for h, n in self.worn.items():
            best = n.most_common(1)[0][0]               # one vote a head
            if tag(h, FACE): self.face[tag(h, FACE)][best] += 1
            self.skin[files(h)[1]][best] += 1
    def of(self, h):
        for how, n in enumerate((self.worn.get(h), self.face.get(tag(h, FACE)) if tag(h, FACE) else None, self.skin.get(files(h)[1]) if files(h)[1] else None)):
            if n:
                (t, k), all_ = n.most_common(1)[0], sum(n.values())
                return (t, how, k, all_) if k * 4 >= all_ * 3 else (0, how, k, all_)    # people who don't agree: not known
        return 0, 0, 0, 0
heads = Heads(rows)
table = {}
for h in items:
    if items[h]['kind'] == 'Heads' and cat(h) == HEAD: table[h] = heads.of(h)
for who, l in OWN.items():                              # their own heads, with the body the game gives them
    t = {tone(int(k, 16)) for k, r in l.items() if r in ('hands', 'feet') and int(k, 16) in F and files(int(k, 16))[1] in own_skin}
    for k, r in l.items():
        h = int(k, 16)
        if r == 'head' and cat(h) == HEAD and len(t) == 1:
            if not table.get(h, (0,))[0]: table[h] = (next(iter(t)), 3, 1, 1)      # one of the looks the game lists as theirs is another face (abc637da): there the people decide
# tones the same head is seen with, more than by accident: two of them are near each other
near = C()
for h, n in heads.worn.items():
    if len(n) > 1:
        (a, x), (b, y) = n.most_common(2)
        if y > 1: near[tuple(sorted((a, b)))] += 1
near = {k: n for k, n in near.items() if n >= 2}

def main():
    OUT.mkdir(exist_ok=True)
    body_rows = sorted((i, 0 if cat(i) == UPPER else 1, 0 if sex(i) == 'lucia' else 1, shape_no[files(i)[0]], relief_no[files(i)[2]], build_no.get(build(i), 0), tone(i), set_of(i), min(used[i], 65535)) for i in bodies if sex(i) in ('lucia', 'jason'))
    known = {h: v for h, v in table.items() if v[0]}
    with open(OUT / 'skin-bodies.tsv', 'w', encoding='utf-8', newline='\n') as f:
        f.write('id\tpart\twho\tshape\trelief\tbuild\ttone\tset\tworn\n')
        for r in body_rows: f.write('%08x\t%s\t%s\t%d\t%d\t%d\t%d\t%d\t%d\n' % (r[0], ('upper', 'lower')[r[1]], ('lucia', 'jason')[r[2]], *r[3:8], r[8]))
    with open(OUT / 'skin-heads.tsv', 'w', encoding='utf-8', newline='\n') as f:
        f.write('id\ttone\thow\tagree\tof\n')
        for h, v in sorted(table.items()): f.write('%08x\t%d\t%s\t%d\t%d\n' % (h, v[0], HOW[v[1]] if v[3] else '', v[2], v[3]))
    with open(OUT / 'skin_data.inc', 'w', encoding='utf-8', newline='\n') as f:
        f.write('// Made by catalog/evidence/skin/make_skin.py. Do not edit.\n// The own pieces of Lucia and Jason: Save Garage by NotHGM (https://github.com/NotHGM/save-garage), GPL-3.0, see NOTICE. All else: Ace\'s own scan.\n')
        f.write('constexpr BodyRow kBodies[] = { // kit, lower, Jason, shape, relief, build, tone, set of pictures, worn. Sorted by kit\n%s\n};\n' % '\n'.join('{0x%08x,%d,%d,%d,%d,%d,%d,%d,%d},' % r for r in body_rows))
        l = ['{0x%08x,%d,%d}' % (h, v[0], v[1] == 3) for h, v in sorted(known.items())]
        f.write('constexpr HeadRow kHeads[] = { // kit, tone, own. Sorted by kit\n%s\n};\n' % '\n'.join(','.join(l[k:k + 6]) + ',' for k in range(0, len(l), 6)))
        f.write('constexpr std::uint8_t kNear[][2] = {%s}; // the same heads are worn with both\n' % ','.join('{%d,%d}' % k for k in sorted(near)))
    listed = [h for h in items if items[h]['kind'] == 'Heads']
    counts = dict(people=len(model_of), people_left_out=held, outfits_with_head_and_body=len(rows), upper_and_lower_of_two_tones=split, tones=[('%08x' % t, sum(tone(r[2]) == number[t] for r in rows)) for t in tones],
                  body_pieces=len(body_rows), of_them_with_a_tone=sum(r[6] > 0 for r in body_rows), shapes=len(shape_no),
                  heads_listed=len(listed), heads_with_a_tone=len(known), by=dict(C(HOW[v[1]] for v in known.values())), heads_where_people_do_not_agree=sum(not v[0] and v[3] > 0 for v in table.values()),
                  heads_by_who={w: [sum(h in known for h in listed if items[h]['who'] == w), sum(items[h]['who'] == w for h in listed)] for w in ('lucia', 'jason', 'both', 'unknown')},
                  near={'%d-%d' % k: n for k, n in near.items()})
    counts['sets of skin pictures'] = {'%s tone %d set %d' % (who, number[t], n): sum(k for (u, _), k in pictures[who, t].items() if set_no[who, 0, u] == n) for (who, h, p), n in sorted(set_no.items(), key=str) for t in [tone_of_skin[p]] if h == 0 and t in number}
    counts['every body people wear, asked for every other tone'] = halves()
    if 'check' in sys.argv: counts['check'] = check()
    (OUT / 'counts.json').write_text(json.dumps(counts, indent=1), encoding='utf-8')
    print(json.dumps(counts, indent=1))

# ---- the test on people and heads the rule has not seen -------------------------------------------------------------------------
def table_of():                                         # what the rule knows of a piece
    return {i: dict(kit=i, lower=cat(i) == LOWER, who=sex(i), shape=files(i)[0], relief=files(i)[2], build=build(i), tone=tone(i), set=set_of(i)) for i in bodies}
def halves():
    """Do upper and lower body come out in skin pictures that somebody wears together? With all pieces, and with those Ace can load."""
    B, seen = table_of(), {k for n in pictures.values() for k in n}
    pairs = sorted({(r[2], r[3]) for r in rows if r[2] in B and r[3] in B} | {(0x492eee75, 0x07d27af3), (0xb9bab173, 0x25789079)})
    out = {}
    for label, usable in (('all pieces', lambda k: True), ('pieces Ace can load', lambda k: items[k]['access'] in ('loaded', 'can ask'))):
        n = C()
        for now in pairs:
            for t in range(1, len(tones) + 1):
                if t == tone(now[0]): continue
                (u, l), fit = in_tone(B, used, now, t, usable)
                n['asked'] += 1
                n['no such body' if fit == NONE else 'pictures worn together' if (picture(u), picture(l)) in seen else 'PICTURES NOBODY WEARS TOGETHER'] += 1
        out[label] = dict(n)
    return out
def check():
    B = table_of()
    out = {}
    start = {}
    def other(right):                                   # the same body in another tone, as if somebody had come with it: (upper, lower), 0 for a half that has none
        if right not in start:
            l = [{(x['tone'], x['set']): x['kit'] for x in B.values() if x['tone'] and x['tone'] != b['tone'] and all(x[k] == b[k] for k in ('lower', 'who', 'shape', 'relief'))} for b in (B[k] for k in right)]
            best = lambda keys: min(keys, key=lambda k: (k[1] != B[right[0]]['set'], k[1], k[0]))
            both = set(l[0]) & set(l[1])
            start[right] = (l[0][best(both)], l[1][best(both)]) if both else tuple(x[best(x)] if x else 0 for x in l)
        return start[right]
    for label, at in (('people held back', 0), ('heads held back', 1)):
        keys = sorted({r[at] for r in rows}); random.Random(1).shuffle(keys)
        fold = {k: n % 5 for n, k in enumerate(keys)}
        n, per_head = C(), DD(C)
        for f in range(5):
            train = [r for r in rows if fold[r[at]] != f]
            H, worn, memo = Heads(train), C(x for r in train for x in r[2:]), {}
            for r in rows:
                if fold[r[at]] != f: continue
                _, h, u, l = r
                t, how, _, _ = H.of(h)
                n['outfits'] += 1
                if not t: n['no answer'] += 1; continue
                n['answers'] += 1; n['tone right'] += t == tone(u); n['answers by: ' + HOW[how]] += 1; n['right by: ' + HOW[how]] += t == tone(u)
                per_head[h][t == tone(u)] += 1
                # does the rule find back the very pieces this person wears? Every outfit is counted: asked, or no start
                if (u, l, t) not in memo:
                    begin = other((u, l))
                    memo[u, l, t] = begin, choose(B, worn, near, begin, t)[0] if any(begin) else (0, 0)
                begin, kits = memo[u, l, t]
                for part, from_, right, kit in zip(('upper', 'lower'), begin, (u, l), kits):
                    if not from_: n[part + ' has no other tone to start from'] += 1; continue
                    n[part + ' pieces asked'] += 1; n[part + ' piece right'] += kit == right
                    if t == tone(right) and kit != right: n[part + ' wrong though the tone is right, set %d of tone %d of %s' % (B[right]['set'], t, B[right]['who'])] += 1
        out[label] = dict(n) | {'heads asked': len(per_head), 'heads always right': sum(not x[False] for x in per_head.values())}
    # one head on two bodies of different shape: the tone learned on one shape, asked on the other
    n = C()
    by = DD(list)
    for r in rows: by[r[1]].append(r)
    for h, l in by.items():
        for s in {files(r[2])[0] for r in l}:
            here, there = [r for r in l if files(r[2])[0] == s], [r for r in l if files(r[2])[0] != s]
            if there:
                t = C(tone(r[2]) for r in there).most_common(1)[0][0]
                n['outfits'] += len(here); n['tone right'] += sum(tone(r[2]) == t for r in here); n['heads'] += 1
    out['another shape'] = dict(n)
    return out

if __name__ == '__main__': main()
