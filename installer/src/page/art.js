// Everything drawn: the living letters with their eyes, the turning spade, scratches, words out of letters.
const calm = () => matchMedia('(prefers-reduced-motion: reduce)').matches || document.documentElement.classList.contains('calm')
const RAMP = ' .:-=/+x7S$6', CW = 6, CH = 10
const INK = ['#1d1a1b', '#383335', '#6a6264', '#b9b1b3', '#2e080b', '#5e0d13', '#a3121c', '#ff2a33']
const hash = (x, y) => { const s = Math.sin(x * 127.1 + y * 311.7) * 43758.5453; return s - Math.floor(s) }
const step = (a, b, x) => { x = Math.min(1, Math.max(0, (x - a) / (b - a))); return x * x * (3 - 2 * x) }
const noise = (x, y) => { const i = Math.floor(x), j = Math.floor(y), u = step(0, 1, x - i), v = step(0, 1, y - j), a = hash(i, j), b = hash(i, j + 1); return (a + (hash(i + 1, j) - a) * u) * (1 - v) + (b + (hash(i + 1, j + 1) - b) * u) * v }
const smoke = (x, y) => noise(x, y) * .55 + noise(x * 2.1 + 7.3, y * 2.1 + 7.3) * .28 + noise(x * 4.3 + 3.1, y * 4.3 + 3.1) * .17

const letters = document.getElementById('letters'), ink = letters.getContext('2d'), rips = []
const mouse = { x: -1, y: -1 }
addEventListener('pointermove', e => { mouse.x = e.clientX; mouse.y = e.clientY })
const ripple = (x = .5, y = .5, force = 1) => { if (!calm()) { rips.push({ x: x * letters.clientWidth / letters.clientHeight, y, age: 0, force }); if (rips.length > 4) rips.shift() } }
document.getElementById('strip').addEventListener('pointerdown', e => ripple(e.clientX / letters.clientWidth, e.clientY / letters.clientHeight, .6))
const EYES = [[.10, .13], [.62, .23], [.14, .70], [.66, .80]]

const lookAt = (x, y, far) => { if (mouse.x < 0) return [0, 0]; const dx = mouse.x - x, dy = mouse.y - y, l = Math.hypot(dx, dy) || 1; return [dx / l * far, dy / l * far] }
function eyes(g, X, Y, scale = 1, look = [0, 0]) { // two red 66 on two more, as a pair
  g.fillStyle = '#000'; g.beginPath(); g.ellipse(X + CW * 3.5 * scale, Y + CH * scale, CW * 7 * scale, CH * 2.4 * scale, 0, 0, 7); g.fill()
  g.fillStyle = INK[7]; g.font = `700 ${9.6 * scale}px JBM, Consolas, monospace`
  for (const side of [0, 5]) for (const row of [1, 2]) g.fillText('66', X + (side * CW + look[0]) * scale, Y + (row * CH - 2 + look[1]) * scale)
}

function drawLetters(t) {
  const W = letters.clientWidth, H = letters.clientHeight, A = W / H, cells = INK.map(() => [])
  for (let r = 0; r * CH < H; r++) for (let c = 0; c * CW < W; c++) {
    let x = (c + .5) * CW / H, y = (r + .5) * CH / H, wave = 0
    const u = c * CW / W, v = r * CH / H
    const logo = step(.09, .15, Math.abs(v - .5)), foot = 1 - step(.86, .9, v)           // calm behind the logo and the small text
    const edge = (1 - step(.55, 1, u)) * (.12 + .88 * logo) * (.1 + .9 * foot) * (.75 + .25 * step(.1, .5, Math.abs(v - .5)))
    for (const p of rips) {
      const dx = x - p.x, dy = y - p.y, l = Math.hypot(dx, dy) + .001, d = l - p.age * .62
      if (d > .035 || d < -.34) continue
      const on = p.force * Math.exp(-p.age * .95) * (1 - step(1.7, 2.5, p.age)) * step(0, .05, l) * (1 - step(-.01, .035, d)) * step(-.34, -.02, d), s = Math.cos(d * 58)
      x -= dx / l * s * on * .042; y -= dy / l * s * on * .042; wave += Math.max(s, 0) * on * (1 - step(.6, 1, u))
    }
    if (edge < .02 && wave < .02) continue
    const f = smoke(x * 4.6 + y * 2.2 + smoke(x * 2, y * 2) * 2, y * 3.4 - x * 1.2 - t * .09), h = hash(c, r)
    const ridge = step(.52, 1, 1 - Math.abs((f * 3.2 % 1) * 2 - 1)) * (.35 + .9 * step(.38, .62, smoke(x * 2.3 + 9, y * 2.3 + t * .05)))
    const L = Math.min(.999, ridge * edge * 1.2 + wave * (.5 + h * .7) + (h - .5) * .08), n = Math.floor(L * RAMP.length); if (n < 1) continue
    const red = wave > .3 || smoke(x * 2.1 + 4, y * 2.1 - t * .04) > .66 + h * .06
    cells[(red ? 4 : 0) + Math.min(3, Math.floor(L * 4.4))].push(RAMP[n], c * CW, r * CH + 8)
  }
  ink.fillStyle = '#000'; ink.fillRect(0, 0, W, H); ink.font = '700 9.6px JBM, Consolas, monospace'
  cells.forEach((l, i) => { ink.fillStyle = INK[i]; for (let k = 0; k < l.length; k += 3) ink.fillText(l[k], l[k + 1], l[k + 2]) })
  EYES.forEach(([u, v], i) => {
    const per = 5.3 + i * 1.37, b = (t + i * 2.1) % per; if (!calm() && b < .16) return
    const X = Math.floor(u * W / CW) * CW, Y = Math.floor(v * H / CH) * CH; eyes(ink, X, Y, 1, lookAt(X, Y, 1.6))
  })
}

// ---- the spade: an outline with a ridge, turned in 3D, drawn in fine scan lines. Left half red, right half white.
const spade = document.getElementById('spade'), sg = spade.getContext('2d')
const half = [[50, 3], [57, 17], [71, 31], [85, 44], [93, 56], [94, 68], [87, 78], [76, 82], [64, 78], [55, 69], [56.5, 80], [62, 90], [70, 97], [50, 97]]
const facets = []
{
  const ring = [...half, ...half.slice(1, -1).reverse().map(([x, y]) => [100 - x, y])].map(([x, y]) => [(x - 50) / 50, (y - 50) / 50])
  const inner = ring.map(([x, y]) => y > .42 && Math.abs(x) < .45 ? [x * .45, y * .93 - .02] : [x * .58, y * .6 + .06])
  const face = (a, b, c, red) => { if (a !== b && b !== c && a !== c) facets.push({ p: [a, b, c], red }) }
  for (const z of [1, -1]) for (let i = 0; i < ring.length; i++) {
    const j = (i + 1) % ring.length, a = [...ring[i], 0], b = [...ring[j], 0], c = [...inner[i], .2 * z], d = [...inner[j], .2 * z]
    const red = ring[i][0] + ring[j][0] < 0, on = p => [0, Math.max(-.62, Math.min(.9, p[1])), .3 * z], e = on(inner[i]), f = on(inner[j]) // the ridge in the middle
    const add = (p, q, r) => z < 0 ? face(p, r, q, red) : face(p, q, r, red)
    add(a, b, d); add(a, d, c); add(c, d, f); add(c, f, e)
  }
}
function drawSpade(t) {
  const S = spade.clientWidth, k = S * .47, turn = t * .6, a = calm() ? .45 : turn - .38 * Math.sin(2 * turn), ca = Math.cos(a), sa = Math.sin(a), light = [-.35, -.55, .76]
  sg.clearRect(0, 0, S, S)
  const seen = []
  for (const f of facets) {
    const p = f.p.map(([x, y, z]) => { const X = x * ca + z * sa, Z = -x * sa + z * ca, q = 1 / (1 - Z * .16); return [X * q, y * q, Z] })
    const u = [0, 1, 2].map(i => p[1][i] - p[0][i]), v = [0, 1, 2].map(i => p[2][i] - p[0][i])
    const n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]], l = Math.hypot(...n) || 1
    if (n[2] <= 0) continue
    seen.push({ p, red: f.red, z: p[0][2] + p[1][2] + p[2][2], on: Math.max(0, (n[0] * light[0] + n[1] * light[1] + n[2] * light[2]) / l) })
  }
  for (const f of seen.sort((a, b) => a.z - b.z)) {
    const s = .3 + .7 * f.on ** 1.3; sg.fillStyle = sg.strokeStyle = f.red ? `rgb(${255 * s},${42 * s},${51 * s})` : `rgb(${255 * s},${248 * s},${249 * s})`; sg.lineWidth = .7
    sg.beginPath(); for (const q of f.p) sg.lineTo(S / 2 + q[0] * k, S / 2 + q[1] * k); sg.closePath(); sg.fill(); sg.stroke()
  }
  sg.fillStyle = '#0000008c'; for (let y = 0; y < S; y += 3) sg.fillRect(0, y, S, 1)
}

// ---- the big eyes of an empty page
function drawEyes(t) {
  const el = document.getElementById('eyes'); if (!el) return
  const g = el.getContext('2d'), d = Math.min(devicePixelRatio || 1, 2), W = el.clientWidth, H = el.clientHeight, box = el.getBoundingClientRect(), s = 7
  if (el.width !== Math.round(W * d)) { el.width = Math.round(W * d); el.height = Math.round(H * d) }
  g.setTransform(d, 0, 0, d, 0, 0); g.clearRect(0, 0, W, H)
  const X = 0, Y = H / 2 - CH * s; if (!calm() && t % 6.1 < .16) return
  eyes(g, X, Y, s, lookAt(box.left + 150, box.top + H / 2, 1))
}

// ---- titles: scratches that cycle through four drawings, a red line, and letters that settle from left to right
function title(el, word) {
  const scratch = () => { const x = 8 + Math.random() * 84, y = 20 + Math.random() * 12 - 6, l = 9 + Math.random() * 15; return `M${x + l * .16} ${y - l}L${x - l * .16} ${y + l}` }
  el.className = 'title'; el.setAttribute('aria-label', word); el.innerHTML = '<span aria-hidden="true"></span>'; el.firstChild.textContent = word
  el.insertAdjacentHTML('beforeend',
    `<svg class="cut" viewBox="0 0 100 40" preserveAspectRatio="none" aria-hidden="true">${[0, 1, 2, 3].map(i => `<path vector-effect="non-scaling-stroke" stroke-width="${.8 + Math.random() * .7}" style="animation-delay:${i * .2 - .8}s" d="${scratch() + scratch() + scratch()}"/>`).join('')}</svg>` +
    `<svg class="under" viewBox="0 0 100 10" preserveAspectRatio="none" aria-hidden="true"><path vector-effect="non-scaling-stroke" stroke-width="3.4" d="M1 6Q28 1 52 5T99 3"/></svg>`)
  if (calm()) { el.classList.add('on'); return }
  const span = el.firstChild, start = performance.now()
  const settle = now => {
    const n = (now - start) / 22, done = word.length ? Math.min(word.length, Math.floor((now - start - 120) / Math.max(22, 420 / word.length))) : 0
    span.textContent = [...word].map((c, i) => i < done || c === ' ' ? c : RAMP[1 + Math.floor(hash(i, Math.floor(n / 3)) * 11)]).join('')
    if (done < word.length) requestAnimationFrame(settle); else { span.textContent = word; el.classList.add('on') }
  }
  requestAnimationFrame(settle)
}

let clock = 20, last = 0
function paint() { drawLetters(clock); drawSpade(clock); drawEyes(clock) }
function fit() {
  const d = Math.min(devicePixelRatio || 1, 2)
  for (const [c, g] of [[letters, ink], [spade, sg]]) { c.width = Math.round(c.clientWidth * d); c.height = Math.round(c.clientHeight * d); g.setTransform(d, 0, 0, d, 0, 0) }
  paint()
}
function loop(now) {
  requestAnimationFrame(loop)
  if (document.hidden || calm() || now - last < (rips.length ? 40 : document.hasFocus() ? 83 : 160)) return
  const dt = Math.min(.16, (now - last) / 1000); last = now; clock += dt
  for (const p of rips) p.age += dt; while (rips[0]?.age > 2.5) rips.shift()
  paint()
}
document.fonts.load('700 10px JBM').then(() => { fit(); addEventListener('resize', fit); requestAnimationFrame(loop) })
