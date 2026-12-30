"""Which pieces are the bare body itself: the layers under the clothes, genitals and pubic hair. They are nothing to put on, so Ace does not list them.

One rule by the game's own definition, for the pieces the older lists named and for every new one the in-game scan brings. Older versions of the list
left out a fixed set of ids: 42 pieces were gone, and 34 more with the same category, style and 3D model were still in it.
Used by build_items.py (generated/left-out-body.tsv) and hash/tools/make_hash_tables.py. The table refuses them on every way in, except
the character's own layers."""
from gamewords import CAT, joaat
GROUP, STYLE = 0x2a8cdb1d, joaat('style')
CATEGORIES = {0xc8bc4e01: 'a bare body layer', 0x560bfb65: 'a bare body layer', joaat('bodygenitals'): 'genitals', joaat('genitalhair'): 'pubic hair'}      # the words of the first two are not known
GENITALS = joaat('genitals')
PROTECTED = {'f31883a7': 'a protected body record', '28b9713f': 'a protected body record'}      # VANTA never offers these two


def bare_layer(k, p):
    """Why this piece is the bare body, or ''. p: its definition, or None."""
    if k in PROTECTED:
        return PROTECTED[k]
    if p is None or p['cat'] == GENITALS:      # that category is an animal's
        return ''
    if p['cat'] in CATEGORIES:
        return CATEGORIES[p['cat']]
    return 'body hair with the style "genitals"' if GENITALS in (*p['tags'].get(GROUP, ()), *p['tags'].get(STYLE, ())) else ''


NOTHING = 0x1a49a1c5bb7da0a2      # the 3D model of "nothing to draw": 1,500 hairstyles have it too


def bare_layers(P):
    """{piece: why} of all definitions: the rule above, and what draws nothing but the 3D models of such a layer."""
    out = {k: why for k, p in P.items() if (why := bare_layer(k, p))}
    models = lambda k: {s['shape'] for s in P[k]['st']} - {0, NOTHING}
    layers = set().union(*(models(k) for k in out))
    return out | {k: 'it draws only the 3D models of a bare body layer' for k in P if k not in out and models(k) and models(k) <= layers}
