// Plays Lottie animations: turns one moment of a Lottie file into SVG markup.
//
// A file is prepared once per data object. Whatever does not move is worked out then or on first use,
// and kept as text. Angles, trims and modifiers follow lottie-web, the player these files are made for.
import * as core from 'bloodyframes'

const Markup = h('').constructor
let used = 0
const uniqueId = core.uniqueId ?? ((prefix) => `${prefix}-${used++}`) // core's starts again at every frame
const MARK = '\x01' // stands for the instance's id prefix until the markup leaves this file
const SHARED = '\x02' // the same, for compositions that several layers point to
const ROUND = 0.5519 // handle length that makes a quarter circle

const short = (v) => (v > -1e9 && v < 1e9 ? Math.round(v * 1000) / 1000 : 0)
const fine = (v) => (v > -1e9 && v < 1e9 ? Math.round(v * 1e6) / 1e6 : 0)
const snap = (v) => Math.round(v * 1e4) / 1e4 // 2.9999999 is frame 3
const list = (v) => (Array.isArray(v) ? v : [v])
const clamp = (v, lo, hi) => (v < lo ? lo : v > hi ? hi : v)
const mix = (a, b, x) => a + (b - a) * x
const rad = Math.PI / 180

// Values that may move. `at(t)` takes a frame number in the time of the layer's composition.
class Still {
  constructor(v) { this.v = v; this.moves = false }
  at() { return this.v }
}

const curves = new Map()
const linear = (x) => x
const bezier = (x1, y1, x2, y2) => {
  if (x1 === y1 && x2 === y2) return linear
  const key = `${x1},${y1},${x2},${y2}`
  let ease = curves.get(key)
  if (ease) return ease
  const cx = 3 * x1, bx = 3 * (x2 - x1) - cx, ax = 1 - cx - bx
  const cy = 3 * y1, by = 3 * (y2 - y1) - cy, ay = 1 - cy - by
  let lastX = 0, lastY = 0
  ease = (x) => {
    if (x <= 0 || x >= 1) return x <= 0 ? 0 : 1
    if (x === lastX) return lastY
    let lo = 0, hi = 1, t = x
    for (let n = 0; n < 40; n++) {
      const off = ((ax * t + bx) * t + cx) * t - x
      if (Math.abs(off) < 1e-7) break
      if (off > 0) hi = t; else lo = t
      const next = t - off / ((3 * ax * t + 2 * bx) * t + cx)
      t = next > lo && next < hi ? next : (lo + hi) / 2
    }
    lastX = x
    return lastY = ((ay * t + by) * t + cy) * t
  }
  curves.set(key, ease)
  return ease
}
const eases = ({ i, o }) => {
  if (!i || !o) return [linear]
  const [x1, y1, x2, y2] = [o.x, o.y, i.x, i.y].map(list)
  const pick = (a, n) => +(a[n] ?? a[0] ?? 0)
  return Array.from({ length: Math.max(x1.length, y1.length, x2.length, y2.length) },
    (_, n) => bezier(clamp(pick(x1, n), 0, 1), pick(y1, n), clamp(pick(x2, n), 0, 1), pick(y2, n)))
}

// A motion path, measured so that speed along it follows the easing.
const measureRoute = ({ from, to, leave, arrive }) => {
  const xs = [from[0]], ys = [from[1]], far = [0], steps = 120
  const bend = (n, t, u) => u * u * u * from[n] + 3 * u * u * t * (from[n] + leave[n]) + 3 * u * t * t * (to[n] + arrive[n]) + t * t * t * to[n]
  for (let k = 1; k <= steps; k++) {
    xs.push(bend(0, k / steps, 1 - k / steps))
    ys.push(bend(1, k / steps, 1 - k / steps))
    far.push(far[k - 1] + Math.hypot(xs[k] - xs[k - 1], ys[k] - ys[k - 1]))
  }
  return { xs, ys, far }
}
const along = ({ xs, ys, far }, x) => {
  const want = clamp(x, 0, 1) * far[far.length - 1]
  let lo = 0, hi = far.length - 1
  while (hi - lo > 1) { const mid = (lo + hi) >> 1; if (far[mid] <= want) lo = mid; else hi = mid }
  const part = far[hi] > far[lo] ? (want - far[lo]) / (far[hi] - far[lo]) : 0
  return [mix(xs[lo], xs[hi], part), mix(ys[lo], ys[hi], part)]
}
// The handles only bend the route when they leave the straight line between the two places.
const isBent = ({ from: [x1, y1], to: [x2, y2], leave, arrive }) => {
  const off = (x, y) => Math.abs(x1 * y2 + y1 * x + x2 * y - x * y2 - y * x1 - x2 * y1) > 0.001
  if (x1 === x2 && y1 === y2) return leave.some(Boolean) || arrive.some(Boolean)
  return off(x1 + leave[0], y1 + leave[1]) || off(x2 + arrive[0], y2 + arrive[1])
}

const blendNumber = (k, x) => mix(k.from, k.to, k.ease[0](x))
const blendVector = (k, x) => {
  const { from, to, ease } = k
  if (k.leave) {
    k.route ??= isBent(k) && measureRoute(k)
    if (k.route) return along(k.route, ease[0](x))
  }
  const same = ease.length === 1 ? ease[0](x) : 0
  return from.map((v, n) => mix(v, to[n] ?? v, ease.length === 1 ? same : (ease[n] ?? ease[0])(x)))
}
const blendPath = ({ from, to, ease }, x) => {
  const p = [], size = Math.min(from.p.length, to.p.length)
  x = ease[0](x)
  for (let n = 0; n < size; n++) p.push(mix(from.p[n], to.p[n], x))
  return { closed: from.closed, p }
}

class Track {
  constructor(keys, blend) { this.keys = keys; this.blend = blend; this.moves = true; this.near = 0 }
  at(t) {
    const { keys } = this, last = keys.length - 1
    if (t <= keys[0].t) return keys[0].from
    if (t >= keys[last].t) return keys[last].from
    let n = this.near
    if (keys[n].t > t) n = 0
    while (keys[n + 1].t <= t) n++
    this.near = n
    const k = keys[n]
    return k.hold ? k.from : this.blend(k, (t - k.t) / (keys[n + 1].t - k.t))
  }
}

let slots // named values the file being prepared shares between its parts
const isKeyed = (k) => Array.isArray(k) && typeof k[0] === 'object' && k[0] !== null && 't' in k[0]
const plain = (data) => (data && data.sid && slots?.[data.sid]?.p) || data
const track = (data, fallback, read, blend) => {
  data = plain(data)
  const k = data != null && typeof data === 'object' && 'k' in data ? data.k : data
  if (k == null) return new Still(fallback)
  if (!isKeyed(k)) return new Still(read(k))
  // Files from before 2018 keep the end value of a step in `e`, and give the last key no value.
  let end
  const keys = k.map((key) => {
    const from = key.s ?? end ?? key.e
    end = key.e ?? from
    return { t: key.t, from: read(from), hold: key.h === 1, ease: eases(key), end: read(end), leave: key.to, arrive: key.ti }
  })
  keys.forEach((key, n) => { key.to = k[n + 1]?.s != null ? keys[n + 1].from : key.end; if (!key.leave || !key.arrive) key.leave = null })
  return keys.length === 1 ? new Still(keys[0].from) : new Track(keys, blend)
}
const number = (data, fallback = 0, scale = 1) => track(data, fallback, (v) => +list(v)[0] * scale, blendNumber)
const vector = (data, fallback = [0, 0], scale = 1) => track(data, fallback, (v) => list(v).map((x) => x * scale), blendVector)
const derived = (parts, make) =>
  parts.some((p) => p.moves) ? { moves: true, at: (t) => make(...parts.map((p) => p.at(t))) } : new Still(make(...parts.map((p) => p.at(0))))

// Transforms are SVG's [a b c d e f].
const times = (m, n) => [
  m[0] * n[0] + m[2] * n[1], m[1] * n[0] + m[3] * n[1],
  m[0] * n[2] + m[2] * n[3], m[1] * n[2] + m[3] * n[3],
  m[0] * n[4] + m[2] * n[5] + m[4], m[1] * n[4] + m[3] * n[5] + m[5],
]
const isPlain = (m) => m[0] === 1 && m[1] === 0 && m[2] === 0 && m[3] === 1 && m[4] === 0 && m[5] === 0
const matrixText = (m) => (m.text ??= m[1] === 0 && m[2] === 0 && m[0] === 1 && m[3] === 1
  ? `translate(${short(m[4])} ${short(m[5])})`
  : `matrix(${fine(m[0])} ${fine(m[1])} ${fine(m[2])} ${fine(m[3])} ${short(m[4])} ${short(m[5])})`)
const around = (a, b, c, d, [x, y]) => [a, b, c, d, x - a * x - c * y, y - b * x - d * y]
const turned = (deg) => [Math.cos(deg * rad), Math.sin(deg * rad), -Math.sin(deg * rad), Math.cos(deg * rad), 0, 0]

const compose = (place, anchor, scale, turn, skew, axis) => {
  let m = turn ? turned(turn) : [1, 0, 0, 1, 0, 0]
  if (skew) m = times(times(times(m, turned(-axis)), [1, 0, Math.tan(-skew * rad), 1, 0, 0]), turned(axis))
  const sx = scale[0] / 100, sy = (scale[1] ?? scale[0]) / 100
  const a = m[0] * sx, b = m[1] * sx, c = m[2] * sy, d = m[3] * sy
  return [a, b, c, d, place[0] - a * anchor[0] - c * anchor[1], place[1] - b * anchor[0] - d * anchor[1]]
}
// A 3D layer seen straight on: turn its two flat axes in space and drop the depth.
const tilt = (rx, ry, rz, [ox = 0, oy = 0, oz = 0]) => {
  const spin = (v, p, q, deg) => {
    const c = Math.cos(deg * rad), s = Math.sin(deg * rad), a = v[p], b = v[q]
    v[p] = a * c - b * s
    v[q] = a * s + b * c
  }
  return [[1, 0, 0], [0, 1, 0]].flatMap((v) => {
    spin(v, 0, 1, rz); spin(v, 2, 0, ry); spin(v, 1, 2, rx)
    spin(v, 0, 1, oz); spin(v, 2, 0, oy); spin(v, 1, 2, ox)
    return [v[0], v[1]]
  })
}

const placeOf = (p) => (p && p.k === undefined && p.x ? derived([number(p.x), number(p.y)], (x, y) => [x, y]) : vector(p))
const transform = (ks = {}, follows = false) => {
  const place = placeOf(ks.p), anchor = vector(ks.a), scale = vector(ks.s, [100, 100]), skew = number(ks.sk), axis = number(ks.sa)
  const parts = [place, anchor, scale, number(ks.r), skew, axis]
  if (!ks.r && (ks.rx || ks.ry || ks.rz)) {
    const space = [number(ks.rx), number(ks.ry), number(ks.rz), vector(ks.or, [0, 0, 0])]
    return derived([...parts, ...space], (p, a, s, r, k, x, rx, ry, rz, or) =>
      times([1, 0, 0, 1, p[0], p[1]], times([...tilt(rx, ry, rz, or), 0, 0], compose([0, 0], a, s, r, k, x))))
  }
  if (!follows || !place.moves) return derived(parts, compose)
  const keys = [ks.p, ks.p.x, ks.p.y].flatMap((p) => (isKeyed(p?.k) ? p.k : [])).map((k) => k.t)
  const first = Math.min(...keys), last = Math.max(...keys)
  return {
    moves: true,
    at: (t) => {
      const now = clamp(t, first + 0.01, last), [x, y] = place.at(now), [px, py] = place.at(now - 0.01)
      return compose(place.at(t), anchor.at(t), scale.at(t), parts[3].at(t) + Math.atan2(y - py, x - px) / rad, skew.at(t), axis.at(t))
    },
  }
}

// A path is { closed, p }, six numbers per corner: the corner, the handle leaving it, the handle arriving.
const readPath = (v, closed) => {
  const p = []
  v = list(v)[0]
  v.v.forEach(([x, y], n) => p.push(x, y, x + v.o[n][0], y + v.o[n][1], x + v.i[n][0], y + v.i[n][1]))
  return { closed: v.c ?? closed ?? false, p }
}
const pathOf = (data, closed) => track(data, { closed: false, p: [] }, (v) => readPath(v, closed), blendPath)
const backwards = ({ closed, p }) => {
  const out = []
  for (let n = 0; n < p.length; n += 6) {
    const at = n === 0 ? 0 : p.length - n
    out.push(p[at], p[at + 1], p[at + 4], p[at + 5], p[at + 2], p[at + 3])
  }
  return { closed, p: out }
}
const rectangle = ([x, y], [w, height], r) => {
  const a = w / 2, b = height / 2, round = Math.max(0, Math.min(a, b, r)), k = round * (1 - ROUND)
  const corners = round === 0
    ? [[a, -b], [a, b], [-a, b], [-a, -b]].map(([cx, cy]) => [cx, cy, cx, cy, cx, cy])
    : [
      [a, round - b, a, round - b, a, k - b], [a, b - round, a, b - k, a, b - round],
      [a - round, b, a - round, b, a - k, b], [round - a, b, k - a, b, round - a, b],
      [-a, b - round, -a, b - round, -a, b - k], [-a, round - b, -a, k - b, -a, round - b],
      [round - a, -b, round - a, -b, k - a, -b], [a - round, -b, a - k, -b, a - round, -b],
    ]
  return { closed: true, p: corners.flat().map((v, n) => v + (n % 2 ? y : x)) }
}
const ellipse = ([x, y], [w, height]) => {
  const a = w / 2, b = height / 2, k = a * ROUND, l = b * ROUND
  return { closed: true, p: [
    x, y - b, x + k, y - b, x - k, y - b, x + a, y, x + a, y + l, x + a, y - l,
    x, y + b, x - k, y + b, x + k, y + b, x - a, y, x - a, y - l, x - a, y + l,
  ] }
}
const star = (pointed) => ([x, y], points, turn, outer, outerRound, inner, innerRound) => {
  const count = Math.floor(points) * (pointed ? 2 : 1), step = (2 * Math.PI) / count, p = []
  for (let n = 0; n < count; n++) {
    const r = pointed && n % 2 ? inner : outer, round = (pointed && n % 2 ? innerRound : outerRound) / 100
    const reach = ((2 * Math.PI * r) / (count * (pointed ? 2 : 4))) * round
    const angle = turn * rad - Math.PI / 2 + n * step, cos = Math.cos(angle), sin = Math.sin(angle)
    const cx = x + r * cos, cy = y + r * sin
    p.push(cx, cy, cx - sin * reach, cy + cos * reach, cx + sin * reach, cy - cos * reach)
  }
  return { closed: true, p }
}

const trace = (path, m) => {
  if (!m && path.text !== undefined) return path.text
  const p = m ? [] : path.p.map(short), size = path.p.length
  if (m) for (let n = 0; n < size; n += 2) {
    const x = path.p[n], y = path.p[n + 1]
    p.push(short(m[0] * x + m[2] * y + m[4]), short(m[1] * x + m[3] * y + m[5]))
  }
  let out = size ? `M${p[0]} ${p[1]}` : ''
  const line = (a, b) => p[a] === p[a + 2] && p[a + 1] === p[a + 3] && p[b] === p[b + 4] && p[b + 1] === p[b + 5]
  const reach = (a, b) => `C${p[a + 2]} ${p[a + 3]} ${p[b + 4]} ${p[b + 5]} ${p[b]} ${p[b + 1]}`
  for (let n = 6; n < size; n += 6) out += line(n - 6, n) ? `L${p[n]} ${p[n + 1]}` : reach(n - 6, n)
  if (path.closed && size) out += line(size - 6, 0) ? 'Z' : `${reach(size - 6, 0)}Z`
  if (!m) path.text = out
  return out
}

// Trimming. `measured` gives each piece its length, and curves a table to find a place by distance.
const TABLE = 32
const measured = (path) => {
  if (path.pieces) return path
  const { p, closed } = path, count = p.length / 6 - (closed ? 0 : 1)
  path.pieces = []
  path.length = 0
  for (let n = 0; n < count; n++) {
    const a = n * 6, b = (a + 6) % p.length
    const c = [p[a], p[a + 1], p[a + 2], p[a + 3], p[b + 4], p[b + 5], p[b], p[b + 1]]
    const piece = { c, length: 0, table: null }
    if (c[0] === c[2] && c[1] === c[3] && c[4] === c[6] && c[5] === c[7]) piece.length = Math.hypot(c[6] - c[0], c[7] - c[1])
    else {
      piece.table = [0]
      let x = c[0], y = c[1]
      for (let k = 1; k <= TABLE; k++) {
        const t = k / TABLE, u = 1 - t, q = [u * u * u, 3 * u * u * t, 3 * u * t * t, t * t * t]
        const nx = q[0] * c[0] + q[1] * c[2] + q[2] * c[4] + q[3] * c[6], ny = q[0] * c[1] + q[1] * c[3] + q[2] * c[5] + q[3] * c[7]
        piece.table.push(piece.length += Math.hypot(nx - x, ny - y))
        x = nx
        y = ny
      }
    }
    path.length += piece.length
    path.pieces.push(piece)
  }
  return path
}
const cutPiece = ({ c, length, table }, from, to) => {
  if (from <= 0 && to >= length) return c
  if (!table) {
    const at = (d) => [mix(c[0], c[6], d / length), mix(c[1], c[7], d / length)], a = at(from), b = at(to)
    return [...a, ...a, ...b, ...b]
  }
  const find = (d) => {
    let n = 1
    while (n < TABLE && table[n] < d) n++
    return clamp((n - 1 + (d - table[n - 1]) / (table[n] - table[n - 1] || 1)) / TABLE, 0, 1)
  }
  const s = find(from), e = find(to), out = []
  for (const [t, u, v] of [[s, s, s], [s, s, e], [s, e, e], [e, e, e]]) for (const n of [0, 1])
    out.push(mix(mix(mix(c[n], c[n + 2], t), mix(c[n + 2], c[n + 4], t), u), mix(mix(c[n + 2], c[n + 4], t), mix(c[n + 4], c[n + 6], t), u), v))
  return out
}
const slice = (path, from, to, p = []) => {
  let start = 0
  for (const piece of measured(path).pieces) {
    const a = Math.max(from - start, 0), b = Math.min(to - start, piece.length)
    start += piece.length
    if (b - a <= 1e-6) continue
    const c = cutPiece(piece, a, b), end = p.length
    if (end === 0) p.push(c[0], c[1], c[2], c[3], c[0], c[1])
    else { p[end - 4] = c[2]; p[end - 3] = c[3] }
    p.push(c[6], c[7], c[6], c[7], c[4], c[5])
  }
  return p
}
const cut = (paths, spans) => {
  if (spans.length === 2 && paths.length === 1 && paths[0].closed) {
    return [{ closed: false, p: slice(paths[0], spans[1][0], spans[1][1], slice(paths[0], spans[0][0], spans[0][1])) }]
  }
  const out = []
  for (const [from, to] of spans) {
    let start = 0
    for (const path of paths) {
      const a = Math.max(from - start, 0), b = Math.min(to - start, measured(path).length)
      start += path.length
      if (b - a > 1e-6) out.push(a <= 0 && b >= path.length - 1e-6 ? path : { closed: false, p: slice(path, a, b) })
    }
  }
  return out
}
const lengthOf = (paths) => paths.reduce((sum, p) => sum + measured(p).length, 0)
const trim = ({ start, end, offset, inTurn }) => (shapes, t) => {
  const turn = (((offset.at(t) / 360) % 1) + 1) % 1
  let s = clamp(start.at(t), 0, 1) + turn, e = clamp(end.at(t), 0, 1) + turn
  if (s > e) [s, e] = [e, s]
  if (e - s < 1e-6) { for (const shape of shapes) shape.paths = []; return }
  if (e - s > 1 - 1e-6 && turn < 1e-6) return
  const spans = e <= 1 ? [[s, e]] : s >= 1 ? [[s - 1, e - 1]] : [[s, 1], [0, e - 1]]
  if (!inTurn || shapes.length < 2) {
    for (const shape of shapes) { const total = lengthOf(shape.paths); shape.paths = cut(shape.paths, spans.map(([a, b]) => [a * total, b * total])) }
    return
  }
  // Shapes were met from the bottom of the list up, and are trimmed from the top down.
  const order = [...shapes].reverse(), lengths = order.map((shape) => lengthOf(shape.paths))
  const total = lengths.reduce((a, b) => a + b, 0)
  let before = 0
  order.forEach((shape, n) => {
    shape.paths = cut(shape.paths, spans.map(([a, b]) => [Math.max(a * total - before, 0), Math.min(b * total - before, lengths[n])]).filter(([a, b]) => b > a))
    before += lengths[n]
  })
}

// Modifiers that change each path by itself.
const eachPath = (amount, change) => (shapes, t) => {
  const v = amount.at(t)
  for (const shape of shapes) shape.paths = shape.paths.map((path) => (path.p.length ? change(path, v) : path))
}
const roundCorners = ({ closed, p }, r) => {
  if (!(r > 0)) return { closed, p }
  const out = [], size = p.length
  for (let n = 0; n < size; n += 6) {
    const [x, y] = [p[n], p[n + 1]]
    const sharp = x === p[n + 2] && y === p[n + 3] && x === p[n + 4] && y === p[n + 5]
    if (!sharp || (!closed && (n === 0 || n === size - 6))) { out.push(...p.slice(n, n + 6)); continue }
    const near = [(n + size - 6) % size, (n + 6) % size].map((to) => {
      const dx = p[to] - x, dy = p[to + 1] - y, far = Math.hypot(dx, dy), part = far ? Math.min(far / 2, r) / far : 0
      return [x + dx * part, y + dy * part, x + dx * part * (1 - ROUND), y + dy * part * (1 - ROUND)]
    })
    const [[ax, ay, ahx, ahy], [bx, by, bhx, bhy]] = near
    out.push(ax, ay, ahx, ahy, ax, ay, bx, by, bx, by, bhx, bhy)
  }
  return { closed, p: out }
}
const pucker = ({ closed, p }, amount) => {
  const middle = [0, 0], part = amount / 100
  for (let n = 0; n < p.length; n += 6) { middle[0] += p[n]; middle[1] += p[n + 1] }
  const count = p.length / 6
  return { closed, p: p.map((v, n) => v + (middle[n % 2] / count - v) * (n % 6 < 2 ? part : -part)) }
}
const zigZag = ({ closed, p }, [size, ridges, kind]) => {
  if (!size) return { closed, p }
  const count = p.length / 6, sides = closed ? count : count - 1, smooth = kind === 2, out = []
  ridges = Math.max(0, Math.round(ridges))
  const corner = (n) => (((n % count) + count) % count) * 6
  const gap = (a, b) => (smooth ? Math.hypot(p[a] - p[b], p[a + 1] - p[b + 1]) / ((ridges + 1) * 2) : 0)
  let side = -1
  const point = (x, y, angle, leave, arrive) => {
    const cos = Math.cos(angle), sin = Math.sin(angle)
    x += cos * side * size
    y -= sin * side * size
    out.push(x, y, x + sin * leave, y + cos * leave, x - sin * arrive, y - cos * arrive)
    side = -side
  }
  const atCorner = (n) => {
    const a = corner(n - 1), b = corner(n), c = corner(n + 1)
    point(p[b], p[b + 1], Math.atan2(p[c] - p[a], p[c + 1] - p[a + 1]), gap(b, c), gap(b, a))
  }
  atCorner(0)
  for (let n = 0; n < sides; n++) {
    const a = corner(n), b = corner(n + 1), reach = gap(a, b)
    // A side without handles is walked at an even speed.
    const bare = [p[a] === p[a + 2] && p[a + 1] === p[a + 3], p[b] === p[b + 4] && p[b + 1] === p[b + 5]]
    const c = [0, 1].map((k) => [p[a + k], bare[0] ? mix(p[a + k], p[b + k], 1 / 3) : p[a + 2 + k], bare[1] ? mix(p[a + k], p[b + k], 2 / 3) : p[b + 4 + k], p[b + k]])
    for (let k = 1; k <= ridges; k++) {
      const t = k / (ridges + 1), u = 1 - t
      const [x, y] = c.map((v) => u * u * u * v[0] + 3 * u * u * t * v[1] + 3 * u * t * t * v[2] + t * t * t * v[3])
      const [dx, dy] = c.map((v) => u * u * (v[1] - v[0]) + 2 * u * t * (v[2] - v[1]) + t * t * (v[3] - v[2]))
      point(x, y, Math.atan2(dx, dy), reach, reach)
    }
    if (closed && n === sides - 1) break
    atCorner(n + 1)
  }
  return { closed, p: out }
}

// Paint. Alpha mattes are drawn in one flat colour ('w' white, 'k' black), so a plain mask can read them.
let mode = ''
const tint = (colour) => (mode === 'w' ? '#fff' : mode === 'k' ? '#000' : colour)
const hex = (r, g, b) => {
  const [x, y, z] = [r, g, b].map((v) => Math.round(clamp(v || 0, 0, 1) * 255))
  return '#' + ((1 << 24) | (x << 16) | (y << 8) | z).toString(16).slice(1)
}
// bodymovin 4 counts colours to 255, later versions to 1.
const colourScale = (data, only = () => true) => {
  data = plain(data)
  const k = data?.k ?? data
  const all = isKeyed(k) ? k.flatMap((key) => [key.s, key.e]) : [k]
  return all.some((v) => list(v).some((x, n) => only(n) && x > 1)) ? 1 / 255 : 1
}
const colour = (data) => derived([vector(data, [0, 0, 0], colourScale(data))], ([r, g, b]) => hex(r, g, b))

const stopsAt = (v, count, scale) => {
  const colours = [], alphas = []
  for (let n = 0; n < count * 4; n += 4) colours.push([v[n], v[n + 1] * scale, v[n + 2] * scale, v[n + 3] * scale])
  for (let n = count * 4; n + 1 < v.length; n += 2) alphas.push([v[n], v[n + 1]])
  // The value just before or just after `x`: two stops at the same place make a hard edge.
  const read = (stops, x, after) => {
    let a = null, b = null
    for (const s of stops) if (after ? s[0] <= x : s[0] < x) a = s; else { b = s; break }
    if (!a || !b) return (a ?? b ?? [0, 1]).slice(1)
    return a.slice(1).map((from, n) => mix(from, b[n + 1], (x - a[0]) / (b[0] - a[0] || 1)))
  }
  const out = []
  for (const x of [...new Set([...colours, ...alphas].map((s) => s[0]))].sort((a, b) => a - b)) {
    const [before, after] = [false, true].map((side) => {
      const alpha = read(alphas, x, side)[0]
      return ` stop-color="${tint(hex(...read(colours, x, side)))}"${alpha < 1 ? ` stop-opacity="${short(Math.max(0, alpha))}"` : ''}`
    })
    for (const look of before === after ? [after] : [before, after]) out.push(`<stop offset="${short(x)}"${look}/>`)
  }
  return out.join('')
}
const gradient = (item, id) => {
  const count = item.g.p, from = vector(item.s), to = vector(item.e), far = number(item.h, 0, 0.01), turn = number(item.a)
  const steps = vector(item.g.k, [], 1), scale = colourScale(item.g.k, (n) => n < count * 4 && n % 4 > 0)
  const parts = [from, to, far, turn, steps]
  return {
    moves: parts.some((p) => p.moves),
    at: (t) => {
      const [a, b, f, r, v] = parts.map((p) => p.at(t)), stops = stopsAt(v, count, scale), name = MARK + id + mode
      const text = item.t === 2
        ? (() => {
          const size = Math.hypot(b[0] - a[0], b[1] - a[1]), angle = Math.atan2(b[1] - a[1], b[0] - a[0]) + r * rad
          const off = clamp(f, -0.99, 0.99) * size
          const focus = off ? ` fx="${short(a[0] + Math.cos(angle) * off)}" fy="${short(a[1] + Math.sin(angle) * off)}"` : ''
          return `<radialGradient id="${name}" gradientUnits="userSpaceOnUse" cx="${short(a[0])}" cy="${short(a[1])}" r="${short(size)}"${focus}>${stops}</radialGradient>`
        })()
        : `<linearGradient id="${name}" gradientUnits="userSpaceOnUse" x1="${short(a[0])}" y1="${short(a[1])}" x2="${short(b[0])}" y2="${short(b[1])}">${stops}</linearGradient>`
      return { url: `url(#${name})`, defs: `<defs>${text}</defs>` }
    },
  }
}

const blends = ['', 'multiply', 'screen', 'overlay', 'darken', 'lighten', 'color-dodge', 'color-burn', 'hard-light', 'soft-light',
  'difference', 'exclusion', 'hue', 'saturation', 'color', 'luminosity', 'plus-lighter']
const blendStyle = (bm) => (bm && blends[bm] && (mode === '' || mode === 'l') ? ` style="mix-blend-mode:${blends[bm]}"` : '')

// A fill or stroke gives { defs, look }: what goes before the path, and the attributes on it.
const styleOf = (item, id) => {
  const isStroke = item.ty === 'st' || item.ty === 'gs', isGradient = item.ty === 'gf' || item.ty === 'gs'
  const paint = isGradient ? gradient(item, id) : colour(item.c), opacity = number(item.o, 1, 0.01)
  const width = number(item.w, 1), dashes = isStroke ? (item.d ?? []).map((d) => [d.n, number(d.v)]) : []
  const cap = ['butt', 'round', 'square'][(item.lc || 2) - 1], join = ['miter', 'round', 'bevel'][(item.lj || 2) - 1]
  const limit = number(item.ml2 ?? item.ml, 4)
  const moves = [paint, opacity, width, limit, ...dashes.map((d) => d[1])].some((p) => p.moves), kept = {}
  const at = (t) => {
    const alpha = opacity.at(t), thick = isStroke ? width.at(t) : 1
    if (!(alpha > 0) || !(thick > 0)) return null
    const { url, defs = '' } = isGradient ? paint.at(t) : { url: tint(paint.at(t)) }
    let look = isStroke ? ` fill="none" stroke="${url}" stroke-width="${short(thick)}"` : ` fill="${url}"`
    if (alpha < 1) look += ` ${isStroke ? 'stroke' : 'fill'}-opacity="${short(alpha)}"`
    if (!isStroke) return { defs, look: look + (item.r === 2 ? ' fill-rule="evenodd"' : '') + blendStyle(item.bm) }
    if (cap !== 'butt') look += ` stroke-linecap="${cap}"`
    look += join === 'miter' ? ` stroke-miterlimit="${short(limit.at(t))}"` : ` stroke-linejoin="${join}"`
    const lengths = dashes.filter(([n]) => n !== 'o').map(([, v]) => short(Math.max(0, v.at(t))))
    if (lengths.some((v) => v > 0)) {
      look += ` stroke-dasharray="${lengths.join(' ')}"`
      const shift = dashes.find(([n]) => n === 'o')?.[1].at(t)
      if (shift) look += ` stroke-dashoffset="${short(shift)}"`
    }
    return { defs, look: look + blendStyle(item.bm) }
  }
  return { kind: 'style', moves, at: moves ? at : (t) => (kept[mode] ??= at(t)) }
}

// Shapes. A list is read from its end: a fill, stroke or modifier acts on every shape listed before it.
const shapeOf = (item) => {
  const flipped = item.d === 3
  const make = (parts, build) => derived(parts, (...v) => [flipped ? backwards(build(...v)) : build(...v)])
  switch (item.ty) {
    case 'sh': { const path = pathOf(item.ks, item.closed); return path.moves ? derived([path], (p) => [p]) : new Still([path.v]) }
    case 'rc': return make([vector(item.p), vector(item.s), number(item.r)], rectangle)
    case 'el': return make([vector(item.p), vector(item.s)], ellipse)
    case 'sr': return make([vector(item.p), number(item.pt), number(item.r), number(item.or), number(item.os), number(item.ir), number(item.is)], star(item.sy !== 2))
  }
}
const modifierOf = (item) => {
  switch (item.ty) {
    case 'tm': {
      const parts = { start: number(item.s, 0, 0.01), end: number(item.e, 1, 0.01), offset: number(item.o), inTurn: item.m === 2 }
      return { parts: [parts.start, parts.end, parts.offset], run: trim(parts) }
    }
    case 'rd': { const r = number(item.r); return { parts: [r], run: eachPath(r, roundCorners) } }
    case 'pb': { const a = number(item.a); return { parts: [a], run: eachPath(a, pucker) } }
    case 'zz': {
      const all = derived([number(item.s), number(item.r), number(item.pt, 1)], (...v) => v)
      return { parts: [all], run: eachPath(all, zigZag) }
    }
  }
}
const shapeList = (items, name) => {
  let nodes = []
  let place = new Still([1, 0, 0, 1, 0, 0]), opacity = new Still(1)
  items.forEach((item, n) => {
    if (item.hd) return
    const id = `${name}-${n}`
    if (item.ty === 'tr') { place = transform(item); opacity = number(item.o, 1, 0.01); return }
    if (item.ty === 'gr') nodes.push({ kind: 'group', bm: item.bm, ...shapeList(item.it, id) })
    else if (item.ty === 'rp') {
      const tr = item.tr ?? {}
      const parts = [number(item.c), number(item.o), vector(tr.p), vector(tr.a), vector(tr.s, [100, 100]), number(tr.r), number(tr.so, 1, 0.01), number(tr.eo, 1, 0.01)]
      const inner = { nodes, moves: nodes.some((x) => x.moves), kept: {} }
      nodes = [{ kind: 'copies', inner, moves: inner.moves || parts.some((p) => p.moves), at: copies(parts, item.m === 2) }]
    } else if (['fl', 'st', 'gf', 'gs'].includes(item.ty)) nodes.push(styleOf(item, id))
    else {
      const shape = shapeOf(item)
      if (shape) { nodes.push({ kind: 'shape', moves: shape.moves, at: (t) => shape.at(t) }); return }
      const change = modifierOf(item)
      if (change) nodes.push({ kind: 'modifier', moves: change.parts.some((p) => p.moves), run: change.run })
    }
  })
  return { nodes, place, opacity, moves: nodes.some((x) => x.moves) || place.moves || opacity.moves, still: !nodes.some((x) => x.moves), kept: {} }
}
// Each copy as [transform, opacity], bottom first.
const copies = (parts, below) => (t) => {
  const [count, offset, p, a, s, r, first, last] = parts.map((v) => v.at(t)), total = clamp(Math.ceil(count), 0, 10000), out = []
  for (let n = 0; n < total; n++) {
    const k = n + offset, whole = Math.trunc(k), part = Math.abs(k - whole)
    // A part of a step grows evenly, whole steps multiply.
    const grow = (v) => { const g = v / 100, x = g ** Math.abs(whole) * mix(1, g, part); return k < 0 ? 1 / x : x }
    const scaled = around(grow(s[0]), 0, 0, grow(s[1] ?? s[0]), a), angle = turned(r * k)
    const m = times(scaled, around(angle[0], angle[1], angle[2], angle[3], a))
    m[4] += p[0] * k
    m[5] += p[1] * k
    out.push([m, total === 1 ? first : mix(first, last, n / (total - 1))])
  }
  return below ? out : out.reverse()
}

const groupText = (inner, m, alpha, bm) => {
  if (inner === '' || !(alpha > 0)) return ''
  const look = (isPlain(m) ? '' : ` transform="${matrixText(m)}"`) + (alpha < 1 ? ` opacity="${short(alpha)}"` : '') + blendStyle(bm)
  return look === '' ? inner : `<g${look}>${inner}</g>`
}
// Ids inside a copy get the copy's number.
const numbered = (text, n) => (text.includes(MARK) ? text.replaceAll(MARK, `${MARK}${n}_`) : text)

const walk = (nodes, t, level, styles, modifiers, out, run) => {
  for (let n = nodes.length - 1; n >= 0; n--) {
    const node = nodes[n]
    if (node.kind === 'style') { const style = { node, level, parts: [] }; out.push(style); styles = [...styles, style] }
    else if (node.kind === 'modifier') { const change = { node, shapes: [] }; run.push(change); modifiers = [...modifiers, change] }
    else if (node.kind === 'shape') {
      const shape = { paths: node.at(t), level }
      for (const change of modifiers) change.shapes.push(shape)
      for (const style of styles) style.parts.push(shape)
    } else {
      const free = styles.length === 0 && modifiers.length === 0
      const group = (inner, m, alpha, bm, number) => {
        if (free) { const text = groupText(alpha > 0 ? listText(inner, t) : '', m, alpha, bm); out.push(number === undefined ? text : numbered(text, number)); return }
        const nested = { m, alpha, bm, number, out: [] }
        out.push(nested)
        walk(inner.nodes, t, { up: level, m }, styles, modifiers, nested.out, run)
      }
      if (node.kind === 'group') group(node, node.place.at(t), node.opacity.at(t), node.bm)
      else node.at(t).forEach(([m, alpha], k) => group(node.inner, m, alpha, 0, k))
    }
  }
}
const outText = (out, t) => {
  let text = ''
  for (const o of out) {
    if (typeof o === 'string') text += o
    else if (o.out) { const inner = groupText(outText(o.out, t), o.m, o.alpha, o.bm); text += o.number === undefined ? inner : numbered(inner, o.number) }
    else {
      const look = o.node.at(t)
      if (!look) continue
      let d = ''
      for (const { paths, level } of o.parts) {
        let m = null
        for (let l = level; l !== o.level; l = l.up) if (!isPlain(l.m)) m = m ? times(l.m, m) : l.m
        for (const path of paths) d += trace(path, m)
      }
      if (d) text += `${look.defs}<path d="${d}"${look.look}/>`
    }
  }
  return text
}
const listText = (node, t) => {
  const still = node.still ?? !node.moves
  if (still && node.kept[mode] !== undefined) return node.kept[mode]
  const out = [], run = []
  walk(node.nodes, t, { up: null, m: null }, [], [], out, run)
  for (let n = run.length - 1; n >= 0; n--) run[n].node.run(run[n].shapes, t)
  const text = outText(out, t)
  if (still) node.kept[mode] = text
  return text
}

// Text: glyph outlines when the file carries them, else a <text> element in the named font.
const textOf = (data, file) => {
  const keys = (data.t?.d?.k ?? []).map((k) => ({ t: k.t ?? 0, ...k.s }))
  const draw = (doc) => {
    const font = file.fonts?.list?.find((f) => f.fName === doc.f) ?? { fFamily: doc.f, fStyle: '' }
    const size = doc.s, gap = ((doc.tr ?? 0) / 1000) * size, step = doc.lh ?? size * 1.2
    const chars = file.chars?.filter((c) => c.fFamily === font.fFamily && c.style === font.fStyle) ?? []
    const glyphs = new Map(chars.map((c) => [c.ch, c]))
    const wide = (s) => [...s].reduce((sum, c) => sum + ((glyphs.get(c)?.w ?? 0) * size) / 100 + gap, 0)
    let lines = String(doc.t ?? '').split(/\r\n|[\r\n\x03]/)
    if (doc.sz && glyphs.size) lines = lines.flatMap((line) => line.split(' ').reduce((rows, word) => {
      const longer = `${rows[rows.length - 1]} ${word}`
      if (rows[0] === null) return [word]
      if (wide(longer) - gap > doc.sz[0]) rows.push(word); else rows[rows.length - 1] = longer
      return rows
    }, [null]))
    const side = doc.j === 1 ? 1 : doc.j === 2 ? 0.5 : 0
    const left = doc.sz ? (doc.ps?.[0] ?? 0) + doc.sz[0] * side : 0
    const top = (doc.sz ? (doc.ps?.[1] ?? 0) + ((font.ascent ?? 75) * size) / 100 : 0) - (doc.ls ?? 0)
    const look = {
      fill: doc.fc ? tint(hex(...doc.fc)) : 'none',
      ...(doc.sc && doc.sw ? { stroke: tint(hex(...doc.sc)), 'stroke-width': doc.sw, 'stroke-linejoin': 'round', 'paint-order': doc.of ? null : 'stroke' } : {}),
    }
    return lines.map((line, n) => {
      const y = top + n * step
      if (!glyphs.size) {
        const weight = font.fWeight || (/black|heavy/i.test(font.fStyle) ? 900 : /semi|demi/i.test(font.fStyle) ? 600 : /bold/i.test(font.fStyle) ? 700 : /medium/i.test(font.fStyle) ? 500 : /light/i.test(font.fStyle) ? 300 : 400)
        return h('text', {
          x: short(left), y: short(y), 'font-family': font.fFamily, 'font-size': size, 'font-weight': weight,
          'font-style': /italic|oblique/i.test(font.fStyle) ? 'italic' : null, 'text-anchor': ['start', 'middle', 'end'][side * 2],
          'letter-spacing': gap || null, ...look,
        }, line)
      }
      let x = left - (wide(line) - gap) * side, d = ''
      for (const c of line) {
        const glyph = glyphs.get(c)
        if (!glyph) { x += gap; continue }
        glyph.paths ??= (glyph.data?.shapes ?? []).flatMap((s) => s.it ?? [s]).filter((s) => s.ty === 'sh').map((s) => pathOf(s.ks).at(0))
        for (const path of glyph.paths) d += trace(path, [size / 100, 0, 0, size / 100, x, y])
        x += (glyph.w * size) / 100 + gap
      }
      return d ? h('path', { d, ...look }) : ''
    }).join('')
  }
  const kept = new Map()
  return (t) => {
    if (!keys.length) return ''
    let doc = keys[0]
    for (const k of keys) if (k.t <= t) doc = k
    const key = mode + keys.indexOf(doc)
    if (!kept.has(key)) kept.set(key, draw(doc))
    return kept.get(key)
  }
}

// `scene` collects what the drawing under way needs beside its shapes, `shared` the compositions used more than once.
let scene, shared
const drawn = (draw) => {
  const outer = scene, mine = (scene = { defs: '', mattes: new Map(), flats: new Set() })
  try {
    const text = draw()
    for (const flat of mine.flats) {
      const row = `0 0 0 0 ${flat === 'w' ? 1 : 0} `
      mine.defs += `<filter id="${MARK}flat${flat}" color-interpolation-filters="sRGB"><feColorMatrix type="matrix" values="${row.repeat(3)}0 0 0 1 0"/></filter>`
    }
    return { defs: mine.defs, text }
  } finally { scene = outer }
}

const imageOf = (asset) => (asset?.p
  ? () => {
    const href = asset.p.startsWith('data:') ? asset.p : ((asset.u ?? '') + asset.p).replace(/^\/+/, '')
    const flat = mode === 'w' || mode === 'k'
    if (flat) scene.flats.add(mode)
    return `${h('image', { href, width: asset.w, height: asset.h, preserveAspectRatio: 'xMidYMid slice', filter: flat ? `url(#${MARK}flat${mode})` : null })}`
  }
  : () => '')

// Compositions and layers.
const composition = (file, layers, width, height, name) => {
  const comp = { width, height, layers: layers.filter((l) => l).map((data, n) => new Layer(file, data, `${name}${n}`)) }
  const named = new Map(comp.layers.map((l) => [l.data.ind, l]))
  comp.layers.forEach((l, n) => {
    l.comp = comp
    l.parent = l.data.parent != null ? named.get(l.data.parent) : undefined
    if (l.data.tt) l.matte = l.data.tp != null ? named.get(l.data.tp) : comp.layers[n - 1]
  })
  return comp
}

class Layer {
  constructor(file, data, id) {
    Object.assign(this, { file, data, id, busy: false, worldAt: NaN })
    this.place = transform(data.ks, data.ao === 1)
    this.opacity = number(data.ks?.o, 1, 0.01)
    this.masks = (data.masksProperties ?? []).filter((m) => m.mode !== 'n').map((m) => ({
      mode: m.mode, inverted: !!m.inv, path: pathOf(m.pt, true), opacity: number(m.o, 1, 0.01), grow: number(m.x),
    }))
    this.clipOnly = this.masks.every((m) => m.mode === 'a' && !m.inverted && !m.opacity.moves && m.opacity.v >= 1 && !m.grow.moves && !m.grow.v)
  }
  prepare() {
    const { data, file: { raw, comps, uses }, id } = this
    slots = raw.slots
    switch (data.ty) {
      case 0: {
        const asset = raw.assets?.find((a) => a.id === data.refId)
        if (!asset?.layers) return () => ''
        const start = data.st ?? 0, stretch = data.sr || 1, remap = data.tm ? number(data.tm, 0, raw.fr) : null
        const width = data.w ?? asset.w ?? raw.w, height = data.h ?? asset.h ?? raw.h, key = `${data.refId} ${width} ${height}`
        if (!comps.has(key)) comps.set(key, composition(this.file, asset.layers, width, height, `p${comps.size}_`))
        this.inside = comps.get(key)
        const draw = uses.get(data.refId) > 1 ? sharedText : compositionText
        return (t) => {
          let time = remap ? remap.at(t) : (t - start) / stretch
          if (remap && time === data.op) time -= 1
          return draw(this.inside, snap(time))
        }
      }
      case 1: return () => `<rect width="${short(data.sw)}" height="${short(data.sh)}" fill="${tint(/^#[\da-f]{3,8}$/i.test(data.sc) ? data.sc : '#000')}"/>`
      case 2: return imageOf(raw.assets?.find((a) => a.id === data.refId))
      case 4: { const root = shapeList(data.shapes ?? [], id); return (t) => listText(root, t) }
      case 5: return textOf(data, raw)
      default: return () => ''
    }
  }
  world(t) {
    if (this.worldAt === t) return this.placed
    let m = this.place.at(t)
    if (this.parent && !this.busy) {
      this.busy = true // a layer that is its own ancestor stops here
      m = times(this.parent.world(t), m)
      this.busy = false
    }
    this.worldAt = t
    return this.placed = m
  }
  shows(t) { return !this.data.hd && (this.data.ip ?? 0) <= t && t < (this.data.op ?? Infinity) }

  text(t) {
    const alpha = this.opacity.at(t)
    if (!this.shows(t) || !(alpha > 0) || this.drawing) return ''
    this.drawing = true // a matte that needs itself stops here
    try {
      const matte = this.matte ? this.matte.asMatte(this.data.tt, t) : ''
      if (matte === null) return ''
      const m = this.world(t)
      if (Math.abs(m[0] * m[3] - m[1] * m[2]) < 1e-12) return ''
      let text = groupText((this.draw ??= this.prepare())(t), m, 1)
      if (text === '') return ''
      if (this.inside && !this.covers(m)) text = this.clipped(text, m)
      if (this.masks.length) text = `<g ${this.masked(m, t)}>${text}</g>`
      const look = (alpha < 1 ? ` opacity="${short(alpha)}"` : '') + blendStyle(this.data.bm)
      if (matte) text = `<g mask="url(#${matte})"${look}>${text}</g>`
      else if (look) text = `<g${look}>${text}</g>`
      return text
    } finally { this.drawing = false }
  }
  // Whether this composition's edges all lie outside the one it is in, so that they never show.
  covers([a, b, c, d, e, f]) {
    const { width, height } = this.inside
    return b === 0 && c === 0 && a > 0 && d > 0 && e <= 0 && f <= 0 && e + a * width >= this.comp.width && f + d * height >= this.comp.height
  }
  clipped(text, m) {
    const id = `${MARK}c${this.id}${mode}`
    scene.defs += `<clipPath id="${id}"><rect width="${short(this.inside.width)}" height="${short(this.inside.height)}"${isPlain(m) ? '' : ` transform="${matrixText(m)}"`}/></clipPath>`
    return `<g clip-path="url(#${id})">${text}</g>`
  }
  maskElement(id, inner) {
    const { width, height } = this.comp
    scene.defs += `<mask id="${id}" maskUnits="userSpaceOnUse" x="0" y="0" width="${width}" height="${height}">${inner}</mask>`
    return id
  }
  // The attribute that applies this layer's own masks. They are written in the space the layer sits in.
  masked(m, t) {
    const { width, height } = this.comp, id = `${MARK}k${this.id}${mode}`
    const place = isPlain(m) ? '' : ` transform="${matrixText(m)}"`
    if (this.clipOnly) {
      const paths = this.masks.map((mask) => `<path d="${trace(mask.path.at(t))}"${place}/>`).join('')
      scene.defs += `<clipPath id="${id}">${paths}</clipPath>`
      return `clip-path="url(#${id})"`
    }
    const board = `<rect width="${width}" height="${height}" fill="#fff"/>`
    let inner = /[ad]/.test(this.masks[0].mode) ? '' : board
    this.masks.forEach((mask, n) => {
      const path = mask.path.at(t), grow = mask.grow.at(t), alpha = clamp(mask.opacity.at(t), 0, 1)
      const paint = mask.mode === 's' ? '#000' : '#fff', look = ` fill="${paint}"${alpha < 1 ? ` fill-opacity="${short(alpha)}"` : ''}`
      let drawn
      if (grow === 0) drawn = mask.inverted
        ? `<path d="M0 0H${width}V${height}H0Z${trace(path, m)}" fill-rule="evenodd"${look}/>`
        : `<path d="${trace(path)}"${place}${look}/>`
      else {
        const body = mask.inverted ? '#000' : '#fff', edge = grow > 0 ? body : mask.inverted ? '#fff' : '#000'
        const shape = `<path d="${trace(path)}"${place} fill="${body}" stroke="${edge}" stroke-width="${short(Math.abs(grow) * 2)}" stroke-linejoin="round"/>`
        const grown = this.maskElement(`${id}g${n}`, (mask.inverted ? board : '') + shape)
        drawn = `<rect width="${width}" height="${height}"${look} mask="url(#${grown})"/>`
      }
      if (mask.mode === 'i' || mask.mode === 'f') inner = `<g mask="url(#${this.maskElement(`${id}i${n}`, inner)})">${drawn}</g>`
      else inner += mask.mode === 'd' ? drawn.replace('/>', ' style="mix-blend-mode:difference"/>') : drawn
    })
    return `mask="url(#${this.maskElement(id, inner)})"`
  }
  // The id of a mask made from this layer, '' when it hides nothing, null when it hides everything.
  asMatte(type, t) {
    const id = `${MARK}m${this.id}t${type}`
    if (scene.mattes.has(id)) return scene.mattes.get(id)
    const outer = mode, inverted = type === 2 || type === 4
    mode = type === 1 ? 'w' : type === 2 ? 'k' : 'l'
    const text = this.text(t)
    mode = outer
    let result
    if (text === '') result = inverted ? '' : null
    else {
      const board = inverted ? `<rect width="${this.comp.width}" height="${this.comp.height}" fill="#fff"/>` : ''
      result = this.maskElement(id, board + (type === 4 ? `<g style="mix-blend-mode:difference">${text}</g>` : text))
    }
    scene.mattes.set(id, result)
    return result
  }
}
const compositionText = (comp, t) => {
  let out = ''
  for (let n = comp.layers.length - 1; n >= 0; n--) if (!comp.layers[n].data.td) out += comp.layers[n].text(t)
  return out
}

// Written once per picture for each time it is seen at, however many layers show it.
const sharedText = (comp, t) => {
  const key = `${mode} ${t}`, seen = shared.seen.get(comp) ?? new Map()
  shared.seen.set(comp, seen)
  if (!seen.has(key)) {
    const { defs, text } = drawn(() => compositionText(comp, t)), id = `${SHARED}${shared.count++}`
    if (text) shared.text += `${defs}<g id="${id}">${text}</g>`.replaceAll(MARK, `${id}_`)
    seen.set(key, text ? `<use href="#${id}"/>` : '')
  }
  return seen.get(key)
}

const files = new Map(), objects = new WeakMap()
const open = (data) => {
  const store = typeof data === 'string' ? files : objects
  let file = data && (typeof data === 'object' || typeof data === 'string') ? store.get(data) : null
  if (file) return file
  const raw = typeof data === 'string' ? JSON.parse(data) : data
  if (!raw || !Array.isArray(raw.layers) || !(raw.fr > 0) || !(raw.op > raw.ip) || !(raw.w > 0) || !(raw.h > 0)) {
    throw new TypeError('This is not a Lottie animation: it needs layers, fr, ip, op, w and h')
  }
  slots = raw.slots
  const uses = new Map()
  for (const layers of [raw.layers, ...(raw.assets ?? []).map((a) => a.layers ?? [])]) for (const l of layers) uses.set(l?.refId, (uses.get(l?.refId) ?? 0) + 1)
  file = { raw, uses, comps: new Map(), first: raw.ip, length: raw.op - raw.ip, rate: raw.fr, last: null, text: '' }
  file.root = composition(file, raw.layers, raw.w, raw.h, '')
  store.set(data, file)
  return file
}

// The file's markup at `frame`, counted from its start, with MARK in front of every id.
const drawFile = (file, frame) => {
  if (file.last === frame) return file.text
  shared = { text: '', seen: new Map(), count: 0 }
  mode = ''
  const { width, height } = file.root
  const { defs, text } = drawn(() => compositionText(file.root, file.first + frame))
  file.last = frame
  return file.text = text === '' ? ''
    : `<defs><clipPath id="${MARK}all"><rect width="${width}" height="${height}"/></clipPath>${shared.text}${defs}</defs><g clip-path="url(#${MARK}all)">${text}</g>`
}

/** Length of the animation in seconds. `data` is the parsed JSON, or its text. */
export const lottieDuration = (data) => { const file = open(data); return file.length / file.rate }

/**
 * The animation at the time of this frame. Nothing is drawn before `start` (seconds). `looping` starts again at the end,
 * otherwise the last frame stays. `width` or `height` scales it, both fit it into that box, centred.
 * `data` is prepared once per object: keep one object for all frames, and do not change it afterwards.
 */
export const playLottie = (frame, data, { start = 0, looping = false, x = 0, y = 0, width, height, speed = 1 } = {}) => {
  const file = open(data), { root, length } = file
  let at = snap((frame.seconds - start) * speed * file.rate)
  if (!(at >= 0)) return new Markup('')
  at = looping ? at % length : at
  const text = drawFile(file, Math.min(at, length - 0.001)) // a layer ends just before its `op`
  if (text === '') return new Markup('')
  const fits = [width != null && width / root.width, height != null && height / root.height].filter((v) => v !== false)
  const scale = fits.length ? Math.min(...fits) : 1
  const left = x + (width != null ? (width - root.width * scale) / 2 : 0), top = y + (height != null ? (height - root.height * scale) / 2 : 0)
  const place = matrixText([scale, 0, 0, scale, left, top])
  const id = uniqueId('lottie')
  return new Markup(`<g transform="${place}">${text.replaceAll(MARK, `${id}-`).replaceAll(SHARED, `${id}s`)}</g>`)
}
