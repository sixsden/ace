"""How good is "likely"? Hides combinations the game itself has and looks whether the rule offers them again. Writes generated/rule-check.txt.

    python -I -B check_rule.py [folder with catalog/ and indexer/]

What this can't show: that everything the rule offers looks good. The game's data has only combinations that exist, none that failed."""
import pathlib, random, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from make_patterns import *


def main(argv):
    P, T = load(base_folder(argv)); B = build(P, T); G = B['G']; out = []
    say = lambda s='': (print(s), out.append(s))
    sets = {d: set(g['pats']) for d, g in G.items() if g['pats']}; kinds = {d: g['kind'] for d, g in G.items()}; users, of_kind = DD(set), DD(C)      # of_kind: on how many drawings of the kind each pattern is
    for d, s in sets.items():
        of_kind[kinds[d]].update(s)
        for q in s: users[q].add(d)
    word = {}
    for d, g in G.items():
        for q, ks in g['pats'].items():
            w = C(TAG_COLOR[x] for k in ks for x in tag(P[k], COLOR)[:1] if x in TAG_COLOR and TAG_COLOR[x] != 'many colors')
            if w: word[d, q] = min(w, key=lambda x: (-w[x], x))
    pairs = sorted((d, q) for d in sets for q in sets[d])
    say('%d combinations of a drawing (shape and pictures) and a pattern, %d drawings, %d patterns' % (len(pairs), len(sets), len(users)))
    rnd = random.Random(29); test = rnd.sample(pairs, 5000)

    def offered(d, own, drop, sets=sets, users=users):
        return {q for e, _ in alike(own, kinds[d], sets, kinds, users, drop | {d}) for q in sets[e]} - own
    # Most patterns of a kind are rare and most hidden ones are common, so a random one is too easy to beat. The fair one is on as many drawings of the kind
    fair_rnd = random.Random(31)
    def as_common(d, q):
        many = of_kind[kinds[d]]; n = many[q] - 1; pool = sorted(x for x, c in many.items() if x not in sets[d] and c == n)
        return fair_rnd.choice(pool or sorted((x for x in many if x not in sets[d]), key=lambda x: (abs(many[x] - n), x))[:5])
    say('\n1. Hide one combination, then ask the rule (5,000 hidden, the same ones in both rows)')
    fair_cases = C()
    for hard in (False, True):
        hit = chance = fair = reach = same = compared = 0; sizes = []
        for d, q in test:
            own = sets[d] - {q}; drop = set()
            if hard: drop = {e for x in own for e in users[x] if e != d and len(sets[e] & own) >= .5 * min(len(own), len(sets[e]))}      # his and her version of one garment
            o = offered(d, own, drop); hit += q in o; sizes.append(len(o))
            others = [e for e in users[q] - drop - {d} if kinds[e] == kinds[d]]; reach += bool(others)
            if of_kind[kinds[d]][q] > 1: fair_cases[hard] += 1; fair += as_common(d, q) in o
            decoys = sorted(set(of_kind[kinds[d]]) - sets[d])
            chance += bool(decoys) and rnd.choice(decoys) in o
            if q in o and (d, q) in word:
                w = [word[e, q] for e in others if (e, q) in word]
                if w: compared += 1; same += word[d, q] in w
        n = len(test); sizes.sort()
        say('   %-32s found again %4.1f%%. Of those the kind has on another drawing at all: %4.1f%%. A random pattern of the kind is offered %4.1f%% of the time. Offered: %d in the middle case'
            % ('also without close twins' if hard else 'all alike drawings known', 100 * hit / n, 100 * hit / reach, 100 * chance / n, sizes[n // 2]))
        say('   %-32s against a pattern as common in the kind (%d cases): found again %.1f%%, the other one offered %.1f%%' % ('', fair_cases[hard], 100 * hit / fair_cases[hard], 100 * fair / fair_cases[hard]))
        say('   %-32s same main color word as on the alike drawings: %d of %d (%.1f%%)' % ('', same, compared, 100 * same / compared))

    rnd5 = random.Random(7); hidden = {d: set(rnd5.sample(sorted(sets[d]), len(sets[d]) // 5)) for d in sorted(sets)}
    rest = {d: sets[d] - hidden[d] for d in sets}; users5 = DD(set); offers = right = 0
    for d, s in rest.items():
        for q in s: users5[q].add(d)
    for d in sorted(rest): o = offered(d, rest[d], set(), rest, users5); offers += len(o); right += len(o & hidden[d])
    many = sum(map(len, hidden.values()))
    say('   a fifth of the patterns of every drawing hidden at once: %.1f%% of %d found again. Of the %d offers %.1f%% are combinations the game is known to have' % (100 * right / many, many, offers, 100 * right / offers))

    say('\n2. What the rule says about our own tries, without knowing them')
    tried, B['tries'] = B['tries'], []; by = {q['id']: q for q in B['pieces']}; tally = C()
    for t in tried:
        if t['palette'] or t['average'] or not t['pattern']: continue
        l, n = level(B, by[t['piece']], t['pattern']); tally[LEVELS[l], t['yes']] += 1
        say('   %08x with %08x: %-15s in the game: %s' % (t['piece'], t['pattern'], LEVELS[l], 'yes' if t['yes'] else 'NO'))
    B['tries'] = tried
    say('   ' + ', '.join('%s: %d worked, %d did not' % (l, tally[l, True], tally[l, False]) for l in LEVELS if tally[l, True] + tally[l, False]))

    say('\n3. Why 0e666096 failed: what was looked at in the data')
    home = next(B['at'][k] for k, _ in B['patterns'][B['pi'][0x0e666096]]['rows'])
    cap = [d for d in sets if d[0] == home[0]]; caps = set().union(*(sets[d] for d in cap))
    say('   It is on 1 piece, a cap. That cap shape has %d patterns, %d of them also on something that is no hat' % (len(caps), sum(any(kinds[e] != kinds[home] for e in users[q]) for q in caps)))
    for t in ('858eaa22', '4146e0e7', '3d087751', '052e6d72'):
        d = B['at'][t]; p = P[t]
        say('   %s (%s): patterns %d, shared with the cap %d, palette %08x, extra pictures %s' % (t, 'worked' if t in ('858eaa22', '4146e0e7') else 'FAILED', len(sets[d]), len(sets[d] & caps), p['palette'], ' '.join(hex8(a) for a, _ in p['states'][0]['extras']) or 'none'))
    ex = {d: {a for a, _ in P[g['pats'][min(g['pats'])][0]]['states'][0]['extras']} for d, g in G.items() if g['pats']}
    of = DD(list)
    for d in sorted(sets): of[kinds[d]].append(d)
    for key in (0x1d543995, 0x1a271de4, 0x46e1a048):
        mixed = other = n = 0
        for q in sorted(users):
            ds = sorted(users[q])
            if len(ds) > 1:
                for a, b in zip(ds, ds[1:]): n += 1; mixed += (key in ex[a]) != (key in ex[b]); other += (key in ex[a]) != (key in ex[rnd.choice(of[kinds[b]])])
        say('   extra picture %08x: %.1f%% of the shared patterns sit on drawings with AND without it, by chance it would be %.1f%%' % (key, 100 * mixed / n, 100 * other / n))

    say('\n4. Plain colors by number: hide all pieces of a shape, then guess the color word from the number')
    rows = []
    for k in sorted(P):
        p = P[k]
        if p['src'] == 'scan' and not p['number'] and p['palette'] in COLOR_TABLES and (d := drawing(p)):
            w = next((TAG_COLOR[x] for x in tag(p, COLOR) if x in TAG_COLOR and TAG_COLOR[x] != 'many colors'), None)
            if w: rows.append((p['palette'], p['colours'][0], w, d[0]))
    all_, by_shape = DD(C), DD(lambda: DD(C))
    for pal, n, w, s in rows: all_[pal, n][w] += 1; by_shape[s][pal, n][w] += 1
    res = DD(C)
    for pal, n, w, s in rows:
        left = all_[pal, n] - by_shape[s][pal, n]
        res[pal]['no answer' if not left else 'right' if min(left, key=lambda x: (-left[x], x)) == w else 'wrong'] += 1
    for pal, c in res.items(): say('   %08x %-18s right %d, wrong %d, no answer %d' % (pal, COLOR_TABLES[pal], c['right'], c['wrong'], c['no answer']))
    groups = DD(lambda: DD(set))
    for k in sorted(P):
        p = P[k]
        if p['src'] == 'scan' and T[k]['tab'] == 'Clothing' and p['palette'] in COLOR_TABLES and (d := drawing(p)):
            groups[bool(p['number']), d, p['number']][(p['palette'], *p['colours'])] |= {TAG_COLOR[x] for x in tag(p, COLOR)[:1] if x in TAG_COLOR}
    for has in (False, True):
        g = [v for (h, _, _), v in groups.items() if h == has and len(v) > 1]
        say('   clothing %s pattern, the same but for palette and numbers: %d groups, %d of them with more than one color word' % ('with a' if has else 'without', len(g), sum(len(set().union(*v.values())) > 1 for v in g)))
    (HERE / 'generated/rule-check.txt').write_text('\n'.join(out) + '\n', encoding='utf-8', newline='\n')


if __name__ == '__main__':
    main(sys.argv[1:])
