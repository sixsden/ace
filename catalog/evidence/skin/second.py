"""second.py: the rule against a second source it was not made from: the people of Save Garage (NotHGM, GPL-3.0), each with head, hands and feet."""
from make_skin import *
t = (ACE / 'ref/save-garage/engine/charlooksdata.py').read_text(encoding='utf-8')
ns = {}; exec('PRESETS = ' + t.split('\nPRESETS = ', 1)[1].split('\n]\n', 1)[0] + '\n]', ns)
n = C(); wrong = []
for p in ns['PRESETS']:
    ids = [int(k, 16) for part in ('face', 'hair', 'body', 'outfit') for k, _ in p.get(part, [])]
    h = [i for i in ids if cat(i) == HEAD]; u = [i for i in ids if cat(i) == UPPER]; l = [i for i in ids if cat(i) == LOWER]
    if len(h) != 1 or len(u) != 1 or len(l) != 1: n['no head or no body'] += 1; continue
    a, b = table.get(h[0], (0,))[0], {tone(u[0]), tone(l[0])}
    if not a or b == {0}: n['not known'] += 1; continue
    n['asked'] += 1; n['right'] += b == {a}
    if b != {a}: wrong.append((p['id'], a, b))
print(dict(n), wrong)
