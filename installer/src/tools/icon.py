# Draws win/app.ico: black square, the faceted spade, half red and half white. Same outline as in page/art.js.
from PIL import Image, ImageDraw
half = [(50, 3), (57, 17), (71, 31), (85, 44), (93, 56), (94, 68), (87, 78), (76, 82), (64, 78), (55, 69), (56.5, 80), (62, 90), (70, 97), (50, 97)]
ring = half + [(100 - x, y) for x, y in reversed(half[1:-1])]
def inner(x, y):
    u, v = (x - 50) / 50, (y - 50) / 50
    u, v = (u * .45, v * .93 - .02) if v > .42 and abs(u) < .45 else (u * .58, v * .6 + .06)
    return u * 50 + 50, v * 50 + 50
S, pad = 1024, .09
im = Image.new("RGB", (S, S), "black"); d = ImageDraw.Draw(im)
P = lambda p: tuple((pad + c / 100 * (1 - 2 * pad)) * S for c in p)
def shade(red, s): return tuple(int(c * s) for c in ((255, 42, 51) if red else (255, 248, 249)))
for i, a in enumerate(ring):
    b = ring[(i + 1) % len(ring)]; ia, ib = inner(*a), inner(*b); red = a[0] + b[0] < 100
    dx, dy = b[1] - a[1], a[0] - b[0]; l = (dx * dx + dy * dy) ** .5 or 1; lit = max(0, (dx * -.45 + dy * -.75) / l)
    d.polygon([P(a), P(b), P(ib), P(ia)], fill=shade(red, .52 + .48 * lit))
    ridge = lambda p: (50, max(19, min(95, p[1])))
    d.polygon([P(ia), P(ib), P(ridge(ib)), P(ridge(ia))], fill=shade(red, .86 + .14 * lit))
im.save("win/app.ico", sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])
