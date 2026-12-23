// What scene files can use: h() for JSX, easing, timelines, colours, transforms.
class Markup { constructor(s) { this.s = s } toString() { return this.s } }
const escape = (s) => String(s).replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c])
const flat = (c) => c == null || c === false || c === true ? '' : c instanceof Markup ? c.s : Array.isArray(c) ? c.map(flat).join('') : escape(c)

globalThis.h = (tag, props, ...children) => {
  if (typeof tag === 'function') return tag({ ...props, children })
  let out = ''
  for (const key in props) {
    let v = props[key]
    if (v == null || v === false) continue
    if (key === 'style' && typeof v === 'object') v = Object.entries(v).map(([k, x]) => `${k}:${x}`).join(';')
    if (typeof v === 'number' && !Number.isFinite(v)) throw new RangeError(`${key} of <${tag}> is ${v}`)
    out += ` ${key}="${escape(v)}"`
  }
  const inner = children.map(flat).join('')
  return new Markup(tag === '' ? inner : inner === '' ? `<${tag}${out}/>` : `<${tag}${out}>${inner}</${tag}>`)
}

const bezier = (x1, y1, x2, y2) => {
  const at = (a, b, t) => ((1 - 3 * b + 3 * a) * t + (3 * b - 6 * a)) * t * t + 3 * a * t
  return (x) => {
    if (x <= 0 || x >= 1) return x <= 0 ? 0 : 1
    let lo = 0, hi = 1
    for (let n = 0; n < 40; n++) { const mid = (lo + hi) / 2; if (at(x1, x2, mid) < x) lo = mid; else hi = mid }
    return at(y1, y2, (lo + hi) / 2)
  }
}
export const Easing = {
  Linear: (t) => t,
  EaseIn: bezier(0.42, 0, 1, 1),
  EaseOut: bezier(0, 0, 0.58, 1),
  EaseInOut: bezier(0.42, 0, 0.58, 1),
  CubicBezier: bezier,
}

export class Color {
  constructor(r, g, b, a = 1) { this.r = r; this.g = g; this.b = b; this.a = a }
  static hex(s) {
    s = s.replace('#', '')
    if (s.length < 6) s = [...s].map((c) => c + c).join('')
    const n = [0, 2, 4, 6].map((at) => parseInt(s.slice(at, at + 2) || 'ff', 16))
    if (n.some(Number.isNaN)) throw new TypeError(`#${s} is not a colour`)
    return new Color(n[0], n[1], n[2], n[3] / 255)
  }
  mix(to, t) { return new Color(...['r', 'g', 'b', 'a'].map((k) => this[k] + (to[k] - this[k]) * t)) }
  toString() { return `rgba(${Math.round(this.r)},${Math.round(this.g)},${Math.round(this.b)},${+this.a.toFixed(4)})` }
}

export class Transform {
  constructor(x = 0, y = 0, sx = 1, sy = sx, rotate = 0) { Object.assign(this, { x, y, sx, sy, rotate }) }
  static translate(x, y) { return new Transform(x, y) }
  static scale(sx, sy = sx) { return new Transform(0, 0, sx, sy) }
  static rotate(deg) { return new Transform(0, 0, 1, 1, deg) }
  mix(to, t) { return new Transform(...['x', 'y', 'sx', 'sy', 'rotate'].map((k) => this[k] + (to[k] - this[k]) * t)) }
  toString() { return `translate(${this.x} ${this.y}) rotate(${this.rotate}) scale(${this.sx} ${this.sy})` }
}

export const mix = (a, b, t) => typeof a === 'number' ? a + (b - a) * t : a.mix(b, t)

// timeline([{ at, until or duration, from, to, ease }, ...]); a step without an end runs until the next one starts.
export const timeline = (steps) => {
  const list = steps.map((s, n) => ({ ease: Easing.EaseInOut, ...s, until: s.until ?? (s.duration != null ? s.at + s.duration : steps[n + 1]?.at ?? s.at + 1) }))
  return (seconds) => {
    let now = list[0]
    for (const s of list) if (seconds >= s.at) now = s
    if (seconds <= now.at) return now.from
    if (seconds >= now.until) return now.to
    return mix(now.from, now.to, now.ease((seconds - now.at) / (now.until - now.at)))
  }
}

class Frame {
  constructor(index, fps, globalIndex = index) { Object.assign(this, { index, fps, globalIndex }) }
  get seconds() { return this.index / this.fps }
  animate(t) { return (typeof t === 'function' ? t : timeline(t))(this.seconds) }
}

let video
globalThis.__open = (v) => {
  if (!v || typeof v.render !== 'function') throw new TypeError('The scene file must `export default` an object with a render(frame) function')
  video = { fps: 30, width: 1920, height: 1080, background: '#000', duration: 5, ...v }
  return [video.width, video.height, video.fps, Math.max(1, Math.round(video.duration * video.fps)), String(video.background)].join(' ')
}
globalThis.__frame = (index) => {
  const { width, height } = video
  return `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${width} ${height}" width="${width}" height="${height}">${flat(video.render(new Frame(index, video.fps), { width, height }))}</svg>`
}
