"""For a piece that Ace knows no way to load: another one with the very same drawing on the same part of the body, which it can load.
  python -I -B catalog/lookalikes.py     writes generated/lookalikes.inc (build_items.py does it too)

Only named on the card. Ace never puts it on by itself. Two rules:
1. Flat pieces (a tattoo, make-up or a skin detail, no model of their own): their definitions are the same in everything: part of the body, texture, colours, layers and
   tags. Two things may differ, and do: the number STRENGTH, so one of them can look a bit stronger, and the tag that goes with it.
2. Everything else, clothes and hats above all: the two definitions are the same to the last value and tag, only the piece's own number differs. The game has such doubles.
Nothing here was looked at in the game."""
import csv, json, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import drawings, scan
from root import ACE
HERE = pathlib.Path(__file__).resolve().parent
STRENGTH_TAG, PRINT, STRENGTH = 0x97fb5ee9, 0xd9f1087b, 0x0a3d7e4e
OWN_ID, TAGS, NUMBERS = '$0x65121749', '$0x12f85293', '$0x9a289423'


def texts():
    sys.path.append(str(ACE / 'ref/save-garage/engine'))
    import charlooks
    out = {k: v.decode() if isinstance(v, (bytes, bytearray)) else v for k, v in charlooks.CUSTOM_CACHE.items()}
    for k, (text, _) in drawings.more_texts(charlooks, json.loads((HERE / 'evidence/save-definitions.json').read_text(encoding='utf-8'))).items():
        out.setdefault(k, text)
    for k, text in scan.definition_texts(HERE / 'evidence/scan').items():
        out.setdefault(k, text)
    return out


def drawing(text):
    """What two pieces have to share, or None: not flat, or the definition doesn't say which part of the body it is for (made from a template)."""
    p, d = drawings.parse(text), dict(json.loads(text, object_pairs_hook=list))
    if p['tmpl'] or not p['cat'] or any(s['shape'] for s in p['st']) or not p['tags'].get(PRINT):
        return None
    rest = {k: v for k, v in d.items() if k not in (OWN_ID, TAGS, NUMBERS)}
    return json.dumps([rest, sorted((k, v) for k, v in p['tags'].items() if k != STRENGTH_TAG), sorted((k, v) for k, v in p['ints'].items() if k != STRENGTH)], sort_keys=True)


def whole(text):
    """For a piece with a model of its own, or one made from a template: all of its definition but its own number. None: a flat piece (see drawing()), or it names nothing to draw."""
    p, d = drawings.parse(text), dict(json.loads(text, object_pairs_hook=list))
    if not p['cat'] and not p['tmpl'] or not p['st'] and not p['tmpl'] or not p['tmpl'] and not any(s['shape'] for s in p['st']):
        return None
    return json.dumps(['whole', sorted((k, json.dumps(v)) for k, v in d.items() if k != OWN_ID)])


def find(items, definitions, only_running=()):
    """only_running: pieces whose definition comes from the running game alone. It lacks one list the files have, so rule 2 can't be asked of them."""
    return sorted(set(_find(items, definitions, drawing)) | set(_find(items, {k: t for k, t in definitions.items() if k not in only_running}, whole)))


def _find(items, definitions, drawing):
    """[(piece, look-alike, does its strength differ)], sorted. For Jason and for Lucia the one that is closest in strength; mostly it is the same one for both."""
    can = lambda r: r['access'] in ('loaded', 'can ask')
    of, seen = {}, {}
    for k, text in definitions.items():
        r = items.get(k)
        if r and not r['animal'] and (x := drawing(text)):
            x = (r['kind'], x)
            ints = drawings.parse(text)['ints'].get(STRENGTH) or (None,)
            seen[k] = x, ints[0]
            if can(r):
                of.setdefault(x, []).append((k, ints[0]))
    out = set()
    for k, (x, strength) in seen.items():
        if can(items[k]):
            continue
        for who in ('jason', 'lucia'):
            if items[k]['who'] not in ('both', 'unknown', who):
                continue
            fit = [(n != strength, abs((255 if n is None else n) - (255 if strength is None else strength)), o) for o, n in of.get(x, ()) if items[o]['who'] in ('both', 'unknown', who)]
            if fit:
                out.add((k, min(fit)[2], min(fit)[0]))
    return sorted(out)


def write():
    csv.field_size_limit(1 << 30)
    with open(HERE / 'generated/ace-items.tsv', encoding='utf-8', newline='') as f:
        items = {r['id']: r for r in csv.DictReader(f, delimiter='\t')}
    pairs = find(items, texts(), scan.definition_texts(HERE / 'evidence/scan'))
    (HERE / 'generated/lookalikes.inc').write_text('// made by catalog/lookalikes.py: a piece, its look-alike, 1: weaker or stronger\n' + ''.join('{0x%s, 0x%s, %d},\n' % p for p in pairs), encoding='utf-8', newline='\n')
    print('look-alikes: %d pieces, %d pairs' % (len({p[0] for p in pairs}), len(pairs)))


if __name__ == '__main__':
    write()
