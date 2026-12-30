// The pages. Everything that touches files happens in the program; this only asks for it and shows the answers.
'use strict'
const $ = id => document.getElementById(id)
const host = window.testHost || {
  post: m => chrome.webview.postMessage(JSON.stringify(m)),
  listen: f => chrome.webview.addEventListener('message', e => f(e.data)),
}
const waiting = new Map(); let nextId = 1, onProgress = null
host.listen(m => {
  if (m.progress) return onProgress?.(m.progress)
  const w = waiting.get(m.id); if (!w) return
  waiting.delete(m.id); m.error ? w[1](m) : w[0](m.data)
})
const ask = (cmd, args = {}) => new Promise((ok, bad) => { const id = nextId++; waiting.set(id, [ok, bad]); host.post({ id, cmd, ...args }) })
const tell = (cmd, args) => { ask(cmd, args).catch(() => {}) }

// h('div.quiet', {onclick}, 'text', child): text never becomes HTML
function h(tag, props, ...kids) {
  const [name, ...cls] = tag.split('.'), el = document.createElement(name || 'div')
  if (cls.length) el.className = cls.join(' ')
  for (const [k, v] of Object.entries(props || {})) if (v !== undefined && v !== false) k.startsWith('on') ? el[k] = v : el.setAttribute(k, v === true ? '' : v)
  for (const k of kids.flat(9)) if (k !== null && k !== undefined && k !== false) el.append(k)
  return el
}
const svg = d => { const s = h('span'); s.innerHTML = `<svg viewBox="0 0 15 15" aria-hidden="true"><path d="${d}"/></svg>`; return s.firstChild }
const ARROW = 'M5.5 3l4.5 4.5L5.5 12', WARN = 'M7.5 1.8L14 13H1zM7.5 6v3.4M7.5 11.2v.1'
const btn = (text, onclick, kind = '', more = {}) => h('button.btn' + (kind && '.' + kind), { onclick, ...more }, text)
const link = (text, key) => h('button.link', { onclick: () => tell('link', { key }) }, text)
const wrong = (text, next) => h('div.wrong', null, svg(WARN), h('p', null, text, next && h('span', { style: 'color:#d6cfd0;display:block' }, next)))
const short = f => { const l = f.split('\\'); return f.length > 44 && l.length > 4 ? [l[0], '\u2026', ...l.slice(-2)].join('\\') : f } // the end tells ports apart
const count = (n, one, many) => `${n} ${n === 1 ? one : many}`

let list_ = null // the list of ports, while it is on the screen
let info = {}, ports = [], sel = 0, back = null, busy = false, turn = 0, stale = false
function page(name, content, foot) {
  turn++
  const t = h('h1', { tabindex: -1 })
  $('page').replaceChildren(h('div.in', null, content(t)))
  title(t, name); if (t.parentNode && t.firstChild) { const fits = t.parentNode.clientWidth / t.firstChild.offsetWidth; if (fits < 1) t.style.fontSize = Math.floor(46 * fits) + 'px' } $('page').scrollTop = 0; $('say').textContent = name
  footer(foot); t.focus({ preventScroll: true })
}
function footer(parts = []) {
  $('foot').replaceChildren(btn('Help', () => help(), 'none'), btn(effects() ? 'Effects off' : 'Effects on', toggle, 'none', { 'aria-pressed': !effects() }), h('span.gap'), ...parts.filter(Boolean))
}
const effects = () => !document.documentElement.classList.contains('calm')
function toggle(e) {
  document.documentElement.classList.toggle('calm'); paint(); e.target.textContent = effects() ? 'Effects off' : 'Effects on'; tell('effects', { on: effects() })
}

// ---- 1. your ports
async function home(again = true) {
  back = null
  if (again || stale) {
    stale = false
    page('Your ports', t => [h('div.top', null, t), h('p.lead', null, 'Looking for ports. Nothing is changed.')])
    const mine = turn
    try { ports = (await ask('search')).ports } catch (e) { if (mine === turn) trouble(e); return }
    if (mine !== turn) return
  }
  sel = Math.min(sel, Math.max(0, ports.length - 1))
  if (!ports.length) return page('No port yet', t => [h('div.top', null, t), h('canvas', { id: 'eyes', 'aria-hidden': 'true' }), h('p.big', null, 'I looked in the usual places and found nothing.'), h('p', null, 'Choose the folder that has the port\'s program in it, for example the one with vodka.exe.')],
    [btn('Search again', () => home(), 'none'), btn('Add a folder', addFolder, 'go')])
  const go = btn('', () => open(ports[sel].folder), 'go'), rows = []
  const newer = h('p.quiet', { style: 'margin:-10px 0 14px' })
  const mark = i => { sel = i; rows.forEach((r, k) => r.classList.toggle('sel', k === i)); go.textContent = 'Go on with ' + ports[i].name }
  ports.forEach((p, i) => rows.push(h('button.row', { onclick: () => open(p.folder), onfocus: () => mark(i), title: p.folder },
    h('span.name', null, p.name), h('span.state'), h('span.path', null, short(p.folder)), h('span.vise.quiet'), svg(ARROW))))
  const fill = () => {
    ports.forEach((p, i) => {
      const [ace, vise] = ['.state', '.vise'].map(q => rows[i].querySelector(q))
      ace.textContent = p.aceText; ace.classList.toggle('in', ['current', 'newer'].includes(p.ace) && !p.aceUpdate)
      vise.textContent = p.supported ? p.viseText + (p.tested ? '' : '. Port not tested yet') : ''
    })
    newer.hidden = !info.newer; newer.replaceChildren(`A newer installer is out: ${info.newer}. `, link('Get it from Ace\'s page', 'ace'))
  }
  fill()
  const list = h('div', { onkeydown: e => { const d = e.key === 'ArrowDown' ? 1 : e.key === 'ArrowUp' ? -1 : 0; if (d) { e.preventDefault(); rows[(sel + d + rows.length) % rows.length].focus() } } }, rows)
  page('Your ports', t => [h('div.top', null, t, h('span.gap'), btn('Add a folder', addFolder, 'none'), btn('Search again', () => home(), 'none')),
    h('p.lead', null, ports.length === 1 ? 'One found.' : `${ports.length} found. Pick the one you play.`), newer, list], [go])
  mark(sel); list_ = { turn, fill }
}
// GitHub answered: the texts change, but no tick the player has set
let late = false
async function news() {
  late = false
  if (busy || !$('ask').hidden) { late = true; return }
  stale = true
  if (at?.turn === turn) return refresh()
  if (list_?.turn !== turn) return
  const mine = turn, now = await ask('rows').catch(() => null); if (!now || mine !== turn) return
  ports = ports.map(p => now.ports.find(n => n.folder === p.folder) || p); stale = false; list_.fill()
}
async function addFolder() {
  let r
  try { r = await ask('addFolder') } catch (e) { return note('This folder does not work', wrong(e.error, e.next)) }
  if (!r.folder) return
  await home(); const i = ports.findIndex(p => p.folder.toLowerCase() === r.folder.toLowerCase()); if (i >= 0) { sel = i; open(r.folder) }
}
const trouble = e => page('That did not work', t => [h('div.top', null, t), h('div.part', null, wrong(e.error, e.next))], [btn('Back to your ports', () => home(), 'go')])

// ---- 2. one port
let at = null
const ticks = a => ({ ace: !!a.p.aceOffer && (a.set.ace ?? a.p.aceTick), vise: !!a.p.offer && (a.set.vise ?? a.p.viseTick) }) // set: by the player
async function open(folder, keep) {
  const mine = ++turn; let p
  try { p = await ask('port', { folder, vise: keep?.picked }) } catch (e) { return trouble(e) }
  if (mine !== turn) return
  const here = p.ace !== 'none' || (p.vise !== 'none' && p.viseVersion !== null)
  const gone = keep?.gone || { ace: true, vise: false } // keep: the page as the player left it
  at = { p, out: keep?.out && here || false, memory: !!keep?.memory && p.memory, unknown: !!keep?.unknown && p.unknown.length > 0, files: false, here, set: keep?.set || {}, picked: keep?.picked }
  at.in = ticks(at); at.gone = { ace: gone.ace && p.ace !== 'none', vise: gone.vise && p.vise !== 'none' && p.viseList }
  back = () => home(false)
  const body = h('div'), tabs = h('div.tabs', { role: 'tablist' })
  page(p.name, t => [h('div.top', null, t), h('p.path', { style: 'margin:12px 0 14px' }, h('span', { style: 'margin-right:14px' }, p.folder), h('button.link', { style: "font-family:Archivo;font-size:13px", onclick: () => tell('open', { folder: p.folder }) }, 'Open folder')), tabs, body])
  at.body = body; at.tabs = tabs; at.turn = turn; show()
}
async function refresh() { // the same page with what is known now
  const a = at, mine = turn, p = await ask('port', { folder: a.p.folder, vise: a.picked }).catch(() => null)
  if (!p || mine !== turn || busy) return
  const on = document.activeElement, main = $('foot').contains(on) && on.classList.contains('go')
  a.p = p; a.in = ticks(a); if (!p.back) a.back = false
  await show(on?.dataset?.key); if (main && mine === turn) $('foot').querySelector('.go')?.focus()
}
const tick = (key, on, set, name, text, state, more = {}) => h('button.tick' + (more.sub ? '.sub' : ''), { role: 'checkbox', 'data-key': key, 'aria-checked': String(on), disabled: more.off, onclick: () => { set(!on); show(key) } }, h('i'), h('div', null, h('b', null, name), text && h('span', null, text)), state && h('em', null, state))
function aceLine(a, c) {
  const { p } = a, o = p.aceOffer, there = `${p.aceVersion} is here`
  if (!o) return tick('ace', false, () => {}, 'Ace ' + p.aceVersion, p.ace === 'newer' ? 'Newer than the one in this installer. It stays as it is.' : 'Newer than the one in this installer, but not complete. Get it from Ace\'s page, or take it out first.', p.ace === 'newer' ? 'up to date' : 'not complete', { off: true })
  const state = { none: 'not here yet', older: p.aceVersion && p.aceVersion !== o.version ? there : 'an older one is here', other: 'an unknown version is here', partly: 'not complete' }[p.ace] || (p.aceUpdate ? there : 'up to date')
  const text = (p.ace === 'other' ? 'The one that is here may be newer. ' : '') + (o.online ? `${o.label ? o.label + ', newer' : 'Newer'} than the one in this installer. ` : `Version of ${o.label}${p.preview ? ', preview' : ''}. `) + (p.ace === 'none' ? '' : o.online ? 'Your settings stay.' : 'Settings and saved things stay.')
  return tick('ace', c.ace, v => { c.ace = a.set.ace = v }, 'Ace ' + o.version, text, state)
}
function viseLine(a, c) {
  const { p } = a, o = p.offer, loads = 'Loads Ace into the game. ', off = p.vise === 'off', usable = off || p.vise === 'on'
  if (o) return tick('vise', c.vise, v => { c.vise = a.set.vise = v }, 'VISE ' + o.version, loads + o.why, usable ? `${p.viseVersion} is here${off ? ', switched off' : ''}` : { none: 'not here yet', old: 'too old', damaged: 'damaged' }[p.vise])
  if (usable) return tick('vise', false, () => {}, 'VISE ' + p.viseVersion, loads + (p.viseWhy || 'It is here and stays as it is.'), off ? 'switched off' : 'ready', { off: true })
  return tick('vise', false, () => {}, 'VISE ' + p.viseVersion, 'It is damaged, and I do not know this version. Repair it with its own installer.', 'damaged', { off: true })
}
async function show(focus) {
  const a = at, { p } = a, c = a.out ? a.gone : a.in
  a.tabs.replaceChildren(...[['Put in', false], ['Take out', true]].map(([n, o]) => h('button.tab' + (a.out === o ? '.on' : ''), { role: 'tab', 'data-key': n, 'aria-selected': String(a.out === o), disabled: o && !a.here, onclick: () => { a.out = o; a.files = a.back = false; show(n) } }, n)))
  const list = h('div'), more = h('div')
  if (a.back) list.append(h('p', { style: 'margin-left:14px' }, `VISE ${p.viseVersion} goes, and ${p.back.version} takes its place. Ace was tried in the game with VISE ${p.back.version} only. Newer ones should load it too, so this is only for when something does not work.`))
  else if (!a.out) {
    list.append(aceLine(a, c), viseLine(a, c))
    if (p.back) list.append(h('p.quiet', { style: 'margin:8px 0 0 14px' }, h('button.link', { 'data-key': 'back', onclick: () => { a.back = true; a.files = false; show('Put in') } }, `Go back to VISE ${p.back.version}, the one Ace was tried with`)))
    else if (p.noBack) list.append(h('p.quiet', { style: 'margin:8px 0 0 14px' }, p.noBack))
  } else {
    if (p.ace !== 'none') {
      list.append(tick('ace', c.ace, v => c.ace = v, 'Ace' + (p.aceVersion ? ' ' + p.aceVersion : ''), 'Only the files that belong to Ace.', ''))
      if (c.ace && p.memory) list.append(tick('memory', a.memory, v => a.memory = v, 'Also what Ace remembered', 'Your history, own outfits, patterns and settings.', '', { sub: true }))
      if (c.ace && p.unknown.length) list.append(tick('unknown', a.unknown, v => a.unknown = v, 'Also Ace files I do not know', p.unknown.join(', '), '', { sub: true }))
    }
    if (p.vise !== 'none') list.append(tick('vise', c.vise, v => c.vise = v, 'VISE' + (p.viseVersion ? ' ' + p.viseVersion : ''), p.viseList ? (p.mods.length ? 'These need it too: ' + p.mods.slice(0, 5).join(', ') + (p.mods.length > 5 ? ` and ${p.mods.length - 5} more` : '') + '.' : 'Nothing else here needs it.') : 'It has no usable list of its files, so it can only be removed with its own installer.', '', { off: !p.viseList }))
  }
  a.body.replaceChildren(...(p.supported || a.out ? [list] : []), more)
  if (focus) [...a.tabs.children, ...list.querySelectorAll('button')].find(b => b.dataset.key === focus)?.focus()

  const choice = a.back ? { out: false, ace: false, vise: true, back: true } : { out: a.out, ace: c.ace, vise: c.vise, memory: a.memory, unknown: a.unknown, aceVersion: p.aceOffer?.version, viseVersion: p.offer?.version }, mine = a.ask = (a.ask || 0) + 1
  const both = [choice.ace && 'Ace', choice.vise && 'VISE'].filter(Boolean).join(' and '), backBtn = btn('Back', () => a.back ? (a.back = false, show('back')) : home(false), 'none')
  const word = a.out ? 'Remove' : c.vise && !c.ace ? p.viseVerb : p.aceVerb
  const title = a.back ? 'Go back to VISE ' + p.back.version : !a.out && c.ace && c.vise && p.aceVerb !== p.viseVerb ? `${p.aceVerb} Ace, ${p.viseVerb.toLowerCase()} VISE` : `${word} ${both}`
  a.ready = null // the question before removing shows the plan for exactly these ticks, so it waits for it
  const main = (text, off) => btn(text, () => a.out ? sure() : work(choice), a.out ? 'bad' : 'go', { disabled: off })
  if (!p.supported && !a.out) { more.replaceChildren(h('div.part', null, wrong(p.name + ' is not supported.', p.notes.join(' ')))); return footer([backBtn]) }
  if (!both) {
    const newest = !a.out && ['current', 'newer'].includes(p.ace) && !p.aceOff && !p.aceUpdate && !p.viseUpdate, all = newest && p.vise === 'on', off = newest && p.vise === 'off'
    more.replaceChildren(all ? h('div.part', null, h('p.big', null, 'Everything is in place.'), h('p', null, `Start ${p.name} and press Home in the game to open Ace.`))
      : off ? h('div.part', null, h('p.big', null, 'Ace and VISE are up to date.'), p.viseNotes.map(s => h('p', null, s)))
        : h('div.part', null, h('p', null, a.out ? 'Choose what should go.' : 'Choose what should go in.'), !a.out && h('ul.notes', null, p.viseNotes.map(s => h('li', null, s)))))
    return footer([backBtn, !all && !off && main(word, true)])
  }
  footer([backBtn, main(title, a.out || !!p.open.length)])
  let plan
  try { plan = await ask('plan', { folder: p.folder, choice }) } catch (e) { plan = e }
  if (mine !== a.ask || a.turn !== turn) return
  if (plan.error) { more.replaceChildren(h('div.part', null, wrong(plan.error, plan.next))); return footer([backBtn, main(title, true)]) }
  a.ready = { plan, choice }; footer([backBtn, main(plan.title, !!p.open.length)])
  const n = [plan.fresh && count(plan.fresh, 'new file', 'new files'), plan.replaced && `${plan.replaced} replaced`, plan.removed && `${plan.removed} removed`].filter(Boolean).join(', ')
  const inside = p.aceOffer?.inside ? `If Ace does not arrive, Ace ${p.aceOffer.inside} is in this installer. ` : ''
  const files = h('div.files', { hidden: !a.files }, plan.files.map(f => h('div', null, h('s', null, f.do.padEnd(9, '\u00a0')), f.file)))
  more.replaceChildren(...[
    p.open.length ? h('div.part', null, wrong(p.open.join(' and ') + (p.open.length > 1 ? ' are running.' : ' is running.'), 'Close it first. I never close it for you.'), h('div.do', { style: 'margin:8px 0 0 28px' }, btn('Look again', () => open(p.folder, a)))) : null,
    h('ul.notes', null, plan.warns.map(w => h('li.warn', null, w)), [...p.notes, ...p.viseNotes, ...plan.says].map(s => h('li', null, s))),
    plan.fetchAce && !plan.fetch ? h('div.box', null, h('p', null, h('b', null, `Ace ${plan.fetchAce.version} comes from its page on GitHub`), `, ${plan.fetchAce.size}, and is checked before it is used. ${inside}`, h('button.link', { onclick: () => tell('link', { key: 'ace' }) }, 'See the page'))) : null,
    plan.fetch ? h('div.box', null, plan.fetchAce
      ? h('p', null, h('b', null, `Ace ${plan.fetchAce.version} and VISE ${plan.fetch.version} come from their pages on GitHub`), `, ${plan.fetchAce.size} and ${plan.fetch.size}, and are checked before they are used. ${inside}VISE is made by letilav0, free under the MIT licence.`)
      : h('p', null, h('b', null, 'VISE is made by letilav0'), `, free under the MIT licence. It comes from its official page on GitHub, ${plan.fetch.size}, and is checked before it is used. The file is VISE-Runner-Bundle-${plan.fetch.version}-windows-x64.zip.`),
      h('div.do', null, btn(plan.fetchAce ? 'I have the VISE ZIP' : 'I have the ZIP', pickZip), plan.fetchAce && btn('Ace\'s page', () => tell('link', { key: 'ace' }), 'none'), btn(plan.fetchAce ? 'VISE\'s page' : 'See the page', () => tell('link', { key: 'vise' }), 'none'), btn('Licence', () => help('Licences', 'vise'), 'none'))) : null,
    n ? h('p.quiet', { style: 'margin:14px 0 0 14px' }, n + (plan.fetch || plan.fetchAce ? `, and the files of ${[plan.fetchAce && 'Ace', plan.fetch && 'VISE'].filter(Boolean).join(' and ')}. ` : '. ') + (plan.replaced || plan.removed ? 'Copies are kept. ' : ''), h('button.link', { 'aria-expanded': String(a.files), onclick: e => { a.files = !a.files; files.hidden = !a.files; e.target.textContent = a.files ? 'Hide the list' : 'Show the list' } }, a.files ? 'Hide the list' : 'Show the list')) : null, files].filter(Boolean))
}
async function pickZip() {
  const a = at, want = a.back ? a.p.back.version : a.p.offer?.version; let r
  try { r = await ask('pickZip') } catch (e) { return note('Not this file', wrong(e.error, e.next)) }
  if (!r.version || at !== a || a.turn !== turn) return
  const other = text => note('Another version', h('p', null, `This is VISE ${r.version}. ${text}`))
  if (a.back && r.version !== want) return other(`To go back I need VISE ${want}: the file VISE-Runner-Bundle-${want}-windows-x64.zip.`)
  if (!a.back) { a.picked = r.version; a.set.vise = true }
  await refresh()
  if (!a.back && a.p.offer?.version !== r.version) { a.picked = undefined; other(`VISE ${a.p.viseVersion} is already here, so it stays.`) }
}
function note(name, ...body) { windowed(name, body, [btn('All right', shut)]) }
function windowed(name, body, buttons) {
  const from = document.activeElement
  $('ask').replaceChildren(h('div.window', { role: 'dialog', 'aria-modal': 'true', 'aria-label': name }, h('h2', null, name), body, h('div.do', null, buttons)))
  $('ask').hidden = false; $('ask').from = from; buttons[0].focus()
  for (const id of ['page', 'foot', 'bar']) $(id).inert = true
}
function shut() { if ($('ask').hidden) return; $('ask').hidden = true; for (const id of ['page', 'foot', 'bar']) $(id).inert = false; $('ask').from?.focus?.(); if (late) news() }
function sure() {
  const a = at; if (!a.ready) return
  const { plan, choice: c } = a.ready
  windowed(`${plan.title} from ${a.p.name}?`, [h('p', null, `${count(plan.removed, 'file goes', 'files go')}. Copies are kept in the installer's backups.`),
    h('ul.notes', { style: 'margin-left:-14px' }, plan.warns.map(w => h('li.warn', null, w)), c.ace && a.p.memory && h('li', null, c.memory ? 'What Ace remembered goes too.' : 'What Ace remembered stays.'))],
    [btn('Keep it', shut, 'none'), btn(plan.title, () => { shut(); work(c) }, 'bad')])
}

// ---- 3. working, and how it went
async function work(choice) {
  const { p } = at, ramp = h('p', { id: 'ramp', 'aria-hidden': 'true' }), text = h('p.big', { role: 'status' }, 'Looking at the folder'), small = h('p.quiet'); let frac = 0
  busy = true; back = null
  page('Working', t => [h('div.top', null, t), ramp, text, small], [])
  $('foot').replaceChildren()
  const N = 48, draw = () => { ramp.replaceChildren([...Array(N)].map((_, i) => { const d = frac * N - i; return d >= 1 ? '6' : d > 0 ? RAMP[1 + Math.floor(Math.random() * 10)] : '' }).join(''), h('s', null, '.'.repeat(Math.max(0, N - Math.ceil(frac * N))))) }
  draw(); const timer = setInterval(() => { if (effects()) draw() }, 160)
  onProgress = m => {
    frac = m.of ? Math.min(1, m.n / m.of) : 0; text.textContent = m.text; const load = m.text.startsWith('Downloading')
    small.textContent = load ? `${(m.n / 1048576).toFixed(1)} of ${(m.of / 1048576).toFixed(1)} MB` : 'Do not start the game now.'
    if (load !== !!$('stop')) $('foot').replaceChildren(h('span.gap'), ...(load ? [btn('Stop', () => tell('stop'), 'none', { id: 'stop' })] : [])); draw()
  }
  let r
  try { r = await ask('run', { folder: p.folder, choice }) } catch (e) { r = { ok: false, error: e.error, errorNext: e.next, takenBack: true, done: [], next: [], stays: [], problems: [] } }
  clearInterval(timer); onProgress = null; busy = false; if (late) news(); result(r, choice)
}
function result(r, choice) {
  const old = at, { p } = old, part = (name, l, big) => l.length ? h('div.part', null, name && h('b', null, name), l.map(x => h(big ? 'p.big' : 'p', null, x))) : null
  const kept = r.backup ? h('p.part.quiet', null, 'The old files are kept in the backups. ', h('button.link', { onclick: () => tell('open', { backup: r.backup }) }, 'Open them')) : null
  if (r.ok) { ripple(.5, .5, 1); stale = true }
  back = () => home()
  page(r.ok ? 'Done' : 'That did not work', t => [h('div.top', null, t), ...(r.ok
    ? [part('', r.done, true), part('What now', r.next), part('Good to know', [...r.stays, ...r.problems]), kept]
    : [h('div.part', null, wrong(r.error, r.errorNext)), h('p.part', { style: 'color:#fff' }, r.takenBack ? 'Your port is as it was before.' : 'Not everything could be put back. The copies are in the backups.'), part('', r.problems), kept])],
    r.ok ? [btn('Back to your ports', () => home(), 'none'), btn('Close', () => tell('close'), 'go')] : [btn('Back', () => open(p.folder, { ...old, out: choice.out }), r.again === false && !r.useInside ? 'go' : 'none'),
      r.again !== false && btn('Try again', () => work(choice), r.useInside ? '' : 'go'), r.useInside && btn('Use Ace ' + r.useInside, () => work({ ...choice, aceVersion: r.useInside }), 'go')])
}

// ---- 4. help
const LICENCES = [['ace', 'Ace'], ['gpl', 'GPL 3'], ['vise', 'VISE'], ['fonts', 'Fonts'], ['installer', 'Installer']]
function help(tab = 'Where it looks', licence = 'ace') {
  if (busy) return
  const from = back, last = at; back = () => { last && from ? open(last.p.folder, last) : home(!ports.length) }
  const body = h('div.help'), tabs = h('div.tabs', { role: 'tablist' })
  const draw = async (name, focus) => {
    tabs.replaceChildren(...['Where it looks', 'Backups', 'Credits', 'Licences'].map(n => h('button.tab' + (n === name ? '.on' : ''), { role: 'tab', 'aria-selected': String(n === name), onclick: () => draw(n, true) }, n)))
    if (focus) tabs.querySelector('.on').focus()
    const H = t => h('h2', null, t), P = (...k) => h('p', null, ...k)
    if (name === 'Where it looks') body.replaceChildren(
      H('To find your ports'), P('In the settings of the launchers, in the port that is running, and in Desktop, Downloads, Documents, Programs and folders like C:\\Games. It only reads there and changes nothing. Your saves are never opened or changed.'),
      H('In a port'), P('Ace goes into its folder plugins, VISE beside the port\'s program. Besides that the installer only writes into its own folder, AppData\\Local\\Ace\\Installer. No administrator rights are needed.'),
      H('On the internet'), P('It asks GitHub for new versions of Ace and VISE and sends nothing about you. Files are only downloaded when you press the button for it.'))
    if (name === 'Backups') {
      const p = P(''); body.replaceChildren(H('Copies of everything'), P('Before a file is replaced or removed, a copy goes into the installer\'s own folder, with a list of where it was. If something fails halfway, everything is put back by itself.'), P('To undo something later, copy the files back by hand. The list says where each one belongs.'), p, h('div', { style: 'margin-top:14px' }, btn('Open the backups', () => tell('open', { backups: true }))))
      const b = await ask('backups').catch(() => null); if (b) p.textContent = b.count ? `${count(b.count, 'backup', 'backups')} so far, ${b.size}. You can delete old ones there.` : 'There are none yet.'
    }
    if (name === 'Credits') body.replaceChildren(
      H('Ace'), P('Based on Save Garage by NotHGM (', link('https://github.com/NotHGM/save-garage', 'garage'), '). Ace is a modified version, not the official one. NotHGM does not make, check or support it.'), P('With data and work from KLVS and Z-ROX, VANTA / Modmee Character Editor, VICEHOOK and VISE.'),
      H('VISE'), P('By letilav0, MIT licence (', link('https://github.com/letilav0/VISE', 'viseHome'), '). It loads Ace into the game.'),
      H('This installer'), P('It and Ace are under the GNU General Public License 3. The source is at ', link('https://github.com/sixsden/ace', 'aceHome'), '.'), P('Letters in Archivo and JetBrains Mono, under the Open Font License.'), P('The program is not signed, so Windows may warn about an unknown publisher when you start it. Then press More info and Run anyway.'),
      P('Made by fans. Not made or approved by Rockstar Games or Take-Two Interactive.'))
    if (name === 'Licences') {
      const pre = h('pre', { tabindex: 0 }), pick = h('div.pick')
      const read = async key => { pick.replaceChildren(...LICENCES.map(([k, n]) => btn(n, () => { read(k).then(() => pick.querySelector('.on').focus()) }, 'none' + (k === key ? '.on' : '')))); pre.textContent = await fetch(`licences/${key}.txt`).then(r => r.text()).catch(() => 'This text could not be read.'); pre.scrollTop = 0 }
      body.replaceChildren(pick, pre); read(licence)
    }
  }
  page('Help', t => [h('div.top', null, t), h('div', { style: 'height:14px' }), tabs, body], [btn('Back', () => back(), 'go')])
  $('foot').firstChild.remove(); draw(tab)
}

// ---- keys, window, start
addEventListener('keydown', e => {
  if (!$('ask').hidden) {
    if (e.key === 'Escape') shut()
    if (e.key === 'Tab') { const b = [...$('ask').querySelectorAll('button')], i = b.indexOf(document.activeElement); e.preventDefault(); b[(i + (e.shiftKey ? -1 : 1) + b.length) % b.length].focus() }
  } else if (e.key === 'Escape' && back && !busy) back()
})
for (const id of ['bar', 'strip']) $(id).addEventListener('pointerdown', e => { if (e.button === 0 && !e.target.closest('button')) tell('drag') })
$('min').onclick = () => tell('minimize'); $('quit').onclick = () => busy ? note('Still working', h('p', null, 'It is done in a moment. Then you can close this.')) : tell('close')
addEventListener('contextmenu', e => e.preventDefault())
ask('start').then(i => {
  info = i; if (!i.effects) document.documentElement.classList.add('calm')
  $('label').append(h('b', null, i.preview ? 'Installer, preview' : 'Installer'), h('br'), `Ace ${i.version}, ${i.label}`)
  if (i.recovered) note(i.recoveredOk ? 'About last time' : 'Something is left over', h('p', { style: 'white-space:pre-line' }, i.recovered))
  home()
  ask('news').then(n => { info.newer = n.installer; if (n.changed || n.installer) news() }).catch(() => {})
}).catch(e => trouble(e))
