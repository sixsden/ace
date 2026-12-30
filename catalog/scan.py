"""Where the in-game scan plugs in. Reads the two files indexer/read_index.py writes; with neither there, the list is built without a scan.

    python -I -B indexer/read_index.py <folder ace-index> catalog/evidence/scan
    python -I -B catalog/build_items.py

index-pieces.tsv     one row per piece the game showed and that may be worn. Columns (the header names them, their order does not matter):
    id new category palette colours pedtype link complete states wardrobes wearers outfits_with_it      wearers: model:name:outfit,...
                     outfit: Ace asked the game for this model with it, and the piece came. 00000000: not known, ask the game for the model's list
index-drawings.txt   'n id definition' per line: the full definitions our drawing data lacks, templates resolved

What build_items.py does with it: new versions and wearers are added to pieces it knows; a definition gives the group, the character, the name, the colour and
the model of a piece without one; a piece in no list before is added when children.refuse_new() has nothing against it, else it stays in waiting-for-scan.tsv.
The scan never makes a child's piece or a child's model available: both are checked again there."""
import collections
import drawings

NEEDED = {'id', 'complete', 'states', 'wearers'}
Piece = collections.namedtuple('Piece', 'id complete states wearers wardrobes')      # wearers: [(model key, model name, outfit)]


def read(folder):
    """({id: Piece}, {id: definition}) from the folder, empty when there is no scan yet."""
    table, texts = folder / 'index-pieces.tsv', folder / 'index-drawings.txt'
    if not table.is_file():
        assert not texts.is_file(), 'index-drawings.txt without index-pieces.tsv'
        return {}, {}
    lines = table.read_text(encoding='utf-8').splitlines()
    head = lines[0].split('\t')
    assert NEEDED <= set(head), 'index-pieces.tsv lacks %s' % sorted(NEEDED - set(head))
    pieces = {}
    for n, line in enumerate(lines[1:], 2):
        cells = line.split('\t')
        assert len(cells) == len(head), 'index-pieces.tsv line %d has %d cells, not %d' % (n, len(cells), len(head))
        r = dict(zip(head, cells))
        assert len(r['id']) == 8 and int(r['id'], 16) and r['id'] == r['id'].lower() and r['id'] not in pieces, 'index-pieces.tsv line %d: id %s' % (n, r['id'])
        wearers = []
        for w in filter(None, r['wearers'].split(',')):
            model, name, outfit = w.split(':')
            wearers.append((int(model, 16), '' if name == model else name, outfit if int(outfit or '0', 16) else ''))
        pieces[r['id']] = Piece(r['id'], r['complete'] == '1', [s for s in r['states'].split(',') if s], wearers, [w for w in r.get('wardrobes', '').split(',') if w])
    found = {k: drawings.parse(text) | {'src': 'game scan'} for k, text in definition_texts(folder).items()}
    assert set(found) <= set(pieces), 'index-drawings.txt has %s, index-pieces.tsv does not' % sorted(set(found) - set(pieces))[:3]
    return pieces, found


def definition_texts(folder):
    """{piece: its definition as text}, also for hash/tools/make_hash_tables.py."""
    texts = folder / 'index-drawings.txt'
    return {k: text for _, k, text in (line.split(' ', 2) for line in texts.read_text(encoding='ascii').splitlines() if line)} if texts.is_file() else {}
