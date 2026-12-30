"""Writes src/scan_numbers.inc: the numbers of pieces that the scan of the running game has and the item list does not. A new piece never gets one of them.

    python -I -B make_numbers.py [LIBS] [SCAN]      LIBS: where catalog/ is, default beside this folder. SCAN: default ../scan/ace-index

Run it again after a new item list or a new scan. session_test rules fails when a number of the scan is missing. The scan has what was loaded that day:
the game can have more numbers than this."""
import pathlib, sys
HERE = pathlib.Path(__file__).resolve().parent


def scan(folder):
    """(numbers of pieces, numbers a piece or a wardrobe only names)"""
    pieces, named = set(), set()
    def lines(name):
        for l in (folder / name).read_text(encoding='ascii').split('\n'):
            if l.endswith(' .'): yield l[:-2].split(' ')
    for w in lines('pieces.txt'):
        if w[0] in 'KN': pieces.add(int(w[1], 16))
        elif w[0] == 'P': pieces.add(int(w[2], 16)); named.add(int(w[3], 16))       # and its template
    for w in lines('wardrobes.txt'):
        if w[0] == 'W': named.update(int(x, 16) for x in w[3:])
        elif w[0] == 'O': named.update(int(x.partition('/')[0], 16) for x in w[3:])
        elif w[0] == 'C': named.update(int(x, 16) for x in w[2:])       # a wardrobe the scan left out
        elif w[0] == 'X': named.add(int(w[2], 16))
    return pieces - {0}, named - pieces - {0}


if __name__ == '__main__':
    libs = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else HERE.parent
    pieces, named = scan(pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else HERE.parent / 'scan/ace-index')
    with open(libs / 'catalog/generated/ace-items.tsv', encoding='utf-8') as f:
        next(f); items = {int(l.split('\t', 1)[0], 16) for l in f}
    out = sorted((pieces | named) - items)
    text = '// %d numbers, made by make_numbers.py. Do not edit\n' % len(out)
    for i in range(0, len(out), 12): text += ' '.join('0x%08x,' % x for x in out[i:i + 12]) + '\n'
    (HERE / 'src/scan_numbers.inc').write_text(text, encoding='ascii', newline='\n')
    print('%d pieces in the scan, %d numbers they or a wardrobe name on top. %d of all these are not in the item list' % (len(pieces), len(named), len(out)))
