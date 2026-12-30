"""Can Ace bring a piece into the game today? The rule of actions/src/under.cpp (request_wearer) on the data of swap/src/people_data.inc and wearers_data.inc.

A fact about today: it changes with the people Ace may ask for, and with the in-game scan. When under.cpp changes, this has to follow."""
import collections, re
from root import ACE
LOADED, CAN_ASK, MAY_NOT, NOTHING = range(4)
TEXTS = ('Ready in the game', 'Ace can ask for somebody who wears it', 'Only people Ace may not ask for wear it', 'Nobody known has it')
CODES = ('loaded', 'can ask', 'may not ask', 'nothing known')
# Their wardrobes hold a piece that may be a child's: nobody of them is asked for before somebody has looked at them. The same list as
# kNotLookedAt in actions/src/pieces.cpp. cs_catfish has 25fd1f01. The scan held the other six back for the eyes a23818c0:
# Prison Guard, Police Dispatch LC, Tourist High, Police Boat KC and Police Ambient LC (all F), and m_bil_fun_f_00
NOT_LOOKED_AT = {0x81d06b37b96821f6, 0x397adc12ac14eee3, 0x51e85dcde2e476a1, 0x7ca631fedd1f9b70, 0x94d07ef2a436a0d3, 0xc3710a826b814ad4, 0xf78bb15d0a04c78b}
LISTS = ('face', 'hair', 'body', 'outfit', 'worn', 'pieces')
Person = collections.namedtuple('Person', 'id name model key who lists wears')


def people():
    """Everybody swap/ can offer, with the piece ids of all their lists."""
    text = (ACE / 'swap/src/people_data.inc').read_text(encoding='utf-8')
    block = lambda name: re.search(r'\b%s\[\] = \{(.*?)\n\};' % name, text, re.S)[1]
    kits = ['%08x' % int(x, 16) for x in re.findall(r'\{(0x[0-9a-f]{8}),', block('kKits'))]
    pool = [kits[int(x, 16) >> 8] for x in re.findall(r'0x[0-9a-f]+', block('kPool'))]
    pieces = [kits[int(x) >> 8] for x in re.findall(r'\{(\d+),\d+,\d+\}', block('kWearPieces'))]
    wears = [(int(a), int(b)) for a, b in re.findall(r'\{"(?:[^"\\]|\\.)*",(\d+),(\d+),\d+\}', block('kWears'))]
    out = []
    for m in re.finditer(r'^\{"([^"]*)","((?:[^"\\]|\\.)*)","([^"]*)",0x([0-9a-f]{16})ull,0x[0-9a-f]{8},Who::(\w+),PersonKind::\w+,\d+,\d+,\d+,[^,]+,((?:\{\d+,\d+\},){6})(\d+),(\d+),(\d+)\}', block('kPeople'), re.M):
        lists = [[int(x) for x in p] for p in re.findall(r'\{(\d+),(\d+)\}', m[6])]
        out.append(Person(m[1], m[2], m[3], int(m[4], 16), m[5].lower(), {n: pool[a:a + c] for n, (a, c) in zip(LISTS, lists)},
                          [k for a, c in wears[int(m[8]):int(m[8]) + int(m[9])] for k in pieces[a:a + c]]))
    assert len(out) == block('kPeople').count('\n') and len(out) > 1000, len(out)
    return out[2:]      # the first two are the looks of Jason and Lucia themselves


def heads_left_out():
    """Heads only seen in a wardrobe the scan left out: their wearers are held back, so the list may not say that nobody has them (indexer/make_wearers.py)."""
    return {l.split('\t')[0] for l in (ACE / 'catalog/evidence/heads-left-out.tsv').read_text(encoding='utf-8').splitlines()[1:]}


def wearers():
    """Grown people on no page: Ace asks the game for what they wear, and never for a head (indexer/make_wearers.py)."""
    out = {int(x, 16) for x in re.findall(r'^\{"wearer-[0-9a-f]{16}","","\w*",0x([0-9a-f]{16})ull\},$', (ACE / 'swap/src/wearers_data.inc').read_text(encoding='utf-8'), re.M)}
    assert out and not out & NOT_LOOKED_AT
    return out


class Access:
    def __init__(self, children):
        self.people = people()
        self.never = [p for p in self.people if p.key in NOT_LOOKED_AT or any(k in children for l in p.lists.values() for k in l)]
        never = {id(p) for p in self.never}
        may = [p for p in self.people if id(p) not in never and p.key]
        self.on_pages = {p.key for p in may}
        self.models = self.on_pages | wearers()
        self.worn = {k for p in may for n in ('face', 'hair', 'body', 'outfit', 'pieces') for k in p.lists[n]} | {k for p in may for k in p.wears}
        self.anybody = {k for p in self.people for l in p.lists.values() for k in l} | {k for p in self.people for k in p.wears} | heads_left_out()

    def of(self, piece, loaded, carriers, head):
        """carriers: model keys in the order of the list; under.cpp looks at the first 400. head: only people on a page are asked for one (Pieces::to_ask)."""
        if loaded:
            return LOADED
        if piece in self.worn or any(k in (self.on_pages if head else self.models) for k in carriers[:400]):
            return CAN_ASK
        return MAY_NOT if carriers or piece in self.anybody else NOTHING
