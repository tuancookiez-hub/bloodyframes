// The files in media/: what they are, how they look and sound, where the scene names them, and what it names that is not there.
'use strict'

/// `version` goes up with every change in the folder.
const shelf = { version: 0, stale: true, known: new Map(), playing: null }

const KINDS = [['picture', 'pictures'], ['clip', 'clips'], ['sound', 'sounds'], ['captions', 'captions'], ['animation', 'animations'], ['font', 'fonts'], ['model', '3D models'], ['shader', 'shaders'], ['text', 'texts'], ['other', 'other files']]

function takeMedia(version) {
  if (version === shelf.version) return
  shelf.version = version
  shelf.stale = true
  waves.again()
  if (dock.isOpen('media')) showMedia()
}

/// The folder or the texts have changed.
function mediaChanged() { shelf.stale = true; if (dock.isOpen('media')) showMedia() }

async function showMedia() {
  if (!shelf.stale) return
  shelf.stale = false
  const reply = await call('/media')
  if (!reply || !reply.ok) { $('files').replaceChildren(el('p', { className: 'quiet' }, await reason(reply))); return }
  const { files: list, missing } = await reply.json()
  const known = new Map()
  for (const f of list) {
    const before = shelf.known.get(f.name)
    // What has not changed keeps its place on the page, with all that was found out about it.
    const entry = before?.mark === f.mark ? before : { name: f.name, mark: f.mark, kind: f.kind, size: f.size, row: null }
    entry.uses = f.uses
    known.set(f.name, entry)
  }
  shelf.known = known
  shelf.missing = missing
  layMedia()
}

function layMedia() {
  const parts = []
  if (shelf.missing.length) parts.push(el('h3', { className: 'bad' }, 'not there'), el('ul', { className: 'missing' }, ...shelf.missing.map((m) => el('li', {}, el('b', {}, m.name), usesOf(m.uses)))))
  for (const [kind, title] of KINDS) {
    const some = [...shelf.known.values()].filter((f) => (f.facts?.kind ?? f.kind) === kind).sort((a, b) => a.name.localeCompare(b.name, undefined, { numeric: true }))
    if (some.length) parts.push(el('h3', {}, title), el('ul', {}, ...some.map((f) => rowOf(f))))
  }
  if (!parts.length) parts.push(el('p', { className: 'quiet' }, 'Nothing is in media/ yet. Put fonts, pictures, clips and sounds there.'))
  $('files').replaceChildren(...parts)
}

/// Where a file is named. A click shows the line.
function usesOf(uses, none = '') {
  const box = el('p', { className: 'uses' })
  for (const [file, line] of uses.slice(0, 6)) box.append(el('button', { onclick: () => { dock.open('text'); showFile(file, line) } }, `${file.replace('media/', '')}:${line}`))
  if (uses.length > 6) box.append(`and ${uses.length - 6} more`)
  if (!uses.length && none) box.append(none)
  return box
}

function sizeText(n) { return n < 1000 ? `${n} bytes` : n < 1e6 ? `${(n / 1e3).toFixed(n < 1e4 ? 1 : 0)} KB` : `${(n / 1e6).toFixed(n < 1e7 ? 1 : 0)} MB` }
const secondsText = (s) => (s < 60 ? `${s.toFixed(s < 10 ? 2 : 1)} s` : `${Math.floor(s / 60)}:${two(Math.floor(s % 60))}`)

function factsText(f) {
  const x = f.facts ?? {}, out = []
  if (x.family) out.push(x.family, `${x.light}${x.heavy !== x.light ? ` to ${x.heavy}` : ''}${x.italic ? ' italic' : ''}`)
  if (x.width) out.push(`${Math.round(x.width)} x ${Math.round(x.height)}`)
  if (x.count !== undefined) out.push(`${x.count} ${x.count === 1 ? 'caption' : 'captions'}`)
  if (x.seconds) out.push(secondsText(x.seconds))
  if (x.fps) out.push(`${+x.fps.toFixed(2)} fps`)
  if (x.rate) out.push(`${+(x.rate / 1000).toFixed(1)} kHz ${x.channels === 1 ? 'mono' : 'stereo'}`)
  else if (f.kind === 'clip' && x.width) out.push('no sound')
  return [...out, sizeText(f.size)].join(', ')
}

const inView = new IntersectionObserver((list) => {
  for (const { target, isIntersecting } of list) if (isIntersecting) { inView.unobserve(target); examine(target.entry) }
}, { root: $('files'), rootMargin: '200px' })

function rowOf(f) {
  if (!f.row) {
    const look = el('button', { className: `look ${f.kind}` }, f.kind === 'sound' || f.kind === 'clip' ? el('canvas') : '', el('span', {}, f.name.slice(f.name.lastIndexOf('.') + 1)))
    const open = ['captions', 'text', 'shader'].includes(f.kind)
    f.row = el('li', { className: 'file', draggable: true, entry: f }, look, el('div', {}, el('b', { title: `${f.name}. Drag it into the text to write its name` }, f.name), el('p', { className: 'facts' }), el('p', { className: 'uses' })))
    f.row.addEventListener('dragstart', (e) => e.dataTransfer.setData('text/plain', f.name))
    if (open) { look.title = 'Open as text'; look.onclick = () => { dock.open('text'); showFile(`media/${f.name}`) } }
    if (f.kind === 'sound') { look.title = 'Listen from here'; look.onclick = (e) => listenTo(f, e) }
    if (f.kind === 'clip') { look.title = 'Move over it to look through it'; look.onpointermove = (e) => { const b = look.getBoundingClientRect(); lookAt(f, clamp((e.clientX - b.left) / b.width, 0, 1)) } }
    inView.observe(f.row)
  }
  f.row.querySelector('.facts').textContent = f.facts?.problem ?? factsText(f)
  f.row.querySelector('.facts').classList.toggle('bad', !!f.facts?.problem)
  const deep = f.kind === 'font' && f.name.includes('/')
  f.row.querySelector('.uses').replaceWith(usesOf(f.uses, deep ? 'Fonts are only found directly in media/' : 'not named in the scene'))
  return f.row
}

/// Finds out what is not known yet of a file that has come into view.
function examine(f) {
  const query = `name=${encodeURIComponent(f.name)}`
  errands.add(async () => {
    const reply = await call(`/about?${query}`)
    if (!reply || !reply.ok) return
    f.facts = await reply.json()
    // A JSON file can turn out to be captions or an animation.
    if (f.facts.kind && f.facts.kind !== f.kind && shelf.known.get(f.name) === f) layMedia(); else rowOf(f)
    if (f.facts.first) f.row.querySelector('.look span').replaceWith(el('q', {}, f.facts.first))
    if (f.facts.problem) return
    if (f.kind === 'sound') { const wave = await call(`/wave?${query}`); if (wave && wave.ok) { f.wave = new Uint8Array(await wave.arrayBuffer()); drawSound(f) } }
    else if (f.kind === 'clip') await lookAt(f, 0.5)
    else if (f.kind === 'picture' || f.kind === 'font' || f.facts.kind === 'animation') {
      const picture = await call(`/look?${query}&w=480`)
      if (!picture || !picture.ok) return
      const src = URL.createObjectURL(await picture.blob())
      f.row.querySelector('.look').replaceChildren(el('img', { src, alt: '', draggable: false, onload: () => URL.revokeObjectURL(src) }))
    }
  })
}

/// A clip at a part of its length. Only the last place asked for is drawn.
async function lookAt(f, part) {
  f.want = part
  if (f.looking || !f.facts?.seconds) return
  f.looking = true
  while (f.want !== null) {
    const at = f.want
    f.want = null
    const reply = await call(`/look?name=${encodeURIComponent(f.name)}&w=480&at=${Math.round(clamp(at * f.facts.seconds, 0, f.facts.seconds - 0.06) * 1000)}`)
    const picture = reply && reply.ok ? await createImageBitmap(await reply.blob()).catch(() => null) : null
    if (!picture) break
    const c = f.row.querySelector('canvas')
    c.width = picture.width
    c.height = picture.height
    c.getContext('2d').drawImage(picture, 0, 0)
    f.row.querySelector('.look span')?.remove()
    f.row.querySelector('.look').style.setProperty('--at', `${at * 100}%`)
  }
  f.looking = false
}

function drawSound(f) {
  const c = f.row.querySelector('canvas')
  if (!f.wave || !c.clientWidth) return
  f.row.querySelector('.look span')?.remove()
  const { pen, w, h } = fitCanvas(c), all = f.wave.length / waves.RATE
  pen.fillStyle = paint.quiet
  for (let x = 0; x < w; x += 2) { const high = Math.max(loudest(f.wave, (x / w) * all, ((x + 2) / w) * all) * h, 1); pen.fillRect(x, (h - high) / 2, 1, high) }
}
const drawSounds = () => { for (const f of shelf.known.values()) if (f.wave && f.row?.isConnected) drawSound(f) }
new ResizeObserver(drawSounds).observe($('files'))
document.addEventListener('look', drawSounds)

/// Plays a sound file from where it was clicked. Another click stops it.
async function listenTo(f, e) {
  const same = shelf.playing?.f === f
  hush()
  if (same || !f.facts?.seconds) return
  pause()
  const look = f.row.querySelector('.look'), b = look.getBoundingClientRect()
  const from = e.detail ? clamp((e.clientX - b.left) / b.width, 0, 0.99) * f.facts.seconds : 0
  const mine = shelf.playing = { f }
  look.classList.add('playing')
  const reply = await call(`/listen?name=${encodeURIComponent(f.name)}&from=${Math.round(from * 1000)}`)
  const context = sound.ready()
  await context.resume()
  const buffer = reply && reply.ok ? await context.decodeAudioData(await reply.arrayBuffer()).catch(() => null) : null
  if (shelf.playing !== mine) return
  if (!buffer) { hush(); toast(`${f.name} cannot be played`); return }
  const node = mine.node = context.createBufferSource()
  node.buffer = buffer
  node.connect(sound.gain)
  node.onended = () => { if (shelf.playing === mine) hush() }
  node.start()
  const began = context.currentTime
  const show = () => { if (shelf.playing !== mine) return; look.style.setProperty('--at', `${((from + context.currentTime - began) / f.facts.seconds) * 100}%`); requestAnimationFrame(show) }
  show()
}

function hush() {
  const p = shelf.playing
  shelf.playing = null
  if (!p) return
  p.node?.stop()
  p.f.row.querySelector('.look').classList.remove('playing')
}

$('tiles').addEventListener('click', () => {
  const on = $('files').classList.toggle('large')
  $('tiles').setAttribute('aria-pressed', on)
  memory.set('large', on)
  drawSounds()
})
$('files').classList.toggle('large', memory.get('large', false))
$('tiles').setAttribute('aria-pressed', memory.get('large', false))
