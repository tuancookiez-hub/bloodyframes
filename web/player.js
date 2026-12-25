// The film: its time, its sound, and its pictures, which are asked for ahead and shown when they are due.
'use strict'

/// { width, height, fps, rate, frames, scenes: [{ name, start, end }] } once the scene has worked for the first time.
let scene = null
/// Which load of the scene that is.
let film = 0
/// How many pictures the program draws at once.
let hands = 2

// ---- time

/// `at` is where playing began, in seconds of the film, and `since` when, or null while the first frames are waited for. `piece` are
/// the frames that play when only a part should, the last one not included.
const clock = { playing: false, at: 0, since: 0, loop: true, piece: null }

const length = () => (scene ? scene.frames / scene.fps : 0)
/// The first frame that plays and the one after the last.
const bounds = () => (clock.piece ? [clock.piece.from, clock.piece.to] : [0, scene.frames])

/// Seconds into the film.
function position() {
  if (!clock.playing || clock.since === null) return clock.at
  const gone = sound.node ? sound.context.currentTime - sound.began - (sound.context.outputLatency || 0) : (performance.now() - clock.since) / 1000
  // Until the first sound is heard the first picture stays.
  const t = clock.at + Math.max(gone, 0)
  const [from, to] = bounds().map((f) => f / scene.fps)
  if (t < to) return t
  return clock.loop ? from + ((t - from) % (to - from)) : to
}

const frameAt = (t) => clamp(Math.floor(t * scene.fps + 1e-4), 0, scene.frames - 1)
const now = () => frameAt(position())

function start() {
  const [from, to] = bounds()
  const f = frameAt(clock.at)
  if (f < from || f >= to) clock.at = from / scene.fps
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

/// Stops on the frame that is on screen.
function pause() { if (clock.playing) { halt(); goTo(frameAt(clock.at)) } }

function play() {
  if (!scene) return
  if (clock.playing) { pause(); return }
  const [from, to] = bounds()
  if (frameAt(clock.at) === to - 1) clock.at = from / scene.fps
  start()
}

function goTo(frame) {
  if (!scene) return
  clock.at = clamp(frame, 0, scene.frames - 1) / scene.fps
  if (clock.playing) { sound.stop(); start() } else pump()
}

function step(by) {
  if (!scene) return
  const from = now()
  if (clock.playing) halt()
  goTo(from + by)
}

function jumpScene(way) {
  if (!scene) return
  const f = now()
  const starts = scene.scenes.map((s) => s.start)
  const to = way > 0 ? starts.find((s) => s > f) : starts.filter((s) => s < f).pop() ?? 0
  if (to !== undefined) goTo(to)
}

/// Plays only the frames `from` to `to`, or everything again without them.
function setPiece(from, to) {
  if (!scene) return
  sound.swap(() => { clock.piece = to > from && (from > 0 || to < scene.frames) ? { from: clamp(from, 0, scene.frames - 1), to: clamp(to, 1, scene.frames) } : null })
  const [first, end] = bounds()
  if (clock.playing && (now() < first || now() >= end)) goTo(first)
  place.set({ piece: clock.piece })
  showPiece()
}

// ---- sound

const sound = {
  context: null, gain: null, buffer: null, node: null, began: 0, version: 0, muted: false, level: 0.8,

  ready() {
    this.context ??= new AudioContext({ sampleRate: 48000, latencyHint: 'playback' })
    if (!this.gain) { this.gain = this.context.createGain(); this.gain.connect(this.context.destination); this.turn() }
    return this.context
  },

  async load(v) {
    this.version = v
    const reply = v ? await call('/sound') : null
    if (this.version !== v) return
    let buffer = null
    if (reply && reply.ok) {
      buffer = await this.ready().decodeAudioData(await reply.arrayBuffer()).catch(() => null)
      if (this.version !== v) return
    } else if (reply && reply.status === 422) toast(`No sound: ${await reply.text()}`)
    this.swap(() => { this.buffer = buffer })
    heardMix(buffer)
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
    const [from, to] = bounds().map((f) => f / scene.fps)
    this.node = this.context.createBufferSource()
    this.node.buffer = this.buffer
    this.node.loop = clock.loop
    this.node.loopStart = from
    this.node.loopEnd = to
    this.node.connect(this.gain)
    this.began = this.context.currentTime
    if (clock.loop) this.node.start(0, at); else this.node.start(0, at, Math.max(to - at, 0))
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

  set(level, muted) {
    this.level = clamp(level, 0, 1)
    this.muted = muted
    memory.set('level', this.level)
    memory.set('muted', muted)
    this.turn()
  },
}

// ---- frames

/// Frame number to { blob, wide, sharp, picture, opening }. Pictures are kept unpacked only around the present.
const store = new Map()
let asking = new Map()
let kept = 0
const KEEP_BYTES = 200e6
const SIZES = [1, 0.75, 0.5, 0.375, 0.25, 0.125]
/// While playing: how far down SIZES to go, and how many frames to leave out, to keep time.
const pace = { down: 0, stride: 1, took: 0, easy: 0, hard: 0, seen: 0 }
/// Frames that could not be drawn, and why. They are not asked for again until the scene changes.
const broken = new Map()

/// Whether the picture changes quickly, so that a smaller one of less quality will do.
const moving = () => clock.playing || line.scrubbing

function wantedWidth() {
  const needed = view.scale * devicePixelRatio
  let at = 0
  while (at + 1 < SIZES.length && SIZES[at + 1] >= needed) at++
  if (moving()) at = Math.min(at + pace.down, SIZES.length - 1)
  return Math.max(Math.round(scene.width * SIZES[at]), Math.min(16, scene.width))
}

/// Whether `f` is as good as it needs to be.
function good(f, wide) {
  const s = store.get(f)
  return s && s.wide >= wide && (s.sharp || moving())
}

/// Frames wanted, the most urgent first.
function wishes() {
  const f = now()
  if (!clock.playing) return (line.scrubbing ? [f] : [f, f + 1, f - 1, f + 2]).filter((n) => n >= 0 && n < scene.frames)
  const [begin, end] = bounds()
  const ahead = Math.ceil(Math.min(scene.fps, 40) / pace.stride)
  const late = clock.since === null ? 0 : Math.ceil((pace.took / 1000) * scene.fps)
  const first = Math.ceil((f + late) / pace.stride) * pace.stride
  const list = new Set()
  for (let i = 0; i < ahead; i++) {
    let n = first + i * pace.stride
    if (n >= end) { if (!clock.loop) break; n = begin + ((n - end) % (end - begin)); n -= n % pace.stride }
    if (n >= begin) list.add(n)
  }
  return [...list]
}

function pump() {
  if (!scene) return
  const wide = wantedWidth()
  for (const f of wishes()) {
    if (asking.size >= hands) return
    if (!asking.has(f) && !good(f, wide) && !broken.has(f)) fetchFrame(f, wide)
  }
  if (!atEase()) return
  thumbs.next()
  errands.next()
}

/// Whether there is time for something else than the pictures of the film.
const atEase = () => line.scrubbing ? !asking.size : !clock.playing || (clock.since !== null && asking.size < Math.max(hands / 2, 1) && !pace.down && pace.stride === 1)

async function fetchFrame(f, wide) {
  const mine = film
  const sharp = !moving()
  const token = {}
  asking.set(f, token)
  const began = performance.now()
  const reply = await call(`/frame?film=${mine}&n=${f}&w=${wide}&sharp=${sharp ? 1 : 0}`)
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
    if (near(f) || line.scrubbing) unpack(f)
    if (!sharp && clock.playing) adjust(performance.now() - began)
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
  const [begin, end] = bounds()
  const d = f - now()
  return clock.loop && d < (begin - end) / 2 ? d + end - begin : d
}
const near = (f) => { const d = distance(f); return d >= -2 && d <= (clock.playing ? 24 : 2) }

async function unpack(f) {
  const s = store.get(f)
  if (!s || s.picture || s.opening) return
  s.opening = true
  const picture = await createImageBitmap(s.blob).catch(() => null)
  s.opening = false
  if (s.gone) { if (picture) picture.close(); return }
  s.picture = picture
  if (picture) thumbs.take(f, picture)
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

/// Another state of the scene: nothing drawn so far is right any more.
function newFilm(number, facts) {
  film = number
  scene = facts
  for (const f of [...store.keys()]) forget(f)
  asking = new Map()
  broken.clear()
  Object.assign(pace, { down: 0, stride: 1, took: 0, easy: 0, hard: 0, seen: 0 })
  if (clock.piece && (clock.piece.from >= scene.frames || clock.piece.to > scene.frames)) clock.piece = null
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
  const end = bounds()[1]
  if (clock.playing && !clock.loop && position() >= end / scene.fps) { halt(); goTo(end - 1) }
  const f = now()
  // Late: the newest picture that is due, or the nearest one while scrubbing. Standing still, only the right one will do.
  let best = store.get(f)?.picture ? f : -1
  if (best < 0 && clock.playing) for (let n = f - 1; n >= 0 && n > f - scene.fps; n--) if (store.get(n)?.picture) { best = n; break }
  if (best < 0 && line.scrubbing) for (const [n, s] of store) if (s.picture && (best < 0 || Math.abs(n - f) < Math.abs(best - f))) best = n
  for (const [n, s] of store) { if (near(n)) unpack(n); else if (s.picture && n !== best) { s.picture.close(); s.picture = null } }
  const s = store.get(best)
  if (s && shown !== s) {
    if (canvas.width !== s.picture.width || canvas.height !== s.picture.height) { canvas.width = s.picture.width; canvas.height = s.picture.height }
    pen.drawImage(s.picture, 0, 0)
    shown = s
  }
  if (clock.playing) pump()
  showTime(f)
  showLine(f)
  showNotes(f)
  if (pick.on && !clock.playing && (pick.frame !== f || pick.film !== film)) pick.load(f)
}
