"""Real drawing data -> the pretend game's memory -> the plugin's files -> drawing data again. Are they the same?

    python -I -B real_pieces.py make <file>              a selection for "scan_test data"
    python -I -B real_pieces.py check <folder ace-index>"""
import pathlib, sys
sys.path[:0] = [str(pathlib.Path(__file__).resolve().parents[1])]
from models import DRAW, KID_PIECES
from read_index import differences, drawing, flatten, parse_piece, read_drawing

def pick():
    special = [i for i, t in DRAW.items() if any(k + '":[{' in t for k in ('3b7601de', '7e43b9a9'))]
    return [i for i in sorted(set(special[::3]) | set(list(DRAW)[::12])) if i not in KID_PIECES]
def words(p):
    out = ['%x' % x for x in (p['id'], p['link'], p['category'], p['palette'], *p['colours'], p['byte'], p['number'])]
    def put(v): out.append('%x' % v)
    def tags(t):
        put(len(t))
        for k, v in t: put(k); put(len(v)); [put(x) for x in v]
    def rows(t):
        put(len(t))
        for k, v in t: put(k); [put(x) for x in v]
    tags(p['tags']); tags(p['second']); put(len(p['states']))
    for s in p['states']:
        put(s['id']); put(s['color']); [put(x) for x in s['files']]; put(s['layer']); put(len(s['links'])); [put(x) for x in s['links']]
        rows(s['masks']); rows(s['own']); rows(s['more']); tags(s['tags'])
    return ' '.join(out)
if sys.argv[1] == 'make':
    ids = pick()
    pathlib.Path(sys.argv[2]).write_text('\n'.join(words(read_drawing(DRAW[i])) for i in ids) + '\n', encoding='ascii')
    print(len(ids), 'real pieces')
else:
    got = {}
    for l in open(pathlib.Path(sys.argv[2]) / 'pieces.txt', encoding='ascii'):
        if l.startswith('P ') and l.endswith(' .\n'): p = parse_piece(l[2:-3].split(' ')); got[p['id']] = p
    text = lambda t: t.replace(' ', '').lower()
    bad, letters, special = [], 0, 0
    for i in pick():
        p = got.get(int(i, 16))
        if not p or differences(flatten([p]), read_drawing(DRAW[i])): bad.append(i); continue
        if '3b7601de":[{' in DRAW[i]: special += 1; continue  # that field is never written back, the others were compared one by one
        if text(drawing(p)) == text(DRAW[i]): letters += 1
        else: bad.append(i)
    size = (pathlib.Path(sys.argv[2]) / 'pieces.txt').stat().st_size
    print(f'{len(got)} pieces, the same letter by letter {letters}, the same field by field {special}, different {len(bad)} {bad[:5]}; {size / max(1, len(got)):.0f} bytes a piece')
    sys.exit(bool(bad) or letters < 1000)
