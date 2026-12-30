"""Reads the in-game scan of the project with the project's own reader."""
import collections, pathlib, sys
sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
ACE = HERE.parents[2]
SCAN = ACE / 'scan/ace-index'
LIVE = HERE / 'frozen' if (HERE / 'frozen').exists() else ACE     # here a frozen copy; in catalog/evidence/skin the project itself
sys.path.insert(0, str(LIVE / 'indexer'))
import read_index as RI

def pieces():
    out = {}
    for line in open(SCAN / 'pieces.txt', encoding='utf-8'):
        w = line.split()
        if w and w[0] == 'P' and w[-1] == '.':
            p = RI.parse_piece(w[1:-1])
            out.setdefault(p['id'], p)
    return out

def flat(P):
    return {i: RI.flatten(RI.chain_of(p, P)[0]) for i, p in P.items()}
