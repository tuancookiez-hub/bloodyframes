// The preview page. It asks for frames ahead of the time, shows each when it is due, and waits for news of the scene.
'use strict'
const $ = (id) => document.getElementById(id)
const clamp = (x, low, high) => Math.min(Math.max(x, low), high)

const post = (path) => fetch(path, { method: 'POST', headers: { 'X-Bloodyframes': '1' } })

let scene = null
let film = 0
let hands = 2
let version = 0

// ---- time

const clock = { playing: false, at: 0, since: 0, loop: true }

const length = () => (scene ? scene.frames / scene.fps : 0)

/// Seconds into the film.
function position() {
  if (!clock.playing || clock.since === null) return clock.at
  let t = clock.at + (sound.node ? sound.context.currentTime - sound.began - (sound.context.outputLatency || 0) : (performance.now() - clock.since) / 1000)
  t = Math.max(t, 0)
  return clock.loop ? t % length() : Math.min(t, length())
}

const frameAt = (t) => clamp(Math.floor(t * scene.fps + 1e-4), 0, scene.frames - 1)

function start() {
  clock.playing = true
  // The first frames have a moment to arrive, so that picture and sound set off together.
  clock.since = null
  clock.patience = performance.now() + 500
  pump()
}

function setOff() {
  clock.since = performance.now()
  sound.play(clock.at)
}

function halt() {
  clock.at = position()
  clock.playing = false
  sound.stop()
}

function play() {
  if (!scene) return
  if (clock.playing) { halt(); goTo(frameAt(clock.at)); return }
  if (frameAt(clock.at) === scene.frames - 1) clock.at = 0
  start()
}

function goTo(frame) {
  if (!scene) return
  clock.at = clamp(frame, 0, scene.frames - 1) / scene.fps
  if (clock.playing) { sound.stop(); start() } else pump()
}

function step(by) {
  if (!scene) return
  const from = frameAt(position())
  if (clock.playing) halt()
  goTo(from + by)
}

function jumpScene(way) {
  if (!scene) return
  const f = frameAt(position())
  const starts = scene.scenes.map((s) => s.start)
  const to = way > 0 ? starts.find((s) => s > f) : starts.filter((s) => s < f).pop() ?? 0
  if (to !== undefined) goTo(to)
}

// ---- sound

const sound = {
  context: null, gain: null, buffer: null, node: null, began: 0, version: 0, muted: false, level: 0.8,

  async load(v) {
    this.version = v
    const reply = v ? await fetch('/sound').catch(() => null) : null
    if (this.version !== v) return
    let buffer = null
    if (reply && reply.ok) {
      this.context ??= new AudioContext({ sampleRate: 48000, latencyHint: 'playback' })
      if (!this.gain) { this.gain = this.context.createGain(); this.gain.connect(this.context.destination); this.turn() }
      buffer = await this.context.decodeAudioData(await reply.arrayBuffer()).catch(() => null)
      if (this.version !== v) return
    } else if (reply && reply.status === 422) toast(`No sound: ${await reply.text()}`)
    this.swap(() => { this.buffer = buffer })
    drawWave()
  },

  /// Changes something about the sound while it plays.
  swap(change) {
    const t = position()
    this.stop()
    change()
    clock.at = t
    if (clock.playing && clock.since !== null) setOff()
  },

  play(at) {
    this.stop()
    // Browsers keep a page silent until it is touched; until then the time runs by itself.
    if (!this.buffer || this.context.state !== 'running' || at >= this.buffer.duration) return
    this.node = this.context.createBufferSource()
    this.node.buffer = this.buffer
    this.node.loop = clock.loop
    this.node.loopEnd = length()
    this.node.connect(this.gain)
    this.began = this.context.currentTime
    this.node.start(0, at)
  },

  stop() {
    if (this.node) { this.node.stop(); this.node.disconnect() }
    this.node = null
  },

  wake() {
    if (this.context && this.context.state === 'suspended') this.context.resume().then(() => this.swap(() => {}))
  },

  turn() {
    if (this.gain) this.gain.gain.value = this.muted ? 0 : this.level ** 2
    use('mute', this.muted || this.level === 0 ? 'mute' : 'sound')
    $('volume').value = this.muted ? 0 : Math.round(this.level * 100)
  },
}

// ---- frames

/// Frame number to { blob, wide, sharp, picture, opening }. Pictures are kept unpacked only around the present.
let store = new Map()
let asking = new Map()
let kept = 0
const KEEP_BYTES = 200e6
const SIZES = [1, 0.75, 0.5, 0.375, 0.25, 0.125]
// While playing: how far down SIZES to go, and how many frames to leave out, to keep time.
const pace = { down: 0, stride: 1, took: 0, easy: 0, hard: 0, seen: 0 }

function wantedWidth() {
  const needed = (view.scale * scene.width * devicePixelRatio) / scene.width
  let at = 0
  while (at + 1 < SIZES.length && SIZES[at + 1] >= needed) at++
  if (clock.playing) at = Math.min(at + pace.down, SIZES.length - 1)
  return Math.max(Math.round(scene.width * SIZES[at]), Math.min(16, scene.width))
}

/// Whether `f` is as good as it needs to be.
function good(f, wide) {
  const s = store.get(f)
  return s && s.wide >= wide && (s.sharp || clock.playing)
}

/// Frames wanted, the most urgent first.
function wishes() {
  const now = frameAt(position())
  if (!clock.playing) return [now, now + 1, now - 1, now + 2].filter((f) => f >= 0 && f < scene.frames)
  const ahead = Math.ceil(Math.min(scene.fps, 40) / pace.stride)
  const late = clock.since === null ? 0 : Math.ceil((pace.took / 1000) * scene.fps)
  const first = Math.ceil((now + late) / pace.stride) * pace.stride
  const list = []
  for (let i = 0; i < ahead; i++) {
    let f = first + i * pace.stride
    if (f >= scene.frames) { if (!clock.loop) break; f = (f - scene.frames) % scene.frames; f -= f % pace.stride }
    list.push(f)
  }
  return list
}

function pump() {
  if (!scene) return
  const wide = wantedWidth()
  for (const f of wishes()) {
    if (asking.size >= hands) break
    if (!asking.has(f) && !good(f, wide) && !broken.has(f)) ask(f, wide)
  }
}

async function ask(f, wide) {
  const mine = film
  const sharp = !clock.playing
  const token = {}
  asking.set(f, token)
  const began = performance.now()
  const reply = await fetch(`/frame?film=${mine}&n=${f}&w=${wide}&sharp=${sharp ? 1 : 0}`).catch(() => null)
  const blob = reply && reply.ok ? await reply.blob().catch(() => null) : null
  const trouble = reply && reply.status === 422 ? await reply.json().catch(() => null) : null
  if (asking.get(f) === token) asking.delete(f)
  if (mine !== film) return
  if (trouble) { broken.set(f, trouble); showMistake() }
  if (blob) {
    forget(f)
    store.set(f, { blob, wide, sharp })
    kept += blob.size
    // Oldest first, but never those that are about to be shown.
    for (const old of store.keys()) { if (kept <= KEEP_BYTES) break; if (!near(old)) forget(old) }
    if (near(f)) open(f)
    if (!sharp) adjust(performance.now() - began)
  }
  if (blob || trouble) pump(); else setTimeout(pump, 300)
}

function forget(f) {
  const s = store.get(f)
  if (!s) return
  kept -= s.blob.size
  if (s.picture) s.picture.close()
  s.gone = true
  store.delete(f)
}

/// Frames from now to `f`, round the end when looping.
function distance(f) {
  const d = f - frameAt(position())
  return clock.loop && d < -scene.frames / 2 ? d + scene.frames : d
}
const near = (f) => { const d = distance(f); return d >= -2 && d <= (clock.playing ? 24 : 2) }

async function open(f) {
  const s = store.get(f)
  if (!s || s.picture || s.opening) return
  s.opening = true
  const picture = await createImageBitmap(s.blob).catch(() => null)
  s.opening = false
  if (s.gone) { if (picture) picture.close(); return }
  s.picture = picture
}

/// Lowers the size, then leaves out frames, when drawing cannot keep up; raises them again when it can with ease.
function adjust(took) {
  // The first frames after a change also pay for loading the scene.
  if (++pace.seen <= hands * 2) return
  pace.took = pace.took ? pace.took * 0.85 + took * 0.15 : took
  const could = (1000 / pace.took) * hands
  if (could < scene.fps * 1.05) {
    pace.easy = 0
    if (++pace.hard > 8) {
      pace.hard = 0
      if (pace.down < 3 && wantedWidth() > scene.width * 0.25) { pace.down++; pace.took *= 0.6 } else pace.stride = clamp(Math.ceil((scene.fps * 1.1) / could), 1, 15)
    }
  } else {
    pace.hard = 0
    if (could > scene.fps * 2.4 && ++pace.easy > scene.fps * 3) {
      pace.easy = 0
      if (pace.stride > 1) pace.stride--; else if (pace.down) { pace.down--; pace.took *= 1.6 }
    }
  }
}

const canvas = $('picture')
const pen = canvas.getContext('2d', { alpha: false })
let shown = null

function tick() {
  requestAnimationFrame(tick)
  if (!scene) return
  if (clock.playing && clock.since === null) {
    const first = wishes().slice(0, 6)
    if (performance.now() > clock.patience || first.every((f) => store.get(f)?.picture)) setOff()
  }
  if (clock.playing && !clock.loop && position() >= length()) { halt(); goTo(scene.frames - 1) }
  const f = frameAt(position())
  for (const [n, s] of store) { if (near(n)) open(n); else if (s.picture && n !== f) { s.picture.close(); s.picture = null } }
  // Late: the newest picture that is due. Standing still, only the right one will do.
  let best = store.get(f)?.picture ? f : -1
  if (best < 0 && clock.playing) for (let n = f - 1; n >= 0 && n > f - scene.fps; n--) if (store.get(n)?.picture) { best = n; break }
  const s = store.get(best)
  if (s && shown !== s) {
    if (canvas.width !== s.picture.width || canvas.height !== s.picture.height) { canvas.width = s.picture.width; canvas.height = s.picture.height }
    pen.drawImage(s.picture, 0, 0)
    shown = s
  }
  if (clock.playing) pump()
  showTime(f)
  if (pick.on && !clock.playing && (pick.frame !== f || pick.film !== film)) pick.load(f)
}

// ---- news of the scene

/// Frames that could not be drawn, and why. They are not asked for again until the scene changes.
const broken = new Map()
let problem = null

async function listen() {
  for (;;) {
    const news = await fetch(`/events?since=${version}`).then((reply) => (reply.ok ? reply.json() : null)).catch(() => null)
    $('link').hidden = !!news
    if (news) take(news)
    else {
      // The program was stopped. If it comes back at this address the page goes on.
      version = 0
      await new Promise((done) => setTimeout(done, 1000))
    }
  }
}

function take(news) {
  const first = version === 0 && !scene
  version = news.version
  hands = news.hands
  if (first) {
    document.title = `${news.name}, bloodyframes`
    $('name').textContent = news.name
    clock.loop = news.loop
    sound.muted = news.mute || localStorage.getItem('muted') === '1'
    sound.level = clamp(Number(localStorage.getItem('level') ?? 0.8), 0, 1)
    sound.turn()
    showLoop()
  }
  problem = news.problem
  if (news.film !== film && news.scene) {
    const fresh = !scene
    const was = fresh ? 0 : frameAt(position())
    film = news.film
    scene = news.scene
    for (const f of [...store.keys()]) forget(f)
    asking = new Map()
    broken.clear()
    Object.assign(pace, { down: 0, stride: 1, took: 0, easy: 0, hard: 0, seen: 0 })
    layTimeline()
    if (!view.zoom) fit(); else place()
    if (fresh) { clock.at = news.start / scene.fps; if (!news.paused) start() } else if (!clock.playing) clock.at = clamp(was, 0, scene.frames - 1) / scene.fps
    fillParts()
  }
  $('facts').textContent = news.compiling ? 'Compiling the scene' : scene ? `${scene.width} x ${scene.height}, ${scene.fps} fps, ${time(length())}` : ''
  if (news.sound !== sound.version) sound.load(news.sound)
  layTracks(news.tracks)
  showMistake()
  showMaking(news.render)
  pump()
}

let told = null
function showMistake() {
  const m = problem || (scene && broken.get(frameAt(position())))
  if (m === told) return
  told = m
  const box = $('mistake')
  box.hidden = !m
  if (!m) return
  box.querySelector('.what').textContent = m.what
  box.querySelector('.where').textContent = m.line ? `${m.file}, line ${m.line}` : m.file
  box.querySelector('pre').replaceChildren(...m.source.map((l) => {
    const e = document.createElement(l.startsWith('>') ? 'b' : 'span')
    e.textContent = `${l}\n`
    return e
  }))
}

let toasting = 0
function toast(text) {
  $('toast').textContent = text
  $('toast').classList.add('on')
  clearTimeout(toasting)
  toasting = setTimeout(() => $('toast').classList.remove('on'), 3500)
}

// ---- controls

const use = (button, icon) => { const u = $(button).querySelector('use'); const to = `${'#'}i-${icon}`; if (u.getAttribute('href') !== to) u.setAttribute('href', to) }

function time(t) {
  const c = Math.round(t * 100)
  const two = (n) => String(n).padStart(2, '0')
  return `${Math.floor(c / 6000)}:${two(Math.floor(c / 100) % 60)}.${two(c % 100)}`
}

let timed = ''
function showTime(f) {
  const key = `${f} ${film} ${clock.playing} ${stretch}`
  if (key === timed) return
  timed = key
  showMistake()
  $('clock').querySelector('b').textContent = time(f / scene.fps)
  $('clock').querySelector('span').textContent = `frame ${f} of ${scene.frames}`
  use('play', clock.playing ? 'pause' : 'play')
  const part = scene.frames > 1 ? f / (scene.frames - 1) : 0
  const tracks = $('tracks')
  $('head').style.left = `calc(${part * 100}% - ${part * 2}px)`
  tracks.setAttribute('aria-valuemax', scene.frames - 1)
  tracks.setAttribute('aria-valuenow', f)
  tracks.setAttribute('aria-valuetext', time(f / scene.fps))
  for (const b of $('scenes').querySelectorAll('.bar')) b.classList.toggle('now', f >= b.from && f < b.to)
  if (stretch > 1 && !scrubbing) {
    const box = $('timeline'), x = part * tracks.offsetWidth
    if (x < box.scrollLeft || x > box.scrollLeft + box.clientWidth - 40) box.scrollLeft = x - box.clientWidth * 0.1
  }
}

const showLoop = () => $('loop').setAttribute('aria-pressed', clock.loop)
function loop() { sound.swap(() => { clock.loop = !clock.loop }); showLoop() }
function mute() {
  sound.muted = !sound.muted
  if (!sound.muted && sound.level === 0) sound.level = 0.8
  localStorage.setItem('muted', sound.muted ? 1 : 0)
  localStorage.setItem('level', sound.level)
  sound.turn()
}

async function still() {
  if (!scene) return
  const reply = await post(`/still?film=${film}&n=${frameAt(position())}`).catch(() => null)
  const said = reply && reply.ok ? await reply.json() : null
  toast(said ? `Saved ${said.saved}` : 'The still was not saved')
}

function fullScreen() {
  if (document.fullscreenElement) document.exitFullscreen()
  else document.documentElement.requestFullscreen?.().catch(() => toast('This browser does not allow full screen'))
}
let idling = 0
function awake() {
  document.body.classList.remove('idle')
  clearTimeout(idling)
  idling = setTimeout(() => document.body.classList.add('idle'), 2500)
}
document.addEventListener('fullscreenchange', () => { document.body.classList.toggle('full', !!document.fullscreenElement); awake() })
document.addEventListener('pointermove', awake)

const help = () => { const d = $('help'); if (d.open) d.close(); else d.showModal() }

function side(which) {
  pick.set(which === 'picked')
  $('side').hidden = !which
  $('picked').hidden = which !== 'picked'
  $('making').hidden = which !== 'making'
  $('render').setAttribute('aria-pressed', which === 'making')
}

for (const [id, act] of Object.entries({
  play, loop, mute, still, back: () => step(-1), next: () => step(1), full: fullScreen, 'help-open': help, 'help-close': help,
  zoom: () => { zoomTo(view.zoom ? 0 : 1) }, pick: () => side(pick.on ? '' : 'picked'), 'side-close': () => side(''),
  render: () => side($('making').hidden || $('side').hidden ? 'making' : ''), make, cancel: () => post('/cancel'),
})) $(id).addEventListener('click', (e) => { act(); if (e.detail) e.currentTarget.blur() })

$('volume').addEventListener('input', (e) => { sound.level = e.target.value / 100; sound.muted = false; localStorage.setItem('level', sound.level); localStorage.setItem('muted', 0); sound.turn() })
$('volume').addEventListener('pointerup', (e) => e.target.blur())
for (const kind of ['pointerdown', 'keydown']) document.addEventListener(kind, () => sound.wake(), true)

document.addEventListener('keydown', (e) => {
  if (e.ctrlKey || e.metaKey || e.altKey) return
  const on = e.target
  if (on.matches('select, input')) return
  if (e.key === ' ' && on.matches('button')) return
  if ($('help').open && !'hH?'.includes(e.key)) return
  const act = {
    ' ': play, ArrowLeft: () => step(e.shiftKey ? -scene?.fps : -1), ArrowRight: () => step(e.shiftKey ? scene?.fps : 1),
    ArrowDown: () => jumpScene(1), ArrowUp: () => jumpScene(-1), Home: () => goTo(0), End: () => { if (clock.playing) halt(); goTo(Infinity) },
    l: loop, m: mute, f: fullScreen, s: still, r: () => post('/reload'), p: () => side(pick.on ? '' : 'picked'),
    0: () => zoomTo(0), 1: () => zoomTo(1), '+': () => zoomTo(view.scale * 1.25), '=': () => zoomTo(view.scale * 1.25), '-': () => zoomTo(view.scale / 1.25),
    h: help, '?': help, F1: help, Escape: () => side(''),
  }[e.key.length === 1 ? e.key.toLowerCase() : e.key]
  if (act) { e.preventDefault(); act() }
})

// ---- the picture: zoom, move, pick

/// `scale` is page pixels for one pixel of the film. `zoom` 0 follows the size of the stage.
const view = { zoom: 0, scale: 1, x: 0, y: 0 }
const stage = $('stage')

function fit() {
  if (!scene) return
  const w = stage.clientWidth, h = stage.clientHeight, gap = document.body.classList.contains('full') ? 0 : 12
  view.scale = Math.max(Math.min((w - gap * 2) / scene.width, (h - gap * 2) / scene.height), 0.01)
  view.x = (w - scene.width * view.scale) / 2
  view.y = (h - scene.height * view.scale) / 2
  place()
}

function place() {
  const p = $('paper')
  p.style.width = `${scene.width * view.scale}px`
  p.style.height = `${scene.height * view.scale}px`
  p.style.transform = `translate(${view.x}px, ${view.y}px)`
  canvas.style.imageRendering = view.scale * devicePixelRatio >= 3 ? 'pixelated' : ''
  $('zoom').textContent = view.zoom ? `${Math.round(view.scale * 100)}%` : 'fit'
  pick.place()
  pump()
}

/// Sets the scale, keeping the point (x, y) of the stage where it is. 0 fits.
function zoomTo(k, x = stage.clientWidth / 2, y = stage.clientHeight / 2) {
  if (!scene) return
  if (!k) { view.zoom = 0; fit(); return }
  k = clamp(k, 0.05, 16)
  view.x = x - ((x - view.x) * k) / view.scale
  view.y = y - ((y - view.y) * k) / view.scale
  view.zoom = view.scale = k
  place()
}

new ResizeObserver(() => { if (scene && !view.zoom) fit(); drawWave() }).observe(stage)

stage.addEventListener('wheel', (e) => {
  if (e.target.closest('#mistake')) return
  e.preventDefault()
  const box = stage.getBoundingClientRect()
  zoomTo(view.scale * Math.exp(-clamp(e.deltaY, -100, 100) * 0.0022), e.clientX - box.left, e.clientY - box.top)
}, { passive: false })

const fingers = new Map()
let moved = 0
stage.addEventListener('pointerdown', (e) => {
  if (e.button || !scene || e.target.closest('#mistake')) return
  fingers.set(e.pointerId, { x: e.clientX, y: e.clientY })
  moved = fingers.size > 1 ? 100 : 0
  stage.setPointerCapture(e.pointerId)
})
stage.addEventListener('pointermove', (e) => {
  const was = fingers.get(e.pointerId)
  if (!was) { if (pick.on && !fingers.size) pick.point(e.clientX, e.clientY); return }
  const dx = e.clientX - was.x, dy = e.clientY - was.y
  moved += Math.abs(dx) + Math.abs(dy)
  if (moved < 5) return
  stage.classList.add('dragging')
  if (fingers.size === 2) {
    const [other] = [...fingers].filter(([id]) => id !== e.pointerId).map(([, p]) => p)
    const box = stage.getBoundingClientRect()
    const k = Math.hypot(e.clientX - other.x, e.clientY - other.y) / Math.max(Math.hypot(was.x - other.x, was.y - other.y), 1)
    zoomTo(view.scale * k, (e.clientX + other.x) / 2 - box.left, (e.clientY + other.y) / 2 - box.top)
  } else { view.zoom = view.scale; view.x += dx; view.y += dy; place() }
  fingers.set(e.pointerId, { x: e.clientX, y: e.clientY })
})
for (const kind of ['pointerup', 'pointercancel']) stage.addEventListener(kind, (e) => {
  if (!fingers.delete(e.pointerId)) return
  stage.classList.remove('dragging')
  if (kind === 'pointerup' && moved < 5 && pick.on) pick.click(e.clientX, e.clientY)
})

/// Finds elements by laying the frame's markup, unseen, over the picture and asking the browser what is at a point.
const pick = {
  on: false, frame: -1, film: 0, root: null, real: new Map(), chosen: null, path: null,

  set(on) {
    if (on === this.on) return
    this.on = on
    if (on && clock.playing) { halt(); goTo(frameAt(clock.at)) }
    $('pick').setAttribute('aria-pressed', on)
    stage.classList.toggle('picking', on)
    if (!on) { this.frame = -1; this.choose(null); this.host?.remove(); this.host = null }
  },

  async load(f) {
    this.frame = f
    this.film = film
    this.loading = true
    const text = await fetch(`/svg?film=${film}&n=${f}`).then((reply) => (reply.ok ? reply.text() : '')).catch(() => '')
    if (this.frame !== f) return
    this.loading = false
    if (!text || !this.on) return
    const doc = new DOMParser().parseFromString(text, 'image/svg+xml')
    if (doc.querySelector('parsererror')) { toast('The markup of this frame cannot be read'); return }
    this.real = new Map()
    const copy = this.copied(doc.documentElement)
    copy.setAttribute('width', '100%')
    copy.setAttribute('height', '100%')
    copy.setAttribute('preserveAspectRatio', 'none')
    if (!copy.getAttribute('viewBox')) copy.setAttribute('viewBox', `0 0 ${scene.width} ${scene.height}`)
    this.host?.remove()
    this.host = document.createElement('div')
    this.host.style.cssText = 'position:absolute;inset:0;opacity:0'
    this.host.attachShadow({ mode: 'open' }).append(copy)
    $('paper').append(this.host)
    this.top = copy
    // After a save or a step, stay on the element that is in the same place.
    this.choose(this.path && this.follow(this.path))
    if (this.early) this.click(this.early.x, this.early.y)
  },

  /// A copy without anything that runs or loads. Pictures become plain boxes.
  copied(e) {
    const skip = new Set(['script', 'foreignObject', 'animate', 'animateTransform', 'animateMotion', 'set'])
    const picture = e.localName === 'image'
    const c = document.createElementNS('http://www.w3.org/2000/svg', picture ? 'rect' : e.localName)
    this.real.set(c, e)
    for (const a of e.attributes) {
      const link = a.localName === 'href'
      if (a.localName.startsWith('on') || (link && !a.value.startsWith('#'))) continue
      if (a.name !== 'xmlns' && !a.name.startsWith('xmlns:')) c.setAttribute(link ? 'href' : a.name, a.value)
    }
    for (const n of e.childNodes) {
      if (n.nodeType === 3 || n.nodeType === 4) c.append(n.data)
      else if (n.nodeType === 1 && !skip.has(n.localName)) c.append(this.copied(n))
    }
    return c
  },

  under(x, y) {
    if (!this.host) return null
    return this.host.shadowRoot.elementsFromPoint(x, y).find((e) => {
      if (!this.real.has(e) || e === this.top) return false
      for (let up = e; up && up !== this.top; up = up.parentNode) if (Number(getComputedStyle(up).opacity) < 0.02) return false
      return true
    }) ?? null
  },

  click(x, y) {
    // A click before the markup has come counts once it is there.
    this.early = this.loading ? { x, y } : null
    if (!this.loading) this.choose(this.under(x, y))
  },

  point(x, y) { this.frameIt(this.under(x, y) ?? this.chosen) },

  frameIt(e) {
    this.framed = e
    const o = $('outline')
    o.hidden = !e
    if (!e) return
    const b = e.getBoundingClientRect(), p = $('paper').getBoundingClientRect()
    Object.assign(o.style, { left: `${b.left - p.left}px`, top: `${b.top - p.top}px`, width: `${b.width}px`, height: `${b.height}px` })
    o.firstChild.textContent = `<${this.real.get(e).nodeName}>`
  },

  place() { if (this.framed) this.frameIt(this.framed) },

  way(e) { const w = []; for (let up = e; up !== this.top; up = up.parentNode) w.unshift([...up.parentNode.children].indexOf(up)); return w },
  follow(way) { let e = this.top; for (const n of way) { e = e.children[n]; if (!e) return null } return this.real.has(e) ? e : null },

  choose(e) {
    this.chosen = e
    if (e) this.path = this.way(e); else if (!this.on) this.path = null
    this.frameIt(e)
    $('hint').hidden = !!e
    const real = e && this.real.get(e)
    const line = []
    for (let up = e; up && this.real.has(up); up = up === this.top ? null : up.parentNode) line.unshift(up)
    $('crumbs').replaceChildren(...line.map((x) => {
      const b = document.createElement('button')
      const id = this.real.get(x).id
      b.textContent = this.real.get(x).nodeName + (id ? `${'#'}${id}` : '')
      b.addEventListener('click', () => this.choose(x))
      return b
    }))
    const words = real && !real.children.length ? real.textContent.trim() : ''
    $('words').textContent = words
    $('attributes').replaceChildren(...(real ? [...real.attributes] : []).map((a) => {
      const row = document.createElement('tr'), name = row.insertCell(), value = row.insertCell()
      name.textContent = a.name
      if (/^(fill|stroke|color|stop-color)$/.test(a.name) && CSS.supports('color', a.value)) { const i = document.createElement('i'); i.style.background = a.value; value.append(i) }
      value.append(a.value.length > 400 ? `${a.value.slice(0, 400)}...` : a.value)
      return row
    }))
  },
}

// ---- timeline

let stretch = 1
let scrubbing = false

const bar = (from, to, total, text) => {
  const b = document.createElement('div')
  b.className = 'bar'
  b.style.left = `${(from / total) * 100}%`
  b.style.width = `${((to - from) / total) * 100}%`
  const s = document.createElement('span')
  s.textContent = b.title = text
  b.append(s)
  return b
}

/// Puts bars in as few rows as they need without covering each other.
function rows(list) {
  const out = []
  for (const { from, to, el } of list) {
    let r = out.find((x) => x.end <= from)
    if (!r) { r = { end: 0, row: document.createElement('div') }; r.row.className = 'row'; out.push(r) }
    r.end = to
    r.row.append(el)
  }
  return out.map((r) => r.row)
}

function layTimeline() {
  $('scenes').replaceChildren(...rows(scene.scenes.map((s) => {
    const el = bar(s.start, s.end, scene.frames, s.name)
    el.from = s.start
    el.to = s.end
    return { from: s.start, to: s.end, el }
  })))
  layRuler()
  timed = ''
}

function layRuler() {
  if (!scene) return
  const wide = $('timeline').clientWidth * stretch
  const step = [0.1, 0.2, 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 1800].find((s) => (s / length()) * wide > 64) ?? 3600
  const marks = []
  for (let i = 0; i * step < length() - step * 0.3; i++) {
    const m = document.createElement('span'), t = i * step
    m.style.left = `${(t / length()) * 100}%`
    m.textContent = step < 1 ? `${t.toFixed(1)}s` : `${Math.floor(t / 60)}:${String(Math.floor(t % 60)).padStart(2, '0')}`
    marks.push(m)
  }
  $('ruler').replaceChildren(...marks)
}

let tracksKey = ''
function layTracks(list) {
  const key = JSON.stringify([list, length()])
  if (key === tracksKey || !scene) return
  tracksKey = key
  $('sounds').replaceChildren(...rows(list.map((t) => {
    const el = bar(t.start, t.end, length(), t.file)
    el.classList.toggle('voice', t.voice)
    return { from: t.start, to: t.end, el }
  })))
}

function drawWave() {
  const c = $('wave')
  c.hidden = !sound.buffer
  if (c.hidden || !scene) return
  const w = (c.width = Math.min(Math.round(c.clientWidth * devicePixelRatio), 8000)), h = (c.height = Math.round(c.clientHeight * devicePixelRatio))
  const g = c.getContext('2d'), d = sound.buffer.getChannelData(0), per = d.length / w
  g.fillStyle = getComputedStyle(c).getPropertyValue('--red')
  for (let x = 0; x < w; x++) {
    let top = 0
    const to = Math.floor((x + 1) * per), hop = Math.max(Math.floor(per / 60), 1)
    for (let i = Math.floor(x * per); i < to; i += hop) top = Math.max(top, Math.abs(d[i]))
    const tall = Math.max(top * h, 1)
    g.fillRect(x, (h - tall) / 2, 1, tall)
  }
}

const tracks = $('tracks')
function scrub(e) {
  const b = tracks.getBoundingClientRect()
  goTo(Math.round(clamp((e.clientX - b.left) / b.width, 0, 1) * (scene.frames - 1)))
}
let resume = false
tracks.addEventListener('pointerdown', (e) => {
  if (e.button || !scene) return
  resume = clock.playing
  if (resume) halt()
  scrubbing = true
  tracks.setPointerCapture(e.pointerId)
  scrub(e)
})
tracks.addEventListener('pointermove', (e) => { if (scrubbing) scrub(e) })
for (const kind of ['pointerup', 'pointercancel']) tracks.addEventListener(kind, () => { if (scrubbing) { scrubbing = false; if (resume) start() } })

$('timeline').addEventListener('wheel', (e) => {
  if (!e.ctrlKey) return
  e.preventDefault()
  const box = $('timeline'), x = e.clientX - box.getBoundingClientRect().left
  const at = (box.scrollLeft + x) / tracks.offsetWidth
  stretch = clamp(stretch * Math.exp(-clamp(e.deltaY, -100, 100) * 0.004), 1, 40)
  tracks.style.width = `${stretch * 100}%`
  layRuler()
  drawWave()
  box.scrollLeft = at * tracks.offsetWidth - x
}, { passive: false })
addEventListener('resize', layRuler)

// ---- render

function fillParts() {
  const was = $('part').value
  const options = [['0-0', 'the whole film'], ...scene.scenes.map((s) => [`${s.start}-${s.end}`, s.name])]
  $('part').replaceChildren(...options.map(([value, text]) => new Option(text, value)))
  if (options.some(([v]) => v === was)) $('part').value = was
}

async function make() {
  const [from, to] = $('part').value.split('-')
  const reply = await post(`/render?from=${from}&to=${to}&draft=${$('size').value}`).catch(() => null)
  if (!reply || !reply.ok) toast('The render did not start')
}

let making = 'idle'
function showMaking(r) {
  const running = r.state === 'running'
  $('make').hidden = running
  $('progress').hidden = !running
  $('progress').querySelector('i').style.width = `${r.percent}%`
  $('progress').querySelector('p').textContent = r.percent ? `${r.percent}% done` : 'starting'
  $('made').textContent = { done: `Saved ${r.text}`, failed: r.text, cancelled: 'Cancelled.' }[r.state] ?? ''
  if (making === 'running' && !running) toast(r.state === 'done' ? `Saved ${r.text}` : r.state === 'failed' ? 'The render failed' : 'Cancelled')
  if (running) $('render').textContent = `${r.percent}%`; else $('render').textContent = 'render'
  making = r.state
}

listen()
tick()
