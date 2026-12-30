"""Makes the two moving pictures of the README: python readme/make.py
Needs Python with numpy and fonttools (pip install numpy fonttools brotli). The fonts come from the installer's page, or from a folder given as argument (archivo.ttf, jbm.ttf).
The letters, the eyes and the turning spade follow the same rules as the installer's own art. The screenshots are not made here.
GitHub keeps pictures for a while: give them a new number in NAMES when they change, and in the README."""
import base64, html, io, math, pathlib, re, sys
import numpy as np
from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

HERE = pathlib.Path(__file__).resolve().parent
NAMES = dict(hero='ace-1', person='person-1')
RED, INK, SOFT = '#ff2a33', '#ffffff', '#d6cfd0'
GREY = ['#1d1a1b', '#383335', '#6a6264', '#b9b1b3']
REDS = ['#2e080b', '#5e0d13', '#a3121c', '#ff2a33']
RAMP = [' .:.', '-=/:', '/x+7', '66S$']                    # from dark to bright
CW, CH = 6, 10                                             # one letter
SECONDS, FRAMES = 6, 36


def font_file(name):
    places = [pathlib.Path(a) for a in sys.argv[1:]] + [p.parent for p in sorted((HERE.parent / 'installer').rglob(name))]
    for p in places:
        if (p / name).exists():
            return p / name
    sys.exit(f'{name} not found. Give the folder with the fonts as argument.')


def font(file, name, text, **axes):
    f = instancer.instantiateVariableFont(TTFont(font_file(file)), axes)
    if 'gvar' in f:
        old = f['gvar'].variations
        f['gvar'].variations = {g: old[g] if g in old else [] for g in f.getGlyphOrder()}
    o = subset.Options()
    o.layout_features, o.hinting = (['kern'] if name == 'A' else []), False
    s = subset.Subsetter(o)
    s.populate(text=text)
    s.subset(f)
    f.flavor = 'woff2'
    b = io.BytesIO()
    f.save(b)
    return f'@font-face{{font-family:{name};font-weight:400 800;src:url(data:font/woff2;base64,{base64.b64encode(b.getvalue()).decode()})}}'


def flip(cls, parts, seconds):
    """Shows one drawing after the other, in hard steps. The first one is the still picture."""
    n = len(parts)
    css = (f'.{cls}{{visibility:hidden;animation:{cls} {seconds}s step-end infinite}}.{cls}0{{visibility:visible}}'
           f'@keyframes {cls}{{0%{{visibility:visible}}{100 / n + .01:.3f}%{{visibility:hidden}}}}')
    return css, ''.join(f'<g class="{cls}{f" {cls}0" if i == 0 else ""}" style="animation-delay:{i * seconds / n - seconds:.3f}s">{p}</g>' for i, p in enumerate(parts))


class Letters:
    def __init__(self, w, h, seed):
        self.rng = np.random.default_rng(seed)
        self.nc, self.nr = w // CW, h // CH
        self.X, self.Y = np.meshgrid((np.arange(self.nc) + .5) * CW, (np.arange(self.nr) + .5) * CH)
        self.waves = []
        for _ in range(24):                                # smoke that leans like the scratches do
            a, k = math.radians(self.rng.normal(38, 26)), 2 * math.pi / self.rng.uniform(70, 340)
            self.waves.append((k * math.cos(a), k * math.sin(a), self.rng.uniform(0, 6.3), self.rng.choice([-2, -1, -1, 1, 1, 2]), self.rng.uniform(.5, 1)))
        self.jit, self.pick = self.rng.random(self.X.shape), self.rng.integers(0, 97, self.X.shape)

    def smoke(self, t):
        v = sum(am * np.sin(kx * self.X + ky * self.Y + p + 2 * math.pi * m * t) for kx, ky, p, m, am in self.waves)
        return 1 - np.abs(v / math.sqrt(sum(w[4] ** 2 for w in self.waves) / 2)) * .85      # ridges

    def calm(self, boxes):
        """0 behind text, 1 far from it."""
        k = np.ones_like(self.X)
        for x0, y0, x1, y1, soft in boxes:
            d = np.hypot(np.maximum(np.maximum(x0 - self.X, self.X - x1), 0), np.maximum(np.maximum(y0 - self.Y, self.Y - y1), 0))
            k *= np.clip(d / soft, 0, 1)
        return k

    def frame(self, n, bright, red, eyes=()):
        """bright: 0 to 1 for each letter. red: which are red."""
        t = n / FRAMES
        level = np.digitize(bright, [.12, .42, .68, .88]) - 1
        ch, col = np.full(self.X.shape, ' '), np.full(self.X.shape, -1)
        for i, r in enumerate(RAMP):
            m = level == i
            ch[m] = np.array(list(r))[((self.pick + n // 4 * (self.pick % 5 == 0)) % len(r))[m]]
            col[m] = i
        col = np.where((col >= 0) & red, col + 4, col)
        for ex, ey, a, b in eyes:                          # pairs of 6es that open, blink and shut
            r0, c0 = int(ey / CH), int(ex / CW)
            for dy in range(-3, 5):
                for dx in range(-8, 9):
                    if (dx / 8.5) ** 2 + ((dy - .5) / 3.2) ** 2 < 1 and 0 <= r0 + dy < self.nr and 0 <= c0 + dx < self.nc:
                        ch[r0 + dy, c0 + dx], col[r0 + dy, c0 + dx] = ' ', -1
            if a <= t < b and not a + (b - a) * .6 <= t < a + (b - a) * .6 + .028:
                for dx in (-4, -3, 1, 2):
                    for dy in (0, 1):
                        if 0 <= r0 + dy < self.nr and 0 <= c0 + dx < self.nc:
                            ch[r0 + dy, c0 + dx], col[r0 + dy, c0 + dx] = '6', 7
        out = []
        for c, color in enumerate(GREY + REDS):
            rows = []
            for r in range(self.nr):
                line = ''.join(np.where(col[r] == c, ch[r], ' '))
                rows += [f'<tspan x="{m.start() * CW}" y="{r * CH + 8}">{m.group()}</tspan>' for m in re.finditer(r'\S(?:.{0,6}?\S)*(?=\s{7}|\s*$)', line)]
            if rows:
                out.append(f'<text fill="{color}">{"".join(rows)}</text>')
        return ''.join(out)


def scratches(rng, x0, y0, x1, y1, n, lo, hi):
    p = ''
    for _ in range(n):
        x, y, a, l = rng.uniform(x0, x1), rng.uniform(y0, y1), math.radians(rng.normal(112, 8)), rng.uniform(.25, 1) * (y1 - y0)
        dx, dy = math.cos(a) * l / 2, math.sin(a) * l / 2
        p += f'<path d="M{x - dx:.0f} {y - dy:.0f}Q{x + rng.normal(0, 2.5):.1f} {y:.0f} {x + dx:.0f} {y + dy:.0f}" stroke-width="{rng.uniform(lo, hi):.1f}"/>'
    return f'<g fill="none" stroke="#000">{p}</g>'


def spade(cx, cy, size, a):
    """Ace's mark, turned by a: an outline with a ridge in the middle, one half red, the other white."""
    half = [(50, 3), (57, 17), (71, 31), (85, 44), (93, 56), (94, 68), (87, 78), (76, 82), (64, 78), (55, 69), (56.5, 80), (62, 90), (70, 97), (50, 97)]
    ring = [((x - 50) / 50, (y - 50) / 50) for x, y in half + [(100 - x, y) for x, y in half[-2:0:-1]]]
    inner = [(x * .45, y * .93 - .02) if y > .42 and abs(x) < .45 else (x * .58, y * .6 + .06) for x, y in ring]
    light, faces, ca, sa = np.array([-.35, -.55, .76]), [], math.cos(a), math.sin(a)
    for z in (1, -1):
        for i in range(len(ring)):
            j = (i + 1) % len(ring)
            deep = lambda p, k=1.0: k * z * float(np.interp(p[1], [-1, -.5, .15, .55, .9], [0, .08, .22, .13, .07]))
            on = lambda p: (0, p[1], deep(p, 1.5))
            p0, p1, q0, q1 = (*ring[i], 0), (*ring[j], 0), (*inner[i], deep(inner[i])), (*inner[j], deep(inner[j]))
            for tri in ((p0, p1, q1), (p0, q1, q0), (q0, q1, on(inner[j])), (q0, on(inner[j]), on(inner[i]))):
                if len(set(tri)) < 3:
                    continue
                pts = []
                for x, y, w in tri if z > 0 else (tri[0], tri[2], tri[1]):
                    X, Z = x * ca + w * sa, -x * sa + w * ca
                    q = 1 / (1 - Z * .16)
                    pts.append((X * q, y * q, Z))
                pts = np.array(pts)
                n = np.cross(pts[1] - pts[0], pts[2] - pts[0])
                if n[2] > 1e-6:
                    lit = .3 + .7 * max(0, n @ light / np.linalg.norm(n)) ** 1.3
                    faces.append((pts[:, 2].sum(), pts, [round(v * lit) for v in ((255, 42, 51) if ring[i][0] + ring[j][0] < 0 else (255, 248, 249))]))
    out = ''
    for _, pts, c in sorted(faces, key=lambda f: f[0]):
        color = '#%02x%02x%02x' % tuple(c)
        out += f'<path color="{color}" d="M{"L".join(f"{cx + p[0] * size / 2:.1f} {cy + p[1] * size / 2:.1f}" for p in pts)}z"/>'
    return out


def save(name, w, h, label, css, body, words):
    base = font('archivo.ttf', 'A', words, wdth=100, wght=(400, 800)) + font('jbm.ttf', 'M', ' .:-=/+x7S$6', wght=700)
    css = (base + "text{font-family:A,'Segoe UI',sans-serif}.f text{font:700 10px M,Consolas,monospace;white-space:pre}" + css
           + '@media (prefers-reduced-motion:reduce){*{animation:none!important}}')
    p = HERE / f'{NAMES[name]}.svg'
    p.write_text(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}" role="img" aria-label="{html.escape(label)}">'
                 f'<style>{css}</style><rect width="{w}" height="{h}" fill="#000"/>{body}</svg>', encoding='utf8', newline='\n')
    print(p.name, p.stat().st_size // 1024, 'KB')


def hero():
    W, H, cx, cy = 900, 400, 655, 176
    L, rng, frames = Letters(W, H, 11), np.random.default_rng(5), []
    keep = L.calm([(70, 90, 500, 320, 80), (70, 290, 615, 330, 50), (cx - 80, cy - 96, cx + 80, cy + 96, 44)])
    eyes = [(48, 50, -.1, .55), (438, 44, .3, .9), (846, 66, -.1, .45), (846, 330, .45, 1.1), (40, 344, .2, .8), (560, 352, -.1, .62)]
    dist = np.hypot(L.X - cx, L.Y - cy)
    for n in range(FRAMES):
        t = n / FRAMES
        age = (t + .62) % 1                                # one ripple from the spade in every round
        ring = np.exp(-((dist - 60 - age * 760) / 26) ** 2) * (1 - age) ** 1.2 * min(1, age * 12)
        b = np.clip((L.smoke(t) - .46) / .54, 0, 2) * keep + ring * (.25 + .75 * keep) * (.5 + .7 * L.jit) * (keep > .02) + (L.jit - .5) * .16
        red = (ring > .16) | (np.exp(-((L.X - 60) / 130) ** 2 - ((L.Y - 60) / 70) ** 2) + np.exp(-((L.X - 860) / 130) ** 2 - ((L.Y - 340) / 90) ** 2) + (L.jit - .5) * .3 > .42)
        frames.append(L.frame(n, np.where(keep < .05, 0, b), red, eyes))
    css, body = flip('f', frames, SECONDS)
    body += '<defs><radialGradient id="g"><stop stop-color="#ff2a33" stop-opacity=".3"/><stop offset="1" stop-color="#ff2a33" stop-opacity="0"/></radialGradient><pattern id="s" width="8" height="4" patternUnits="userSpaceOnUse"><rect width="8" height="1.3" fill="#000" fill-opacity=".5"/></pattern></defs>'
    body += f'<ellipse class="gl" cx="{cx}" cy="{cy}" rx="170" ry="160" fill="url(#g)"/>'
    css += '.gl{animation:gl 4s ease-in-out infinite}@keyframes gl{0%,100%{opacity:.5}50%{opacity:1}}'
    turns = [spade(cx, cy, 216, u - .38 * math.sin(2 * u)) for u in (math.pi + .95 + 2 * math.pi * i / 48 for i in range(48))]
    c, b = flip('t', turns, 8)
    css, body = css + c + '.t path{fill:currentColor;stroke:currentColor;stroke-width:.7;stroke-linejoin:round}', body + b + f'<rect x="{cx - 130}" y="{cy - 120}" width="260" height="240" fill="url(#s)"/>'
    body += f'<text x="70" y="258" font-size="236" font-weight="800" letter-spacing="-14" fill="{INK}">ace</text>'
    c, b = flip('c', [scratches(rng, 84, 120, 470, 262, 12, .7, 2.4) for _ in range(4)], .8)
    css, body = css + c, body + b
    line = 'Change how Lucia and Jason look, inside the game.'
    body += f'<text x="82" y="318" font-size="23" fill="{SOFT}">{line}</text>'
    save('hero', W, H, 'ace. ' + line, css, body, 'ace' + line)


def person():
    W, H, cx = 900, 460, 450
    L, rng, frames = Letters(W, H, 3), np.random.default_rng(9), []
    X, Y = np.abs(L.X - cx), L.Y
    side = L.X - cx

    def limb(x0, y0, r0, x1, y1, r1):                      # how deep a letter is inside: 0 at the edge, 1 in the middle
        k = np.clip(((X - x0) * (x1 - x0) + (Y - y0) * (y1 - y0)) / ((x1 - x0) ** 2 + (y1 - y0) ** 2), 0, 1)
        return 1 - np.hypot(X - x0 - k * (x1 - x0), Y - y0 - k * (y1 - y0)) / (r0 + k * (r1 - r0))
    blob = lambda x, y, rx, ry: 1 - np.hypot((X - x) / rx, (Y - y) / ry)
    head, neck = blob(0, 92, 33, 45), limb(0, 125, 15, 0, 158, 17)
    hair = np.where((Y < 74) | (X > 25) & (Y < 104), blob(0, 82, 42, 48), -1)
    wide = np.interp(Y, [152, 166, 184, 285, 350], [22, 62, 76, 50, 62])
    torso = np.where((Y > 150) & (Y < 352), 1 - X / wide, -1)
    arm = np.maximum(limb(80, 184, 20, 104, 270, 15), limb(104, 270, 15, 112, 350, 11))
    hand, leg = blob(114, 374, 13, 22), limb(33, 350, 33, 38, 520, 27)
    skin = np.maximum.reduce([head, neck, arm, hand])
    cloth = np.maximum.reduce([torso, leg, np.where(Y < 232, arm + .12, -1)])
    fig = np.maximum.reduce([skin, cloth, hair]) > 0
    near = np.maximum.reduce([limb(0, 92, 75, 0, 130, 90), limb(40, 190, 110, 60, 460, 110)]) > 0
    tattoo = np.sin(Y * .33 + side * .16) + np.sin(Y * .13 - side * .3) > .7
    spots = Letters(W, H, 21)

    def look(kind):                                        # three patterns for the same clothes: brightness and red
        if kind == 0:
            return np.full(X.shape, .8), np.full(X.shape, True)
        if kind == 1:
            return np.where((side + 600) // 12 % 2 == 0, .95, .3), np.full(X.shape, False)
        v = np.sin(L.X * .085 + L.Y * .03) + np.sin(L.Y * .1 - L.X * .035) + np.sin(L.X * .05 + L.Y * .07 + 2)
        return np.where(v > .7, .95, np.where(v < -.6, .3, .6)), v > -.1

    keep = L.calm([(130, 60, 770, 420, 70)])
    eyes = [(52, 60, -.1, .6), (846, 226, -.1, .4), (52, 392, .3, .95), (846, 50, .5, 1.1), (846, 404, .1, .7)]
    for n in range(FRAMES):
        t = n / FRAMES
        now, part = int(t * 3), t * 3 % 1
        old, new = look((now + 2) % 3), look(now)
        edge = 60 + 520 * part / .4                        # the new pattern comes down from the top
        b_cloth = np.where(Y < edge, new[0], old[0]) * (.86 + .24 * np.clip(cloth, 0, 1))
        r_cloth = np.where(Y < edge, new[1], old[1])
        lit = np.exp(-((Y - edge) / 9) ** 2)
        b = np.clip((L.smoke(t) - .5) / .5, 0, 2) * keep * ~near
        red = np.exp(-((L.X - 40) / 100) ** 2 - ((Y - 400) / 110) ** 2) + np.exp(-((L.X - 870) / 100) ** 2 - ((Y - 60) / 110) ** 2) + (L.jit - .5) * .3 > .42
        b = np.where(skin > 0, .6 + .25 * skin, b)
        red = np.where(skin > 0, False, red)
        ink = (arm > .15) & (Y > 236) & tattoo
        b, red = np.where(ink, .95, b), np.where(ink, True, red)
        b, red = np.where(hand > 0, np.where(Y > 380, .97, b), b), np.where((hand > 0) & (Y > 380), True, red)
        b, red = np.where(cloth > 0, b_cloth, b), np.where(cloth > 0, r_cloth, red)
        b, red = np.where(hair > 0, .7 + .3 * ((L.pick + n // 6) % 3 > 0), b), np.where(hair > 0, False, red)
        b = np.where((cloth > 0) & (lit > .3), 1, b)
        for ex in (-12, 12):                               # the eyes
            m = (np.abs(side - ex) < 7) & (np.abs(Y - 95) < 5)
            b, red = np.where(m, 1, b), np.where(m, True, red)
        frames.append(L.frame(n, b + (L.jit - .5) * .12 * (b > 0), red, eyes))
    css, body = flip('f', frames, SECONDS)
    words = [('people', 236, 72, 'end', 246, 66, 412, 96, 10), ('tattoos', 212, 208, 'end', 222, 202, 336, 268, -12), ('nails', 226, 372, 'end', 236, 364, 326, 382, 8),
             ('hair', 640, 62, 'start', 630, 56, 494, 62, 8), ('clothes', 684, 172, 'start', 674, 166, 516, 204, 10), ('patterns', 664, 282, 'start', 654, 276, 500, 288, -10), ('body', 668, 392, 'start', 658, 384, 520, 400, 10)]
    j, drawn = (lambda s: rng.normal(0, s)), []
    for _ in range(4):
        p = ''
        for _, _, _, _, x, y, u, v, bow in words:
            l = math.hypot(u - x, v - y)
            mx, my = (x + u) / 2 - (v - y) / l * bow, (y + v) / 2 + (u - x) / l * bow
            p += f'<path d="M{x + j(.8):.1f} {y + j(.8):.1f}Q{mx + j(1.8):.1f} {my + j(1.8):.1f} {u + j(1):.1f} {v + j(1):.1f}"/>'
        drawn.append(f'<g fill="none" stroke-linecap="round" stroke="#000" stroke-width="8">{p}</g><g fill="none" stroke-linecap="round" stroke="{RED}" stroke-width="2.6">{p}</g>')
    c, b = flip('l', drawn, .8)
    css, body = css + c, body + b
    for word, x, y, anchor, *_ in words:
        body += f'<text x="{x}" y="{y}" text-anchor="{anchor}" font-size="38" font-weight="750" letter-spacing="-1.2" fill="{INK}">{word}</text>'
    c, b = flip('c', [''.join(scratches(rng, x - 130 if a == 'end' else x, y - 30, x if a == 'end' else x + 130, y + 4, 2, .5, 1.4) for _, x, y, a, *_ in words) for _ in range(4)], .8)
    save('person', W, H, 'What Ace changes: people, tattoos, nails, hair, clothes, patterns and the body.', css + c, body + b, ''.join(w[0] for w in words))


if __name__ == '__main__':
    hero()
    person()
