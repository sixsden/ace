"""python -I -B make_real_eyes.py <pieces.txt of the scan>   writes real_eyes.inc beside this file: eyes of the real game with their templates, for the tests.
For both characters the own eyes, and for each iris the first person of swap/ who has it: one pair that says so itself, and one that leaves it to a template.
Also everybody the tests name. The lines of pieces.txt: indexer/README.md"""
import pathlib, re, sys
HERE = pathlib.Path(__file__).resolve().parent
EYES, BASE = 'ea24b45e', '44e21c90'
ALSO = ('Mandy', 'Jaylah', 'Andr\u00e9s', 'Bush', 'Dancer Nine1Nine (F)')
pieces = {}
for line in open(sys.argv[1], encoding='utf-8'):
    w = line.split()
    if w[:2] == ['P', '0'] and w[-1] == '.':
        states = [w[14 + 13 * i:27 + 13 * i] for i in range(int(w[13], 16))]
        assert len(w) == 15 + 13 * len(states), line
        pieces[int(w[2], 16)] = dict(link=int(w[3], 16), category=w[4], palette=w[5], tints=w[6:10], pattern=w[10], tags=w[11], tags2=w[12], states=states)
text = (HERE.parents[1] / 'swap/src/people_data.inc').read_text(encoding='utf-8')
def block(name): at = text.index('{', text.index(name)); return text[at + 1:text.index('\n};', at)]
kits = [int(x, 16) for x in re.findall(r'\{(0x[0-9a-f]+),', block('kKits[]'))]
pool = [int(x, 0) for x in re.findall(r'0x[0-9a-f]+|\d+', block('kPool[]'))]
def chain(k): return [k] + (chain(pieces[k]['link']) if pieces[k]['link'] else [])
def iris(k): return next(s[3] for x in chain(k) for s in pieces[x]['states'] if s[0] == BASE and s[3] != '0')
want, seen = [], set()
for m in re.finditer(r'^\{"[^"]*","([^"]*)",.*?Who::(\w+),PersonKind::(\w+),.*?\{(\d+),(\d+)\}', block('kPeople[]'), re.M):
    name, who, kind, first, count = m[1], m[2], m[3], int(m[4]), int(m[5])
    for k in (kits[p >> 8] for p in pool[first:first + count]):
        if k not in pieces or pieces[k]['category'] != EYES: continue
        key = who, iris(k), any(s[0] == BASE and s[3] != '0' for s in pieces[k]['states'])
        if kind == 'Own' or name in ALSO or key not in seen: want.append((k, f'{who}, {name}'))
        seen.add(key)
def lists(t): return [] if t == '-' else [x.split(':') for x in t.split(';')]
def numbers(t): return '{' + ','.join('0x' + x for x in t.split(',')) + '}'
def tags(t): return '{' + ','.join('{0x%s,%s}' % (k, numbers(v)) for k, v in lists(t)) + '}'
def is_sorted(t): k = [int(x[0], 16) for x in lists(t)]; return bool(k) and k == sorted(k)
def version(s):
    assert s[7] == s[8] == s[10] == s[11] == '-', s # no extra files, links or data of the running game: no eyes have those
    marks = (2 if is_sorted(s[9]) else 0) + (4 if is_sorted(s[12]) else 0)
    return '{0x%s,0x%s,0x%s,0x%s,0x%s,0x%s,0x%s,{},0,%s,{},%s,%d}' % (*s[:7], tags(s[12]), tags(s[9]), marks)
def row(k):
    p = pieces[k]
    assert p['tags2'] == '-', p
    return '{0x%08x,0x%08x,0x%s,0x%s,0x%s,%s,%s,{%s}}' % (k, p['link'], p['category'], p['palette'], p['pattern'], numbers(','.join(p['tints'])), tags(p['tags']), ','.join(map(version, p['states'])))
done, out = set(), ['// Made by make_real_eyes.py out of the scan of the running game. Do not edit.', 'const std::vector<Def> kRealEyes{']
for k, name in want:
    if k not in done: out.append(f'    {row(k)}, // {name}')
    done.add(k)
up = sorted({x for k in done for x in chain(k)[1:]})
out += ['};', 'const std::vector<Def> kRealEyesTemplates{'] + [f'    {row(k)},' for k in up] + ['};']
(HERE / 'real_eyes.inc').write_text('\n'.join(out) + '\n', encoding='utf-8', newline='\n')
print(len(done), 'pairs,', len(up), 'templates')
