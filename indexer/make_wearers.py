"""Who else may bring a piece: grown people of the in-game scan who are on no page of Ace. Writes swap/src/wearers_data.inc,
and catalog/evidence/heads-left-out.tsv: the heads that were only seen in a wardrobe the scan left out.

    python -I -B indexer/make_wearers.py <folder ace-index of the scan> [output file]

They have no face and no name in Ace, so nobody becomes one, and no list shows them. The game is asked for what they wear, as the scan did: clothes, hair, tattoos and the like,
and never for a head (Pieces::to_ask in actions/). The rule, all of it:
1. A person said yes to this one: wearers-yes.txt, 298 people. Nobody is ever added to that file by a script.
2. models.py lets Ace ask for the model: nothing speaks for a child, and something speaks for a grown person. Nor is it one of those nobody has looked at (catalog/access.py).
3. The scan read the whole wardrobe in the running game. No piece in it, and no template of one, is made for a child or left out of the list as one (left-out.tsv), and no child
   and nobody held back uses the same wardrobe. Three hairstyles of a "kids" group (KIDS_HAIR) don't count against a person: guards and valets have them too, and a person said
   yes to the nine this is about once more. The hairstyles themselves stay out of Ace.
4. VANTA lists the person as grown, or the wardrobe has at least three clothes or shoes with a body tag that no child's piece has (male_xxl, female_bodybuilder and the like).
Who fails is printed with the reason, and stays out."""
import csv, pathlib, re, sys
sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / 'catalog')]
import access, gamewords, models as MO, read_index as RI  # noqa: E402
ENOUGH = 3
KIDS_HAIR = {'4b7b8cdd', '4b6daa84', '20b35510'}
CHILD_BODY = {'bodylowersi', 'bodyuppersi', 'bodylowersk', 'bodyuppersk'}
h8 = lambda v: '%08x' % v


def yes():
    return [int(l.split()[0], 16) for l in (HERE / 'wearers-yes.txt').read_text(encoding='utf-8').splitlines() if l.strip() and l[0] != '#']


def check(folder):
    """[(model, name, why not or '', clothes only grown people have, VANTA lists it as grown)] for everybody in wearers-yes.txt."""
    csv.field_size_limit(1 << 30)
    r, M = RI.read_folder(folder), MO.all_models()
    assert r['whole'] and r['complete'], 'the scan is not finished'
    pieces, users = r['pieces'], {}
    for k, m in r['models'].items(): users.setdefault(m['home'], []).append(k)
    left = {x['id'] for x in csv.DictReader(open(HERE.parent / 'catalog/generated/left-out.tsv', encoding='utf-8'), delimiter='\t', quoting=csv.QUOTE_NONE)}
    never = (left | MO.KID_PIECES | {h8(i) for i in r['kids']}) - KIDS_HAIR
    types = lambda chain: {x for c in chain for t, v in c['tags'] if t == RI.PEDTYPE for x in v}
    def of_child(i):
        if h8(i) in MO.BLANK: return False
        chain, whole = RI.chain_of(pieces[i], pieces) if i in pieces else ([], True)
        ids = [i, *(c['id'] for c in chain), *([] if whole else [chain[-1]['link']])]
        return any(h8(x) in never - MO.BLANK for x in ids) or RI.for_child(chain) or any(gamewords.CAT.get(c['category']) in CHILD_BODY for c in chain)
    def why(k):
        name, use, reason = M.get(k, ('', MO.HELD, 'not in our lists'))
        if use != MO.LOAD or k in MO.WHY_CHILD: return reason or use
        if k in access.NOT_LOOKED_AT: return 'nobody has looked at this person yet'
        if k in MO.PEOPLE: return 'is on the People page already'
        m = r['models'].get(k)
        if not m or m['use'] != 0: return 'the scan did not ask for this person'
        home = m['home']
        if home in r['held'] or home in r['reasons'] or home in r['apart'] or home in r['closed']: return "the scan left the wardrobe out: %s" % (r['held'].get(home) or r['reasons'].get(home) or 'closed')
        if home not in r['homes'] or home not in r['ended']: return 'the wardrobe was not read to the end'
        if kid := next((i for i in r['homes'][home] if of_child(i)), None): return "the wardrobe has a piece that may be a child's: " + h8(kid)
        other = next((o for o in users[home] if M.get(o, ('', MO.HELD))[1] in (MO.KIDS, MO.HELD) or o in access.NOT_LOOKED_AT), None)
        return 'shares the wardrobe with somebody who is held back' if other else '' if k in MO.ADULT_MODELS or grown(k) >= ENOUGH else 'not enough speaks for a grown person'
    def grown(k):
        n = 0
        for i in r['homes'].get(r['models'].get(k, {}).get('home'), ()):
            x = MO.ITEMS.get(h8(i))
            if x and x['tab'] == 'Clothing' and x['kind'] not in MO.SMALL and i in pieces:
                t = {h8(v) for v in types(RI.chain_of(pieces[i], pieces)[0])}
                n += bool(t & MO.ADULT_ONLY) and not t & {MO.KID, MO.INFANT}
        return n
    return [(k, M.get(k, ('',))[0], why(k), grown(k), k in MO.ADULT_MODELS) for k in yes()]


def heads_left_out(folder):
    """{head: models} of heads the scan saw, but only in a wardrobe that is left out. The scan's lists for the catalog don't name their wearers, and Ace must not put such a head on."""
    r = RI.read_folder(folder)
    open_ = {i for ids in r['homes'].values() for i in ids}
    out = {}
    for home, ids in r['closed'].items():
        for i in ids:
            if i not in open_ and MO.ITEMS.get(h8(i), {}).get('kind') == 'Heads':      # the scan did not read these pieces, the item list knows what they are
                out.setdefault(h8(i), set()).update(k for k, m in r['models'].items() if m['home'] == home)
    return out


def main(folder, out, heads=HERE.parent / 'catalog/evidence/heads-left-out.tsv'):
    if heads:
        heads.write_text('id\tmodels\n' + ''.join('%s\t%s\n' % (i, ','.join('%016x' % k for k in sorted(ks))) for i, ks in sorted(heads_left_out(folder).items())), encoding='utf-8', newline='\n')
    all_ = check(folder)
    may = [x for x in all_ if not x[2]]
    assert may and len({x[0] for x in all_}) == len(all_) and all(re.fullmatch(r'\w*', x[1]) for x in all_)
    L = ['// Made by indexer/make_wearers.py from the scan in the game. Do not edit.', '// Grown people who are on no page: the game is asked for what they wear, never for a head. No child is among them (the rule: make_wearers.py)',
         'constexpr Person kWearers[] = {', *('{"wearer-%016x","","%s",0x%016xull},' % (k, n, k) for k, n, *_ in may), '};', '']
    out.write_text('\n'.join(L), encoding='utf-8', newline='\n')
    print('wearers-yes.txt has %d people. %d may bring pieces, %d stay out:' % (len(all_), len(may), len(all_) - len(may)))
    for k, n, w, g, v in all_:
        if w: print('  %016x %s: %s' % (k, n or '(no name)', w))
    print('Why the others count as grown: %d by at least %d clothes only grown people have, %d by VANTA\'s list alone' % (sum(x[3] >= ENOUGH for x in may), ENOUGH, sum(x[3] < ENOUGH for x in may)))


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    main(pathlib.Path(sys.argv[1]), *((pathlib.Path(sys.argv[2]), None) if len(sys.argv) > 2 else (HERE.parent / 'swap/src/wearers_data.inc',)))
