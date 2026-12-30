"""The game's own definitions of pieces ("drawings"), read from the local copies into small dicts.

From    ref/save-garage/engine (charlooks.CUSTOM_CACHE), ref/vanta-1120/tools/vanta_jsav_engine.zip (rpf_drawings.txt),
        evidence/save-definitions.json (pieces that only a saved game defines; not in the repository) and the in-game scan (scan.py)
A piece {tmpl, cat, pal, col, layer, e13, tags {key: [values]}, ints {key: numbers}, st [versions], src}"""
import json, zipfile
from root import ACE

EMPTY_ID = 0


def number(v):
    if isinstance(v, list):                       # a list of pairs {"$data": x}
        v = dict(v).get('$data')
    if isinstance(v, int):
        return v
    return int(v, 16) if isinstance(v, str) else 0


def tags(rows):
    out = {}
    for e in rows or []:
        k, vs = None, []
        for a, b in e:
            if a == '$key':
                k = int(b, 16)
            elif a == '$0x063fa3f2':
                vs.append(number(b))
        out.setdefault(k, [])
        out[k] += [v for v in vs if v not in out[k]]
    return out


def ints(rows):
    out = {}
    for e in rows or []:
        d = dict(e)
        out[int(d['$key'], 16)] = tuple(int(x, 16) if isinstance(x, str) else x for x in d.get('$data') or [])
    return out


def parse(text):
    d = dict(json.loads(text, object_pairs_hook=list))
    versions = []
    for s in d.get('$0xebacf18c') or []:
        s = dict(s)
        g = dict(s.get('$0xe7cb9e1b') or [])
        versions.append({'id': number(s.get('$0x3eaddcd7')), 'shape': number(g.get('$0x41acf8eb')), 'masks': bool(s.get('$0x3b7601de'))})
    return {'tmpl': number(d.get('$0x080eec39')), 'cat': number(d.get('$0xb53667be')), 'pal': number(d.get('$0x5ecf9331')), 'layer': number(d.get('$0xa41d353b')),
            'e13': number(d.get('$0xe13ebaf8')), 'tags': tags(d.get('$0x12f85293')), 'ints': ints(d.get('$0x9a289423')), 'st': versions}


def more_texts(charlooks, saves):
    """{piece: (its definition as text, source)} for the pieces Save Garage has no drawing data for. An earlier source is never replaced by a later one."""
    out = {}
    z = zipfile.ZipFile(ACE / 'ref/vanta-1120/tools/vanta_jsav_engine.zip')
    name = next(x for x in z.namelist() if x.endswith('rpf_drawings.txt'))
    for line in z.open(name):
        _, k, text = line.decode().strip().split(' ', 2)
        if k not in charlooks.CUSTOM_CACHE:
            out.setdefault(k, (text, 'vanta'))
    for k, v in saves.items():
        if k not in charlooks.CUSTOM_CACHE:
            out.setdefault(k, (json.dumps(v['definition'], separators=(',', ':')), 'save'))
    return out


def load(charlooks, saves):
    """Every local definition."""
    out = {k: parse(v.decode() if isinstance(v, (bytes, bytearray)) else v) | {'src': 'save garage'} for k, v in charlooks.CUSTOM_CACHE.items()}
    return out | {k: parse(text) | {'src': src} for k, (text, src) in more_texts(charlooks, saves).items()}
