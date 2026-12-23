// Lengths, scenes and their transitions, sound and clips: everything about when something plays.
import { h, mediaInfo, only, uniqueId } from 'bloodyframes'

export const value = (v, self) => typeof v === 'function' ? v.call(self) : v

// 32-bit seconds are a little off: 2.1 s at 30 fps is 62.999996 frames. A time this close to the next frame is that frame.
/** The frame that shows `seconds`, which is also how many whole frames fit in it. */
export const secondsToFrames = (seconds, fps) => {
  const frames = seconds * fps
  return frames > 0 ? Math.floor(frames + Math.max(1e-3, frames * 4 * 2 ** -23)) : 0
}
const lengthOf = (file) => mediaInfo(file).seconds

/** A length of time. Plain numbers are seconds. */
export class Duration {
  constructor(kind, a, b) { this.kind = kind; this.a = a; this.b = b }
  static of(v, where = 'duration') {
    if (v instanceof Duration) return v
    if (!Number.isFinite(v)) throw new TypeError(`${where} is ${v}. It can be a number of seconds or a Duration`)
    return Duration.seconds(v)
  }
  static seconds(n) { return new Duration('seconds', n) }
  static frames(n) { return new Duration('frames', n) }
  /** As long as a file in `media/`. */
  static fromAudio(file) { return new Duration('file', file) }
  static fromVideo(file) { return new Duration('file', file) }
  plus(d) { return new Duration('plus', this, Duration.of(d)) }
  minus(d) { return new Duration('minus', this, Duration.of(d)) }
  /** `audioFrames` gives the length of the sound, for Duration.auto. */
  toFrames(fps, audioFrames) {
    const { kind, a, b } = this
    if (kind === 'seconds') return secondsToFrames(a, fps)
    if (kind === 'frames') return a
    if (kind === 'file') return secondsToFrames(lengthOf(a), fps)
    if (kind === 'plus') return a.toFrames(fps, audioFrames) + b.toFrames(fps, audioFrames)
    if (kind === 'minus') return Math.max(0, a.toFrames(fps, audioFrames) - b.toFrames(fps, audioFrames))
    if (kind === 'auto' && audioFrames) return audioFrames()
    throw new TypeError(kind === 'auto' ? 'Duration.auto needs sound or scenes to take the length from' : 'Eof is the end of a sound file: use it for `until` of a track')
  }
  /** Exact seconds, for sound. `eof` gives the moment the file of the track ends. */
  toSeconds(fps, eof) {
    const { kind, a, b } = this
    const seconds = kind === 'seconds' ? a : kind === 'frames' ? a / fps : kind === 'file' ? lengthOf(a)
      : kind === 'plus' ? a.toSeconds(fps, eof) + b.toSeconds(fps, eof)
      : kind === 'minus' ? a.toSeconds(fps, eof) - b.toSeconds(fps, eof)
      : kind === 'eof' && eof ? eof() : NaN
    if (Number.isNaN(seconds)) throw new TypeError('A sound can start at a number of seconds or a Duration, and end at those or at Eof')
    return Math.max(0, seconds)
  }
}
/** As long as the scenes, or as the sound when there are none. */
Duration.auto = new Duration('auto')
/** The end of the sound file of a track. */
export const Eof = new Duration('eof')

/** How many seconds a scene shares with its neighbours. They are added to its duration. */
export const Overlap = {
  previous: (seconds) => ({ previous: seconds }),
  next: (seconds) => ({ next: seconds }),
  previousAndNext: (previous, next) => ({ previous, next }),
  none: {},
}

const moving = (seconds, draw) => Object.assign(draw, { seconds })
const ways = { left: [1, 0], right: [-1, 0], up: [0, 1], down: [0, -1] }
const way = (name) => { if (!ways[name]) throw new TypeError(`"${name}" is not a direction. Use left, right, up or down`); return ways[name] }
const smooth = (t) => t * t * (3 - 2 * t)
/**
 * How a scene comes in over the one before it. Your own is a function (markup, progress, { width, height }) => markup, with the
 * length given by `overlap`.
 */
export const Transition = {
  fade: (seconds = 0.5) => moving(seconds, (scene, t) => h('g', { opacity: t }, scene)),
  slide: (seconds = 0.5, towards = 'left') => {
    const [x, y] = way(towards)
    return moving(seconds, (scene, t, { width, height }) => h('g', { transform: `translate(${x * width * (1 - smooth(t))} ${y * height * (1 - smooth(t))})` }, scene))
  },
  wipe: (seconds = 0.5, towards = 'left') => {
    const [x, y] = way(towards)
    return moving(seconds, (scene, t, { width, height }) => {
      const id = uniqueId('wipe'), w = x ? width * smooth(t) : width, hgt = y ? height * smooth(t) : height
      if (w <= 0 || hgt <= 0) return null
      return [h('clipPath', { id }, h('rect', { x: x > 0 ? width - w : 0, y: y > 0 ? height - hgt : 0, width: w, height: hgt })), h('g', { 'clip-path': `url(#${id})` }, scene)]
    })
  },
}

// Scenes as a list, or as { Intro, Outro } so that they get their names.
const listed = (scenes) => Array.isArray(scenes) ? scenes.map((scene, n) => [scene?.name || `Scene${n + 1}`, scene]) : Object.entries(scenes ?? {}).map(([key, scene]) => [scene?.name || key, scene])

/** Puts the scenes of a video one after another, in frames. */
export const resolveFilm = (video) => {
  const { fps } = video, scenes = []
  let end = 0
  const all = listed(value(video.scenes, video))
  all.forEach(([name, scene], index) => {
    if (typeof scene?.render !== 'function') throw new TypeError(`Scene ${name} has no render(frame) function`)
    const wanted = value(scene.duration, scene) ?? (scene.audio ? Duration.auto : undefined)
    if (wanted === undefined) throw new TypeError(`Scene ${name} has no duration`)
    const length = Duration.of(wanted, `The duration of scene ${name}`).toFrames(fps, () => soundEnd(scene, fps, `Scene ${name}`))
    const asked = value(scene.overlap, scene) ?? scene.transition?.seconds ?? 0
    const { previous = 0, next = 0, ...rest } = typeof asked === 'number' ? { previous: asked } : asked
    only(rest, ['previous', 'next'], `The overlap of scene ${name}`)
    const before = secondsToFrames(previous, fps), after = secondsToFrames(next, fps)
    if (before > end) throw new RangeError(index === 0 ? `Scene ${name} is the first, so it cannot overlap a previous one` : `Scene ${name} overlaps by ${previous} s, but only ${end / fps} s come before it`)
    scenes.push({ name, scene, index, startFrame: end - before, endFrame: end + length + after, durationInFrames: length, overlapFrames: before, totalScenesInVideo: all.length, isLast: index === all.length - 1 })
    end = Math.max(0, end + length - after)
  })
  const wanted = value(video.duration, video) ?? (scenes.length || video.audio ? Duration.auto : 5)
  const frames = wanted === Duration.auto && scenes.length ? end : Duration.of(wanted).toFrames(fps, () => soundEnd(video, fps, 'The video'))
  return { frames: Math.max(1, frames), scenes }
}

const soundEnd = (owner, fps, who) => {
  const ends = placed(owner, fps, 0, who).filter((t) => t.end !== null || !t.loop)
    .map((t) => secondsToFrames(t.end ?? t.start + Math.max(0, lengthOf(t.file) - t.offset) / t.rate, fps))
  if (!ends.length) throw new TypeError(`${who} takes its duration from its sound, but has none that ends`)
  return Math.max(...ends)
}

const curves = ['linear', 'equalPower', 'sCurve', 'exponential']
const settings = (given, defaults, where) => { only(given, Object.keys(defaults), where); return { ...defaults, ...given } }
/** Steps for `effects` of a track, applied in order. */
export const Effect = {
  normalizeLufs: (lufs) => ({ type: 'normalizeLufs', lufs }),
  highpass: (hz, q = Math.SQRT1_2) => ({ type: 'highpass', hz, q }),
  lowpass: (hz, q = Math.SQRT1_2) => ({ type: 'lowpass', hz, q }),
  lowShelf: (hz, db) => ({ type: 'lowShelf', hz, db }),
  highShelf: (hz, db) => ({ type: 'highShelf', hz, db }),
  peak: (hz, db, q) => ({ type: 'peak', hz, db, q }),
  compress: (o = {}) => ({ type: 'compress', ...settings(o, { thresholdDb: -18, ratio: 3, attack: 0.01, release: 0.15, kneeDb: 6, makeupDb: 0 }, 'Effect.compress') }),
  width: (width) => ({ type: 'width', width: Math.max(0, width) }),
}

const trackFields = ['file', 'at', 'until', 'duration', 'gainDb', 'volume', 'pan', 'fadeIn', 'fadeOut', 'fadeCurve', 'offset', 'rate', 'voice', 'loop', 'duck', 'effects']
const clamp = (v, lo, hi) => Math.min(hi, Math.max(lo, v))
// The tracks of a video or scene that starts at `start` seconds, with their places in seconds of the film.
const placed = (owner, fps, start, who) => (value(owner.audio, owner) ?? []).map((t, n) => {
  const where = `${who}, audio track ${n + 1}`
  only(t, trackFields, where)
  if (typeof t.file !== 'string') throw new TypeError(`${where} has no file`)
  for (const key of ['gainDb', 'volume', 'pan', 'fadeIn', 'fadeOut', 'offset', 'rate']) if (t[key] !== undefined && !Number.isFinite(t[key])) throw new TypeError(`${where}: ${key} is ${t[key]}, it must be a number`)
  if (t.fadeCurve !== undefined && !curves.includes(t.fadeCurve)) throw new TypeError(`${where}: fadeCurve can be ${curves.join(', ')}`)
  for (const e of t.effects ?? []) if (!e?.type) throw new TypeError(`${where}: effects are made with Effect, such as Effect.highpass(80)`)
  const at = Duration.of(t.at ?? 0, `${where}: at`), rate = clamp(t.rate ?? 1, 0.05, 20), offset = Math.max(0, t.offset ?? 0)
  const from = at.toSeconds(fps)
  const until = t.until != null ? Duration.of(t.until, `${where}: until`) : t.duration != null ? at.plus(t.duration) : Eof
  // A plain end of file stays open: the mixer knows it, and asking here would open every sound file for each worker.
  const to = until === Eof ? null : until.toSeconds(fps, () => from + (lengthOf(t.file) - offset) / rate)
  return {
    file: t.file, start: start + from, end: to === null ? null : start + Math.max(from, to), offset, rate, loop: t.loop === true,
    gainDb: t.volume !== undefined ? 20 * Math.log10(Math.max(t.volume, 1e-6)) : t.gainDb ?? 0,
    pan: clamp(t.pan ?? 0, -1, 1), fadeIn: Math.max(0, t.fadeIn ?? 0), fadeOut: Math.max(0, t.fadeOut ?? 0), fadeCurve: t.fadeCurve ?? 'equalPower',
    voice: t.voice === true, effects: t.effects ?? [],
    duck: t.duck ? settings(t.duck === true ? {} : t.duck, { depthDb: -12, attack: 0.2, hold: 0.3, release: 0.8, mergeGap: 0.8 }, `${where}: duck`) : null,
  }
})
/** Every track of the video and its scenes, cut to the length of the film. */
export const resolveTracks = (video, film) => {
  const length = film.frames / video.fps
  return [...placed(video, video.fps, 0, 'The video'), ...film.scenes.flatMap((s) => placed(s.scene, video.fps, s.startFrame / video.fps, `Scene ${s.name}`))]
    .filter((t) => t.start < length).map((t) => ({ ...t, end: t.end === null ? null : Math.min(t.end, length) }))
}

/** The seconds `from` to `to` of a film file, or all of it. Draw it with <image href={clip.href(frame)} />. */
export class Clip {
  constructor(file, from = 0, to = Infinity) {
    if (typeof file !== 'string') throw new TypeError('A Clip needs the name of a file in media/')
    Object.assign(this, { file, from, to, starts: 0, rate: 1, backwards: false, loops: false })
  }
  #with(change) { return Object.assign(new Clip(this.file, this.from, this.to), this, change) }
  /** The second of the scene when it starts. */
  at(seconds) { return this.#with({ starts: seconds }) }
  speed(speed) {
    if (!(speed > 0)) throw new RangeError(`The speed of a clip is ${speed}, it must be above 0`)
    return this.#with({ rate: Math.max(1, Math.round(speed * 1000)) / 1000 })
  }
  reverse() {
    if (this.to === Infinity) throw new RangeError(`${this.file} can only play backwards if the clip has an end: new Clip(file, from, to)`)
    return this.#with({ backwards: true })
  }
  looping() { return this.#with({ loops: true }) }
  /** How long it plays, in seconds. */
  get seconds() { return Math.max(0, this.to - this.from) / this.rate }
  /** The same as a `duration` for a scene. A clip without an end lasts for the rest of its file. */
  duration() { return this.to < Infinity ? Duration.seconds(this.seconds) : Duration.fromVideo(this.file).minus(this.from) }
  /** The second of the file on frame `index` of the clip, or null when it is over. */
  sourceSeconds(index, fps) {
    const count = this.to < Infinity ? secondsToFrames(this.seconds, fps) : Infinity
    if (count === 0 || (index >= count && !this.loops)) return null
    const step = this.rate / fps, played = (count < Infinity ? index % count : index) * step
    if (this.backwards) return Math.max(this.from, this.to - step - played)
    return this.from + played
  }
  /** `width`: decode at this many pixels, which is quicker for a large film shown small. */
  href(frame, { width } = {}) {
    const index = frame.index - secondsToFrames(this.starts, frame.fps)
    const seconds = index < 0 ? null : this.sourceSeconds(index, frame.fps)
    return seconds === null ? null : Clip.still(this.file, seconds) + (width ? `&w=${Math.round(width)}` : '') + (this.loops && this.to === Infinity ? `&loop=${this.from}` : '')
  }
  static still(file, seconds) { return `${file}#t=${+seconds.toFixed(6)}` }
}
