"""Writes src/sunburn_data.inc: every piece whose definition says pedappearance (002f77d9) = sunburn (aa369e03), the game's own words (catalog/evidence/words/tags.txt).
    python -I -B swap/tools/make_sunburn.py
Run it again when the definitions are new. It stops when one of them is anything but a flat layer: only a layer can be left out."""
import json, pathlib, sys
sys.dont_write_bytecode = True
SWAP = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(SWAP.parent / 'catalog'))
from root import ACE  # noqa: E402
sys.path.insert(0, str(ACE / 'ref/save-garage/engine'))
import charlooks, drawings  # noqa: E402
LOOKS, SUNBURN = 0x002f77d9, 0xaa369e03
words = {a: b for a, b in (l.split()[:2] for l in (SWAP.parent / 'catalog/evidence/words/tags.txt').read_text(encoding='utf-8').splitlines() if len(l.split()) > 1)}
assert (words['%08x' % LOOKS], words['%08x' % SUNBURN]) == ('pedappearance', 'sunburn')
saves = json.loads((SWAP.parent / 'catalog/evidence/save-definitions.json').read_text(encoding='utf-8'))
P = drawings.load(charlooks, saves.get('pieces', saves) if 'pieces' in saves else saves)
ids = sorted(i for i, p in P.items() if SUNBURN in p['tags'].get(LOOKS, []))
assert ids and all(P[i]['tags'][LOOKS] == [SUNBURN] and not any(s['shape'] for s in P[i]['st']) for i in ids)
rows = [','.join('0x' + i for i in ids[n:n + 12]) + ',' for n in range(0, len(ids), 12)]
(SWAP / 'src/sunburn_data.inc').write_text('// Made by swap/tools/make_sunburn.py. Do not edit. Sorted.\n// Definitions: Save Garage by NotHGM (https://github.com/NotHGM/save-garage), GPL-3.0 with the terms in swap/NOTICE.\nconstexpr uint32_t kSunburn[] = {\n' + '\n'.join(rows) + '\n};\n', encoding='utf-8', newline='\n')
print(len(ids), 'pieces')
