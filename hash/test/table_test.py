"""Checks generated/ace-hash.bin against Ace's item list and against SaveGarage without that list.
    python -I -B hash/test/table_test.py
- Every piece of the list is in the table with the list's versions, and none of them is refused as a child's piece.
- Every piece has the layer the game's own files give it.
- Every piece the list leaves out as a child's is in the table and refused, and so are the ones that were found by hand.
- Every piece of the bare body the list leaves out is refused too.
- For what SaveGarage knows itself, the list changes only three things: the missing versions of pieces without a definition, whom a piece is for (it adds
  a character, never takes one away), and the names of two places on the body."""
import collections, csv, os, random, struct, sys
sys.dont_write_bytecode = True
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace('\\', '/') + '/'
sys.path[:0] = [ROOT + 'hash/tools', ROOT + 'catalog']
from root import ACE  # noqa: E402
# sources/child-ids.txt (what the sorting found under a child's tag; not in the repository), the three hairstyles of a children's group, a skin tone tagged infant,
# a sweatshirt only children wear, and other versions of children's heads
BY_HAND = '''0d30b509 10d60ed4 10db4714 1324f512 153290e6 16874fc3 1b534700 219f3b21 250339a4 25fd1f01 20b35510 4b6daa84 4b7b8cdd ca9e0ac5 2982da08 2fc91ceb 7795059b 4f107448 8a6dfb4a a23818c0 045f5069'''.split()
CHILD, BARE, KNOWN, BODY = 16, 8192, 1, {'lucia': 2048, 'jason': 4096}
failed = 0


def check(ok, what):
    global failed
    failed += not ok
    if not ok and failed <= 15: print('FAILED:', what)


def table(path):
    d = open(path, 'rb').read()
    at = [struct.unpack_from('<II', d, 24 + 8 * i) for i in range(11)]
    lists = [struct.unpack_from('<II', d, at[1][0] + 8 * i) for i in range(at[1][1])]
    states = struct.unpack_from('<%dI' % at[2][1], d, at[2][0])
    states = [['%08x' % s for s in states[a:a + n]] for a, n in lists]
    text = lambda o: d[at[10][0] + o:d.index(b'\0', at[10][0] + o)].decode()
    out = {}
    for i in range(at[0][1]):
        k, name, l, where, parts, flags, what, slot, area, groups, f1, f2, layer = struct.unpack_from('<IIHHHHBBBBBBH', d, at[0][0] + 24 * i)
        out['%08x' % k] = {'name': text(name), 'states': states[l], 'where': struct.unpack_from('<I', d, at[3][0] + 16 * where)[0] if where else 0, 'parts': parts, 'flags': flags,
                           'layer': struct.unpack_from('<IIIBBH', d, at[3][0] + 16 * layer)[0::4] if layer else None, 'rest': (what, slot, area, groups, f1, f2)}
    return out


def main():
    T = table(ROOT + 'hash/generated/ace-hash.bin')
    with open(ROOT + 'catalog/generated/ace-items.tsv', encoding='utf-8', newline='') as f:
        rows = list(csv.DictReader(f, delimiter='\t', quoting=csv.QUOTE_NONE))
    more = 0
    for r in rows:
        t = T.get(r['id'])
        check(t is not None, 'the list has %s, the table does not' % r['id'])
        if not t: continue
        check(not t['flags'] & (CHILD | BARE), 'a listed piece is refused ' + r['id'])
        want = [] if r['states'][0] == '?' else r['states'].split(',')
        check(set(t['states']) <= set(want), 'a version the list does not know ' + r['id'])
        check(set(t['states']) == set(want), 'a version is missing %s %s %s' % (r['id'], want, t['states']))
    # whom a piece is for: the page must not say "made for the other one" about a piece on this character's list
    other = collections.Counter()
    for r in rows:
        flags = T[r['id']]['flags'] if r['id'] in T else 0
        for w, o in (('jason', 'lucia'), ('lucia', 'jason')):
            if r['who'] in (w, 'both') and flags & KNOWN and flags & BODY[o] and not flags & BODY[w]: other[w] += 1
    check(not other, 'listed for a character, but the table says only the other one can have it: %s' % dict(other))
    with open(ROOT + 'catalog/generated/left-out-body.tsv', encoding='utf-8') as f:
        bodies = [l.split('\t')[0] for l in f][1:]
    check(len(bodies) > 75 and not set(bodies) & {r['id'] for r in rows} and not any(k in T and T[k]['flags'] & CHILD for k in bodies), 'the bare body is not listed, and no child\'s piece')
    check({k for k, t in T.items() if t['flags'] & BARE} == set(bodies), 'the table refuses exactly the bare body the list leaves out')
    with open(ROOT + 'catalog/generated/left-out.tsv', encoding='utf-8') as f:
        left = [l.split('\t')[0] for l in f][1:]
    check(len(left) > 160 and set(BY_HAND) <= set(left), 'the pieces found by hand are left out: %s' % sorted(set(BY_HAND) - set(left)))
    extra = ACE / 'sources/child-ids.txt'
    if extra.is_file(): check(set(extra.read_text().split()) <= set(left), 'everything the sorting found')
    for k in left: check(k in T and T[k]['flags'] & CHILD, 'a child\'s piece is not refused ' + k)
    check({k for k, t in T.items() if t['flags'] & CHILD} == set(left), 'the table refuses exactly what the list leaves out')

    if not (ACE / 'catalog/evidence/save-definitions.json').is_file(): # not in the repository (BUILD.md)
        print('table_test: %d pieces, %d of them in the list, %d refused, %d failed. SKIPPED: the comparison of the list with SaveGarage alone' % (len(T), len(rows), len(left), failed)); return failed != 0
    # SaveGarage alone, then with the list
    sys.path.insert(0, ACE.as_posix() + '/ref/save-garage/engine')
    import charlookshash as H, charlooks as L, make_hash_tables as M
    rnd = random.Random(3)
    ks = rnd.sample(sorted(L.CUSTOM_CACHE), 1500) + rnd.sample(sorted(H._index()), 1500)
    ask = lambda k: (H.known('jason', k), H.known('lucia', k), H.where_of(k), H.name_of('jason', k), k in L.CUSTOM_CACHE)
    before, versions = [ask(k) for k in ks], [H.states_of(k) for k in ks]
    label = H.where_of('0ff162e3')['label']
    M.with_the_list(L, H)
    want = M.layers(L, H, {r['id']: r for r in rows})
    for k, t in T.items():
        w = want.get(k)
        check(t['layer'] == (w and (int(w[0], 16), M.LAYER_PARTS[w[1]] | w[2] << 7)), 'the layer of ' + k)
    check(sum(t['layer'] is not None for t in T.values()) > 50000, 'the layers are there')
    who, wider = {r['id']: r['who'] for r in rows}, 0
    check(label == 'Tattoo, Right Leg' and H.where_of('0ff162e3')['label'] == 'Tattoo, Left Leg' == H.where_of('8b79f04a')['label'], 'the left leg is called the left leg')
    check(H.where_of('f66a1dc0')['label'] == 'Tattoo, Chest or Belly', 'the tattoo that is on the stomach is not called a chest one')

    def same(k, was, now):
        """The two named differences, and nothing else."""
        nonlocal wider
        more_people = {'jason', 'lucia'} & ({'jason', 'lucia'} if who.get(k) == 'both' else {who.get(k)})
        want = [x and {**x, 'body': sorted({*x['body'], *more_people}) if x['body'] else x['body']} for x in was[:2]]
        if want != list(was[:2]): wider += 1
        place = was[2] and {**was[2], 'label': {'75eb5122': 'Tattoo, Left Leg', '69dabb8b': 'Tattoo, Chest or Belly'}.get(was[2]['category'][-8:], was[2]['label'])}
        return [{**x, 'body': sorted(x['body'])} if x else x for x in now[:2]] == [{**x, 'body': sorted(x['body'])} if x else x for x in want] and now[2] == place and now[3:] == was[3:]
    for k, b, v in zip(ks, before, versions):
        check(same(k, b, ask(k)) or not b[4], 'the list changed an answer of SaveGarage ' + k)
        check(H.states_of(k) == v or not v, 'the list changed versions SaveGarage has ' + k)
        more += H.states_of(k) != v
    print('table_test: %d pieces, %d of them in the list, %d refused, versions added for %d of %d pieces looked at, a character for %d, %d failed' % (len(T), len(rows), len(left), more, len(ks), wider, failed))
    return failed != 0


if __name__ == '__main__': sys.exit(main())
