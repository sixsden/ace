"""make_wearers.py on a small made-up scan, and the finished list. python -I -B indexer/test/wearers_test.py <empty folder>"""
import pathlib, re, sys
sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parent), str(HERE.parents[1] / 'catalog')]
import access, make_wearers as MW, models as MO
root = pathlib.Path(sys.argv[1]) / 'ace-index'; root.mkdir(parents=True, exist_ok=True)
M = MO.all_models(); fails = 0
def expect(good, what):
    global fails; fails += not good; print('ok     ' if good else 'FAILED ', what)
ok = [k for k in MW.yes() if k not in MO.ADULT_MODELS]
good, kid, link, kids_hair, few, open_, held, shared, closed, young = ok[:10]
listed = next(k for k in MW.yes() if k in MO.ADULT_MODELS)
bad = next(k for k in sorted(M) if M[k][1] == MO.HELD)
big = [i for i, x in sorted(MO.ITEMS.items()) if x['tab'] == 'Clothing' and x['kind'] == 'Pants'][:3]
XXL, MALE = '69bf94f9', '1c2b2213'
P = lambda i, types, link='0', cat='11': f'P 0 {i} {link} {cat} 0 ff ff ff 0 0 3a57a0fc:{types} - 1 44e21c90 0 aa bb cc dd ee - - - - - - .'
own = lambda n: ' '.join(big if n == 3 else big[:n])
homes = {'a1': (good, own(3)), 'a2': (kid, own(3) + ' ' + sorted(MO.CHILD_ITEMS)[0]), 'a3': (link, own(3) + ' f0000002'), 'a4': (kids_hair, own(3) + ' 4b7b8cdd'), 'a5': (few, own(2)), 'a6': (open_, own(3)), 'a7': (held, own(3)),
         'a8': (shared, own(3)), 'a9': (closed, own(3)), 'aa': (young, own(3) + ' f0000003'), 'ab': (listed, own(2) + ' 10db4714')}
(root / 'models.txt').write_text('\n'.join(['G 1 2 3 4 .', *(f'M {k:016x} 0 {h} f6a70676 1 b1 .' for h, (k, _) in homes.items()), f'M {bad:016x} 0 a8 f6a70676 1 b1 .', 'B a9 a child uses it .', 'Z .']) + '\n')
(root / 'pieces.txt').write_text('\n'.join([*(P(i, MALE + ',' + XXL) for i in big), P('f0000001', 'df3d37b1'), P('f0000002', MALE, 'f0000001'), P('f0000003', 'df3d37b1'), P('10db4714', '63c8ca33')]) + '\n')
(root / 'wardrobes.txt').write_text('\n'.join(x for h, (_, l) in homes.items() for x in (f'W {h} l {l} .', *([] if h == 'a6' else [f'E {h} .']))) + '\n')
(root / 'progress.txt').write_text('begin x .\nheld a7 a23818c0 .\ncomplete .\n')
r = {k: (why, n) for k, _, why, n, _ in MW.check(root)}
expect(r[good] == ('', 3), 'three clothes only grown people have, and nothing of a child: may bring clothes')
expect("a child's: " + sorted(MO.CHILD_ITEMS)[0] in r[kid][0], "a child's piece in the wardrobe: stays out")
expect("a child's: f0000002" in r[link][0], 'also when only the template is made for a child')
expect(r[kids_hair] == ('', 3), 'a hairstyle of a "kids" group says nothing about the person: may bring clothes')
expect(MW.KIDS_HAIR <= {l.split('\t')[0] for l in (HERE.parents[1] / 'catalog/generated/left-out.tsv').read_text(encoding='utf-8').splitlines()}, 'and the three hairstyles themselves stay out of the list')
expect("a child's: f0000003" in r[young][0], "also a piece nobody knew before, by the game's own word on it")
expect(r[few] == ('not enough speaks for a grown person', 2), 'two clothes are not enough')
expect('not read to the end' in r[open_][0], 'a wardrobe that was not read to the end: stays out')
expect('left the wardrobe out' in r[held][0] and 'left the wardrobe out' in r[closed][0], 'a wardrobe the scan left out: stays out')
expect('held back' in r[shared][0], 'shares the wardrobe with somebody held back: stays out')
expect(r[listed] == ('', 2), "on VANTA's list of grown people, and an empty placeholder is no child's piece: may bring clothes")
expect(all('did not ask' in why for k, (why, _) in r.items() if k not in {x for x, _ in homes.values()}), 'nobody the scan has not seen')
yes, now, people = set(MW.yes()), access.wearers(), {p.key for p in access.people()}
names = re.findall(r'^\{"wearer-', (HERE.parents[1] / 'swap/src/wearers_data.inc').read_text(encoding='utf-8'), re.M)
expect(len(yes) == 298 and now <= yes and len(names) == len(now), f'the finished list has only people of wearers-yes.txt: {len(now)} of {len(yes)}')
nine = {0x19431ba83d4db6e4, 0x1bd8d11113f52f91, 0x3ed64b00dadd7c1c, 0x40c1646119c0134c, 0x4a444eb2be64b280, 0x7af9c7c05149d111, 0x91e16afb10db2c21, 0xd3526c0b063c80e6, 0xd52b14ab471f5eb6}
expect(nine <= now and not nine & people, 'the nine people let in by hand bring clothes, and are on no page')
expect(not now & (people | set(MO.WHY_CHILD) | access.NOT_LOOKED_AT) and all(M[k][1] == MO.LOAD for k in now), 'none of them is on the People page, a child, or held back')
print(f'{fails} failures'); sys.exit(bool(fails))
