// Shaders: small programs that give every pixel its colour, run by the graphics card. The scene shows one as an <image> whose
// address holds the whole program and its values, so a frame still depends on nothing else. shade.c draws it.
import { Clip, Color, h, only } from 'bloodyframes'

// Comments become blanks, so that words in them are not taken for code.
const bare = (source) => source.replace(/\/\*[^]*?\*\/|\/\/.*/g, (c) => c.replace(/[^\n]/g, ' '))
const has = (code, name) => new RegExp(`(^|[^\\w.])${name}(?!\\w)`).test(code)
const count = (text) => text.split('\n').length

// What Shadertoy declares by itself, and its value.
const given = {
  iResolution: ['vec3', (f, w, h) => [w, h, 1]], iTime: ['float', (f) => f.seconds], iTimeDelta: ['float', (f) => 1 / f.fps], iFrameRate: ['float', (f) => f.fps],
  iFrame: ['int', (f) => f.index], iMouse: ['vec4', () => [0, 0, 0, 0]], iSampleRate: ['float', () => 44100], iChannelTime: ['float', (f) => Array(4).fill(f.seconds), 4],
  // Year, month from 0, day, seconds of the day. A real clock would give another film every time.
  iDate: ['vec4', (f) => [2000, 0, 1, f.seconds]],
  iChannelResolution: ['vec3', null, 4], ...Object.fromEntries([0, 1, 2, 3].map((n) => [`iChannel${n}`, ['sampler2D']])),
}

// Skia's names for the same things.
const skia = `${['float', 'half', 'int', 'bool'].flatMap((t) => [2, 3, 4].map((n) => `#define ${t}${n} ${{ int: 'i', bool: 'b' }[t] ?? ''}vec${n}`)).join('\n')}
${['float', 'half'].flatMap((t) => [2, 3, 4].map((n) => `#define ${t}${n}x${n} mat${n}`)).join('\n')}
#define half float
#define saturate(x) clamp(x, 0.0, 1.0)
vec4 bf_eval(sampler2D s, vec2 at) { return texture(s, at / vec2(textureSize(s, 0))); }
#define main bf_main
`

// The whole program in GLSL. #line keeps the line numbers of the author; what comes after is numbered from a million.
const translate = (source, first, transparent) => {
  // A driver may refuse letters outside ASCII even in comments.
  let body = source.replace(/[^\n\t\x20-\x7e]/g, '?').replace(/^[ \t]*#[ \t]*version.*/m, ''), code = bare(body)
  const toy = /\bvoid\s+mainImage\s*\(/.test(code)
  if (!toy && !/\b(half4|float4|vec4)\s+main\s*\(/.test(code)) throw new TypeError('A shader needs `void mainImage(out vec4 color, in vec2 coord)`, as on Shadertoy, or `half4 main(float2 coord)`, as in Skia')
  if (!toy) {
    const children = [...code.matchAll(/\buniform\s+shader\s+(\w+)/g)].map((m) => m[1])
    body = body.replace(/\buniform\s+shader\b/g, 'uniform sampler2D').replace(/\blayout\s*\(\s*color\s*\)/g, '')
    for (const name of children) body = body.replace(new RegExp(`\\b${name}\\s*\\.\\s*eval\\s*\\(`, 'g'), `bf_eval(${name}, `)
  }
  const declared = Object.keys(given).filter((name) => toy && has(code, name) && !new RegExp(`\\buniform\\b[^;]*\\b${name}\\b`).test(code))
  const end = toy
    ? `bf_color = vec4(0.0, 0.0, 0.0, 1.0);\nmainImage(bf_color, gl_FragCoord.xy * bf_view.xy);\nbf_color = clamp(bf_color, 0.0, 1.0);\nbf_color = ${transparent ? 'vec4(bf_color.rgb * bf_color.a, bf_color.a)' : 'vec4(bf_color.rgb, 1.0)'};`
    : 'bf_color = clamp(bf_main(vec2(gl_FragCoord.x, bf_view.z - gl_FragCoord.y) * bf_view.xy), 0.0, 1.0);\nbf_color.rgb = min(bf_color.rgb, bf_color.a);'
  return {
    mode: !toy ? 2 : transparent ? 1 : 0, code,
    glsl: `#version 330 core\nout vec4 bf_color;\nuniform vec4 bf_view;\n${declared.map((n) => `uniform ${given[n][0]} ${n}${given[n][2] ? `[${given[n][2]}]` : ''};\n`).join('')}`
      + `${toy ? '#define texture2D texture\n' : skia}#line ${first}\n${body}\n#line 1000000\n${toy ? '' : '#undef main\n'}void main() {\n${end}\n}\n`,
  }
}

const sibling = (from, name) => {
  const parts = from.split('/').slice(0, -1)
  for (const p of name.split('/')) if (p === '..') parts.pop(); else if (p !== '.') parts.push(p)
  return parts.join('/')
}
const read = (path) => { try { return __read(path, false).replace(/\r\n?/g, '\n') } catch { return '' } }
// Where the shader was written: inside the scene file that asked for it, or in a file that one imports or loads.
const placeOf = (source, stack) => {
  for (const line of stack.split('\n')) {
    const file = (/\((.+?):\d+(:\d+)?\)$/.exec(line) ?? /\bat (.+?):\d+(:\d+)?$/.exec(line))?.[1]
    if (!file || /^(bloodyframes|jsx\.js|<)/.test(file)) continue
    const text = read(file), at = text.indexOf(source)
    if (at >= 0) return { file, first: count(text.slice(0, at)) }
    for (const [, how, name] of text.matchAll(/(\bfrom\s*|\bloadText\(\s*)['"]([^'"\n]+)['"]/g)) {
      if (!/\.\w+$/.test(name) || /\.(m?js|jsx|json)$/i.test(name)) continue
      const path = sibling(file, how.startsWith('from') ? name : `media/${name}`)
      if (read(path) === source) return { file: path, first: 1 }
    }
  }
  return { file: '', first: 1 }
}

const colour = (c) => [c.r / 255, c.g / 255, c.b / 255, c.a]
const isColour = (v) => v instanceof Color || typeof v === 'string'
const numbers = (v, where) => {
  if (typeof v === 'boolean') return [+v]
  if (typeof v === 'number' && Number.isFinite(v)) return [v]
  if (isColour(v)) return colour(typeof v === 'string' ? Color.hex(v) : v)
  if (typeof v?.[Symbol.iterator] === 'function') return [...v].flatMap((x) => numbers(x, where))
  throw new TypeError(`${where} is ${v}. It can be a number, a colour, or a list of those`)
}
const valueLine = (name, v) => {
  const list = numbers(v, `The uniform ${name}`)
  if (!list.length) throw new TypeError(`The uniform ${name} is an empty list`)
  return `${isColour(v) || (Array.isArray(v) && v.every(isColour)) ? 'c' : 'u'} ${name} ${list.join(' ')}\n`
}
const pick = (v, allowed, where) => { if (!allowed.includes(v)) throw new TypeError(`${where} is "${v}". It can be ${allowed.join(' or ')}`); return v }
const pictureLine = (name, v, frame, toy) => {
  const { src, filter, wrap, ...rest } = v === null || typeof v === 'string' || v instanceof Clip ? { src: v } : v ?? {}
  only(rest, ['src', 'filter', 'wrap'], `The input ${name}`)
  if (src === undefined) throw new TypeError(`The input ${name} has no picture`)
  const file = src instanceof Clip ? src.href(frame) : src
  if (file !== null && typeof file !== 'string') throw new TypeError(`The input ${name} is ${file}. It can be the name of a picture in media/, a Clip, or the href of another shader`)
  // Shadertoy repeats its pictures and shrinks them smoothly, but shows films plainly.
  const still = toy && file !== null && !file.includes('#t=') && !file.startsWith('bf-')
  return `i ${name} ${pick(filter ?? (still ? 'mipmap' : 'linear'), ['linear', 'nearest', 'mipmap'], `filter of ${name}`)} ${pick(wrap ?? (still ? 'repeat' : 'clamp'), ['clamp', 'repeat'], `wrap of ${name}`)} ${file ?? ''}\n`
}
const size = (v, name) => {
  const n = typeof v === 'string' && v.trim() !== '' ? +v : v
  if (!(typeof n === 'number' && n > 0 && n < Infinity)) throw new TypeError(`The ${name} of a shader is ${v}, it must be a number above 0`)
  return n
}

/**
 * Makes a component from GLSL with Shadertoy's `mainImage`, or from Skia's `half4 main(float2 coord)`. Do this once, at the top
 * of the file: `const Waves = shader(source)`. Then in the picture:
 *
 *   <Waves frame={frame} x={0} y={0} width={1920} height={1080} uniforms={{ speed: 2, tint: '#dc1f3a' }} />
 *
 * `uniforms`: values for the `uniform`s the shader declares: numbers, true or false, colours, lists for vectors and arrays, and
 *   matrices column by column. Colours arrive as 0 to 1. One that is left out has the value the shader gives it, or 0.
 *   iTime, iMouse and the rest are set already; naming one here replaces it.
 * `inputs`: pictures for `sampler2D`s such as iChannel0: a file in media/, a Clip, the href of another shader, or null for an
 *   empty one. { src, filter: 'linear' | 'nearest' | 'mipmap', wrap: 'clamp' | 'repeat' } says how it is read.
 * `density`: pixels for each unit of width and height, 1 if left out. 2 is finer, 0.5 is quicker. The shader's coordinates stay the same.
 * Everything else, such as opacity, transform or clip-path, goes to the <image>.
 *
 * `transparent: true` uses the alpha that mainImage writes; the colour is an ordinary one, not multiplied. Skia's form always
 * does, and its colour must be multiplied by alpha, as in Skia.
 * `Waves.href(frame, { width, height, uniforms, inputs, density })` is the address alone.
 */
export const shader = (source, options = {}) => {
  if (typeof source !== 'string') throw new TypeError(`A shader is made from its source text, not from ${source === null ? 'null' : typeof source}`)
  only(options, ['transparent'], 'A shader')
  source = source.replace(/\r\n?/g, '\n')
  const { file, first } = placeOf(source, new Error().stack)
  const { mode, code, glsl } = translate(source, first, options.transparent === true)
  const tail = encodeURIComponent(`\n${file}\n${first} ${first + count(source.trimEnd()) - 1}\n${glsl}`)
  const mine = Object.keys(given).filter((name) => given[name][1] && has(code, name))
  // Skia shaders often declare the size without Shadertoy's third number.
  const flat = /\b(vec2|float2|half2)\s+iResolution\b/.test(code)
  const known = (names, what) => {
    for (const name of names) if (!has(code, name.replace(/[.[].*/, ''))) throw new TypeError(`The shader has no ${what} ${name}`)
  }
  const href = (frame, { width, height, uniforms = {}, inputs = {}, density = 1 } = {}) => {
    if (!Number.isFinite(frame?.seconds)) throw new TypeError('A shader needs the frame: <Waves frame={frame} ... />')
    const w = size(width, 'width'), t = size(height, 'height'), d = size(density, 'density')
    const across = Math.max(1, Math.round(w * d)), down = Math.max(1, Math.round(t * d))
    known(Object.keys(uniforms), 'uniform')
    known(Object.keys(inputs), 'input')
    let head = `${across} ${down} ${mode}\n${valueLine('bf_view', [w / across, t / down, down, 0])}`
    // Only what the shader reads, so frames that look the same have the same address.
    for (const name of mine) if (!(name in uniforms)) head += valueLine(name, name === 'iResolution' && flat ? [w, t] : given[name][1](frame, w, t))
    for (const name in uniforms) if (uniforms[name] !== undefined) head += valueLine(name, uniforms[name])
    for (const name in inputs) if (inputs[name] !== undefined) head += pictureLine(name, inputs[name], frame, mode !== 2)
    return `bf-shader:${encodeURIComponent(head)}${tail}`
  }
  const Layer = ({ frame, width, height, uniforms, inputs, density, children, ...rest }) =>
    h('image', { preserveAspectRatio: 'none', ...rest, width, height, href: href(frame, { width, height, uniforms, inputs, density }) })
  return Object.assign(Layer, { href })
}
