"""Makes indexer/generated/index_data.inc, what the plugin has to know: models, known pieces, pieces of children, the quick test.

    python -I -B indexer/make_data.py"""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from models import ACE, BLANK, CHILD_ITEMS, DRAW, HELD, HERE, ITEMS, KID_PIECES, KIDS, LOAD, NOT_PEOPLE, TYPES, UNKNOWN, WEAR, all_models, key64
import re, struct

# pieces the report looks for by name. The last twelve are cross pants
NAMED = [('4c919e47', 'racer jacket'), ('ed014ea6', 'spider hoodie'), ('b6fd1d3c', 'pink blue teal cross pants'), ('5043d2d9', 'red cross pants'), ('1b4b890a', 'vein, left arm'), ('f66a1dc0', 'stomach spider'),
         ('984bb406', 'right arm tattoo'), ('50b569b4', 'hanging spider'), ('cb2d9dcc', 'left leg flower tiger'), ('ec17d8c8', 'right leg flower'), ('d70d5a5d', 'bow, face'), ('e267b179', 'crazy, face')]
MORE = 'f743d19b fae2aa5f 9c5063c6 740029ec b2a65b15 5bf28838 50b1d86e fe20e2cc a487714e 75a233d1 0c6475c4 4c9d5577'.split()
# known contents, small and large, both bodies; the first three hold pieces named above
QUICK = ['0xb690372a3e5ef3db', 'g_m_m_koltandassoc_00', 'cs_pricilla_pace', 'cs_dj_tipdollaz', 'cs_marv_carpenter', 's_f_y_aa_dancernine1nine_00']

def known_ids():
    """Every id any local list has: Ace's list, the drawing data, the children's pieces and the scan of the running game."""
    b = (ACE / 'hash/generated/ace-hash.bin').read_bytes()
    at, n = struct.unpack_from('<II', b, 24)
    size = struct.calcsize('<IIHHHHBBBBBBH')
    return set(ITEMS) | set(DRAW) | CHILD_ITEMS | {'%08x' % struct.unpack_from('<I', b, at + i * size)[0] for i in range(n)}

if __name__ == '__main__':
    M = all_models()
    known = sorted(known_ids())
    state = {LOAD: 0, HELD: 1, KIDS: 2, NOT_PEOPLE: 3, UNKNOWN: 4}
    quick = [int(m, 16) if m.startswith('0x') else key64(m) for m in QUICK]
    for k in quick: assert M[k][1] == LOAD and len(WEAR[k]) > 3, (hex(k), M[k], len(WEAR[k]))
    row = lambda xs, n=12: '\n'.join(','.join(xs[i:i + n]) + ',' for i in range(0, len(xs), n))
    L = ['// Made by indexer/make_data.py. Do not edit.',
         '// Based on data of Save Garage by NotHGM and VANTA 11.20 (both GPL-3.0) and vicehook\'s list of the game\'s models.',
         f'constexpr ModelRow kModels[] = {{ // {len(M)}: 0 asked for, 1 held back, 2 child, 3 not people, 4 nothing known',
         row(['{0x%xull,%d,"%s"}' % (k, state[M[k][1]], M[k][0]) for k in sorted(M)], 3), '};',
         f'constexpr uint32_t kKnown[] = {{ // {len(known)} ids in our lists', row(['0x' + k for k in known]), '};',
         f'constexpr uint32_t kKidPieces[] = {{ // {len(KID_PIECES)}', row(['0x' + k for k in sorted(KID_PIECES)]), '};',
         'constexpr uint32_t kBlank[] = {', row(['0x' + k for k in sorted(BLANK)]), '};',
         'constexpr NamedRow kNamed[] = {', *('{0x%s,"%s"},' % n for n in NAMED), *('{0x%s,""},' % n for n in MORE), '};']
    for i, k in enumerate(quick): L += [f'constexpr uint32_t kQuick{i}[] = {{', row(['0x' + p for p in sorted(WEAR[k]) if p not in KID_PIECES]), '};']
    L += ['const QuickRow kQuickRows[] = {', *('{0x%xull,kQuick%d},' % (k, i) for i, k in enumerate(quick)), '};', '']
    (HERE / 'generated').mkdir(exist_ok=True)
    (HERE / 'generated/index_data.inc').write_text('\n'.join(L), encoding='ascii', newline='\n')
    print(len(M), 'models,', len(known), 'known ids,', len(KID_PIECES), 'pieces of children, quick:', [(M[k][0] or hex(k), len(WEAR[k])) for k in quick])
