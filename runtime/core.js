// What scene files can use: h() for JSX, easing, timelines, colours, transforms, frames. Scenes, sound and clips are in scenes.js.
import { Clip, Duration, resolveFilm, resolveTracks, value } from 'bloodyframes/scenes'
import { loadCaptions } from 'bloodyframes/captions'
export { Clip, Duration, Effect, Eof, Overlap, Transition, secondsToFrames } from 'bloodyframes/scenes'

// The same picture must come out whichever worker draws it and whenever, so nothing here may depend on the clock or on chance.
const refuse = (what) => () => { throw new Error(`${what} is different at every run, so frames would not match. Use frame.seconds`) }
const RealDate = Date
RealDate.now = refuse('Date.now()')
globalThis.Date = new Proxy(RealDate, {
  construct: (target, args) => args.length ? new target(...args) : refuse('new Date()')(),
  apply: refuse('Date()'),
})
globalThis.performance = { now: refuse('performance.now()') }

const hash = (seed) => {
  let n = 2166136261
  for (const c of String(seed)) n = Math.imul(n ^ c.codePointAt(0), 16777619)
  return n >>> 0
}
const generator = (state) => () => {
  state = (state + 0x6D2B79F5) | 0
  let t = Math.imul(state ^ (state >>> 15), 1 | state)
  t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t
  return ((t ^ (t >>> 14)) >>> 0) / 4294967296
}
/** One number from 0 to 1, always the same for the same seed. */
export const random = (seed) => generator(hash(seed))()
Math.random = generator(hash('start'))
let ids = 0
/** An id for <defs>, unique in the frame. Counting starts again at every frame. */
export const uniqueId = (prefix = 'id') => `${prefix}-${ids++}`

const show = (v) => typeof v === 'string' ? v : v instanceof Error ? `${v}\n${v.stack}` : typeof v === 'object' && v !== null && !(v instanceof Markup) ? JSON.stringify(v) : String(v)
globalThis.console = Object.fromEntries(['log', 'info', 'warn', 'error', 'debug'].map((k) => [k, (...all) => __print(all.map(show).join(' '))]))

let answers = new Map()
/** Asks the program for something only it knows, such as a text width. `args` is one object of plain values. */
export const ask = (kind, args) => {
  const text = JSON.stringify(args), key = `${kind}\n${text}`
  if (answers.has(key)) return answers.get(key)
  if (answers.size >= 4000) answers = new Map()
  const answer = JSON.parse(__ask(key))
  answers.set(key, answer)
  return answer
}

/** About a sound, film or picture in `media/`: { seconds, width, height, sampleRate, channels }. */
export const mediaInfo = (file) => ask('media', { about: file })

const files = new Map()
const once = (key, make) => { if (!files.has(key)) files.set(key, make()); return files.get(key) }
const parse = (text, name) => { try { return JSON.parse(text) } catch (e) { throw new SyntaxError(`${name} is not valid JSON: ${e.message}`) } }
/** The text of a file in `media/`. */
export const loadText = (name) => once(name, () => __read(name, true))
/** A JSON file in `media/`. The same object every time, so do not change it. */
export const loadJson = (name) => once(`${name}\njson`, () => parse(loadText(name), `media/${name}`))
globalThis.__data = (path) => /\.json$/i.test(path) ? parse(__read(path, false), path) : __read(path, false)

class Markup { constructor(s) { this.s = s } toString() { return this.s } }
/** SVG text to put into the picture as it is. */
export const raw = (svg) => new Markup(String(svg))
const special = { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }
const escape = (s) => { s = String(s); return /[&<>"]/.test(s) ? s.replace(/[&<>"]/g, (c) => special[c]) : s }
const flat = (c) => {
  if (c == null || c === false || c === true) return ''
  if (c instanceof Markup) return c.s
  if (Array.isArray(c)) return c.map(flat).join('')
  if (typeof c === 'function') throw new TypeError(`The function ${c.name || 'here'} was put into the picture. Call it, or write it as <${c.name || 'Name'} />`)
  if (c instanceof Promise) throw new TypeError('A promise was put into the picture. Rendering cannot wait: load data at the top of the file')
  if (typeof c === 'object' && !(c instanceof Color)) throw new TypeError(`An object with ${Object.keys(c).join(', ') || 'no fields'} was put into the picture. Put in one of its fields`)
  return escape(c)
}
const kebab = (s) => s.replace(/[A-Z]/g, (c) => '-' + c.toLowerCase())
// React's spelling of the attributes that SVG writes with a dash.
const dashed = /^(alignment|baseline|clip|color|dominant|fill|flood|font|image|letter|lighting|marker|mask|mix|paint|shape|stop|stroke|text|transform|unicode|vector|word|writing)[A-Z]/
const undashed = /^(clipPathUnits|markerHeight|markerUnits|markerWidth|maskContentUnits|maskUnits|textLength)$/
const names = new Map([['className', 'class'], ['xlinkHref', 'href']])
const attribute = (key) => {
  if (!names.has(key)) names.set(key, dashed.test(key) && !undashed.test(key) ? kebab(key) : key)
  return names.get(key)
}

export const h = globalThis.h = globalThis.__h = (tag, props, ...children) => {
  // As in React, `<g {...props} />` in a component draws what stood between the component's tags.
  if (!children.length && props?.children != null) children = [].concat(props.children)
  if (typeof tag === 'function') return tag({ ...props, children })
  if (typeof tag !== 'string') throw new TypeError(`A tag in the markup is ${tag}, not a component. Is it imported, and is the name right?`)
  let out = ''
  for (const key in props) {
    let v = props[key]
    if (v == null || v === false || key === 'key' || key === 'children') continue
    if (key === 'style' && typeof v === 'object') v = Object.entries(v).map(([k, x]) => `${k.startsWith('--') ? k : kebab(k)}:${x}`).join(';')
    if (typeof v === 'number' ? !Number.isFinite(v) : v === 'NaN') throw new RangeError(`${key} of <${tag}> is ${v}`)
    if (typeof v === 'function') throw new TypeError(`${key} of <${tag}> is a function. Call it`)
    out += ` ${attribute(key)}="${escape(v)}"`
  }
  const inner = children.map(flat).join('')
  return new Markup(tag === '' ? inner : inner === '' ? `<${tag}${out}/>` : `<${tag}${out}>${inner}</${tag}>`)
}

const f32 = Math.fround
const clamp = (v, lo, hi) => Math.min(hi, Math.max(lo, v))

// The curve parameter at x, solved exactly rather than searched for. From fframes' cubic_bezier.rs.
const bezierParameter = (x, a, b, c) => {
  const j = 1 / Math.max(c, Math.sqrt(x)), k = x * j, l = k * j, s = c * j, q = b * l, m = s * s + q
  const h = -s * (s * s + 1.5 * q) - a * k * l, d = h * h - m * m * m
  let v
  if (m === 0 || d > 1e-12 * h * h) {
    const u = -Math.cbrt(h < 0 ? h - Math.sqrt(d) : h + Math.sqrt(d))
    v = u + m / u
    if (Number.isNaN(v)) v = 0
  } else {
    const r = Math.sqrt(m)
    v = 2 * r * Math.cos(Math.acos(clamp(-h / (m * r), -1, 1)) / 3)
  }
  return Math.min(1, k / (v + s))
}
const bezier = (x1, y1, x2, y2) => {
  if (![x1, y1, x2, y2].every(Number.isFinite)) throw new TypeError('Easing.CubicBezier needs four numbers: x1, y1, x2, y2')
  x1 = clamp(x1, 0, 1)
  x2 = clamp(x2, 0, 1)
  if (x1 === y1 && x2 === y2) return (x) => x
  const a = (3 * x1 - 3 * x2 + 1) / 2, b = x2 - 2 * x1
  return (x) => {
    if (!(x > 0 && x < 1)) return clamp(x, 0, 1)
    const t = bezierParameter(x, a, b, x1)
    return (((3 * y1 - 3 * y2 + 1) * t + 3 * (y2 - 2 * y1)) * t + 3 * y1) * t
  }
}

// fframes counts coarse steps until 32-bit numbers can no longer tell the spring from 1, then scales the count.
// Where a spring is cut off depends on that, so it is repeated here in 32 bits.
const settleTime = (zeta, w0) => {
  const step = f32(0.166667), wd = zeta < 1 ? f32(w0 * f32(Math.sqrt(f32(1 - f32(zeta * zeta))))) : 0
  const b = zeta < 1 ? f32(f32(zeta * w0) / wd) : w0
  let t = 0, still = 0
  while (still < 128) {
    t = f32(t + step)
    const left = zeta < 1
      ? f32(f32(Math.exp(f32(f32(-t * zeta) * w0))) * f32(f32(Math.cos(f32(wd * t))) + f32(b * f32(Math.sin(f32(wd * t))))))
      : f32(f32(1 + f32(b * t)) * f32(Math.exp(f32(-t * w0))))
    still = f32(1 - left) === 1 ? still + 1 : 0
  }
  return f32(t * step)
}
const spring = ({ mass = 1, stiffness = 100, damping = 10 } = {}) => {
  for (const [name, v] of Object.entries({ mass, stiffness, damping })) if (!(v > 0 && v < Infinity)) throw new RangeError(`Easing.Spring: ${name} is ${v}, it must be a number above 0`)
  const zeta = damping / (2 * Math.sqrt(stiffness * mass)), w0 = Math.sqrt(stiffness / mass)
  const wd = zeta < 1 ? w0 * Math.sqrt(1 - zeta * zeta) : 0, b = zeta < 1 ? zeta * w0 / wd : w0
  const ease = (_, t) => 1 - (zeta < 1 ? Math.exp(-t * zeta * w0) * (Math.cos(wd * t) + b * Math.sin(wd * t)) : (1 + b * t) * Math.exp(-t * w0))
  ease.settles = settleTime(f32(f32(damping) / f32(2 * f32(Math.sqrt(f32(stiffness * mass))))), f32(Math.sqrt(f32(stiffness / mass))))
  return ease
}
/** An easing is a function of (progress from 0 to 1, seconds since the start); your own works too. */
export const Easing = {
  Linear: (t) => t,
  EaseIn: bezier(0.42, 0, 1, 1),
  EaseOut: bezier(0, 0, 0.58, 1),
  EaseInOut: bezier(0.42, 0, 0.58, 1),
  CubicBezier: bezier,
  /** Ends by itself when it has come to rest; an `until` or `duration` only cuts it short. */
  Spring: spring,
}

/** An easing over `duration` seconds, for start times that are only known while rendering. */
export class AnimationRuntime {
  constructor(duration, easing = Easing.EaseInOut) {
    if (typeof easing !== 'function') throw new TypeError('The easing must be one of Easing.*, such as Easing.EaseOut')
    this.easing = easing
    this.duration = Math.min(duration, easing.settles ?? Infinity)
  }
  getDuration() { return this.duration }
  solve(seconds) { return this.easing(seconds / this.duration, seconds) }
}

const byte = (from, to, t) => Math.trunc(clamp(f32(from + f32((to - from) * f32(t))), 0, 255))
export class Color {
  /** Red, green and blue from 0 to 255, `a` from 0 to 1. */
  constructor(r, g, b, a = 1) { this.r = r; this.g = g; this.b = b; this.a = a }
  /** #RGB, #RGBA, #RRGGBB or #RRGGBBAA */
  static hex(text) {
    let s = String(text).replace('#', '')
    if (!/^([\da-f]{3,4}|[\da-f]{6}|[\da-f]{8})$/i.test(s)) throw new TypeError(`"${text}" is not a colour like #0ea5e9`)
    if (s.length < 6) s = [...s].map((c) => c + c).join('')
    const [r, g, b, a = 255] = s.match(/../g).map((x) => parseInt(x, 16))
    return Color.rgba(r, g, b, a)
  }
  static hexNum(n) { return Color.hex(n.toString(16).padStart(n <= 0xfff ? 3 : n <= 0xffff ? 4 : n <= 0xffffff ? 6 : 8, '0')) }
  static rgb(r, g, b) { return new Color(r, g, b) }
  /** All four from 0 to 255, as in fframes. */
  static rgba(r, g, b, a) {
    if (a > 0 && a < 1) throw new RangeError(`Color.rgba: the last number goes from 0 to 255, not to 1. For ${a} write ${Math.round(a * 255)}`)
    return new Color(r, g, b, a / 255)
  }
  withAlpha(a) { return Color.rgba(this.r, this.g, this.b, a) }
  isTransparent() { return this.a === 0 }
  isOpaque() { return this.a === 1 }
  mix(to, t) { return new Color(byte(this.r, to.r, t), byte(this.g, to.g, t), byte(this.b, to.b, t), byte(this.a * 255, to.a * 255, t) / 255) }
  toString() {
    const rgb = `${Math.round(this.r)},${Math.round(this.g)},${Math.round(this.b)}`
    return this.a === 1 ? `rgb(${rgb})` : `rgba(${rgb},${+this.a.toFixed(4)})`
  }
}
Object.assign(Color, { BLACK: Color.rgb(0, 0, 0), WHITE: Color.rgb(255, 255, 255), TRANSPARENT: Color.rgba(0, 0, 0, 0), CHROMA_KEY: Color.rgba(0, 177, 64, 0) })

/** Moves, then rotates (in degrees), scales and skews. */
export class Transform {
  /** Also `new Transform({ translateX, translateY, rotate, origin, scale, skewX, skewY })`; `scale` is a number or [x, y]. */
  constructor(x = 0, y = 0, sx = 1, sy = sx, rotate = 0, skewX = 0, skewY = 0, origin = null) {
    if (typeof x === 'object') {
      const { translateX = 0, translateY = 0, scale = 1, ...rest } = x
      only(rest, ['rotate', 'origin', 'skewX', 'skewY'], 'Transform')
      ;[sx, sy] = [scale].flat().concat(scale)
      Object.assign(this, { x: translateX, y: translateY, sx, sy, rotate: 0, skewX: 0, skewY: 0, origin: null }, rest)
    } else Object.assign(this, { x, y, sx, sy, rotate, skewX, skewY, origin })
  }
  static translate(x, y = 0) { return new Transform(x, y) }
  static scale(sx, sy = sx) { return new Transform(0, 0, sx, sy) }
  /** Around the point (`x`, `y`), or around 0,0. */
  static rotate(deg, x, y = 0) { return new Transform(0, 0, 1, 1, deg, 0, 0, x == null ? null : [x, y]) }
  static skew(x, y = 0) { return new Transform(0, 0, 1, 1, 0, x, y) }
  mix(to, t) { return new Transform(...['x', 'y', 'sx', 'sy', 'rotate', 'skewX', 'skewY'].map((k) => this[k] + (to[k] - this[k]) * t), this.origin ?? to.origin) }
  toString() {
    const { x, y, sx, sy, rotate, skewX, skewY, origin } = this
    if (![x, y, sx, sy, rotate, skewX, skewY].every(Number.isFinite)) throw new RangeError(`A Transform has a part that is not a number: ${JSON.stringify(this)}`)
    const parts = []
    if (rotate !== 0) parts.push(`rotate(${rotate}${origin ? ` ${origin[0]} ${origin[1]}` : ''})`)
    if (sx !== 1 || sy !== 1) parts.push(`scale(${sx} ${sy})`)
    if (skewX !== 0) parts.push(`skewX(${skewX})`)
    if (skewY !== 0) parts.push(`skewY(${skewY})`)
    if (x !== 0 || y !== 0 || !parts.length) parts.unshift(`translate(${x} ${y})`)
    return parts.join(' ')
  }
}

/** Throws when `object` has a field that is not in `allowed`: nearly always a typing mistake. */
export const only = (object, allowed, where) => {
  for (const key in object) if (!allowed.includes(key)) throw new TypeError(`${where} has no "${key}". It can have: ${allowed.join(', ')}`)
}

/** `a` to `b` at `t`: numbers, colours, transforms, or lists of numbers. */
export const mix = (a, b, t) => typeof a === 'number' ? a + (b - a) * t : Array.isArray(a) ? a.map((v, n) => mix(v, b[n], t)) : a.mix(b, t)

const animatable = (v, where) => {
  if (typeof v === 'string') return Color.hex(v)
  if (Array.isArray(v)) return v.map((x) => animatable(x, where))
  if (typeof v === 'number' ? Number.isFinite(v) : typeof v?.mix === 'function') return v
  throw new TypeError(`${where} is ${v}. It can be a number, a Color, a Transform or a list of numbers`)
}

/**
 * timeline([{ at, until or duration, from, to, ease }, ...]) gives a function of seconds. A step without an end runs until the
 * next one starts, a spring until it rests, and any other last step for one second.
 */
export const timeline = (steps) => {
  if (typeof steps === 'function') return steps
  if (!Array.isArray(steps) || !steps.length) throw new TypeError('A timeline is a list of steps: [{ at: 0, until: 1, from: 0, to: 100 }]')
  const list = steps.map((s, n) => {
    const where = `Timeline step ${n + 1}`
    only(s, ['at', 'until', 'duration', 'from', 'to', 'ease'], where)
    for (const key of ['at', 'until', 'duration']) if ((key === 'at' || s[key] != null) && !Number.isFinite(s[key])) throw new TypeError(`${where}: ${key} is ${s[key]}, it must be a number of seconds`)
    if (s.ease !== undefined && typeof s.ease !== 'function') throw new TypeError(`${where}: ease must be one of Easing.*, such as Easing.EaseOut`)
    const from = animatable(s.from, `${where}: from`), to = animatable(s.to, `${where}: to`)
    if (from.constructor !== to.constructor || from.length !== to.length) throw new TypeError(`${where}: from and to are different kinds of value`)
    return { at: s.at, end: s.until ?? (s.duration != null ? s.at + s.duration : undefined), from, to, ease: s.ease ?? Easing.EaseInOut }
  }).sort((a, b) => a.at - b.at)
  const last = list[list.length - 1]
  // A last step without an end only marks where a loop begins again.
  const loop = (last.end ?? last.at) - list[0].at
  list.forEach((s, n) => {
    const open = n + 1 < list.length ? list[n + 1].at : s.ease.settles ? Infinity : s.at + 1
    s.runtime = new AnimationRuntime((s.end ?? open) - s.at, s.ease)
    s.end = f32(s.at + s.runtime.duration)
    s.start = f32(s.at)
  })
  const at = (seconds) => {
    const now = f32(seconds)
    if (now < list[0].start) return list[0].from
    let before = list[0]
    for (const s of list) {
      if (now < s.start) return before.to
      if (now < s.end) return mix(s.from, s.to, s.runtime.solve(seconds - s.at))
      before = s
    }
    return last.to
  }
  at.totalDuration = loop || last.end - last.at
  return at
}

const fontOf = (font) => {
  only(font, ['family', 'size', 'weight', 'italic', 'style', 'stretch', 'spacing'], 'A font')
  const { family = 'Arial', size = 16, weight = 500, style = 'normal', italic = style !== 'normal', stretch = 100, spacing = 0 } = font
  return { family, size, weight, italic, stretch, spacing }
}

export class Frame {
  constructor(index, fps, globalIndex = index) { this.index = index; this.fps = fps; this.globalIndex = globalIndex }
  get seconds() { return this.index / this.fps }
  frameToSecond(index) { return index / this.fps }
  secondToFrame(seconds) { return Duration.seconds(seconds).toFrames(this.fps) }
  /** The same moment, counted from the start of the film instead of the scene. */
  intoGlobal() { return new Frame(this.globalIndex, this.fps, this.globalIndex) }
  /** The value of a timeline now. */
  animate(steps) { return timeline(steps)(this.seconds) }
  /** The same, starting again whenever the timeline is over. */
  animateLoop(steps) { const t = timeline(steps); return t(this.seconds % t.totalDuration) }
  animateRuntime({ onSecond, from, to, animationRuntime }) {
    const t = this.seconds - onSecond
    return t < 0 ? from : t > animationRuntime.duration ? to : mix(from, to, animationRuntime.solve(t))
  }
  /** How wide `text` is in a font: { family, size, weight, italic, stretch (percent), spacing }. */
  textWidth(font, text) { return ask('text', { ask: 'width', ...fontOf(font), text: String(text) }) }
  /** `text` cut to `width`, ending with `marker` if something was cut. */
  textFit(font, text, width, marker = '…') { return ask('text', { ask: 'fit', ...fontOf(font), text: String(text), width, marker }) }
  /** The lines of `text` at most `width` wide: [{ text, width }]. */
  textLines(font, text, width) { return ask('text', { ask: 'lines', ...fontOf(font), text: String(text), width }) }
  /** A <text> with one <tspan> for each line. `x` is the left edge of the column, `y` the first baseline. */
  textBreakLines(text, { font, width, x = 0, y = 0, lineHeight = 1.1, align = 'left', fill, opacity, ...rest }) {
    const look = fontOf(font), room = { left: 0, center: 0.5, right: 1 }[align]
    if (room === undefined) throw new TypeError(`align is "${align}". It can be left, center or right`)
    return h('text', { fill, opacity, 'font-family': look.family, 'font-size': look.size, 'font-weight': look.weight, 'font-style': look.italic ? 'italic' : null, 'font-stretch': look.stretch === 100 ? null : `${look.stretch}%`, 'letter-spacing': look.spacing || null, ...rest },
      this.textLines(font, text, width).map((line, n) => h('tspan', { x: x + Math.max(0, width - line.width) * room, y: y + n * lineHeight * look.size }, line.text)))
  }
  /** Loudness per frequency of a sound file now: sampleSize / 2 numbers, lowest first. `window` is hann, hamming or none. */
  visualizeAudioFrame({ file, sampleSize = 256, smoothLevel = 0, window = 'none' }) { return ask('media', { spectrum: file, frame: this.index, fps: this.fps, size: sampleSize, smooth: smoothLevel, window }) }
  /** `count` samples of a sound file from now on, both sides averaged, for a waveform. */
  audioSamples(file, count) { return ask('media', { samples: file, from: Math.round(this.seconds * mediaInfo(file).sampleRate), count }) }
  /** A film file playing from `startFrom`: a name for <image href>. */
  getSyncedVideoFrame(file, { startFrom = 0, looping = false, speed = 1 } = {}) {
    const clip = new Clip(file).at(startFrom).speed(speed)
    return (looping ? clip.looping() : clip).href(this)
  }
  /** The picture at `seconds` of a film file: a name for <image href>. */
  videoFrameAt(file, seconds) { return Clip.still(file, seconds) }
  /** The caption cue at this frame. Unlike Captions, a cue still counts at the exact moment it ends. */
  getSubtitleCue(track) { return track.cueAt(this.#milliseconds()) }
  getSubtitlePhrase(track) { return this.getSubtitleCue(track)?.phrase ?? null }
  /** Every cue that starts before now plus `overlap` milliseconds. */
  getCueStack(track, overlap = 0) { return track.cues.filter((c) => c.start < (this.#milliseconds() + overlap) / 1000) }
  #milliseconds() { return Math.trunc(f32(f32(this.seconds) * 1000)) }
}

const drawn = (made, who) => {
  if (made === undefined) throw new TypeError(`${who} returned nothing. Write \`return\`, or return null for an empty picture`)
  return raw(flat(made))
}

let video, film, ctx
globalThis.__open = (v) => {
  if (!v || typeof v !== 'object') throw new TypeError('The scene file must `export default` an object like { duration: 5, render: (frame) => <circle r="10" /> }')
  video = { fps: 30, width: 1920, height: 1080, background: '#000', ...v }
  for (const key of ['fps', 'width', 'height']) if (!Number.isInteger(video[key]) || video[key] < 1) throw new RangeError(`${key} is ${video[key]}, it must be a whole number above 0`)
  if (video.width % 2 || video.height % 2) throw new RangeError(`The size is ${video.width}x${video.height}. Video needs an even width and height`)
  film = resolveFilm(video)
  if (typeof video.render !== 'function' && !film.scenes.length) throw new TypeError('The scene file must `export default` an object with a render(frame) function, or with scenes')
  const { width, height, fps } = video
  ctx = {
    width, height, fps, durationInFrames: film.frames, scenes: film.scenes,
    /** Draws the scenes that are on screen at `frame`, the later ones on top. */
    renderScenes: (frame) => film.scenes.filter((s) => frame.index >= s.startFrame && frame.index < s.endFrame).map((s) => {
      const local = new Frame(frame.index - s.startFrame, fps, frame.globalIndex)
      try {
        const made = drawn(s.scene.render(local, ctx), 'render')
        const { transition } = s.scene
        return transition && local.index < s.overlapFrames ? transition(made, local.index / s.overlapFrames, ctx) : made
      } catch (e) { throw placed(e, `scene ${s.name}, ${local.seconds.toFixed(2)} s into it`) }
    }),
    getSceneInfo: (scene) => film.scenes.find((s) => s.scene === scene || s.name === scene) ?? null,
    scenesAt: (index) => film.scenes.filter((s) => index >= s.startFrame && index < s.endFrame),
    getSubtitles: loadCaptions,
  }
  return JSON.stringify({ width, height, fps, frames: film.frames, background: String(value(video.background, video)) })
}
const placed = (e, where) => {
  if (e instanceof Error && !e.placed) { e.placed = true; e.message = `${e.message} (${where})` }
  return e
}
globalThis.__timeline = () => JSON.stringify({ fps: video.fps, frames: film.frames, scenes: film.scenes.map((s) => ({ name: s.name, start: s.startFrame, end: s.endFrame })) })
globalThis.__tracks = () => JSON.stringify(resolveTracks(video, film))
globalThis.__frame = (index) => {
  const { width, height, fps } = video
  Math.random = generator(hash(index))
  ids = 0
  const frame = new Frame(index, fps)
  try {
    const made = video.render ? drawn(video.render(frame, ctx), 'render') : ctx.renderScenes(frame)
    return `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${width} ${height}" width="${width}" height="${height}">${flat(made)}</svg>`
  } catch (e) { throw placed(e, `frame ${index}`) }
}
