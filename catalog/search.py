"""How the search orders its hits. items.cpp does the same in C++; generated/queries.tsv, written with this file, checks that both agree.

A hit counts more in the piece's own name than in its group, its color or the word for its kind, less in a synonym, and least in the name of somebody who wears it.
A whole word comes before the start of one ("scar" before "scarlet"), and that before letters inside one ("ear" in "beard"). The points of all typed words are added; the
fewest come first. With the same points, what Ace can bring into the game comes before the rest, then the order of the list decides."""
import re
OWN, GROUP, ALSO, PEOPLE = range(4)      # two bits in the file
WHOLE, START, INSIDE = range(3)
POINTS = ((0, 4, 7), (1, 5, 8), (3, 6, 9), (10, 11, 12))
NONE = 255
MOST_WORDS = 16

# another way to write the same word: counts like the word itself
SPELLING = {a: b for x, y in (('gray', 'grey'), ('color', 'colour'), ('colored', 'coloured'), ('multicolored', 'multicoloured'), ('mustache', 'moustache'), ('blonde', 'blond'), ('armor', 'armour'), ('makeup', 'make-up')) for a, b in ((x, y), (y, x))}
# what a player may type -> words a piece has to have (whole words of its name or group). No brand names: nothing in the game's data names one
SAME_AS = {'teeth': 'grill grills', 'heels': 'stiletto stilettos', 'bulletproof': 'armor', 'trousers': 'pants', 'sweater': 'sweatshirt sweatshirts cardigan', 'jumper': 'sweatshirt sweatshirts', 'trainers': 'sneakers', 'runners': 'sneakers',
           'sunglasses': 'shades', 'purse': 'bag bags', 'handbag': 'bag bags', 'stockings': 'tights fishnet', 'pantyhose': 'tights', 'purple': 'violet lilac', 'violet': 'purple lilac', 'joggers': 'sweatpants', 'sweatpants': 'joggers', 'dreads': 'dreadlocks locs',
           'panties': 'underwear', 'tee': 'tshirt', 'stomach': 'belly', 'navel': 'belly', 'haircut': 'hairstyle hairstyles', 'jewelry': 'necklace ring bracelet earrings', 'jewellery': 'necklace ring bracelet earrings', 'coat': 'jacket', 'swimwear': 'swimsuit bikini',
           'earring': 'piercing', 'polish': 'nails toenails', 'face': 'cheek eyebrow forehead chin jaw temple lip', 'lashes': 'eyelashes', 'brows': 'eyebrows', 'ink': 'tattoo', 'injury': 'injuries wound', 'dirty': 'dirt', 'uniform': 'police duty guard firefighter',
           'bald': 'buzz', 'nurse': 'scrubs medical stethoscope', 'doctor': 'scrubs medical stethoscope', 'necktie': 'tie'}
# a word that says something else about most pieces: it counts like a synonym, but not in this kind. "Tie Dye Tank" is no tie, a dress shirt is no dress, and a beard's color is no beard
MEANS = {'tie': 'Accessories', 'dress': 'Dresses and jumpsuits', 'beard': 'Beards', 'chest': 'Body hair', 'mustache': 'Beards', 'moustache': 'Beards'}
MEANS_ANYWAY = {'chest': ('Body hair colors',), 'beard': ('Beard and brow colors',), 'mustache': ('Beard and brow colors',), 'moustache': ('Beard and brow colors',)}      # only there it counts less. No entry: everywhere


def words(fold, s):
    s = fold(s)
    return set(re.findall('[a-z0-9]+', s)) | {re.sub("[-']", '', x) for x in re.findall("[a-z0-9]+(?:[-'][a-z0-9]+)+", s)}


def words_of(fold, own, group, people, kind=''):
    """{word: where it is from}, the best place for each."""
    out = {}
    for field, text in ((OWN, own), (GROUP, group)):
        for w in words(fold, text):
            for x in (w, SPELLING.get(w)):
                if x and '-' not in x:
                    out.setdefault(x, field)
    for typed, has in SAME_AS.items():
        if any(w in out for w in has.split()):
            out.setdefault(typed, ALSO)
    for w, means in MEANS.items():
        if w in out and kind != means and kind in MEANS_ANYWAY.get(w, (kind,)):
            out[w] = max(out[w], ALSO)
    for w in words(fold, people):
        out.setdefault(w, PEOPLE)
    return out


def one_wrong(a, b):
    """One letter is wrong, missing, too many, or two have changed places. The first one has to be right."""
    if a[0] != b[0] or a == b or abs(len(a) - len(b)) > 1:
        return False
    n = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
    return a[n + 1:] == b[n + 1:] or a[n:] == b[n + 1:] or a[n + 1:] == b[n:] or a[n:n + 2] == b[n:n + 2][::-1] and a[n + 2:] == b[n + 2:]


class Search:
    """index: {word: [(rank, field)]}; ids and usable: by rank, the place in the order to show."""

    def __init__(self, index, ids, usable, fold):
        self.index, self.ids, self.usable, self.fold, self.seen = index, ids, usable, fold, {}

    def one(self, w, whole, wrong):
        """The points of every place for one typed word. whole: only whole words. wrong: when nothing has the word, one letter may be wrong."""
        if (w, whole, wrong) not in self.seen:
            best = [NONE] * len(self.ids)
            for typed in (w, w[:-1]) if len(w) > 3 and w.endswith('s') else (w,):      # "heels" also finds "heel", when nothing has "heels"
                hit = False
                for v, posts in self.index.items():
                    if typed in v:
                        hit, how = True, WHOLE if v in (typed, typed + 's', typed + 'es') else START if v.startswith(typed) else INSIDE
                        if whole and how != WHOLE:
                            continue
                        for rank, field in posts:
                            best[rank] = min(best[rank], POINTS[field][how])
                for rank, k in enumerate(self.ids):
                    if re.sub('^0x', '', typed) == k and len(typed) in (8, 10):
                        hit, best[rank] = True, 0
                if hit:
                    break
            else:
                for v, posts in self.index.items() if wrong and len(w) > 3 and not re.search('[0-9]', w) else ():
                    if one_wrong(w, v):
                        for rank, field in posts:
                            best[rank] = min(best[rank], POINTS[field][START])
            self.seen[w, whole, wrong] = best
        return self.seen[w, whole, wrong]

    def ask(self, q, fits, closest, whole=False):
        ws = re.findall('[a-z0-9]+', self.fold(q[:]))[:MOST_WORDS]
        if not ws:
            return [] if q.strip() else [k for k, f in zip(self.ids, fits) if f]
        points = [0 if f else NONE for f in fits]
        add = lambda a, b: [NONE if NONE in x else sum(x) for x in zip(a, b)]
        for wrong in (False, True) if closest else (False,):
            every = points
            for w in ws:
                every = add(every, self.one(w, whole, wrong))
            if min(every) != NONE:
                break
        if closest and len(ws) > 1 and min(every) == NONE:      # nothing has all of them: the last word names the thing ("belly piercing"), so it goes first
            every = points
            for w in reversed(ws):
                some = add(every, self.one(w, whole, True))
                every = some if min(some) != NONE else every
            if every is points:
                return []
        return [self.ids[n] for n in sorted((n for n in range(len(every)) if every[n] != NONE), key=lambda n: (every[n], not self.usable[n], n))]
