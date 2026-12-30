"""The rule in Python, the same as in_tone() in actions/src/skin.cpp. The test compares the two on every body people wear.

Upper and lower body are chosen together. A tone has several sets of skin pictures (the usual one, a second one, ...), each with a picture
for the upper and one for the lower body. People wear both halves from one set, so a pair from two sets comes last.
A half in another tone: the same part, the same body, the same shape. Then, best first:
    SAME    the same relief, so only the color is another one. Of the sets of that tone the one with the same number as now.
            With Lucia's or Jason's own head (own) their own set
    RELIEF  the same shape and tone, but the muscles are drawn a little differently: the relief people wear most
    NEAR    the nearest tone the data knows, else nothing
A half that has the tone already stays."""
NONE, SAME, RELIEF, NEAR, ALREADY = range(5)
OWN_SET = 3                                             # the number of Lucia's and Jason's own set. The others count 0, 1, 2, 4, ...

def cost(worn, now, x, own):
    same = x['relief'] == now['relief']
    return (not same, x['build'] != now['build'], not (own and same and x['set'] == OWN_SET), same and x['set'] != now['set'], x['set'], -worn[x['kit']])

def in_tone(B, worn, now, tone, usable=lambda k: True, own=False):
    """now: (upper, lower), kits, 0 for a half that is not asked for. Gives ((upper, lower), fit)"""
    halves = [B[k] if k else None for k in now]
    if all(h['tone'] == tone for h in halves if h): return tuple(now), ALREADY
    best = []                                           # for each half: set -> (cost, piece)
    for h in halves:
        if not h: best.append({None: ((0,) * 6, 0, None)}); continue
        l = {}
        for x in B.values():
            if x is not h if h['tone'] == tone else (x['lower'], x['who'], x['shape'], x['tone']) != (h['lower'], h['who'], h['shape'], tone) or not usable(x['kit']): continue
            c = (cost(worn, h, x, own), x['kit'], x)
            if x['set'] not in l or c[:2] < l[x['set']][:2]: l[x['set']] = c
        best.append(l)
    if not best[0] or not best[1]: return (0, 0), NONE
    a, b = min(((a, b) for a in best[0] for b in best[1]), key=lambda s: (None not in s and s[0] != s[1], tuple(i + j for i, j in zip(best[0][s[0]][0], best[1][s[1]][0])), best[0][s[0]][1], best[1][s[1]][1]))
    kits = best[0][a][1], best[1][b][1]
    return kits, RELIEF if any(h and B[k]['relief'] != h['relief'] for h, k in zip(halves, kits)) else SAME

def choose(B, worn, near, now, tone, usable=lambda k: True, own=False):
    kits, fit = in_tone(B, worn, now, tone, usable, own)
    if fit != NONE: return kits, fit
    for t in sorted({b if a == tone else a for a, b in near if tone in (a, b)}):
        kits, fit = in_tone(B, worn, now, t, usable)
        if fit != NONE: return kits, NEAR
    return (0, 0), NONE
