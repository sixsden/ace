# Compares what is left on after "Take off" with what SaveGarage's own code (ref/save-garage, read only, no save file is
# opened) writes for the same clothes: npcdress.plan, "wear it now", with everything but the pieces taken off.
#   python -I -B actions/test/diff_test.py <test folder>/removals.txt      written by actions_test's part "wear"
# One difference is allowed, counted, and has to show up: where nothing covers any more, Ace puts underwear on.
import collections, os, sys
sys.dont_write_bytecode = True
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace('\\', '/') + '/'
sys.path[:0] = [ROOT + 'ref/save-garage/engine']
import equip, featurelib as fl, npcdress as N
UNDER = {'lucia': {'f5434f36', '39d4343a'}, 'jason': {'6afb626b'}}
split = lambda t: [] if t == '-' else [tuple(x.split('.')) for x in t.strip(',').split(',')]
# no save: the worn outfit is given, the wardrobe has no rows
worn = []
N._state = lambda t, who: ({'kits': ((0, 0), worn), 'ptr': {}, 'cache': None}, worn)
N.look_now = lambda t, who: N.pieces(who, worn) or None
equip._wardrobes = lambda inv: {w: (0, []) for w in N.WHO}
equip._records = lambda t, who: [(int(k, 16), int(s, 16)) for k, s in worn]
count, bad = collections.Counter(), []
for line in open(sys.argv[1], encoding='ascii'):
    who, before, off, after = line.split()
    worn = split(before); gone = {k for k, _ in split(off)}; mine = set(split(after))
    want = [(k, s) for k, s in worn if N.is_clothes(who, k) and k not in gone]
    strange = {k for k in gone if not N.is_clothes(who, k)}     # SaveGarage doesn't list it and has no way to take it off
    count['pieces taken off that SaveGarage has too'] += len(gone - strange); count['pieces taken off that SaveGarage does not list'] += len(strange)
    if gone == strange: continue
    if not want: count['nothing left: SaveGarage leaves the outfit alone then'] += 1; continue
    try: theirs = {x for x in N.plan('', '', who, want)[2] if x[0] not in strange}
    except fl.FeatureError as e: count['SaveGarage refuses: ' + str(e)] += 1; continue
    count[who] += 1
    extra = {k for k, _ in mine - theirs}
    if mine != theirs and not (theirs <= mine and extra <= UNDER[who]): bad.append((who, sorted(theirs - mine), sorted(mine - theirs)))
    count['with underwear on top'] += bool(extra)
for k, n in sorted(count.items()): print('%5d %s' % (n, k))
for b in bad[:10]: print('DIFFERENT', b)
print('%d different' % len(bad))
sys.exit(bool(bad) or not count['lucia'] or not count['jason'] or not count['with underwear on top'])
