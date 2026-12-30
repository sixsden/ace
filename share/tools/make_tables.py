# Builds share/generated/garments.inc: what SaveGarage knows about a garment in an outfit, for the outfit codes.
# Based on Save Garage by NotHGM (https://github.com/NotHGM/save-garage), GPL-3.0.
# Reads ref/ only and asks SaveGarage's own tables, so no list is typed in by hand.
#   python -I -B share/tools/make_tables.py
import os, sys
sys.dont_write_bytecode = True
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace('\\', '/') + '/'
sys.path[:0] = [ROOT + 'ref/save-garage/engine']
import charlooks as L, equip, fursuit, garmentdrops, items, npcdress as N, outfitdata as D, outfiteditor as O, tryonpieces as T, wearstates

WHO = ('lucia', 'jason')
# one bit a line; L and J are the two characters. The same names are in src/garments.hpp
BITS = ('ClothesL ClothesJ LookL LookJ HidesL HidesJ OtherL OtherJ NewL NewJ Dropped HidesAny NotShown Tights Undies ItemL ItemJ KeptL KeptJ').split()
hx = lambda v: '%08x' % v


def static_evidence(who):
    """The part of outfiteditor._Evidence that does not come from a save: garment -> states, bundled and story apart."""
    seen, story = {}, {}
    for o in O.BUNDLED[who]:
        for g, s in o['kits']: seen.setdefault(int(g, 16), set()).add(int(s, 16))
    for o in O.STORY[who]:
        for g, s in o['kits']: story.setdefault(int(g, 16), set()).add(int(s, 16))
    return seen, story


def main():
    ev = {w: static_evidence(w) for w in WHO}
    ids = {int(k, 16) for k in N.LOOK_CLOTHES | N.LOOK_PIECES | N.BUNDLED | N.VESTS} | set(items.ITEMS) | set(O.HIDES_ANY) | set(garmentdrops.DROPPED) \
        | set(O.TIGHTS) | set(O.UNDIES) | set(O.ONE_BODY) | {int(k, 16) for k in items.TRY_ON} | {int(k, 16) for k in T.BY_ID} | set(T.NO_SHOW_INT) | set(T.NO_SHOW_PS5_INT)
    slots, rows = [0], []
    kept = {w: {} for w in WHO}                          # npcdress.kept_pieces: piece -> the catalogue slots that take it off
    for (w, _), d in L.LOOK_PIECES.items():
        for k, _ in d['kits']: kept[w].setdefault(int(k, 16), set()).update(d['slots'])
    for (w, _), d in L.RECIPE_PIECES.items():
        for k, _ in d['kits']: kept[w].setdefault(int(k, 16), set()).update([d['slots'][k]] if d['slots'].get(k) else [])
    kept_slots = {s for d in kept.values() for v in d.values() for s in v}
    for g in sorted(ids):
        k, f = hx(g), set()
        def put(n, on):
            if on: f.add(n)
        e = items.ITEMS.get(g)
        for w, x in zip(WHO, 'LJ'):
            seen, story = ev[w]
            shown = g in seen or g in story
            cat = None if not e or e['l'] != 4 else 'mine' if items.WHO_CODE[w] in e['c'] else 'other'
            tw = items.TRY_ON.get(k, {}).get('who') or (T.BY_ID.get(k) or {}).get('who')
            put('Clothes' + x, N.is_clothes(w, k)); put('Look' + x, N.is_piece(w, k))
            put('Hides' + x, g in equip.HIDES[w])
            put('Other' + x, not shown and (cat == 'other' or tw not in (None, w) or (cat is None and O._body(g) not in (None, w) and g not in O.HIDES_ANY)))
            put('New' + x, cat is None and not shown)    # the game never gave it to this character: the stricter lists count
            put('Item' + x, bool(e and items.WHO_CODE[w] in e.get('c', '')))
            put('Kept' + x, g in kept[w])
        put('Dropped', g in garmentdrops.DROPPED and g not in T.DROPPED_OK)
        put('HidesAny', g in O.HIDES_ANY)
        # not an Xbox, "allow" on: what outfiteditor.garment() still refuses then
        put('NotShown', g in T.NO_SHOW_PS5_INT or (g in T.NO_SHOW_INT and g not in T.NO_SHOW_XBOX_INT))
        put('Tights', g in O.TIGHTS); put('Undies', g in O.UNDIES)
        s = equip._slot_of_kit(g) or 0
        item_slot = int(e['s'], 16) if e and e.get('s') else 0   # npcdress.kept_pieces looks at this one
        if hx(item_slot) not in kept_slots: item_slot = 0
        for v in (s, item_slot):
            if v not in slots: slots.append(v)
        if f or s:
            rows.append((g, sum(1 << BITS.index(n) for n in f), slots.index(s), slots.index(item_slot)))
    assert len(slots) < 256 and len(BITS) <= 32
    pairs = [(w, g, int(s, 16)) for w in WHO for g, ss in sorted(kept[w].items()) for s in sorted(ss)]
    out = ['// Made by share/tools/make_tables.py from ref/save-garage. Do not edit.',
           '// Based on Save Garage by NotHGM (https://github.com/NotHGM/save-garage), GPL-3.0.',
           '// Bits: ' + ' '.join(BITS),
           'constexpr std::uint32_t kSlots[] = {' + ', '.join('0x%08x' % s for s in slots) + '};',
           'constexpr Garment kGarments[] = {   // id, bits, wardrobe slot, slot in the item list']
    line = ''
    for g, f, a, b in rows:
        x = '{0x%08x,%#x,%d,%d},' % (g, f, a, b)
        if len(line) + len(x) > 150: out.append(line); line = ''
        line += x
    out += [line, '};', 'constexpr KeptPiece kKept[] = {   // stays on under new clothes, unless one of them is an item of this slot']
    out += ['{%d, 0x%08x, 0x%08x},' % (WHO.index(w), g, s) for w, g, s in pairs] + ['};']
    for w, x in zip(WHO, 'LJ'):                          # outfiteditor._Evidence.known_states without the save's own
        seen, story = ev[w]
        st = set(equip.STATES) | {s for d in (seen, story) for v in d.values() for s in v} | {s for _, s in O.PS5_SEEN[w]} \
            | {s for _, v in wearstates.GAME[w].values() for s in v} | ({int(s, 16) for s in fursuit.HEAD_STATES} if w == 'jason' else set())
        out.append('constexpr std::uint32_t kStates%s[] = {%s};' % (x, ','.join('0x%08x' % s for s in sorted(st))))
    ps5 = sorted((WHO.index(w), g, s) for w in WHO for g, s in O.PS5_SEEN[w])
    out.append('constexpr KeptPiece kSeenWorn[] = {%s};   // garment and state: a console kept it' % ', '.join('{%d, 0x%08x, 0x%08x}' % x for x in ps5))
    with open(ROOT + 'share/generated/garments.inc', 'w', encoding='utf-8', newline='\n') as f: f.write('\n'.join(out) + '\n')
    import collections
    print(len(rows), 'garments,', len(slots) - 1, 'slots;', dict(collections.Counter(n for r in rows for i, n in enumerate(BITS) if r[1] >> i & 1)))


if __name__ == '__main__': main()
