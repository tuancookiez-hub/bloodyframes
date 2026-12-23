// The blood look, for any scene: wet letters and shapes, drips, halftone, torn labels, hatching and rough lines.
//
// Wet things are drawn in three steps. Make a `pool`, put shapes in it (`letters`, `ball`, `box`, `runner`, `drip`, `cut`), then
// return `wet(pool)`. Shapes in one pool melt into each other. All of it depends only on the numbers you pass in.
import { cells, capHeight, code, kern, plain, unitsPerEm, wet as shapes } from './anton.js'

export const ink = {
  ground: '#0a0a0a', panel: '#161412', blood: '#dc1f3a', light: '#ff4258', dark: '#7a0f20', glint: '#ffe3dc',
  text: '#e3e1dd', quiet: '#a8a195', line: '#686868', sand: '#d1bc8c',
}
export const clamp = (v, lo = 0, hi = 1) => v < lo ? lo : v > hi ? hi : v
/** 0 to 1 while `t` goes from `from` to `to`, gently at both ends. */
export const ramp = (t, from, to) => { const k = clamp((t - from) / (to - from)); return k * k * (3 - 2 * k) }
/** Always the same number from 0 to 1 for the same `n`. */
export const chance = (n) => { const v = Math.sin(n * 127.1 + 11.7) * 43758.5453; return v - Math.floor(v) }
const short = (v) => Math.round(v * 10) / 10

// ---------------------------------------------------------------- wet shapes

/** A sheet of cells over part of the picture. Each holds the distance to the nearest edge, positive inside. */
export const pool = (x, y, width, height, cell = 4) => {
  const across = Math.ceil(width / cell) + 1, down = Math.ceil(height / cell) + 1
  return { x, y, cell, across, down, depth: new Float32Array(across * down).fill(-1e3) }
}
/** A pool that starts as a copy, for things that do not change from frame to frame. */
export const copy = (from) => ({ ...from, depth: from.depth.slice() })

// Joins two shapes; `melt` is how far apart they start to pull on each other.
const join = (a, b, melt) => {
  const near = melt - Math.abs(a - b)
  return (a > b ? a : b) + (near > 0 ? near * near / (4 * melt) : 0)
}
const each = (p, x0, y0, x1, y1, change) => {
  const left = Math.max(0, Math.floor((x0 - p.x) / p.cell)), right = Math.min(p.across - 1, Math.ceil((x1 - p.x) / p.cell))
  const top = Math.max(0, Math.floor((y0 - p.y) / p.cell)), bottom = Math.min(p.down - 1, Math.ceil((y1 - p.y) / p.cell))
  for (let row = top; row <= bottom; row++) {
    for (let col = left; col <= right; col++) {
      const at = row * p.across + col
      p.depth[at] = change(p.depth[at], p.x + col * p.cell, p.y + row * p.cell)
    }
  }
}

/** A round drop. `stretch` pulls its tail upwards. */
export const ball = (p, cx, cy, r, stretch = 0, melt = 10) => {
  if (r <= 0) return
  const tail = r * stretch, m = r + melt
  each(p, cx - m, cy - tail - m, cx + m, cy + m, (d, x, y) => {
    const up = tail > 0 ? clamp((cy - y) / tail) : 0
    return join(d, r * (1 - 0.8 * up) - Math.hypot(x - cx, y - (cy - up * tail)), melt)
  })
}
/** A box with soft corners. */
export const box = (p, x, y, width, height, round = 6, melt = 4) => {
  const cx = x + width / 2, cy = y + height / 2
  each(p, x - melt, y - melt, x + width + melt, y + height + melt, (d, px, py) => {
    const dx = Math.abs(px - cx) - width / 2 + round, dy = Math.abs(py - cy) - height / 2 + round
    return join(d, round - Math.hypot(Math.max(dx, 0), Math.max(dy, 0)) - Math.min(Math.max(dx, dy), 0), melt)
  })
}
/** A round hole. */
export const cut = (p, cx, cy, r) => {
  each(p, cx - r - 24, cy - r - 24, cx + r + 24, cy + r + 24, (d, x, y) => Math.min(d, Math.hypot(x - cx, y - cy) - r))
}
/** A wet line from one point to the next. `r(u)` is how thick it is on its way, `u` from 0 to 1. */
export const vein = (p, x0, y0, x1, y1, r, melt = 8) => {
  const dx = x1 - x0, dy = y1 - y0, long = dx * dx + dy * dy, m = 24
  each(p, Math.min(x0, x1) - m, Math.min(y0, y1) - m, Math.max(x0, x1) + m, Math.max(y0, y1) + m, (d, x, y) => {
    const u = clamp(((x - x0) * dx + (y - y0) * dy) / long)
    return join(d, r(u) - Math.hypot(x - x0 - u * dx, y - y0 - u * dy), melt)
  })
}
/** Cuts everything in `shape`, a pool of the same size and place, out of `p`. */
export const carve = (p, shape) => { for (let n = 0; n < p.depth.length; n++) p.depth[n] = Math.min(p.depth[n], -shape.depth[n]) }

const swing = (at, middle, wide) => { const off = ((at - middle) % 1 + 1.5) % 1 - 0.5; return Math.exp(-off * off / (wide * wide)) }
/**
 * Someone running to the right, `high` pixels tall, with the ground at `y`. `step` counts strides: 0 to 1 is left and right once,
 * and 1 looks like 0. Drawn from thick lines that melt together at the joints.
 */
export const runner = (p, x, y, high, step) => {
  const k = high / 100, melt = 5 * k, limb = (x0, y0, x1, y1, from, to) => vein(p, x0, y0, x1, y1, (u) => (from + (to - from) * u) * k, melt)
  // Angles count from straight down, in turns; forward is positive.
  const go = (x0, y0, long, turn) => [x0 + long * k * Math.sin(turn * 2 * Math.PI), y0 + long * k * Math.cos(turn * 2 * Math.PI)]
  const hipX = x - 4 * k, hipY = y - (47 - 3.5 * Math.cos(4 * Math.PI * (step - 0.06))) * k
  const [neckX, neckY] = go(hipX, hipY, 31, 0.47)
  for (const side of [0.5, 0]) {
    const at = step + side
    const thigh = 0.035 + 0.125 * Math.cos(2 * Math.PI * at), bend = 0.05 + 0.27 * swing(at, 0.71, 0.17)
    const [kneeX, kneeY] = go(hipX, hipY, 23, thigh), [heelX, heelY] = go(kneeX, kneeY, 23, thigh - bend)
    const [toeX, toeY] = go(heelX, heelY, 8, thigh - bend + 0.22 - 0.06 * swing(at, 0.5, 0.15))
    limb(hipX, hipY, kneeX, kneeY, 6.4, 4.6); limb(kneeX, kneeY, heelX, heelY, 4.6, 2.7); limb(heelX, heelY, toeX, toeY, 2.7, 2)
    const upper = -0.03 - 0.13 * Math.cos(2 * Math.PI * at), [elbowX, elbowY] = go(neckX, neckY + 4 * k, 15, upper), [handX, handY] = go(elbowX, elbowY, 14, upper + 0.25)
    limb(neckX, neckY + 4 * k, elbowX, elbowY, 4, 3); limb(elbowX, elbowY, handX, handY, 3, 2.4)
  }
  limb(hipX, hipY, neckX, neckY + 5 * k, 6.5, 7.2)
  ball(p, neckX + 4.5 * k, neckY - 9.5 * k, 7.6 * k, 0, 3 * k)
}

/** The runner alone, wet. `y` is the ground. */
export const Runner = ({ step, size, x = 320, y = 300 }) => {
  const high = +size, p = pool(x - high, y - high * 1.2, high * 2, high * 1.35, high > 90 ? 3 : 2)
  runner(p, x, y, high, step)
  return wet(p, { soft: Math.max(high * 0.07, 5), dots: high > 90 ? 5 : 4 })
}

/** Keeps only what lies below the line `surface(x)`, inside the given part of the pool. */
export const level = (p, x0, y0, x1, y1, surface) => each(p, x0, y0, x1, y1, (d, x, y) => Math.min(d, y - surface(x)))

/** How wide `letters` will be, for capitals `size` high. */
export const lettersWidth = (words, size, spacing = 0) => {
  let x = 0
  for (let n = 0; n < words.length; n++) x += (plain[words[n]][0] + (kern[words.slice(n, n + 2)] ?? 0)) * size / capHeight + spacing
  return x - spacing
}
/** Anton capitals, `size` high, standing on `y`. `drop(n)` may move letter `n` down. */
export const letters = (p, words, x, y, size, { spacing = 0, melt = 3, drop = () => 0 } = {}) => {
  const k = size / cells.cap
  for (let n = 0; n < words.length; n++) {
    const shape = shapes[words[n]]
    if (shape) {
      const [wide, text] = shape, high = cells.cap + 2 * cells.pad
      const left = x - cells.pad * k, top = y + drop(n) - (cells.cap + cells.pad) * k
      const at = (col, row) => { const v = (code.indexOf(text[row * wide + col]) - cells.levels) / cells.levels; return v * Math.abs(v) * cells.reach * k }
      each(p, left, top, left + (wide - 1) * k, top + (high - 1) * k, (d, px, py) => {
        const u = (px - left) / k - 0.5, v = (py - top) / k - 0.5, col = Math.floor(u), row = Math.floor(v)
        if (col < 0 || row < 0 || col >= wide - 1 || row >= high - 1) return d
        const a = u - col, b = v - row
        return join(d, (at(col, row) * (1 - a) + at(col + 1, row) * a) * (1 - b) + (at(col, row + 1) * (1 - a) + at(col + 1, row + 1) * a) * b, melt)
      })
    }
    x += (plain[words[n]][0] + (kern[words.slice(n, n + 2)] ?? 0)) * k * cells.cap / capHeight + spacing
  }
}

/** The lowest wet point above `y1` near `x`: where a drip can hang. Undefined when nothing is there. */
export const edge = (p, x, y0, y1) => {
  const col = Math.round((x - p.x) / p.cell)
  for (let row = Math.min(p.down - 1, Math.floor((y1 - p.y) / p.cell)); row * p.cell + p.y >= y0; row--) {
    if (p.depth[row * p.across + col] > 1.5 * p.cell) return p.y + row * p.cell
  }
}

const FALL = 1500 // pixels per second, per second
/** The time a drop needs from the moment it lets go. */
export const fallTime = (distance) => Math.sqrt(2 * Math.max(distance, 0) / FALL)
/**
 * One drip that swells, stretches, pinches off, falls and pulls back, then starts again.
 * `t` is seconds since it began, out of `every`; it lets go at `lets go`. Give `floor` to stop the drop there.
 */
export const drip = (p, x, y, t, { r = 6, long = 40, letsGo = 2, every = 4, floor = 1e9 }) => {
  const swell = ramp(t, 0, letsGo), grow = swell * swell, back = ramp(t, letsGo, letsGo + 0.45)
  const rest = r * 0.9 // what hangs there all the time, so that the end meets the beginning
  const reach = t < letsGo ? rest + (long - rest) * grow : rest + (long * 0.55 - rest) * (1 - back)
  const bulb = t < letsGo ? r * (0.62 + 0.38 * swell) : r * (0.42 + 0.2 * back)
  const neck = t < letsGo ? r * (0.6 - 0.36 * ramp(t, letsGo * 0.55, letsGo)) : r * (0.3 + 0.3 * back)
  each(p, x - r - 14, y - r, x + r + 14, y + reach + r + 14, (d, px, py) => {
    const down = clamp((py - y) / reach), width = r * 0.85 * (1 - down) * (1 - down) + neck
    return join(d, width - Math.hypot(px - x, py - (y + down * reach)), 9)
  })
  ball(p, x, y + reach, bulb, 0, 4)
  if (t >= letsGo) {
    const s = t - letsGo, at = y + long + FALL * s * s / 2
    if (at < floor) ball(p, x, at, r, clamp(s * 7, 0, 2.6), 3)
  }
}

// ---------------------------------------------------------------- drawing what is in a pool

// The outline of everything above `edge`, as one closed path with holes. Corners are cut to the middle of each side,
// which gives liquid its round shape for free.
const outline = (p, field, edge) => {
  const { across, down, cell } = p, next = new Map(), along = across * down
  const inside = (col, row) => col > 0 && row > 0 && col < across - 1 && row < down - 1 && field[row * across + col] > edge
  for (let row = 0; row < down - 1; row++) {
    let a = false, d = false // the left two corners, carried over from the cell before
    for (let col = 0; col < across - 1; col++) {
      const b = inside(col + 1, row), c = inside(col + 1, row + 1)
      if (a !== b || b !== c || c !== d) {
        const i = row * across + col, top = i, bottom = i + across, left = along + i, right = along + i + 1
        if (a && !b) next.set(top, d ? (c ? right : bottom) : (c ? right : left))
        if (b && !c) next.set(right, a ? (d ? bottom : left) : (d ? bottom : top))
        if (c && !d) next.set(bottom, b ? (a ? left : top) : (a ? left : right))
        if (d && !a) next.set(left, c ? (b ? top : right) : (b ? top : bottom))
      }
      a = b; d = c
    }
  }
  const point = (id) => {
    const upright = id >= along, i = upright ? id - along : id, col = i % across, row = (i - col) / across
    const from = field[i], to = field[upright ? i + across : i + 1]
    const k = clamp((edge - from) / (to - from), 0.02, 0.98)
    return [p.x + (col + (upright ? 0 : k)) * cell, p.y + (row + (upright ? k : 0)) * cell]
  }
  let path = ''
  while (next.size) {
    const first = next.keys().next().value, ring = []
    for (let id = first; next.has(id);) { ring.push(point(id)); const to = next.get(id); next.delete(id); id = to }
    if (ring.length < 4) continue
    const middle = (n) => { const a = ring[n % ring.length], b = ring[(n + 1) % ring.length]; return `${short((a[0] + b[0]) / 2)} ${short((a[1] + b[1]) / 2)}` }
    path += `M${middle(0)}`
    for (let n = 1; n <= ring.length; n++) { const [x, y] = ring[n % ring.length]; path += `Q${short(x)} ${short(y)} ${middle(n)}` }
    path += 'Z'
  }
  return path
}

/**
 * Draws a pool: a flat red shape, dark and light halftone dots whose size follows the light, and hard glints.
 * `soft` is how far in the edge keeps curving. `ripple(x, y)` raises the surface by some pixels.
 */
export const wet = (p, { soft = 13, dots = 5, ripple = () => 0, colors = ink } = {}) => {
  const { across, down, depth, cell } = p, high = new Float32Array(depth.length), shine = new Float32Array(depth.length).fill(-1)
  for (let i = 0; i < depth.length; i++) {
    if (depth[i] < -cell) continue
    const k = 1 - clamp(depth[i] / soft), col = i % across
    high[i] = soft * Math.sqrt(1 - k * k) + (depth[i] > 0 ? ripple(p.x + col * cell, p.y + (i - col) / across * cell) : 0)
  }
  const shade = new Float32Array(depth.length)
  for (let row = 1; row < down - 1; row++) {
    for (let col = 1; col < across - 1; col++) {
      const i = row * across + col
      if (depth[i] < -cell) continue
      const nx = (high[i - 1] - high[i + 1]) / (2 * cell), ny = (high[i - across] - high[i + across]) / (2 * cell)
      const size = Math.sqrt(nx * nx + ny * ny + 1)
      // Light from the upper left, a little in front.
      shade[i] = (-0.5 * nx - 0.62 * ny + 0.6) / size
      // A glint is the reflection of a long lamp: a thin band of slopes, broken where the surface is uneven.
      const x = p.x + col * cell, y = p.y + row * cell
      const wave = Math.sin(x * 0.031 + y * 0.023 + ripple(x, y) * 0.5) + Math.sin(x * 0.017 - y * 0.041 + 2)
      shine[i] = depth[i] > 1.5 ? 0.13 - Math.abs((-0.62 * nx - 0.78 * ny) / size - 0.6) - Math.max(0, 0.5 - wave) * 0.16 : -1
    }
  }
  const dark = [], light = [], step = dots * Math.SQRT1_2
  // Rows of dots turned by 45 degrees and fixed to the picture, so that dots only grow and shrink.
  for (let n = Math.ceil(p.y / step); n * step < p.y + (down - 1) * cell; n++) {
    for (let m = Math.ceil(p.x / (2 * step)) * 2 + (n & 1); m * step < p.x + (across - 1) * cell; m += 2) {
      const x = m * step, y = n * step, u = (x - p.x) / cell, v = (y - p.y) / cell, col = Math.floor(u), row = Math.floor(v)
      const i = row * across + col, a = u - col, b = v - row
      if (depth[i] < -cell) continue
      const mixed = (f) => (f[i] * (1 - a) + f[i + 1] * a) * (1 - b) + (f[i + across] * (1 - a) + f[i + across + 1] * a) * b
      const room = mixed(depth)
      if (room < 0.8) continue
      const s = mixed(shade)
      const r = Math.min(dots * 0.62 * Math.sqrt(clamp(s < 0.57 ? (0.57 - s) * 1.7 : (s - 0.66) * 2.4)), room)
      if (r > 0.35) (s < 0.57 ? dark : light).push(h('circle', { cx: short(x), cy: short(y), r: short(r) }))
    }
  }
  return h('g', null,
    h('path', { d: outline(p, depth, 0), fill: colors.blood }),
    h('g', { fill: colors.dark }, dark), h('g', { fill: colors.light }, light),
    h('path', { d: outline(p, shine, 0), fill: colors.glint }))
}

// ---------------------------------------------------------------- marks and lettering

/** Plain Anton as one path. `y` is the line the letters stand on, `anchor` is 'start', 'middle' or 'end'. */
export const Headline = ({ words, x, y, size, fill = ink.text, anchor = 'start' }) => {
  const k = size / capHeight, wide = lettersWidth(words, size)
  let at = anchor === 'middle' ? -wide / 2 : anchor === 'end' ? -wide : 0
  return h('g', { fill }, [...words].map((c, n) => {
    const part = h('path', { d: plain[c][1], transform: `translate(${short(x + at)} ${short(y)}) scale(${k} ${-k})` })
    at += (plain[c][0] + (kern[words.slice(n, n + 2)] ?? 0)) * k
    return part
  }))
}
/** OpenMono: every character is 0.6 of the size wide. */
export const Mono = ({ words, x, y, size = 24, fill = ink.text, anchor }) =>
  h('text', { x: short(x), y: short(y), 'font-family': 'OpenMono', 'font-weight': 600, 'font-size': size, fill, 'text-anchor': anchor, 'xml:space': 'preserve' }, words)

/** A block with torn, brushed ends. */
export const torn = (x, y, width, height, seed = 1, rough = 3) => {
  let n = seed * 100
  const next = () => chance(n++), top = [], bottom = []
  for (let u = 0; u < width; u += 7 + 16 * next()) top.push([x + u, y + rough * (next() < 0.3 ? next() - 0.5 : 0.1 * next())])
  for (let u = width; u > 0; u -= 7 + 16 * next()) bottom.push([x + u, y + height + rough * (next() < 0.3 ? next() - 0.5 : -0.1 * next())])
  // Bristles: short uneven steps, now and then a long one.
  const side = (at, down) => {
    const teeth = []
    for (let v = 0; v < height; v += height * (0.06 + 0.13 * next())) {
      const out = (next() - 0.6) * (next() < 0.25 ? 3.2 : 1.2) * rough
      teeth.push([at + out, y + (down ? v : height - v)], [at + out, y + (down ? v + height * 0.05 : height - v - height * 0.05)])
    }
    return teeth
  }
  return 'M' + [...top, ...side(x + width, true), ...bottom, ...side(x, false)].map(([a, b]) => `${short(a)} ${short(b)}`).join('L') + 'Z'
}
export const labelWidth = (words, size = 24) => (words.length + 0.7) * size * 0.6
/** A key word in capitals on a torn red block. `x` and `y` place the text; `show` from 0 to 1 brushes it in. */
export const Label = ({ words, x, y, size = 24, seed = 1, fill = ink.blood, color = ink.ground, show = 1 }) => {
  const wide = labelWidth(words, size) * show
  if (show <= 0) return null
  return h('g', null, h('path', { d: torn(x - size * 0.21, y - size * 0.96, wide, size * 1.27, seed, size / 9), fill }),
    show > 0.6 ? Mono({ words, x, y, size, fill: color }) : null)
}
/** A box full of slanted lines: something from before, or not there yet. */
export const Hatched = ({ x, y, width, height, gap = 8, line = '#3a3937', border = ink.line, fill = ink.ground, shift = 0 }) => {
  let d = ''
  for (let c = gap / 2 + shift % gap; c < width + height; c += gap) {
    const x0 = Math.max(0, c - height), x1 = Math.min(width, c)
    d += `M${short(x + x0)} ${short(y + c - x0)}L${short(x + x1)} ${short(y + c - x1)}`
  }
  return h('g', null, h('rect', { x, y, width, height, fill }), h('path', { d, fill: 'none', stroke: line, 'stroke-width': 1.5 }),
    border ? h('rect', { x, y, width, height, fill: 'none', stroke: border, 'stroke-width': 1.5 }) : null)
}
/** A hand-made line. `show` from 0 to 1 draws it. */
export const Rough = ({ x, y, width, thick = 5, seed = 1, fill = ink.blood, show = 1 }) => {
  if (show <= 0) return null
  const over = [], under = []
  for (let u = 0, n = seed * 50; u <= width * show; u += 12, n += 2) {
    over.push(`${short(x + u)} ${short(y + Math.round(chance(n) * 2) * thick * 0.18)}`)
    under.unshift(`${short(x + u)} ${short(y + thick - Math.round(chance(n + 1) * 2) * thick * 0.22)}`)
  }
  return over.length < 2 ? null : h('path', { d: `M${[...over, ...under].join('L')}Z`, fill })
}
