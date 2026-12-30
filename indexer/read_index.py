"""Reads what ace-index.asi wrote and says what is new. Changes nothing but its own output folder.

    python -I -B indexer/read_index.py <folder ace-index> [output folder]

Writes into the output folder (default: indexer/build/result)
    report.txt          the numbers, the named pieces, what differs from our drawing data, what was left out
    index-pieces.tsv    one row for each piece that may be worn: for catalog/build_items.py
    index-unsure.tsv    the same for pieces a person has to check first, with the reason in the last column
    index-drawings.txt  the full definitions of pieces our drawing data lacks, in the form of VANTA's rpf_drawings.txt
"""
import collections, json, pathlib, sys
sys.dont_write_bytecode = True
C, DD = collections.Counter, collections.defaultdict
BASE = 0x44e21c90
PEDTYPE, KID, INFANT = 0x3a57a0fc, 0xdf3d37b1, 0x63c8ca33
ADULT = {0xec8426cf, 0x69bf94f9, 0x581034ce, 0x5c0bdd1f}

# ---------------------------------------------------------------- the lines of pieces.txt (README.md, "The files")
def pairs(w): return [] if w == '-' else [(int(k, 16), [int(x, 16) for x in v.split(',')] if v else []) for k, _, v in (p.partition(':') for p in w.split(';'))]
def numbers(w): return [] if w == '-' else [int(x, 16) for x in w.split(',')]
def parse_piece(words):
    """The words after "P"."""
    n = [int(x, 16) for x in words[:10]]
    p = dict(cat=n[0], id=n[1], link=n[2], category=n[3], palette=n[4], colours=n[5:8], byte=n[8], number=n[9], tags=pairs(words[10]), second=pairs(words[11]), states=[])
    count, rest = int(words[12], 16), words[13:]
    if len(rest) != 13 * count: raise ValueError('a piece with %d words for %d states' % (len(rest), count))
    for i in range(count):
        w = rest[13 * i:13 * i + 13]
        p['states'].append(dict(id=int(w[0], 16), color=int(w[1], 16), files=[int(x, 16) for x in w[2:6]], layer=int(w[6], 16), extras=pairs(w[7]), links=numbers(w[8]), masks=pairs(w[9]), own=pairs(w[10]), more=pairs(w[11]), tags=pairs(w[12])))
    return p

# ---------------------------------------------------------------- the drawing data of Save Garage and VANTA
def read_drawing(text):
    """The same fields from a drawing entry. "own" (3b7601de) is written there with steps of 9 numbers over rows of 8: taken apart again."""
    many = lambda d, k: [v for a, v in d if a == k]
    d = json.loads(text, object_pairs_hook=lambda x: x)
    get = lambda d, k: next(v for a, v in d if a == k)
    val = lambda d, k: int(dict(get(d, k))['$data'], 16)
    tags = lambda v: [(int(get(t, '$key'), 16), [int(dict(x)['$data'], 16) for x in many(t, '$0x063fa3f2')]) for t in v]
    num = lambda x: int(x, 16) if isinstance(x, str) else x
    rows = lambda v: [(int(get(t, '$key'), 16), [num(x) for x in get(t, '$data')]) for t in v]
    p = dict(cat=0, id=val(d, '$0x65121749'), link=val(d, '$0x080eec39'), category=val(d, '$0xb53667be'), palette=val(d, '$0x5ecf9331'), colours=[get(d, k) for k in ('$0xc4d75d79', '$0xf4fb3dec', '$0xab5d2a85')],
             byte=get(d, '$0xa41d353b'), number=val(d, '$0xe13ebaf8'), tags=tags(get(d, '$0x12f85293')), second=rows(get(d, '$0x9a289423')), states=[])
    for s in get(d, '$0xebacf18c'):
        f = get(s, '$0xe7cb9e1b')
        own = [x for k, v in rows(get(s, '$0x3b7601de')) for x in (k, *v)]
        n = len(own) // 9
        p['states'].append(dict(id=val(s, '$0x3eaddcd7'), color=num(get(s, '$0x46d26d93')), files=[val(f, k) for k in ('$0x41acf8eb', '$0xead733fc', '$0xd689b17f', '$0x9d1000d8')], layer=val(s, '$0x1d52bc91'), extras=[],
                                links=[int(dict(x)['$data'], 16) for x in get(s, '$0x83698d93')], masks=rows(get(s, '$0x35ff19d7')), own=[(own[8 * i], own[8 * i + 1:8 * i + 8]) for i in range(n)], more=rows(get(s, '$0x7e43b9a9')), tags=tags(get(s, '$0x12f85293'))))
    return p
def drawing(p):
    """A full definition in the form of rpf_drawings.txt. 3b7601de stays empty: it belongs to the running game."""
    h, q = lambda v: '{"$data":"0x%08x"}' % v, lambda v: '{"$data":"0x%016x"}' % v
    tags = lambda t: '[%s]' % ','.join('{"$key":"0x%08x"%s}' % (k, ''.join(',"$0x063fa3f2":' + h(x) for x in v)) for k, v in t)
    rows = lambda t: '[%s]' % ','.join('{"$content":"int_array","$key":"0x%08x","$data":[%s]}' % (k, ','.join('"0x%08x"' % x for x in v)) for k, v in t)
    states = ','.join('{"$0x3eaddcd7":%s,"$0x46d26d93":"0x%08x","$0xe7cb9e1b":{"$0x41acf8eb":%s,"$0xead733fc":%s,"$0xd689b17f":%s,"$0x9d1000d8":%s,"$0xb70a22c1":[]},"$0x1d52bc91":%s,"$0x83698d93":[%s],"$0x35ff19d7":%s,"$0x3b7601de":[],"$0x7e43b9a9":%s,"$0x12f85293":%s}'
                      % (h(s['id']), s['color'], *map(q, s['files']), h(s['layer']), ','.join(map(h, s['links'])), rows(s['masks']), rows(s['more']), tags(s['tags'])) for s in p['states'])
    return '{"$0x65121749":%s,"$0x080eec39":%s,"$0xebacf18c":[%s],"$0xb53667be":%s,"$0x5ecf9331":%s,"$0xc4d75d79":%d,"$0xf4fb3dec":%d,"$0xab5d2a85":%d,"$0xa41d353b":%d,"$0xe13ebaf8":%s,"$0x12f85293":%s,"$0x9a289423":[%s]}' % (
        h(p['id']), h(p['link']), states, h(p['category']), h(p['palette']), *p['colours'], p['byte'], h(p['number']), tags(p['tags']), ','.join('{"$content":"int_array","$key":"0x%08x","$data":[%s]}' % (k, ','.join(map(str, v))) for k, v in p['second']))

def chain_of(p, pieces):
    out, seen = [p], {p['id']}
    while out[-1]['link'] and out[-1]['link'] not in seen and out[-1]['link'] in pieces: out.append(pieces[out[-1]['link']]); seen.add(out[-1]['id'])
    return out, not out[-1]['link']
def flatten(chain):
    """The values the game uses: what is empty comes from the templates, the colour of a state from the farthest one.
    Tags of the templates are added when the piece has none with that key: the exact rule differs from tag to tag, so this part is an approximation."""
    first = lambda key: next((c[key] for c in chain if c[key]), 0)
    p = dict(chain[0], link=0, category=first('category'), number=first('number'), byte=first('byte'))
    with_palette = next((c for c in chain if c['palette']), chain[0])
    p['palette'], p['colours'] = with_palette['palette'], with_palette['colours']
    def merged(lists):
        out, keys = list(lists[0]), {k for k, _ in lists[0]}
        for l in lists[1:]: out += [(k, v) for k, v in l if k not in keys]; keys |= {k for k, _ in l}
        return sorted(out, key=lambda t: t[0])
    if len(chain) > 1: p['tags'], p['second'] = merged([c['tags'] for c in chain]), merged([c['second'] for c in chain])
    p['states'], ids = [], []
    for c in chain: ids += [s['id'] for s in c['states'] if s['id'] not in ids]
    for i in ids:
        all_ = [s for c in chain for s in c['states'] if s['id'] == i]
        some = lambda key: next((s[key] for s in all_ if s[key]), all_[0][key])
        p['states'].append(dict(all_[0], files=[next((s['files'][k] for s in all_ if s['files'][k]), 0) for k in range(4)], layer=some('layer'), color=next((s['color'] for s in reversed(all_) if s['color']), 0),
                                **{k: some(k) for k in ('extras', 'links', 'masks', 'own', 'more')}, tags=merged([s['tags'] for s in all_]) if len(all_) > 1 else all_[0]['tags']))
    return p
def differences(game, ours):
    """Names of the fields that differ. Order and doubles don't count, and neither do colours without a palette."""
    out = [k for k in ('category', 'palette', 'number', 'byte') if game[k] != ours[k]]
    if game['palette'] and game['palette'] == ours['palette'] and game['colours'] != ours['colours']: out.append('colours')
    flat = lambda t: {(k, x) for k, v in t for x in v or [None]}
    rows = lambda t: {(k, tuple(v)) for k, v in t}
    if flat(game['tags']) != flat(ours['tags']): out.append('tags')
    if rows(game['second']) != rows(ours['second']): out.append('second tags')
    a, b = ({s['id']: s for s in p['states']} for p in (game, ours))
    if a.keys() != b.keys(): out.append('states')
    for i in a.keys() & b.keys():
        x, y = a[i], b[i]
        out += [k for k in ('color', 'layer') if x[k] != y[k]] + [n for n, u, v in zip(('shape', 'texture 1', 'texture 2', 'material'), x['files'], y['files']) if u != v]
        if set(x['links']) != set(y['links']): out.append('links')
        out += [k for k in ('masks', 'own', 'more') if rows(x[k]) != rows(y[k])]
        if flat(x['tags']) != flat(y['tags']): out.append('state tags')
    return sorted(set(out))
def for_child(chain):
    for c in chain:
        t = {x for k, v in c['tags'] if k == PEDTYPE for x in v}
        if t & {KID, INFANT} and not t & ADULT: return True
    return False

# ---------------------------------------------------------------- what the plugin wrote
def read_folder(folder):
    r = dict(models={}, listed={}, pieces={}, other={}, kids=set(), only_left=set(), whole=False, apart={}, reasons={}, never=DD(set), homes={}, how={}, outfits=DD(dict), closed={}, ended=set(), missing=DD(list), done=set(), fail={}, held={}, asked=[], by={}, came={}, quick='', complete=False, stays=0, cut=0, game='')
    def lines(name):
        f = folder / name
        if not f.is_file(): return
        for l in f.read_text(encoding='ascii', errors='replace').split('\n'):
            if l.endswith(' .'): yield l[:-2].split(' ')
            elif l: r['cut'] += 1
    for w in lines('models.txt'):
        if w[0] == 'M': r['models'][int(w[1], 16)] = dict(use=int(w[2]), home=int(w[3], 16), body=w[4], person=w[5], outfits=[int(x, 16) for x in w[6:]])
        elif w[0] == 'L': r['listed'][int(w[1], 16)] = (int(w[2]), len(w) > 3)
        elif w[0] == 'G': r['game'] = ' '.join(w[1:])
        elif w[0] == 'B': r['apart' if w[2] == 'another' else 'reasons'][int(w[1], 16)] = ' '.join(w[2:])
        elif w[0] == 'Z': r['whole'] = True
    for w in lines('pieces.txt'):
        if w[0] == 'P': p = parse_piece(w[1:]); (r['other'] if p['cat'] else r['pieces'])[p['id']] = p
        elif w[0] == 'K': r['kids'].add(int(w[1], 16))       # made for a child
        elif w[0] == 'N': r['only_left'].add(int(w[1], 16))  # an ordinary piece that was only in a left-out wardrobe at that moment
    for w in lines('wardrobes.txt'):
        h = int(w[1], 16)
        if w[0] == 'W': r['homes'][h], r['how'][h] = [int(x, 16) for x in w[3:]], w[2]; r['missing'].pop(h, None); [s.discard(h) for s in r['never'].values()]  # read again: only the last time counts
        elif w[0] == 'O': r['outfits'][h][int(w[2], 16)] = [(int(a, 16), int(b, 16) if b else BASE) for a, _, b in (x.partition('/') for x in w[3:])]
        elif w[0] == 'C': r['closed'][h] = [int(x, 16) for x in w[2:]]
        elif w[0] == 'E': r['ended'].add(h)
        elif w[0] in 'XY':
            r['missing'][h].append(' '.join(w[2:]))
            if w[0] == 'X': r['never'][int(w[2], 16)].add(h)
    for w in lines('progress.txt'):
        if w[0] == 'done': r['done'].add(int(w[1], 16)); r['fail'].pop(int(w[1], 16), None); r['came'][int(w[1], 16)] = r['by'].get(int(w[1], 16))
        elif w[0] == 'fail': r['fail'][int(w[1], 16)] = ' '.join(w[2:])
        elif w[0] == 'held': r['held'][int(w[1], 16)] = w[2]
        elif w[0] == 'ask': r['asked'].append(int(w[1], 16)); r['by'][int(w[1], 16)] = tuple(int(x, 16) for x in w[2:4])
        elif w[0] == 'again': r['fail'].clear()
        elif w[0] == 'quick': r['quick'] = w[1]
        elif w[0] == 'complete': r['complete'] = True
        elif w[0] == 'stays': r['stays'] += 1
    return r

def main(folder, out):
    sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
    import models as MO, make_data as MD
    h8 = lambda v: '%08x' % v
    r, M = read_folder(folder), MO.all_models()
    if not r['whole']: sys.exit('The list of people in models.txt is not complete, so nobody can say what belongs to a child. Nothing was written.\nStart "Scan everything" in the game once more and wait until it says "Scanning".')
    known, ours = MD.known_ids(), MO.DRAW
    name = lambda k: M.get(k, ('',))[0] or '%016x' % k
    # ---- who may count as a wearer. The rules for children once more, from the lists as they are now
    bad_homes, users, nobody_knows = {}, DD(list), {}
    for k, m in r['models'].items():
        use = M.get(k, ('', MO.HELD, 'not in our lists'))[1]
        if use == MO.UNKNOWN and m['use'] in (0, 4) or use == MO.LOAD and m['use'] == 4: nobody_knows[m['home']] = name(k)
        elif use != MO.LOAD or m['use'] != 0: bad_homes[m['home']] = 'used by ' + name(k)
        else: users[m['home']].append(k)
    for h, k in nobody_knows.items():
        if h not in users: bad_homes.setdefault(h, 'only used by people nothing is known about: ' + k)
    for h, why in r['apart'].items(): bad_homes.setdefault(h, why)
    for h in r['closed']: bad_homes.setdefault(h, r['reasons'].get(h, 'left out by the plugin'))
    for h, p in r['held'].items(): bad_homes[h] = "has a child's piece: " + p
    def of_child(i):
        if h8(i) in MO.KID_PIECES or i in r['kids']: return True
        chain, whole = chain_of(r['pieces'][i], r['pieces']) if i in r['pieces'] else ([], True)
        return for_child(chain) or any(h8(c['id']) in MO.KID_PIECES for c in chain) or not whole and h8(chain[-1]['link']) in MO.KID_PIECES
    def template_unknown(chain, whole):  # nothing says for whom the piece is, and what could say it was not there
        says = {h8(x) for c in chain for k, v in c['tags'] if k == PEDTYPE for x in v} | (set() if whole else MO.TYPES.get(h8(chain[-1]['link']), set()))
        return not whole and (not says & {'1c2b2213', '6d155a1b', *MO.ADULT_ONLY} or MO.for_child(says))
    for h, ids in r['homes'].items():
        kid = next((i for i in ids if h8(i) not in MO.BLANK and of_child(i)), None)
        if kid: bad_homes.setdefault(h, "has a child's piece: " + h8(kid))
    homes_of, only_bad = DD(list), set()
    for h, ids in r['homes'].items():
        for i in ids: homes_of[i].append(h)
    for h, ids in r['closed'].items():
        for i in ids: homes_of[i].append(h)
    rows, unsure, left = [], [], []
    for i, p in r['pieces'].items():
        chain, whole = chain_of(p, r['pieces'])
        read = [h for h in homes_of[i] if h not in bad_homes and h in r['ended']]
        good = [h for h in read if users[h]]
        if of_child(i): left.append((i, 'made for a child')); continue
        if homes_of[i] and all(h in bad_homes for h in homes_of[i]): left.append((i, 'only in wardrobes that are left out')); continue
        why = 'its template was not there, and nothing says for whom it is' if template_unknown(chain, whole) else '' if good else 'only in a wardrobe nobody in our list uses' if read else 'in no wardrobe that was read'
        (unsure if why else rows).append((i, p, chain, whole, good, why))
    # ---- the table for the catalogue
    head = 'id new category palette colours pedtype link complete states wardrobes wearers outfits_with_it'.split()
    lines, unsure_lines, wearers_of = ['\t'.join(head)], ['\t'.join([*head, 'why'])], {}
    for i, p, chain, whole, good, why in sorted(rows + unsure, key=lambda x: x[0]):
        f = flatten(chain)
        wear = []
        for h in good:
            # The outfit is the one Ace asked the game for, and the whole wardrobe came with it. A wardrobe's own outfits (the lines "O") have other numbers: in the scan of
            # In our scan none of them was in the game's list of outfits for its model, in 1,699 wardrobes of 1,699, so nobody can be asked for with one. 0: ask the game for the list
            for k in users[h]: wear.append((k, h, r['came'][h][1] if r['came'].get(h) and r['came'][h][0] == k else 0))
        if not why: wearers_of[i] = wear
        types = sorted({x for k, v in f['tags'] if k == PEDTYPE for x in v})
        (unsure_lines if why else lines).append('\t'.join([h8(i), str(int(h8(i) not in known)), h8(f['category']), h8(f['palette']), ','.join(map(str, f['colours'])), ','.join(map(h8, types)), h8(p['link']), str(int(whole)), ','.join(h8(s['id']) for s in f['states']),
                                ','.join(map(h8, good)), ','.join('%016x:%s:%s' % (k, M[k][0], h8(o)) for k, _, o in wear), str(sum(any(a == i for a, _ in ps) for h in good for ps in r['outfits'][h].values())), *([why] if why else [])]))
    out.mkdir(parents=True, exist_ok=True)
    (out / 'index-pieces.tsv').write_text('\n'.join(lines) + '\n', encoding='utf-8', newline='\n')
    (out / 'index-unsure.tsv').write_text('\n'.join(unsure_lines) + '\n', encoding='utf-8', newline='\n')
    new_drawings = ['2 %s %s' % (h8(i), drawing(flatten(chain))) for i, p, chain, whole, *_ in rows if whole and h8(i) not in ours]
    (out / 'index-drawings.txt').write_text('\n'.join(new_drawings) + '\n' * bool(new_drawings), encoding='ascii', newline='\n')
    # ---- the numbers
    listed = {i for i, *_ in rows}
    orphans = {i for i, x in MO.ITEMS.items() if x['loaded'] != 'loaded' and not x['carriers']}
    import re
    unlisted = {i for i, x in MO.ITEMS.items() if x['loaded'] != 'loaded' and x['carriers'] and not any(int(k, 16) in MO.PEOPLE for k in re.findall(r'(?:^|,)([0-9a-f]{16}):', x['carriers']))}
    seen, worn = {h8(i) for i in r['pieces']}, {h8(i) for i in listed if wearers_of.get(i)}
    diff, same, where = C(), 0, {}
    for i, p, chain, whole, *_ in rows:
        if not whole or h8(i) not in ours: continue
        d = differences(flatten(chain), read_drawing(ours[h8(i)]))
        same += not d
        for k in d: diff[k] += 1; where.setdefault(k, []).append(h8(i))
    dressed = {m['home'] for m in r['models'].values() if m['use'] == 0 and m['outfits']}
    wanted = dressed - bad_homes.keys()
    bare = {m['home'] for m in r['models'].values() if m['use'] == 0} - dressed - bad_homes.keys()
    out_people = sum(v[1] in (MO.HELD, MO.KIDS, MO.UNKNOWN) for v in M.values())
    in_closed = DD(list)
    for h, ids in r['closed'].items():
        for i in ids: in_closed[i].append(h)
    said, unsure_why, listed_now = dict(left), {i: why for i, *_, why in unsure}, {i for i, *_ in rows}
    never = {i for i, h in r['never'].items() if h and i not in r['pieces']}
    def story(v):
        """Where a named piece was seen. Whatever the game itself showed or named is a real piece."""
        if v in listed_now: return 'FOUND' + (', worn by ' + ', '.join(sorted({name(k) for k, _, _ in wearers_of[v]})[:3]) if wearers_of[v] else ', no wearer')
        if v in unsure_why: return 'FOUND, but to be checked: ' + unsure_why[v]
        if of_child(v): return 'in the game, but left out: made for a child'
        if v in said: return 'in the game, but left out: ' + said[v]
        if v in in_closed: return 'in the game, but only in a wardrobe that is left out: ' + '; '.join(sorted({bad_homes[h] for h in in_closed[v]})[:2])
        if v in r['only_left']: return 'in the game, but only in a wardrobe that is left out'
        if v in r['other']: return 'in the game, but only for other bodies'
        if v in never: return 'in the game: wardrobe %s names it, but the game did not give it' % h8(min(r['never'][v]))
        new = '' if h8(v) in MO.ITEMS else ', and in none of our lists'
        if not r['complete']: return 'not seen' + new + ': the scan has not read everything yet'
        fails = f", and {len(r['fail'])} wardrobe{'s' * (len(r['fail']) > 1)} could not be read" if r['fail'] else ''
        return f'not seen{new}. {out_people} people were left out{fails}, so it can still be in the game. Or somebody made it with an editor'
    T = ['Ace index: what the game itself holds', '', f"Quick test: {r['quick'] or 'not done'}. Scan: {'finished' if r['complete'] else 'NOT finished'}. At the start the game had (pieces, room, other bodies, room): {r['game']}",
         f"Wardrobes read: {len(r['ended'] & wanted)} of {len(wanted)} that may be asked for. Could not be read: {len(r['fail'])}. Held back for a child's piece: {len(r['held'])}. Stayed loaded: {r['stays']}. Cut-off lines: {r['cut']}",
         f"Left out: {len(bad_homes.keys() - r['apart'].keys())} wardrobes for children, or in doubt. Other body: {len(r['apart'])}, no listed outfit: {len(bare)}. People never asked for: {out_people}",
         f"Wardrobes in the game that nobody in our list uses: {sum(x for _, x in r['listed'].values())}", '',
         f"Pieces read: {len(r['pieces'])}, and {len(r['other'])} for other bodies",
         f"  may be worn, in the table: {len(rows)}", f"  IN NONE OF OUR LISTS BEFORE: {sum(h8(i) not in known for i in listed)}", f"  full definitions our drawing data lacks: {len(new_drawings)}",
         f"  to be checked by a person, in index-unsure.tsv: {len(unsure)}, in none of our lists before: {sum(h8(i) not in known for i, *_ in unsure)}. {C(x[-1] for x in unsure).most_common()}",
         f"  named by a wardrobe, but the game did not give them: {len(never)}", f"  left out: {C(w for _, w in left).most_common()}", '',
         f'Of the {len(orphans)} pieces without a wearer: the game showed {len(orphans & seen)}, and {len(orphans & worn)} have a wearer now',
         f'Of the {len(unlisted)} pieces with unlisted wearers only: the game showed {len(unlisted & seen)}, and {len(unlisted & worn)} have a wearer Ace may ask for', '',
         f'Compared with our drawing data: {same} pieces are the same, {sum(1 for _ in {i for v in where.values() for i in v})} differ. By field (templates resolved, tags only roughly):',
         *(f'  {k}: {n}   for example {" ".join(where[k][:4])}' for k, n in diff.most_common()), '', 'The named pieces:']
    for i, n in [*MD.NAMED, *((x, 'cross pants') for x in MD.MORE)]:
        v = int(i, 16)
        T.append(f"  {i} {n}: {story(v)}")
    T += ['', 'Could not be read:', *(f"  {h8(h)} {', '.join(name(k) for k in users[h][:2])}: {w}" for h, w in sorted(r['fail'].items())), '', 'Left out for children, or in doubt:', *(f'  {h8(h)} {w}' for h, w in sorted(bad_homes.items())),
          '', 'Pieces a wardrobe names and the game did not give:', *(f'  {h8(h)}: {x}' for h, v in sorted(r['missing'].items()) for x in v[:5]), '', 'New, to be checked:', '  ' + ' '.join(h8(x[0]) for x in sorted(unsure, key=lambda x: x[0])[:400] if h8(x[0]) not in known)]
    (out / 'report.txt').write_text('\n'.join(T) + '\n', encoding='utf-8', newline='\n')
    print('\n'.join(T[:T.index('Could not be read:') - 1]))
    print('\nEverything is in', out)

if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    if len(sys.argv) not in (2, 3): sys.exit(__doc__)
    source = pathlib.Path(sys.argv[1])
    if not (source / 'pieces.txt').is_file(): sys.exit(f'There is no pieces.txt in {source}')
    main(source, pathlib.Path(sys.argv[2]) if len(sys.argv) == 3 else pathlib.Path(__file__).resolve().parent / 'build/result')
