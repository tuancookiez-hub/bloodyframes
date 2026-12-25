// The time line: a ruler, small pictures of the film, its scenes and its sounds.
'use strict'

const tracks = $('tracks')

/// The part of the film in view, in seconds. `span` 0 is all of it.
const lens = { from: 0, span: 0 }
const spanOf = () => lens.span || length()
const across = () => tracks.clientWidth
const xOf = (t) => ((t - lens.from) / spanOf()) * across()
const tAt = (x) => lens.from + (x / across()) * spanOf()

/// What has to be drawn again at the next tick, and whether the pointer moves the time.
const line = { stale: true, scrubbing: false, scenes: [], sounds: [], tracks: '', frame: -1 }
const redraw = () => { line.stale = true }
document.addEventListener('look', redraw)

// ---- zoom

/// Shows so many times less of the film, with second `t` staying where it is.
function zoomLine(by, x = null) {
  if (!scene) return
  const all = length()
  if (x === null) { x = xOf(position()); if (x < 0 || x > across()) x = across() / 2 }
  const t = tAt(x)
  const span = clamp(spanOf() / by, Math.min(all, 12 / scene.fps), all)
  lens.span = span > all * 0.999 ? 0 : span
  moveLine(t - (x / across()) * spanOf())
}

function moveLine(from) {
  lens.from = lens.span ? clamp(from, 0, length() - lens.span) : 0
  place.set({ lens })
  redraw()
}

function wholeLine() { lens.span = 0; moveLine(0) }

/// Turns the page when the time has left the view.
function keepInView(f) {
  if (!lens.span || line.scrubbing) return
  const t = f / scene.fps
  if (t < lens.from || t > lens.from + lens.span * 0.97) moveLine(t - lens.span * 0.08)
}

// ---- small pictures

/// Small pictures by frame. Those from before a change stay until there are new ones, so that nothing flickers.
const thumbs = {
  all: new Map(), wanted: [], busy: 0,
  MOST: 700,

  /// In pixels of the picture: as large as the largest place needs them, on an ordinary screen and a fine one.
  size() { return scene.width >= scene.height ? 192 : Math.max(Math.round((192 * scene.width) / scene.height), 16) },

  fresh(f) { return this.all.get(f)?.film === film },

  /// Frames to have, the most urgent first.
  want(list) { this.wanted = list.filter((f) => !this.fresh(f)); pump() },

  next() {
    if (!this.wanted.length || document.hidden) return
    const most = clock.playing ? 1 : Math.max(hands - 1, 1)
    while (this.busy < most && this.wanted.length) this.fetch(this.wanted.shift())
  },

  async fetch(f) {
    if (this.fresh(f) || broken.has(f)) return
    const mine = film
    this.busy++
    const reply = await call(`/frame?film=${mine}&n=${f}&w=${this.size()}&small=1`)
    const picture = reply && reply.ok ? await reply.blob().then((b) => createImageBitmap(b)).catch(() => null) : null
    this.busy--
    if (picture && mine === film) this.keep(f, picture)
    pump()
  },

  /// Frames that are drawn anyway give their small pictures for nothing.
  async take(f, picture) {
    const at = this.wanted.indexOf(f)
    if (at < 0) return
    this.wanted.splice(at, 1)
    const mine = film, wide = this.size()
    const small = await createImageBitmap(picture, { resizeWidth: wide, resizeHeight: Math.max(Math.round((wide * scene.height) / scene.width), 1), resizeQuality: 'medium' }).catch(() => null)
    if (small && mine === film) this.keep(f, small)
  },

  keep(f, picture) {
    this.all.get(f)?.picture.close()
    this.all.delete(f)
    this.all.set(f, { film, picture })
    for (const [old, t] of this.all) { if (this.all.size <= this.MOST) break; t.picture.close(); this.all.delete(old) }
    redraw()
    if (peek.frame === f) peek.draw()
  },

  /// The picture nearest to `f` that is less than `reach` frames away.
  nearest(f, reach) {
    let best = this.all.get(f), off = reach
    if (!best) for (const [n, t] of this.all) if (Math.abs(n - f) < off) { best = t; off = Math.abs(n - f) }
    return best?.picture
  },
}

const STEPS = [1, 2, 3, 4, 6, 8, 12]
/// Frames from one small picture to the next: as many as fit without a gap.
function stripStep(per) {
  let step = 1
  for (let k = 1; k < 1e7; k *= 16) for (const s of STEPS) { if (s * k > per) return step; step = s * k }
  return step
}

function drawStrip() {
  const { pen, w, h } = fitCanvas($('strip'))
  const tall = h, wide = (tall * scene.width) / scene.height
  const perFrame = w / (spanOf() * scene.fps)
  const step = stripStep(wide / perFrame)
  const first = Math.floor((lens.from * scene.fps) / step), last = Math.ceil(((lens.from + spanOf()) * scene.fps) / step)
  const head = now(), want = []
  for (let k = first; k < last; k++) {
    if (k * step >= scene.frames) break
    const f = Math.min(k * step + (step >> 1), scene.frames - 1)
    const x = xOf((k * step) / scene.fps), room = Math.min(step * perFrame, wide)
    want.push(f)
    const picture = thumbs.nearest(f, step)
    if (!picture) { pen.fillStyle = paint.raised; pen.fillRect(x, 0, room - 1, tall); continue }
    // Cut at the sides to what there is room for.
    const cut = (picture.width * room) / wide
    pen.drawImage(picture, (picture.width - cut) / 2, 0, cut, picture.height, x, 0, room - 1, tall)
  }
  thumbs.want(want.sort((a, b) => Math.abs(a - head) - Math.abs(b - head)))
}

// ---- ruler

/// Seconds between two marks with a number, for marks at least `room` pixels apart, and into how many parts that is divided.
function rulerStep(room) {
  const fps = scene.fps, per = across() / spanOf()
  const frames = [[1, 1], [2, 2], [5, 5], [10, 10]].filter(([n]) => n < fps).map(([n, parts]) => [n / fps, parts])
  const seconds = [[0.5, 5], [1, 5], [2, 4], [5, 5], [10, 5], [15, 3], [30, 6], [60, 6], [120, 4], [300, 5], [600, 5], [1800, 6], [3600, 6]]
  return [...frames, ...seconds].find(([s]) => s * per >= room) ?? [7200, 4]
}

function drawRuler() {
  const { pen, w, h } = fitCanvas($('ruler'))
  const [every, parts] = rulerStep(62)
  pen.font = `11px ${getComputedStyle(document.body).fontFamily}`
  pen.textBaseline = 'top'
  const small = every / parts
  for (let i = Math.floor(lens.from / small); i * small <= lens.from + spanOf(); i++) {
    if (i < 0) continue
    const t = i * small, x = Math.round(xOf(t)) + 0.5, named = i % parts === 0
    if (x > w) break
    pen.strokeStyle = named ? paint.mark : paint.line
    pen.beginPath()
    pen.moveTo(x, named ? 0 : h - 6)
    pen.lineTo(x, h)
    pen.stroke()
    if (!named || w - x < 26) continue
    // Counted from the first frame of the second, which 29.97 frames a second do not begin with.
    const s = Math.floor(t + 1e-6), rest = every < 1 ? Math.round(t * scene.fps) - Math.ceil(s * scene.fps - 1e-4) : 0
    pen.fillStyle = rest ? paint.mark : paint.quiet
    pen.fillText(every < 1 && rest ? `+${rest}` : `${Math.floor(s / 60)}:${two(s % 60)}`, x + 4, 2)
  }
}

// ---- scenes and sounds

/// Puts bars in as few rows as they need without covering each other.
function rowsOf(list) {
  const ends = []
  for (const b of list) {
    let row = ends.findIndex((end) => end <= b.from + 1e-6)
    if (row < 0) row = ends.push(0) - 1
    ends[row] = b.to
    b.row = row
  }
  return ends.length
}

const barOf = (name, title) => el('div', { className: 'bar', title }, el('span', {}, name))

/// Bars for the scenes. Where two overlap, both show it.
function layScenes() {
  const at = (f) => f / scene.fps
  line.scenes = scene.scenes.map((s, n) => {
    const b = { from: at(s.start), to: at(s.end), el: barOf(s.name, `${s.name}: ${time(at(s.start))} to ${time(at(s.end))}, ${s.end - s.start} frames. A double click plays only this scene`), scene: s }
    b.overs = scene.scenes.filter((o, k) => k !== n && o.start < s.end && o.end > s.start).map((o) => ({ from: at(Math.max(o.start, s.start)), to: at(Math.min(o.end, s.end)), el: el('i', { className: 'over' }) }))
    b.el.append(...b.overs.map((o) => o.el))
    return b
  })
  const n = rowsOf(line.scenes)
  $('scenes').style.height = `${n * 26}px`
  $('scenes').replaceChildren(...line.scenes.map((b) => { b.el.style.top = `${b.row * 26}px`; return b.el }))
  line.frame = -1
  redraw()
}

const SOUND_ROW = 32
function laySounds(list) {
  const key = JSON.stringify([list, length()])
  if (key === line.tracks || !scene) return
  line.tracks = key
  line.sounds = list.map((t) => ({ from: t.start, to: t.end, track: t, el: barOf(t.file, `${t.file}: ${time(t.start)} to ${time(t.end)}${t.gain ? `, ${t.gain > 0 ? '+' : ''}${t.gain} dB` : ''}`) }))
  const n = rowsOf(line.sounds)
  for (const b of line.sounds) { b.el.style.top = `${b.row * SOUND_ROW}px`; b.el.classList.toggle('voice', b.track.voice); waves.want(b.track.file) }
  $('sounds').style.height = `${n * SOUND_ROW}px`
  $('sounds').replaceChildren($('waves'), ...line.sounds.map((b) => b.el))
  $('mix').hidden = line.sounds.length < 2 || !mix
  redraw()
}

/// The loudest sample of each hundredth of a second, from 0 to 255, by file.
const waves = {
  RATE: 100, all: new Map(), asked: new Map(),

  /// Asks again after every change in the media folder. The program only looks at a file again when that has changed.
  want(file) {
    if (this.asked.get(file) === shelf.version) return
    this.asked.set(file, shelf.version)
    errands.add(async () => {
      const reply = await call(`/wave?name=${encodeURIComponent(file)}`)
      if (!reply || !reply.ok) return
      this.all.set(file, new Uint8Array(await reply.arrayBuffer()))
      redraw()
    })
  },

  again() { for (const b of line.sounds) this.want(b.track.file) },
}

/// The loudest of `wave` from second `a` to second `b`, from 0 to 1.
function loudest(wave, a, b) {
  let top = 0
  const from = Math.max(Math.floor(a * waves.RATE), 0), to = Math.min(Math.max(Math.ceil(b * waves.RATE), from + 1), wave.length)
  for (let i = from; i < to; i++) if (wave[i] > top) top = wave[i]
  return top / 255
}

function drawWaves() {
  if (!line.sounds.length) return
  const { pen, w } = fitCanvas($('waves'))
  const per = spanOf() / w
  for (const { from, to, row, track: t } of line.sounds) {
    const wave = waves.all.get(t.file)
    if (!wave) continue
    const end = wave.length / waves.RATE, gain = 10 ** (t.gain / 20), middle = row * SOUND_ROW + SOUND_ROW / 2, half = SOUND_ROW / 2 - 3
    pen.fillStyle = t.voice ? paint.sand : paint.quiet
    for (let x = Math.max(Math.floor(xOf(from)), 0), last = Math.min(xOf(to), w); x < last; x++) {
      const s = Math.max(tAt(x), from)
      let at = t.offset + (s - from) * t.rate
      if (t.loop && end > t.offset) at = t.offset + ((at - t.offset) % (end - t.offset))
      if (at >= end) break
      const fade = Math.min(t.fadeIn ? (s - from) / t.fadeIn : 1, t.fadeOut ? (to - s) / t.fadeOut : 1, 1)
      const high = Math.max(Math.min(loudest(wave, at, at + per * t.rate) * gain * fade, 1) * half, 0.5)
      pen.fillRect(x, middle - high, 1, high * 2)
    }
  }
}

/// The wave of everything together, once it is mixed.
let mix = null
function heardMix(buffer) {
  mix = null
  if (buffer) {
    const each = buffer.sampleRate / waves.RATE, sides = [...Array(buffer.numberOfChannels).keys()].map((n) => buffer.getChannelData(n))
    mix = new Uint8Array(Math.ceil(buffer.length / each))
    for (let i = 0; i < mix.length; i++) {
      let top = 0
      for (const d of sides) for (let k = Math.floor(i * each), to = Math.min(Math.floor((i + 1) * each), d.length); k < to; k += 2) { const v = Math.abs(d[k]); if (v > top) top = v }
      mix[i] = Math.min(top, 1) * 255
    }
  }
  $('mix').hidden = line.sounds.length < 2 || !mix
  redraw()
}

function drawMix() {
  const c = $('mix')
  if (c.hidden) return
  const { pen, w, h } = fitCanvas(c)
  pen.fillStyle = paint.red
  for (let x = 0; x < w; x++) {
    const high = Math.max(loudest(mix, tAt(x), tAt(x + 1)) * h, 1)
    pen.fillRect(x, (h - high) / 2, 1, high)
  }
}

// ---- drawing it all

/// Puts a bar where it belongs. What is out of view is cut off, so that its name stays readable. The name needs `room` pixels.
function placeBar({ el: e, from, to }, room) {
  const w = across(), a = Math.max(xOf(from), -6), b = Math.min(xOf(to), w + 6)
  e.hidden = b <= 0 || a >= w || b - a < 0.5
  if (e.hidden) return a
  e.style.left = `${a}px`
  e.style.width = `${Math.max(b - a - 1, 2)}px`
  e.classList.toggle('thin', b - a < room)
  return a
}

function layLine() {
  line.stale = false
  if (!scene || !across()) return
  drawRuler()
  drawStrip()
  for (const b of line.scenes) {
    const from = placeBar(b, 36)
    for (const o of b.overs) { o.el.style.left = `${xOf(o.from) - from}px`; o.el.style.width = `${xOf(o.to) - xOf(o.from)}px` }
  }
  // Its wave is worth more than half a name on top of it.
  for (const b of line.sounds) placeBar(b, 110)
  drawWaves()
  drawMix()
  placeFlags()
  showPiece()
  drawMap()
  placeHead(now())
}

function placeHead(f) {
  const per = across() / (spanOf() * scene.fps), x = xOf(f / scene.fps)
  const head = $('head')
  head.hidden = x < -per || x > across()
  head.style.transform = `translateX(${x}px)`
  // Close up, the head is as wide as its frame.
  head.style.setProperty('--wide', `${Math.max(per, 2)}px`)
  $('overview').style.setProperty('--at', `${(f / scene.frames) * 100}%`)
}

/// At every tick: `f` is the frame on screen.
function showLine(f) {
  if (f !== line.frame) {
    line.frame = f
    keepInView(f)
    tracks.setAttribute('aria-valuemax', scene.frames - 1)
    tracks.setAttribute('aria-valuenow', f)
    tracks.setAttribute('aria-valuetext', time(f / scene.fps))
    for (const b of line.scenes) b.el.classList.toggle('now', f >= b.scene.start && f < b.scene.end)
    if (!line.stale) placeHead(f)
  }
  if (line.stale) layLine()
}

new ResizeObserver(redraw).observe(tracks)
new ResizeObserver(redraw).observe($('strip'))

// ---- the part that plays

function showPiece() {
  const p = clock.piece, band = $('piece-band')
  band.hidden = !p
  $('piece').hidden = !p
  $('part').querySelector('[value=piece]')?.toggleAttribute('hidden', !p)
  if (!p && $('part').value === 'piece') $('part').value = '0-0'
  if (!p) return
  const from = xOf(p.from / scene.fps), to = xOf(p.to / scene.fps)
  band.style.left = `${from}px`
  band.style.width = `${to - from}px`
  $('piece').textContent = `${time(p.from / scene.fps)} to ${time(p.to / scene.fps)}`
}

const markFrom = () => { const f = now(); setPiece(f, Math.max(clock.piece?.to ?? scene.frames, f + 1)) }
const markTo = () => { const f = now(); setPiece(Math.min(clock.piece?.from ?? 0, f), f + 1) }
function pieceOfScene(f = now()) {
  const s = scene.scenes.findLast((x) => f >= x.start && f < x.end)
  if (s) setPiece(s.start, s.end)
}

// ---- the pointer

/// The frame under the pointer, and the edge between two frames that is nearest to it.
const pointed = (e) => tAt(e.clientX - tracks.getBoundingClientRect().left) * scene.fps
const frameUnder = (e) => clamp(Math.floor(pointed(e)), 0, scene.frames - 1)
const edgeUnder = (e) => clamp(Math.round(pointed(e)), 0, scene.frames)

/// Moves the view along when the pointer pulls at its end.
function pullLine(e) {
  const b = tracks.getBoundingClientRect(), over = e.clientX < b.left ? e.clientX - b.left : e.clientX > b.right ? e.clientX - b.right : 0
  if (over && lens.span) moveLine(lens.from + (clamp(over, -60, 60) / 60) * spanOf() * 0.05)
}

const touches = new Map()
tracks.addEventListener('pointerdown', (e) => {
  if (e.button || !scene || e.target.closest('.flag')) return
  const end = e.target.dataset.end
  if (end) {
    e.stopPropagation()
    follow(e, (at) => { pullLine(at); const f = edgeUnder(at), p = clock.piece; if (p) setPiece(end === 'from' ? Math.min(f, p.to - 1) : p.from, end === 'to' ? Math.max(f, p.from + 1) : p.to) })
    return
  }
  if (e.pointerType === 'touch') { touches.set(e.pointerId, e.clientX); if (touches.size === 2) return }
  if (e.shiftKey) {
    const from = edgeUnder(e)
    follow(e, (at) => { pullLine(at); const f = edgeUnder(at); if (f !== from) setPiece(Math.min(f, from), Math.max(f, from)) })
    return
  }
  const resume = clock.playing
  if (resume) halt()
  line.scrubbing = true
  peek.hide()
  goTo(frameUnder(e))
  follow(e, (at) => {
    if (touches.size === 2) { pinchLine(at); return }
    pullLine(at)
    goTo(frameUnder(at))
  }, () => {
    touches.delete(e.pointerId)
    line.scrubbing = false
    if (resume) start(); else pump()
  })
})
for (const kind of ['pointerup', 'pointercancel']) tracks.addEventListener(kind, (e) => touches.delete(e.pointerId))

function pinchLine(e) {
  const before = [...touches.values()]
  touches.set(e.pointerId, e.clientX)
  const after = [...touches.values()], left = tracks.getBoundingClientRect().left
  const wide = (x) => Math.max(Math.abs(x[0] - x[1]), 20)
  zoomLine(wide(after) / wide(before), (after[0] + after[1]) / 2 - left)
}

tracks.addEventListener('dblclick', (e) => { if (scene && e.target.closest('#scenes')) { pieceOfScene(frameUnder(e)); if (!clock.playing) play() } })

$('timeline').addEventListener('wheel', (e) => {
  if (!scene) return
  const rows = $('rows'), scrolls = rows.scrollHeight > rows.clientHeight + 1 && e.target.closest('#rows')
  if (!(e.ctrlKey || e.metaKey) && !e.shiftKey && !e.deltaX && (scrolls || !lens.span)) return
  e.preventDefault()
  if (e.ctrlKey || e.metaKey) zoomLine(Math.exp(-clamp(e.deltaY, -100, 100) * 0.004), clamp(e.clientX - tracks.getBoundingClientRect().left, 0, across()))
  else moveLine(lens.from + ((e.deltaX || e.deltaY) / across()) * spanOf())
}, { passive: false })

/// What is at the pointer: a picture, the time and the scene, while the head stays where it is.
const peek = {
  frame: -1,

  show(e) {
    if (line.scrubbing || e.buttons || e.pointerType === 'touch') { this.hide(); return }
    const f = frameUnder(e), box = $('peek'), b = tracks.getBoundingClientRect()
    $('ghost').hidden = false
    $('ghost').style.transform = `translateX(${xOf(f / scene.fps)}px)`
    box.hidden = false
    if (f !== this.frame) {
      this.frame = f
      const names = scene.scenes.filter((s) => f >= s.start && f < s.end).map((s) => s.name)
      box.lastChild.replaceChildren(el('b', {}, time(f / scene.fps)), ` ${f}`, el('br'), names.join(', '))
      this.draw()
      clearTimeout(this.soon)
      // While it plays, what is there has to do.
      if (!clock.playing && !thumbs.fresh(f)) this.soon = setTimeout(() => { thumbs.wanted = [f, ...thumbs.wanted.filter((n) => n !== f)]; pump() }, 60)
    }
    const wide = box.offsetWidth
    box.style.left = `${clamp(e.clientX - wide / 2, 6, innerWidth - wide - 6)}px`
    box.style.top = `${b.top - box.offsetHeight - 8}px`
  },

  draw() {
    const c = $('peek').firstChild, wide = scene.width >= scene.height ? 192 : (150 * scene.width) / scene.height
    c.style.width = `${wide}px`
    c.style.height = `${(wide * scene.height) / scene.width}px`
    const { pen, w, h } = fitCanvas(c)
    const picture = thumbs.nearest(this.frame, scene.fps * 2)
    if (picture) pen.drawImage(picture, 0, 0, w, h)
  },

  hide() { this.frame = -1; $('peek').hidden = $('ghost').hidden = true },
}
tracks.addEventListener('pointermove', (e) => { if (scene) peek.show(e) })
tracks.addEventListener('pointerleave', () => peek.hide())

// ---- the whole film, small, with the part in view

function drawMap() {
  const { pen, w, h } = fitCanvas($('overview').firstElementChild)
  const all = length()
  for (const b of line.scenes) { pen.fillStyle = paint[b.row % 2 ? 'scene-low' : 'scene']; pen.fillRect((b.from / all) * w, 4, Math.max(((b.to - b.from) / all) * w - 1, 1), h - 8) }
  $('pane').style.left = `${(lens.from / all) * 100}%`
  $('pane').style.width = `${(spanOf() / all) * 100}%`
}

$('overview').addEventListener('pointerdown', (e) => {
  if (e.button || !scene) return
  const b = $('overview').getBoundingClientRect(), all = length()
  const at = (x) => clamp((x.clientX - b.left) / b.width, 0, 1) * all
  const end = e.target.dataset.end, [from, to] = [lens.from, lens.from + spanOf()], least = Math.min(all, 12 / scene.fps)
  const began = at(e)
  if (!end && (began < from || began > to)) moveLine(began - spanOf() / 2)
  const origin = lens.from
  follow(e, (x) => {
    if (!end) { moveLine(origin + at(x) - began); return }
    const [a, z] = end === 'from' ? [Math.min(at(x), to - least), to] : [from, Math.max(at(x), from + least)]
    lens.span = z - a > all * 0.999 ? 0 : z - a
    moveLine(a)
  })
})
$('overview').addEventListener('dblclick', wholeLine)
