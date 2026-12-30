"""Which part of a look a tattoo or make-up belongs to: by the spot it is on, from the game's own word for its category (gamewords.py).

Save Garage files the tattoos that people bring under the face, wherever they are, and their make-up under the body. So with "Face and
make-up" alone a tattoo on the leg went, and the lipstick stayed. In Ace a spot on the body goes with the body, one on the head with the
face. Both table makers and both comparisons with Save Garage ask here (swap/tools, hash/tools, swap/test, hash/test)."""
import pathlib
from gamewords import CAT, tattoo_place

FACE_WORDS = ('face', 'cheekbone', 'forehead', 'head')      # after "tattoo"; also beside the ear and the back of the head
OTHER_MAKE_UP = 0x83973cba      # nobody knows its word, and there is nothing but make-up in it


def spot(category):
    """'face', 'body', or None: no tattoo and no make-up, or nobody knows where it is."""
    word = CAT.get(category, '')
    if word.startswith('tattoo'):
        return 'face' if word[6:].startswith(FACE_WORDS) else 'body' if tattoo_place(word) else None
    if word == 'makeupbodyglitter':
        return 'body'
    return 'face' if word.startswith('makeup') or category == OTHER_MAKE_UP else None


def refile(L, place=None):
    """Files the tattoos and the make-up of Save Garage's people by their spot: its lists of every look, its table of kits and group_of.
    Returns {kit: 'face' or 'body'} for every piece with a known spot. The characters' own pieces stay where Save Garage has them.
    place: {kit: category}, from someone who knows more pieces than the definitions do (the shop's make-up: hash/tools)."""
    import charlooksdata as C
    if place is None:
        import json, drawings, sorting
        saves = json.loads((pathlib.Path(__file__).resolve().parent / 'evidence/save-definitions.json').read_text(encoding='utf-8'))
        place = sorting.Definitions(drawings.load(L, saves), lambda k: '-').place
    spots = {k: s for k, c in place.items() if (s := spot(c))}
    for (who, name), p in {**L.PRESETS, **L.library()}.items():
        if name == 'own':
            continue
        for a, b in (('face', 'body'), ('body', 'face')):
            moved = [x for x in p.get(a) or [] if spots.get(x[0]) == b and x[0] not in C.OWN[who]]
            if moved:
                p[a] = [x for x in p[a] if x not in moved]
                p[b] = [*(p.get(b) or []), *moved]
    for k, g in L._PRESET_KITS.items():
        if g in ('face', 'body') and k in spots:
            L._PRESET_KITS[k] = spots[k]
    plain = L.group_of

    def group_of(who, k):
        g = plain(who, k)
        return spots[k] if g in ('face', 'body') and k in spots and k not in C.OWN[who] else g
    L.group_of = group_of
    return spots
