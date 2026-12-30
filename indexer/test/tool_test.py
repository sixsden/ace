"""read_index.py on a small made-up result. python -I -B tool_test.py <empty folder>"""
import pathlib, shutil, subprocess, sys
HERE = pathlib.Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parent)]
import models as MO, make_data as MD, read_index as RI
root = pathlib.Path(sys.argv[1]); shutil.rmtree(root, ignore_errors=True); (root / 'ace-index').mkdir(parents=True)
M = MO.all_models(); fails = 0
def expect(good, what):
    global fails; fails += not good; print('ok     ' if good else 'FAILED ', what)
kind = lambda k: [m for m in sorted(M) if M[m][1] == k and M[m][0]]
adult, adult2, adult3, adult4, adult5, adult6, adult7, adult8 = kind(MO.LOAD)[:8]; unknown = kind(MO.UNKNOWN)[0]; child = kind(MO.KIDS)[0]; held = kind(MO.HELD)[0]
orphan = next(i for i, x in MO.ITEMS.items() if x['loaded'] != 'loaded' and not x['carriers'] and i in MO.DRAW and i not in MO.KID_PIECES and '3b7601de":[{' not in MO.DRAW[i])
kid = sorted(MO.CHILD_ITEMS)[0]
def P(i, link=0, types='1c2b2213', cat=0, states=1, shape='aa'): return f'P {cat} {i} {link:x} 11 fcef23e3 ff ff ff 0 0 3a57a0fc:{types};2a8cdb1d:5 -' + f' {states:x}' + ' 44e21c90 0 %s bb cc dd ee - - - - - -' % shape * states + ' .'
def raw(i):  # a real piece, in the plugin's words
    p = RI.read_drawing(MO.DRAW[i]); h = lambda v: '%x' % v
    t = lambda t: ';'.join(h(k) + (':' + ','.join(map(h, v)) if v else '') for k, v in t) or '-'
    return 'P 0 ' + ' '.join([i, h(p['link']), h(p['category']), h(p['palette']), *map(h, p['colours']), h(p['byte']), h(p['number']), t(p['tags']), t(p['second']), h(len(p['states']))]
                             + [' '.join([h(s['id']), h(s['color']), *map(h, s['files']), h(s['layer']), '-', ','.join(map(h, s['links'])) or '-', t(s['masks']), '-', t(s['more']), t(s['tags'])]) for s in p['states']]) + ' .'
assert not any(x in MD.known_ids() for x in ('f0000001', 'f0000002', 'f0000003', 'f0000004', 'f0000005', 'f0000006', 'f0000007', 'f0000008', 'f0000009', 'f000000a', 'f000000b', 'f000000c', 'f000000d', 'f000000e', 'f0000010', 'f0000011', 'f0000012', 'f0000013', 'f0000014'))
W = lambda n: (root / 'ace-index' / n)
grown = next(i for i, t in MO.TYPES.items() if t == {'1c2b2213'} and i not in MO.KID_PIECES and i != orphan)  # a template our lists know
W('models.txt').write_text('\n'.join(['G 100 35000 5 100 .', *(f'M {k:016x} {u} {h} f6a70676 1 {o} .' for k, u, h, o in ((adult, 0, 'a1', 'b1'), (adult2, 0, 'a2', 'b2'), (child, 2, 'a3', 'b3'), (adult3, 0, 'a3', 'b3'), (held, 1, 'a4', 'b4'), (adult4, 0, 'a5', 'b5'), (unknown, 4, 'a1', 'b1'), (unknown, 4, 'ab', 'bb'), (adult5, 0, 'ac', 'bc'), (adult6, 0, 'ae', 'be'), (adult8, 0, 'af', 'bf'))),
    f'M {held:016x} 0 a2 f6a70676 1 b2 .', f'M {adult7:016x} 0 ad f6a70676 1 .', 'L a1 1 .', 'L a9 1 nobody .', 'B a3 a child uses it .', 'B ac another kind of body .', 'B a4 somebody held back uses it .', 'B ab nothing is known .', 'Z .']) + '\n')
W('pieces.txt').write_text('\n'.join([P('f0000001', 0xf0000002), P('f0000002', shape='77'), P('f0000003'), P('f0000004', types='df3d37b1'), P('f0000005'), P('f0000006'), P('f0000007', 0xf0000004), P('f0000009'), raw(orphan), P('4c919e47'), P(kid),
    P('f0000008', cat=1), P('1b4b890a', cat=1), 'K f0000033 .', 'K 10db4714 .', 'N f0000002 .', P('f000000a', 0xf00000fe, types=''), P('f000000b', 0xf00000fe), P('f000000c', int(grown, 16), types=''), P('f000000d', int(sorted(MO.CHILD_ITEMS)[1], 16)), P('f0000013', int(kid, 16), types=''),
    P('f000000e'), P('f0000010'), P('f0000011'), P('f0000012'), P('f0000014'), 'P 0 f00000aa 0 11 cut o']) + '\n')
W('wardrobes.txt').write_text('\n'.join(['W a1 l f0000001 f0000002 f0000003 .', 'X a1 f00000bb not in the list .', 'E a1 .', f'W a1 l f0000001 f0000002 {orphan} 4c919e47 f000000a f000000b f000000c 5043d2d9 10db4714 .', 'X a1 5043d2d9 not in the list of loaded pieces .', f'O a1 c1 f0000001 {orphan}/5 .', 'E a1 .', 'W a2 l f0000003 .', 'E a2 .', 'W a3 l f0000005 .', 'E a3 .', 'C a4 f0000009 b6fd1d3c .', 'W a9 r f0000010 .', 'E a9 .', 'W ab r f0000011 .', 'E ab .', 'W ae l f000000d f0000012 .', 'E ae .', 'W af l f0000013 f0000014 .', 'E af .', f'W a5 l f0000004 f0000001 .', 'E a5 .', 'W a6 l f0000006 .']) + '\n')
W('progress.txt').write_text(f'begin x .\nask a1 {adult:x} b1 .\ndone a1 4 .\nask a7 1 b1 .\nfail a7 the game refused it .\nquick good .\ncomplete .\n')
r = subprocess.run([sys.executable, '-I', '-B', str(HERE.parent / 'read_index.py'), str(root / 'ace-index'), str(root / 'out')], capture_output=True, text=True, encoding='utf-8')
print(r.stderr[-1500:]); expect(r.returncode == 0, 'runs')
report = (root / 'out/report.txt').read_text(encoding='utf-8')
table = lambda n: {l.split('\t')[0]: l.split('\t') for l in (root / 'out' / n).read_text(encoding='utf-8').splitlines()[1:]}
rows, unsure = table('index-pieces.tsv'), table('index-unsure.tsv')
expect(set(rows) == {'f0000001', 'f0000002', orphan, '4c919e47', 'f000000b', 'f000000c'}, f'only what grown people wear: {sorted(rows)}')
expect('f0000003' not in rows, 'a wardrobe somebody held back uses, although the plugin did not know it: left out')
expect('f0000005' not in rows and 'f0000009' not in rows, "a child's wardrobe, shared with a grown person: left out")
expect('f0000004' not in rows and 'f0000007' not in rows and kid not in rows, "marked for a child, also through the template: left out")
expect(unsure.keys() == {'f000000a', 'f0000006', 'f000000e', 'f0000010'} and not unsure.keys() & rows.keys(), f'to be checked by a person: {sorted(unsure)}')
expect('no wardrobe' in unsure['f0000006'][-1] and 'no wardrobe' in unsure['f000000e'][-1] and 'f0000006' in report.split('New, to be checked')[1], 'in no wardrobe, or in one that was not read to the end: to be checked')
expect('template' in unsure['f000000a'][-1], 'the template was not there, and nothing says for whom the piece is: to be checked')
expect('f000000b' in rows and rows['f000000b'][7] == '0' and 'f000000c' in rows, 'the piece itself, or the template in our lists, says that it is for a grown body: in the table')
expect(not {'f000000d', 'f0000012', 'f0000013', 'f0000014'} & (rows.keys() | unsure.keys()), "the template is a child's piece in our lists, whether it was there or not: the whole wardrobe is left out")
expect('10db4714' not in rows.keys() | unsure.keys(), 'the empty placeholder tagged for a child is not listed, and its wardrobe stays')
expect('nobody in our list' in unsure['f0000010'][-1], 'a wardrobe of nobody in our list: to be checked')
expect('f0000011' not in rows.keys() | unsure.keys() and f'{unknown:016x}' not in rows['f0000001'][10], 'somebody nothing is known about: left out, and no wearer. The wardrobe shared with a grown person stays')
expect('Wardrobes read: 1 of 1 that' in report and 'Other body: 1, no listed outfit: 1.' in report, 'counts only wardrobes that can be read')
expect(rows['f0000001'][1] == '1' and f'{adult:016x}:{M[adult][0]}:000000b1' in rows['f0000001'][10] and rows[orphan][1] == '0', 'wearer with the outfit Ace asked for, not with the number the wardrobe has for its own')
expect('the game showed 1, and 1 have a wearer now' in report and 'IN NONE OF OUR LISTS BEFORE: 4' in report and 'Cut-off lines: 1' in report, 'the numbers')
expect('4c919e47 racer jacket: FOUND, worn by' in report and 'cross pants: in the game, but only in a wardrobe that is left out: somebody held back uses it' in report and '5043d2d9 red cross pants: in the game: wardrobe 000000a1 names it, but the game did not give it' in report and
       '1b4b890a vein, left arm: in the game, but only for other bodies' in report and 'fae2aa5f cross pants: not seen, and in none of our lists. ' in report and ' people were left out, and 1 wardrobe could not be read, so it can still be in the game. Or somebody made it with an editor' in report, 'the named pieces, and where they were seen')
expect('named by a wardrobe, but the game did not give them: 1' in report and 'f00000bb' not in report, 'read a second time: what was missing the first time does not count')
expect('0000%s the game refused' % '' not in report and '000000a7' in report, 'what could not be read')
drawn = {l.split(' ')[1]: l.split(' ', 2)[2] for l in (root / 'out/index-drawings.txt').read_text().splitlines()}
p = RI.read_drawing(drawn['f0000001'])
expect(set(drawn) == {'f0000001', 'f0000002'} and p['states'][0]['files'][0] == 0xaa and p['link'] == 0, 'full definitions of the new ones, as VANTA writes them')
d = RI.differences(RI.flatten([RI.parse_piece(raw(orphan)[2:-2].split(' '))]), RI.read_drawing(MO.DRAW[orphan]))
expect(d == [], f'a real piece compares as equal {d}')
expect('1 pieces are the same' in report, 'and the report says so')
# the values of a template: the nearest that has one, the colour from the farthest
a, b, c = (RI.parse_piece(P(x, l, states=1)[2:-2].split(' ')) for x, l in (('1', 2), ('2', 3), ('3', 0)))
a['category'] = 0; a['states'][0]['files'] = [0, 1, 0, 0]; b['states'][0]['files'] = [2, 2, 0, 0]; c['states'][0]['files'] = [3, 3, 3, 0]; b['states'][0]['color'] = 5; c['states'][0]['color'] = 6; a['palette'] = 0; b['palette'] = 9; b['colours'] = [1, 2, 3]
f = RI.flatten([a, b, c])
expect(f['states'][0]['files'] == [2, 1, 3, 0] and f['states'][0]['color'] == 6 and f['colours'] == [1, 2, 3] and f['category'] == 0x11, 'what comes from templates')
# who is asked for: something has to say that it is a grown person
free = [m for m in M if M[m][1] == MO.LOAD and M[m][2] != 'a person has looked']
listed = lambda m: m in MO.ADULT_MODELS or m in MO.PEOPLE
nothing = [m for m in free if M[m][0] and not listed(m) and not M[m][0].startswith('s_') and not MO.evidence(m)[0]]
hats = [m for m in free if (not M[m][0] or M[m][0].split('_')[0] in ('cs', 'css', 'csc', 'ig', 'con') and not listed(m)) and MO.evidence(m)[0] < 3]
expect(len(free) > 1500 and not nothing and not hats, f'{len(free)} people are asked for. Without any sign that they are grown: {len(nothing)}, only for hats and the like: {len(hats)}')
expect(not [m for m in free if m in MO.WHY_CHILD or MO.evidence(m)[3] or MO.word_in(M[m][0])], 'no child, nobody with a known piece of a child, no name in doubt')
expect(M[0xb690372a3e5ef3db][1] == MO.LOAD and MO.evidence(0xb690372a3e5ef3db)[0] >= 10, 'the only known wearer of the racer jacket: many clothes for a grown body')
before = MO.LOOKED_AT; MO.LOOKED_AT = set(M); now = MO.all_models(); MO.LOOKED_AT = before
expect(now[unknown][1] == MO.LOAD and all(now[m][1] != MO.LOAD for m in M if M[m][1] in (MO.KIDS, MO.NOT_PEOPLE) or MO.evidence(m)[3]), 'looked-at.txt lets nobody through who is a child or wears a known piece of a child')
# the list of people was cut off: nothing may be written
t = W('models.txt').read_text(); W('models.txt').write_text(t.replace('Z .\n', '')); shutil.rmtree(root / 'out')
r = subprocess.run([sys.executable, '-I', '-B', str(HERE.parent / 'read_index.py'), str(root / 'ace-index'), str(root / 'out')], capture_output=True, text=True, encoding='utf-8')
expect(r.returncode != 0 and 'is not complete' in r.stderr and not (root / 'out').exists(), 'a cut-off list of people: refused')
print(fails, 'failures'); sys.exit(bool(fails))
