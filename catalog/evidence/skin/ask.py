"""ask.py head [upper lower]: what the rule says for this head on this body. ask.py: the cases with a known answer, from saves."""
import sys
from make_skin import *
from choose import NONE, SAME, RELIEF, NEAR, ALREADY
FIT = ('nothing', 'same shape and muscles', 'same shape, other muscles', 'nearest color', 'matches already')
B = table_of()
def say(what, h, u, l, want=None):
    t = table[h][0]
    r, fit = choose(B, used, near, (u, l), t)
    print('%-46s head %08x tone %d | %08x %08x (tone %d) -> %08x %08x  %s%s' % (what, h, t, u, l, B[u]['tone'], *r, FIT[fit], '' if want is None else '  RIGHT' if r == tuple(want) else '  WRONG, should be %08x %08x' % want))
L, J = (0x492eee75, 0x07d27af3), (0xb9bab173, 0x25789079)
if __name__ == '__main__':
    print('own heads', [(k, items[int(k, 16)]['name'][:40], table.get(int(k, 16))) for w in OWN for k, r in OWN[w].items() if r == 'head' and int(k, 16) in items])
    D = 0x8af697f2
    say('Dancer on Lucia\'s own body', D, *L, (0x806b7d17, 0x2d338191))
    say('Dancer on the body she has', D, 0x806b7d17, 0x2d338191, (0x806b7d17, 0x2d338191))
    print('  heads of Koltandassoc (F), each body she is seen with:')
    for b in sorted({(r[2], r[3]) for r in rows if r[0] == 0x31409ce62c250bde}): say('  Dancer on Koltandassoc\'s body', D, *b, (0x806b7d17, 0x2d338191))
    say('Lucia, own head and body', 0x144e6ee3, *L, L)
    say('Jason, own head and body', 0x1ffa54dc, *J, J)
    say('Jason with the head of Yago (an edited look)', 0x6169252e, 0x6219b6a2, 0xd2d31d4a, (0x6219b6a2, 0xd2d31d4a))
    say('Yago\'s head on Jason\'s own body', 0x6169252e, *J)
    say('Yago\'s head, the same body in tone 1', 0x6169252e, 0x7ffd5c92, 0x115c9349, (0x6219b6a2, 0xd2d31d4a))
    # every body people wear and every single half, in every tone: for the test of the C++ side
    used = C({k: min(n, 65535) for k, n in used.items()})
    pairs = sorted({(r[2], r[3]) for r in rows} | {L, J}) + sorted((0, b['kit']) if b['lower'] else (b['kit'], 0) for b in B.values() if b['tone'] and b['who'] in ('lucia', 'jason'))
    with open(OUT / 'skin-rule.tsv', 'w', encoding='utf-8', newline='\n') as f:
        for u, l in pairs:
            if u and u not in B or l and l not in B: continue
            for t in range(1, 7):
                for o in (False, True):
                    kits, fit = choose(B, used, near, (u, l), t, own=o)
                    f.write('%08x\t%08x\t%d\t%d\t%08x\t%08x\t%d\n' % (u, l, t, o, *kits, fit))
