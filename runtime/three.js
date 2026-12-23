// 3D scenes: build one while the file loads, move its parts in render(), and show it with scene.image({ camera }).
// The names and the camera and geometry conventions follow fframes' three_d (MIT) and three.js: Y is up, the camera looks along
// -Z, angles are radians unless a name says degrees, and `#rrggbb` colours are what a designer sees.
// three.blood reads what `Scene.href` writes: words between spaces, and commas inside a geometry or a texture.
import { Color, ask, h, only, raw } from 'bloodyframes'

/** Degrees to radians. */
export const deg = (degrees) => degrees * Math.PI / 180

const number = (v, where) => {
  if (typeof v !== 'number' || !Number.isFinite(v)) throw new TypeError(`${where} is ${typeof v === 'string' ? `"${v}"` : v}, it must be a number`)
  return v
}
// Eight digits are more than the 32-bit numbers of a graphics card can hold.
const text = (v) => Number.isInteger(v) ? String(v) : String(+v.toPrecision(8))
const word = (s) => '=' + encodeURIComponent(s)
const flag = (v) => v ? '1' : '0'
const between = (v, lo, hi, where) => { if (number(v, where) < lo || v > hi) throw new RangeError(`${where} is ${v}, it must be from ${lo} to ${hi}`); return v }

// Frames are drawn in any order by any worker, so a frame must not see what another one did. Whatever was made while the file
// loaded is put back as it was after each frame.
let loading = [], built = []
const draw = globalThis.__frame
globalThis.__frame = (index) => {
  if (loading) { built = loading.map((thing) => thing.keep()); loading = null }
  try { return draw(index) } finally { for (const back of built) back() }
}
// Lists and plain objects are copied two levels deep; nodes, materials and geometries stay the same things.
const copy = (v, depth = 2) => {
  if (depth === 0 || v === null || typeof v !== 'object') return v
  if (Array.isArray(v)) return v.map((x) => copy(x, depth - 1))
  return Object.getPrototypeOf(v) === Object.prototype ? Object.fromEntries(Object.entries(v).map(([k, x]) => [k, copy(x, depth - 1)])) : v
}
const keeper = (thing) => {
  const was = {}
  for (const key in thing) was[key] = copy(thing[key])
  return () => {
    for (const key in thing) if (!(key in was)) delete thing[key]
    for (const key in was) thing[key] = copy(was[key])
  }
}

/** A point or direction. Everything that takes one also takes a list [x, y, z]. */
export class Vec3 {
  constructor(x = 0, y = 0, z = 0) { this.x = x; this.y = y; this.z = z }
  set(x, y, z) { this.x = x; this.y = y; this.z = z; return this }
  *[Symbol.iterator]() { yield this.x; yield this.y; yield this.z }
  add(b) { const v = point(b); return new Vec3(this.x + v[0], this.y + v[1], this.z + v[2]) }
  sub(b) { const v = point(b); return new Vec3(this.x - v[0], this.y - v[1], this.z - v[2]) }
  times(k) { return new Vec3(this.x * k, this.y * k, this.z * k) }
  length() { return Math.hypot(this.x, this.y, this.z) }
  mix(to, t) { return new Vec3(this.x + (to.x - this.x) * t, this.y + (to.y - this.y) * t, this.z + (to.z - this.z) * t) }
}
export const vec3 = (x, y, z) => new Vec3(x, y, z)

const point = (v, where = 'A point') => {
  if (v instanceof Node) v = v.worldPosition()
  const list = v instanceof Vec3 ? [v.x, v.y, v.z] : v
  if (!Array.isArray(list) || list.length !== 3) throw new TypeError(`${where} must be three numbers, such as [0, 1, 0]`)
  for (let n = 0; n < 3; n++) number(list[n], `${where}: ${'xyz'[n]}`)
  return list
}
const size3 = (v, where) => typeof v === 'number' ? [number(v, where), v, v] : point(v, where)
const minus = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]]
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
const unit = (v, fallback) => { const l = Math.hypot(...v); return l > 1e-9 ? v.map((x) => x / l) : fallback }

const toLinear = (c) => c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4
/**
 * A colour as light: '#ff8800', 0xff8800, a Color, or [r, g, b] that is linear already. Times `intensity`, so that
 * rgb('#22e8ff', 6) is bright enough to bloom.
 */
export const rgb = (color, intensity = 1) => {
  if (typeof color === 'number') color = Color.hex('#' + color.toString(16).padStart(6, '0'))
  if (typeof color === 'string') color = Color.hex(color)
  if (color instanceof Color) return [color.r, color.g, color.b].map((c) => toLinear(c / 255) * intensity)
  if (Array.isArray(color) && color.length === 3) return color.map((c) => number(c, 'A part of a colour') * intensity)
  throw new TypeError(`A colour is ${color}. Write '#ff8800', 0xff8800, a Color or a list of three numbers`)
}

// Placements are 12 numbers: where the x, y and z axes go, then the position.
const still = [1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0]
const turned = (x, y, z) => {
  const [a, b, c, d, e, f] = [Math.cos(x), Math.sin(x), Math.cos(y), Math.sin(y), Math.cos(z), Math.sin(z)]
  return [c * e, a * f + b * e * d, b * f - a * e * d, -c * f, a * e - b * f * d, b * e + a * f * d, d, -b * c, a * c]
}
const turnedBy = (q) => {
  if (!Array.isArray(q) || q.length !== 4) throw new TypeError('A quaternion must be four numbers: x, y, z, w')
  const l = Math.hypot(...q.map((v) => number(v, 'A part of a quaternion'))) || 1, [x, y, z, w] = q.map((v) => v / l)
  return [1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)]
}
const direct = (m, v) => [m[0] * v[0] + m[3] * v[1] + m[6] * v[2], m[1] * v[0] + m[4] * v[1] + m[7] * v[2], m[2] * v[0] + m[5] * v[1] + m[8] * v[2]]
const move = (m, v) => { const d = direct(m, v); return [d[0] + m[9], d[1] + m[10], d[2] + m[11]] }
const inside = (m, n) => [...direct(m, n.slice(0, 3)), ...direct(m, n.slice(3, 6)), ...direct(m, n.slice(6, 9)), ...move(m, n.slice(9, 12))]
const placement = ({ position = [0, 0, 0], rotation = [0, 0, 0], quaternion, scale = 1 }, where) => {
  const t = quaternion ? turnedBy(quaternion) : turned(...point(rotation, `${where}: rotation`)), s = size3(scale, `${where}: scale`)
  return [...t.map((v, n) => v * s[Math.trunc(n / 3)]), ...point(position, `${where}: position`)]
}

/** A smooth curve through `points`, as a list of points for Geometry.tube. */
export const curve = (points, { closed = false, steps = 12 } = {}) => {
  const p = points.map((v) => point(v, 'A point of a curve')), n = p.length
  if (n < 2) throw new RangeError('A curve needs at least two points')
  const at = (i) => closed ? p[(i + n) % n] : p[Math.min(n - 1, Math.max(0, i))], out = []
  for (let i = 0; i < (closed ? n : n - 1); i++) {
    const [a, b, c, d] = [at(i - 1), at(i), at(i + 1), at(i + 2)]
    for (let s = 0; s < steps; s++) {
      const t = s / steps
      out.push([0, 1, 2].map((k) => 0.5 * (2 * b[k] + (c[k] - a[k]) * t + (2 * a[k] - 5 * b[k] + 4 * c[k] - d[k]) * t * t + (3 * b[k] - a[k] - 3 * c[k] + d[k]) * t * t * t)))
    }
  }
  out.push(closed ? p[0] : p[n - 1])
  return out
}

const pairs = (points, where) => {
  if (!Array.isArray(points)) throw new TypeError(`${where} must be a list of points [x, y]`)
  return points.flatMap((p, n) => [number(p?.[0], `${where}: x of point ${n + 1}`), number(p?.[1], `${where}: y of point ${n + 1}`)])
}
const whole = (v, least, where, most = 4096) => {
  if (!Number.isInteger(v) || v < least || v > most) throw new RangeError(`${where} is ${v}, it must be a whole number from ${least} to ${most}`)
  return v
}

/**
 * The shape of a mesh. It is only a description: the drawing side builds it once and remembers it, so making the same one again in
 * every frame costs little. Sizes are in metres and shapes are around 0, 0, 0.
 */
export class Geometry {
  constructor(name, parts) { this.text = [name, ...parts.map((p, n) => typeof p === 'number' ? text(number(p, `Geometry.${name}: value ${n + 1}`)) : p)].join(','); Object.freeze(this) }
  static cuboid(width = 1, height = 1, depth = 1) { return new Geometry('box', [width, height, depth, 0, 1]) }
  static roundedBox(width = 1, height = 1, depth = 1, radius = 0.1, segments = 4) { return new Geometry('box', [width, height, depth, radius, whole(segments, 1, 'segments')]) }
  static sphere(radius = 1, around = 48, down = 24) { return Geometry.dome(radius, 0, Math.PI, around, down) }
  /** The part of a sphere from the angle `start`, counted from the top. Geometry.dome(1) is the upper half. */
  static dome(radius = 1, start = 0, length = Math.PI / 2, around = 48, down = 16) { return new Geometry('sphere', [radius, whole(around, 3, 'around'), whole(down, 2, 'down'), start, length]) }
  static cylinder(top = 1, bottom = 1, height = 1, around = 48, { open = false } = {}) { return new Geometry('cylinder', [top, bottom, height, whole(around, 3, 'around'), flag(open)]) }
  static cone(radius = 1, height = 1, around = 48) { return Geometry.cylinder(0, radius, height, around) }
  /** `length` is the straight part between the two round ends. */
  static capsule(radius = 0.5, length = 1, ends = 12, around = 32) { return new Geometry('capsule', [radius, length, whole(ends, 2, 'ends'), whole(around, 3, 'around')]) }
  static torus(radius = 1, tube = 0.4, around = 24, along = 96, arc = Math.PI * 2) { return new Geometry('torus', [radius, tube, whole(around, 3, 'around'), whole(along, 3, 'along'), arc]) }
  /** Stands upright and faces +Z. */
  static plane(width = 1, height = 1) { return new Geometry('plane', [width, height]) }
  /** Lies flat and faces up. Textures repeat once per metre. */
  static floor(width = 10, depth = 10) { return new Geometry('floor', [width, depth]) }
  static circle(radius = 1, around = 64) { return Geometry.ring(0, radius, around) }
  static ring(inner = 0.5, outer = 1, around = 64) { return new Geometry('ring', [inner, outer, whole(around, 3, 'around')]) }
  /** detail 0 has 20 flat faces, higher ones are round. */
  static icosahedron(radius = 1, detail = 0) { return new Geometry('icosahedron', [radius, whole(detail, 0, 'detail', 64)]) }
  /** Turns a profile of [radius, y] points, from bottom to top, around the Y axis. */
  static lathe(points, around = 64) { return new Geometry('lathe', [whole(around, 3, 'around'), ...pairs(points, 'The profile')]) }
  /** A round tube through a list of points. See curve() for a smooth path. */
  static tube(path, radius = 0.1, around = 16) {
    if (!Array.isArray(path) || path.length < 2) throw new RangeError('Geometry.tube needs a list of at least two points')
    return new Geometry('tube', [radius, whole(around, 3, 'around'), ...path.flatMap((p) => point(p, 'A point of the tube'))])
  }
  /**
   * Makes a flat shape `depth` thick. The shape is the `d` of an SVG path, which is centred and set upright, or a list of [x, y]
   * points, which stay where they are. `bevel` rounds the edges; `scale` is the metres for one unit of the shape.
   */
  static extrude(shape, depth = 0.2, bevel = 0, { bevelSegments = 3, scale = 1 } = {}) {
    const look = [depth, bevel, whole(bevelSegments, 1, 'bevelSegments', 64), scale]
    return typeof shape === 'string' ? new Geometry('extrude', [...look, word(shape)]) : new Geometry('polygon', [...look, ...pairs(shape, 'The shape')])
  }
  /** Letters `size` high from a font file in media/. They stand on y = 0. `align` is left, center or right of x = 0. */
  static text(font, words, size = 1, depth = 0.2, bevel = 0, { align = 'left', spacing = 0 } = {}) {
    const room = { left: 0, center: 0.5, right: 1 }[align]
    if (room === undefined) throw new TypeError(`align is "${align}". It can be left, center or right`)
    return new Geometry('text', [size, depth, bevel, spacing, room, word(font), word(String(words))])
  }
  static stl(file) { return new Geometry('stl', [word(file)]) }
  static obj(file) { return new Geometry('obj', [word(file)]) }
  /** Triangles of your own. All are flat lists of numbers; only `positions` is needed. */
  static custom({ positions, normals = [], uvs = [], colors = [], indices = [], ...rest }) {
    only(rest, ['positions', 'normals', 'uvs', 'colors', 'indices'], 'Geometry.custom')
    const lists = { positions, normals, uvs, colors, indices }, count = positions?.length / 3
    for (const [name, each] of [['positions', 3], ['normals', 3], ['uvs', 2], ['colors', 3]]) {
      if (!(lists[name]?.length >= 0) || (lists[name].length && lists[name].length !== count * each)) throw new RangeError(`Geometry.custom: ${name} must have ${each} numbers for each corner`)
    }
    return new Geometry('custom', Object.values(lists).flatMap((l) => [l.length, ...l]))
  }
  /** Joins several into one, which draws faster than many meshes. */
  static merge(list) { return new Geometry('merge', [list.length, ...list.map((g) => word(shapeOf(g).text))]) }
  /** The corners of a regular polygon for extrude. */
  static polygon(radius = 1, sides = 6) { return Array.from({ length: sides }, (_, n) => [Math.cos(Math.PI * (0.5 + 2 * n / sides)) * radius, Math.sin(Math.PI * (0.5 + 2 * n / sides)) * radius]) }

  /** Moves, turns and scales the points themselves: { position, rotation, quaternion, scale }. */
  transform(how) { only(how, ['position', 'rotation', 'quaternion', 'scale'], 'transform'); return new Geometry('move', [...placement(how, 'transform'), this.text]) }
  translate(x, y, z) { return this.transform({ position: [x, y, z] }) }
  rotateX(angle) { return this.transform({ rotation: [angle, 0, 0] }) }
  rotateY(angle) { return this.transform({ rotation: [0, angle, 0] }) }
  rotateZ(angle) { return this.transform({ rotation: [0, 0, angle] }) }
  scale(x, y = x, z = x) { return this.transform({ scale: [x, y, z] }) }
  /** Rounds the look of edges that bend less than `degrees`. Good for STL files. */
  smooth(degrees = 35) { return new Geometry('smooth', [degrees, this.text]) }
  flat() { return new Geometry('flat', [this.text]) }
  /** Paints every corner, so that parts of different colours can be merged. */
  withColor(color) { return new Geometry('paint', [...rgb(color), this.text]) }
  /** { min, max } of the points. */
  bounds() { return ask('three', { bounds: this.text }) }
}
const shapeOf = (g) => { if (g instanceof Geometry) return g; throw new TypeError(`A geometry is ${g}. Make one with Geometry, such as Geometry.sphere(1)`) }

/**
 * A picture on a surface: a file in media/, or the address from clip.href(frame) to play a film on it. `repeat` and `offset` are
 * [across, down].
 */
export class Texture {
  constructor(source, options = {}) {
    if (typeof source !== 'string' || !source) throw new TypeError(`A texture needs the name of a picture in media/, not ${source}`)
    only(options, ['repeat', 'offset'], 'A texture')
    Object.assign(this, { source: `file,${word(source)}`, repeat: [1, 1], offset: [0, 0] }, options)
    loading?.push(this)
  }
  /** SVG or JSX as a texture of `width` x `height` pixels. Its fonts must be in media/. */
  static draw(markup, width, height, options) {
    const t = new Texture('drawing', options)
    t.source = `svg,${whole(width, 1, 'width')},${whole(height, 1, 'height')},${word(typeof markup === 'string' ? markup : String(raw(h('g', {}, markup))))}`
    return t
  }
  keep() { return keeper(this) }
}

const maps = ['map', 'emissiveMap', 'metalRoughMap', 'normalMap', 'aoMap']
const shadings = ['standard', 'unlit', 'shadowCatcher', 'normals']
const sides = ['front', 'back', 'double']
const plain = {
  shading: 'standard', color: '#ffffff', opacity: 1, metalness: 0, roughness: 0.5, emissive: '#000000', emissiveIntensity: 1,
  clearcoat: 0, clearcoatRoughness: 0.05, reflection: 0, envIntensity: 1, flatShading: false, side: 'front', additive: false,
  transparent: false, depthWrite: false, fog: true, normalScale: 1, map: null, emissiveMap: null, metalRoughMap: null, normalMap: null, aoMap: null,
}
/** The look of a surface. Every field can be changed while a frame is made: `mesh.material.opacity = 0.5`. */
export class Material {
  constructor(options = {}) { only(options, Object.keys(plain), 'A material'); Object.assign(this, plain, options); loading?.push(this) }
  /** Plastic, paint, wood, cloth. */
  static standard(color, options) { return new Material({ color, ...options }) }
  static metal(color, roughness = 0.3, options) { return new Material({ color, metalness: 1, roughness, ...options }) }
  /** Shows its colour whatever the light. */
  static unlit(color, options) { return new Material({ shading: 'unlit', color, ...options }) }
  /** Light that is added to what is behind it. */
  static glow(color, intensity = 1, options) { return new Material({ shading: 'unlit', color: rgb(color, intensity), additive: true, fog: false, ...options }) }
  /** Invisible apart from the shadows that fall on it. */
  static shadowCatcher(opacity = 0.5) { return new Material({ shading: 'shadowCatcher', opacity }) }
  /** Shows which way the surface faces. */
  static normals() { return new Material({ shading: 'normals' }) }
  clone(options) { return new Material({ ...this, ...options }) }
  keep() { return keeper(this) }
}

const lamps = { ambient: ['color', 'intensity'], hemisphere: ['sky', 'ground', 'intensity'], directional: ['color', 'intensity', 'direction', 'shadow'], point: ['color', 'intensity', 'distance', 'decay'], spot: ['color', 'intensity', 'distance', 'decay', 'angle', 'penumbra', 'direction'] }
const lamp = (kind, fields) => { const n = new Node(); n.light = { kind, ...fields }; return n }
/** Lights are nodes: add them, move them, and change `node.light.intensity`. */
export const Light = {
  ambient: (color = '#ffffff', intensity = 1) => lamp('ambient', { color, intensity }),
  hemisphere: (sky = '#ffffff', ground = '#444444', intensity = 1) => lamp('hemisphere', { sky, ground, intensity }),
  /** Shines everywhere from the side of `from`. An intensity of Math.PI shows a white surface as white. */
  directional: (color = '#ffffff', intensity = 1, from = [0, 1, 0]) => lamp('directional', { color, intensity, direction: unit(minus([0, 0, 0], point(from, 'from')), [0, -1, 0]), shadow: null }),
  /** A directional light with soft shadows: { mapSize, softness, strength, bias, bounds: { min, max } }. */
  sun: (color = '#ffffff', intensity = 1, from = [0, 1, 0], shadow = {}) => { const n = Light.directional(color, intensity, from); n.light.shadow = shadow; return n },
  /** Fades with the square of the distance, and out completely at `distance` when that is above 0. */
  point: (color = '#ffffff', intensity = 1, distance = 0) => lamp('point', { color, intensity, distance, decay: 2 }),
  /** `angle` is half the cone, `penumbra` the part of it that is soft. Aim it with node.aim(point). */
  spot: (color = '#ffffff', intensity = 1, angle = Math.PI / 6, penumbra = 0.3) => lamp('spot', { color, intensity, distance: 0, decay: 2, angle, penumbra, direction: [0, -1, 0] }),
}

/** Many copies of one mesh, drawn in one go. Each is a position or { position, rotation, quaternion, scale, color }. */
export class Instances {
  constructor(list) {
    if (!Array.isArray(list)) throw new TypeError('Instances needs a list')
    this.text = list.map((it, n) => {
      const one = Array.isArray(it) || it instanceof Vec3 ? { position: it } : it
      only(one, ['position', 'rotation', 'quaternion', 'scale', 'color'], `Instance ${n + 1}`)
      return [...placement(one, `Instance ${n + 1}`), ...one.color == null ? [1, 1, 1] : rgb(one.color)].map((v) => +v.toPrecision(6)).join(',')
    }).join(',') || '-'
    Object.freeze(this)
  }
}

const nodeFields = ['name', 'visible', 'position', 'rotation', 'quaternion', 'scale', 'geometry', 'material', 'castShadow', 'receiveShadow', 'instances', 'morph', 'light', 'particles', 'additive', 'model', 'plays', 'parts', 'children', 'parent']
/** A thing in the scene, with others inside it. It moves with what it is in. */
export class Node {
  #position = new Vec3(); #rotation = new Vec3(); #scale = new Vec3(1, 1, 1)
  constructor() {
    Object.assign(this, {
      name: '', visible: true, children: [], parent: null, quaternion: null,
      geometry: null, material: null, castShadow: true, receiveShadow: true, instances: null, morph: [],
      light: null, particles: null, additive: false, model: null, plays: [], parts: {},
    })
    loading?.push(this)
  }
  static group() { return new Node() }
  static mesh(geometry, material = new Material()) {
    const n = new Node()
    n.geometry = shapeOf(geometry)
    n.material = material
    return n
  }
  static instanced(geometry, material, instances) { const n = Node.mesh(geometry, material); n.instances = instances instanceof Instances ? instances : new Instances(instances); return n }
  /** Round dots that face the camera: a list of { position, size, color, opacity }. */
  static particles(list, { additive = false } = {}) { const n = new Node(); n.particles = list; n.additive = additive; return n }

  get position() { return this.#position }
  set position(v) { this.#position = new Vec3(...point(v, 'position')) }
  /** Turns around x, y and z, in radians. `quaternion` is used instead when it is set. */
  get rotation() { return this.#rotation }
  set rotation(v) { this.#rotation = new Vec3(...point(v, 'rotation')); this.quaternion = null }
  get scale() { return this.#scale }
  set scale(v) { this.#scale = new Vec3(...size3(v, 'scale')) }

  at(x, y, z) { this.position = Array.isArray(x) || x instanceof Vec3 ? x : [x, y, z]; return this }
  turn(x, y = 0, z = 0) { this.rotation = [x, y, z]; return this }
  scaled(x, y = x, z = x) { this.scale = [x, y, z]; return this }
  named(name) { this.name = name; return this }
  shadows(cast, receive = cast) { this.castShadow = cast; this.receiveShadow = receive; return this }
  hidden() { this.visible = false; return this }
  /** Points a light at a place, seen from where the light is. */
  aim(target) { this.light.direction = unit(minus(point(target, 'aim'), point(this.position)), [0, -1, 0]); return this }
  /** Turns the front, which is +Z, towards a place in the space this node is in. */
  lookAt(target, up = [0, 1, 0]) {
    const z = unit(minus(point(target, 'lookAt'), point(this.position)), [0, 0, 1]), x = unit(cross(point(up), z), [1, 0, 0]), y = cross(z, x)
    this.rotation = [Math.atan2(-z[1], z[2]), Math.asin(Math.max(-1, Math.min(1, z[0]))), Math.atan2(-y[0], x[0])]
    return this
  }
  /** Puts nodes inside this one. Gives back the first. */
  add(...nodes) {
    const list = nodes.flat(Infinity).filter((n) => n)
    for (const n of list) {
      if (!(n instanceof Node)) throw new TypeError(`${n} was added to a scene. It must be a node, such as Node.mesh(geometry, material)`)
      for (let up = this; up; up = up.parent) if (up === n) throw new TypeError('A node was added to itself or to something inside it')
      n.parent?.remove(n)
      n.parent = this
      this.children.push(n)
    }
    return list[0]
  }
  remove(node) { this.children = this.children.filter((n) => n !== node); node.parent = null; return this }
  /** The first node with this name, however deep. */
  find(name) {
    for (const c of this.children) { const n = c.name === name ? c : c.find(name); if (n) return n }
    return null
  }
  matrix() { return placement(this, this.name ? `"${this.name}"` : 'A node') }
  worldMatrix() { return this.parent ? inside(this.parent.worldMatrix(), this.matrix()) : this.matrix() }
  worldPosition() { return new Vec3(...this.worldMatrix().slice(9)) }
  /** Where a point of this node is in the scene. */
  localToWorld(v) { return new Vec3(...move(this.worldMatrix(), point(v))) }

  /** Plays a clip of a model, by name or number, at `seconds`, over and over. Later ones cover earlier ones by `weight`. */
  play(clip, seconds, weight = 1) {
    if (!this.model) throw new TypeError('Only a model can play a clip: use the node from model.instance()')
    this.plays.push([typeof clip === 'number' ? `#${clip}` : String(clip), number(seconds, 'The time of a clip'), between(weight, 0, 1, 'The weight of a clip')])
    return this
  }
  /** A named part of a model, to change its position, rotation, quaternion, scale, visible or material. */
  part(name) {
    if (!this.model) throw new TypeError('Only a model has parts: use the node from model.instance()')
    return this.parts[name] ??= {}
  }
  /** Where a part of a model is in the scene now, with the clips it plays. */
  partPosition(name) { return new Vec3(...move(this.worldMatrix(), ask('three', { part: String(name), model: modelWords(this, () => -1).join(' ') }))) }

  keep() {
    const back = keeper(this), [position, rotation, scale] = [this.#position, this.#rotation, this.#scale], was = [[...position], [...rotation], [...scale]]
    return () => {
      back()
      this.#position = position.set(...was[0])
      this.#rotation = rotation.set(...was[1])
      this.#scale = scale.set(...was[2])
    }
  }
}

/** A .glb or .gltf file in media/. Load it once and add model.instance() to the scene. */
export class Model {
  constructor(file) { this.file = file; Object.freeze(this) }
  static load(file) {
    if (!/\.(glb|gltf)$/i.test(file)) throw new TypeError(`${file} is not a .glb or .gltf file. STL and OBJ files are shapes: Geometry.stl(file), Geometry.obj(file)`)
    return new Model(file)
  }
  instance() { const n = new Node(); n.model = this; return n }
  /** { clips: [{ name, seconds }], parts: [name], min, max } */
  info() { return ask('three', { info: this.file }) }
}

const cameraFields = ['position', 'target', 'up', 'roll', 'fov', 'height', 'near', 'far', 'shift', 'focusDistance', 'blur']
/** Cameras are values: every method gives a new one, so all frames can start from the same. */
export class Camera {
  constructor(options = {}) {
    only(options, cameraFields, 'A camera')
    Object.assign(this, { position: [0, 0, 5], target: [0, 0, 0], up: [0, 1, 0], roll: 0, fov: 40, height: 0, near: 0.05, far: 500, shift: [0, 0], focusDistance: 0, blur: 0 }, options)
    for (const key of ['position', 'target', 'up']) this[key] = [...point(this[key], `camera ${key}`)]
    for (const key of ['roll', 'near', 'far', 'focusDistance', 'blur']) number(this[key], `camera ${key}`)
    if (!this.height) between(this.fov, 1, 170, 'The field of view in degrees')
    if (!(this.near > 0 && this.far > this.near)) throw new RangeError('camera: near must be above 0 and below far')
    Object.freeze(this)
  }
  /** `fov` is the angle from top to bottom in degrees. */
  static perspective(fov = 40) { return new Camera({ fov }) }
  /** No perspective: shows `height` metres from top to bottom. */
  static orthographic(height = 5) { if (!(height > 0)) throw new RangeError(`The height of an orthographic camera is ${height}, it must be above 0`); return new Camera({ height }) }
  with(options) { return new Camera({ ...this, ...options }) }
  at(x, y, z) { return this.with({ position: Array.isArray(x) || x instanceof Vec3 ? x : [x, y, z] }) }
  lookAt(target) { return this.with({ target }) }
  /** Goes around `target`: 0 degrees is in front (+Z), 90 is at the right, and `elevation` lifts the camera. */
  orbit(target, distance, azimuth = 0, elevation = 0) {
    const t = point(target, 'The target'), a = deg(number(azimuth, 'azimuth')), e = deg(number(elevation, 'elevation'))
    return this.with({ target: t, position: [t[0] + Math.sin(a) * Math.cos(e) * distance, t[1] + Math.sin(e) * distance, t[2] + Math.cos(a) * Math.cos(e) * distance] })
  }
  /** Only things `distance` metres away are sharp. `blur` is in pixels of a picture 1080 high: 6 is natural, 16 is a macro lens. */
  focus(distance, blur = 6) { return this.with({ focusDistance: distance, blur }) }
  focusOn(target, blur = 6) { return this.focus(Math.max(0.05, dot(minus(point(target, 'focusOn'), this.position), this.axes()[2])), blur) }
  rolled(radians) { return this.with({ roll: radians }) }
  clip(near, far) { return this.with({ near, far }) }
  /** Moves the picture without turning the camera: 1 is half a frame. */
  shifted(x, y) { return this.with({ shift: [x, y] }) }
  /** What is right, up and forward for the camera, in the scene. */
  axes() {
    const forward = unit(minus(this.target, this.position), [0, 0, -1]), right = unit(cross(forward, this.up), [1, 0, 0]), up = cross(right, forward)
    if (!this.roll) return [right, up, forward]
    const c = Math.cos(this.roll), s = Math.sin(this.roll)
    return [right.map((v, n) => v * c - up[n] * s), up.map((v, n) => v * c + right[n] * s), forward]
  }
  /** Where a point or node is in a picture `width` x `height`: { x, y, depth }, or null when it is behind the camera. */
  project(target, width, height) {
    const [right, up, forward] = this.axes(), d = minus(point(target, 'project'), this.position), depth = dot(d, forward)
    if (depth <= 1e-6 && !this.height) return null
    const half = this.height ? this.height / 2 : Math.tan(deg(this.fov) / 2) * depth
    return { x: (dot(d, right) / (half * width / height) + this.shift[0] + 1) / 2 * width, y: (1 - dot(d, up) / half - this.shift[1]) / 2 * height, depth }
  }
  /** How many pixels `metres` are at a point, in a picture `height` high. */
  pixelSize(target, metres, height) {
    if (this.height) return metres / this.height * height
    const depth = Math.max(1e-4, Math.abs(dot(minus(point(target), this.position), this.axes()[2])))
    return metres / (2 * depth * Math.tan(deg(this.fov) / 2)) * height
  }
}

// The studio of fframes, which is made for products.
const studio = {
  sky: [0.05, 0.055, 0.065], horizon: [0.12, 0.12, 0.13], ground: [0.02, 0.02, 0.022], intensity: 1, rotation: 0,
  softboxes: [
    { direction: [-0.6, 0.75, 0.6], width: 50, height: 30, color: [3.2, 3.2, 3.3] },
    { direction: [1, 0.2, 0.15], width: 14, height: 70, color: [2.4, 2.45, 2.6] },
    { direction: [-0.3, 0.35, -1], width: 70, height: 8, color: [1.8, 1.9, 2.1] },
    { direction: [0, 1, 0], width: 40, height: 40, color: [0.9, 0.9, 0.95] },
  ],
}
/** The light all around, which metal reflects. */
export const Environment = {
  /** A dark photo studio with four soft lamps. `softboxes` are { direction, width, height, color }, sizes in degrees. */
  studio(options = {}) { only(options, Object.keys(studio), 'Environment.studio'); return { kind: 'studio', ...studio, ...options } },
  /** A panorama in media/: .hdr, .jpg or .png. */
  map(file, options = {}) { only(options, ['intensity', 'rotation'], 'Environment.map'); return { kind: 'map', file, intensity: 1, rotation: 0, ...options } },
}

// Long descriptions that come back in another picture are given to the program once and then called by name.
const seen = new WeakMap()
let round = 0, keeps = true
const brief = (thing) => {
  if (thing.text.length < 2000 || !keeps) return thing.text
  const was = seen.get(thing)
  if (!was) { seen.set(thing, { round, name: '' }); return thing.text }
  if (!was.name && was.round !== round) try { was.name = ask('three', { keep: thing.text }) } catch { keeps = false }
  return was.name || thing.text
}

const modelWords = (node, material) => [
  word(node.model.file), node.material ? material(node.material) : -1,
  node.plays.length, ...node.plays.flatMap(([clip, seconds, weight]) => [word(clip), text(seconds), text(weight)]),
  Object.keys(node.parts).length, ...Object.entries(node.parts).flatMap(([name, p]) => {
    const where = `Part "${name}"`
    only(p, ['position', 'rotation', 'quaternion', 'scale', 'visible', 'material'], where)
    const turn = p.quaternion ? turnedBy(p.quaternion) : p.rotation ? turned(...point(p.rotation, `${where}: rotation`)) : null
    return [word(name), ...p.position ? [1, ...point(p.position, `${where}: position`).map(text)] : [0], ...turn ? [1, ...turn.map(text)] : [0],
      ...p.scale != null ? [1, ...size3(p.scale, `${where}: scale`).map(text)] : [0], flag(p.visible !== false), p.material ? material(p.material) : -1]
  }),
]

const tones = ['linear', 'aces', 'neutral']
const imageFields = ['camera', 'width', 'height', 'samples', 'exposure', 'toneMapping', 'bloom', 'motionBlur']
const sceneFields = ['environment', 'background', 'fog', 'reflector']

export class Scene extends Node {
  /**
   * { environment, background, fog, reflector }. `background` is null for see-through, a colour, or { blur } to show the
   * environment. `fog` is { color, near, far } or { color, density }. `reflector` is { point, normal, scale }: a mirror that
   * materials with `reflection` show.
   */
  constructor(options = {}) {
    super()
    only(options, sceneFields, 'A scene')
    Object.assign(this, { environment: null, background: null, fog: null, reflector: null }, options)
  }

  /**
   * The picture of the scene as it is now, as an address for <image href>. `samples` smooths edges. `toneMapping` is aces, neutral
   * or linear. `bloom` is true or { strength, radius, threshold }. `motionBlur` is { samples, pose }: pose(offset) sets the scene to
   * a moment from -0.5 to 0.5 around this one and may return another camera.
   */
  href(options) {
    only(options, imageFields, 'scene.href')
    const { width, height, samples = 4, exposure = 1, toneMapping = 'aces', bloom = null, motionBlur = null } = options
    whole(width, 1, 'The width of a 3D picture', 8192)
    whole(height, 1, 'The height of a 3D picture', 8192)
    if (![1, 2, 4, 8].includes(samples)) throw new RangeError(`samples is ${samples}. It can be 1, 2, 4 or 8`)
    if (!tones.includes(toneMapping)) throw new TypeError(`toneMapping is "${toneMapping}". It can be ${tones.join(', ')}`)
    round++
    const lists = { geometry: new Map(), texture: new Map(), instances: new Map(), material: new Map() }
    const index = (kind, words) => { const list = lists[kind]; if (!list.has(words)) list.set(words, list.size); return list.get(words) }
    const moments = []
    if (motionBlur) {
      only(motionBlur, ['samples', 'pose'], 'motionBlur')
      const count = whole(motionBlur.samples ?? 4, 1, 'motionBlur: samples', 64)
      for (let n = 0; n < count; n++) {
        const back = this.keepAll()
        try { moments.push(this.#moment(motionBlur.pose((n + 0.5) / count - 0.5) ?? options.camera, width / height, index)) } finally { back() }
      }
    } else moments.push(this.#moment(options.camera, width / height, index))
    const glow = bloom && { strength: 0.8, radius: 0.6, threshold: 1, ...bloom === true ? {} : bloom }
    if (glow) only(glow, ['strength', 'radius', 'threshold'], 'bloom')
    return 'bf-3d:' + [
      width, height, samples, text(number(exposure, 'exposure')), tones.indexOf(toneMapping),
      ...glow ? [1, ...[glow.strength, glow.radius, glow.threshold].map((v) => text(number(v, 'bloom')))] : [0],
      ...Object.values(lists).flatMap((list) => [list.size, ...list.keys()]),
      moments.length, ...moments,
    ].join(' ')
  }

  /** The same as an <image>. Other options, such as x, y and opacity, become its attributes. */
  image(options) {
    const own = {}, rest = {}
    for (const key in options) (imageFields.includes(key) ? own : rest)[key] = options[key]
    return h('image', { x: 0, y: 0, width: own.width, height: own.height, ...rest, href: this.href(own) })
  }

  keepAll() {
    const all = new Set()
    const visit = (n) => { all.add(n); for (const m of [n.material, ...Object.values(n.parts).map((p) => p.material)]) if (m) { all.add(m); maps.forEach((k) => { if (m[k] instanceof Texture) all.add(m[k]) }) } n.children.forEach(visit) }
    visit(this)
    const backs = [...all].map((thing) => thing.keep())
    return () => { for (const back of backs) back() }
  }

  #moment(camera, aspect, index) {
    if (!(camera instanceof Camera)) throw new TypeError('A 3D picture needs a camera, such as Camera.perspective(35).orbit([0, 0, 0], 5)')
    const out = [], put = (...values) => { for (const v of values) out.push(typeof v === 'number' ? text(number(v, 'A value in the 3D scene')) : v) }
    const [right, up, forward] = camera.axes(), [sx, sy] = camera.shift, { near, far } = camera
    // The camera is at 0, 0, 0 here: positions are taken relative to it before they are multiplied, which keeps them exact.
    const flat = camera.height > 0, half = flat ? camera.height / 2 : Math.tan(deg(camera.fov) / 2), kx = 1 / (half * aspect), ky = 1 / half
    const a = (flat ? 2 : far + near) / (far - near), b = (flat ? -(far + near) : -2 * far * near) / (far - near)
    for (let n = 0; n < 3; n++) put(kx * right[n] + (flat ? 0 : sx * forward[n]), ky * up[n] + (flat ? 0 : sy * forward[n]), a * forward[n], flat ? 0 : forward[n])
    put(flat ? sx : 0, flat ? sy : 0, b, flat ? 1 : 0, ...camera.position, ...forward, flag(flat), ky, camera.focusDistance, camera.blur)

    const material = (m) => {
      if (!(m instanceof Material)) throw new TypeError(`A material is ${m}. Make one with Material, such as Material.standard('#ff4a00')`)
      only(m, Object.keys(plain), 'A material')
      for (const [name, list] of [['shading', shadings], ['side', sides]]) if (!list.includes(m[name])) throw new TypeError(`${name} of a material is "${m[name]}". It can be ${list.join(', ')}`)
      const part = (name) => between(m[name], 0, 1, `${name} of a material`)
      const words = [shadings.indexOf(m.shading), ...rgb(m.color), part('opacity'), part('metalness'), part('roughness'), ...rgb(m.emissive, number(m.emissiveIntensity, 'emissiveIntensity')),
        part('clearcoat'), part('clearcoatRoughness'), part('reflection'), number(m.envIntensity, 'envIntensity'),
        flag(m.flatShading), sides.indexOf(m.side), flag(m.additive), flag(m.transparent || m.additive || m.opacity < 1), flag(m.depthWrite), flag(m.fog), number(m.normalScale, 'normalScale')]
      maps.forEach((name, slot) => {
        const t = typeof m[name] === 'string' ? new Texture(m[name]) : m[name]
        if (t && !(t instanceof Texture)) throw new TypeError(`${name} of a material must be a Texture or the name of a picture in media/`)
        words.push(...t ? [index('texture', `${flag(slot < 2)},${t.source}`), ...t.repeat, ...t.offset] : [-1])
      })
      return index('material', words.map((v) => typeof v === 'number' ? text(number(v, 'A value of a material')) : v).join(' '))
    }

    const e = this.environment
    if (!e) put(0)
    else if (e.kind === 'studio') {
      if (e.softboxes.length > 8) throw new RangeError('A studio can have 8 softboxes')
      put(1, e.intensity, e.rotation, ...rgb(e.sky), ...rgb(e.horizon), ...rgb(e.ground), e.softboxes.length)
      for (const s of e.softboxes) { only(s, ['direction', 'width', 'height', 'color'], 'A softbox'); put(...unit(point(s.direction, 'The direction of a softbox'), [0, 1, 0]), deg(s.width) / 2, deg(s.height) / 2, ...rgb(s.color)) }
    } else if (e.kind === 'map') put(2, e.intensity, e.rotation, index('texture', `0,panorama,${word(e.file)}`))
    else throw new TypeError('The environment must be Environment.studio() or Environment.map(file)')

    const { background, fog, reflector } = this
    if (background == null) put(0)
    else if (Object.hasOwn(Object(background), 'blur')) put(2, between(background.blur, 0, 1, 'The blur of the background'))
    else put(1, ...rgb(background))
    if (!fog) put(0)
    else {
      only(fog, ['color', 'near', 'far', 'density'], 'fog')
      if (fog.density != null) put(2, ...rgb(fog.color), fog.density, 0)
      else if (fog.far > fog.near) put(1, ...rgb(fog.color), fog.near, fog.far)
      else throw new RangeError('fog needs a density, or near and a larger far')
    }
    if (!reflector) put(0)
    else {
      const { point: at = [0, 0, 0], normal = [0, 1, 0], scale = 0.5, ...rest } = reflector
      only(rest, ['point', 'normal', 'scale'], 'reflector')
      put(1, ...point(at), ...unit(point(normal), [0, 1, 0]), between(scale, 0.1, 1, 'The scale of a reflector'))
    }

    let lights = 0, shadows = 0
    const shine = ({ kind, ...l }, at) => {
      if (!lamps[kind]) throw new TypeError('A light must come from Light, such as Light.sun()')
      only(l, lamps[kind], `A ${kind} light`)
      number(l.intensity, 'The intensity of a light')
      if (kind === 'ambient') return put('A', ...rgb(l.color, l.intensity))
      if (kind === 'hemisphere') return put('H', ...rgb(l.sky, l.intensity), ...rgb(l.ground, l.intensity))
      if (++lights > 16) throw new RangeError('A scene can have 16 directional, point and spot lights')
      const way = l.direction && unit(direct(at, point(l.direction, 'The direction of a light')), [0, -1, 0])
      if (kind !== 'directional') {
        put(kind === 'point' ? 'O' : 'S', ...rgb(l.color, l.intensity), ...at.slice(9), l.distance, l.decay)
        if (kind === 'spot') put(...way, Math.cos(between(l.angle, 0.001, 1.57, 'The angle of a spot light')), Math.cos(l.angle * (1 - between(l.penumbra, 0.001, 1, 'penumbra'))))
        return
      }
      put('D', ...rgb(l.color, l.intensity), ...way)
      if (!l.shadow) return put(0)
      if (++shadows > 2) throw new RangeError('Two lights of a scene can cast shadows. Use Light.directional for the others')
      const { mapSize = 2048, softness = 1.5, strength = 1, bias = 1.5, bounds, ...rest } = l.shadow
      only(rest, ['mapSize', 'softness', 'strength', 'bias', 'bounds'], 'A shadow')
      put(1, whole(mapSize, 64, 'mapSize', 8192), between(softness, 0, 32, 'softness'), between(strength, 0, 1, 'strength'), bias, ...bounds ? [1, ...point(bounds.min, 'bounds.min'), ...point(bounds.max, 'bounds.max')] : [0])
    }
    const walk = (n, from) => {
      if (!n.visible) return
      const where = n.name ? `"${n.name}"` : 'A node', at = inside(from, n.matrix())
      only(n, n instanceof Scene ? [...nodeFields, ...sceneFields] : nodeFields, where)
      if (n.geometry) {
        if (n.instances && !(n.instances instanceof Instances)) throw new TypeError(`${where}: instances must be new Instances([...])`)
        put('M', index('geometry', brief(shapeOf(n.geometry))), material(n.material), ...at, flag(n.castShadow), flag(n.receiveShadow))
        put(n.instances ? index('instances', brief(n.instances)) : -1, n.morph.length, ...n.morph)
      }
      if (n.light) shine(n.light, at)
      if (n.model) put('G', ...at, flag(n.castShadow), flag(n.receiveShadow), ...modelWords(n, material))
      if (n.particles) {
        const grow = Math.cbrt(Math.abs(dot(at.slice(0, 3), cross(at.slice(3, 6), at.slice(6, 9)))))
        put('P', flag(n.additive), n.particles.length)
        for (const p of n.particles) {
          only(p, ['position', 'size', 'color', 'opacity'], 'A particle')
          put(...move(at, point(p.position, 'The position of a particle')), number(p.size ?? 0.05, 'The size of a particle') * grow, ...rgb(p.color ?? '#ffffff'), p.opacity ?? 1)
        }
      }
      for (const c of n.children) walk(c, at)
    }
    walk(this, still)
    out.push('.')
    return out.join(' ')
  }
}

const nodeOf = ({ children = [], ...props }) => {
  only(props, nodeFields, 'A node in the markup')
  const n = new Node()
  Object.assign(n, props)
  if (n.geometry) n.material ??= new Material()
  if (Array.isArray(n.instances)) n.instances = new Instances(n.instances)
  n.add(...children)
  return n
}
/** Scenes can be markup too: <View3D camera={camera} width={1920} height={1080}><Mesh geometry={...} position={[0, 1, 0]} /></View3D> */
export const Mesh = nodeOf
export const Group = nodeOf
export const View3D = ({ children = [], environment = null, background = null, fog = null, reflector = null, ...options }) => {
  const scene = new Scene({ environment, background, fog, reflector })
  scene.add(...children)
  return scene.image(options)
}
