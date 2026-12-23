// Small Lottie files, one per feature, for lottie_check.mjs. All are 200 by 200, 60 frames at 30 a second.
const v = (k) => ({ a: 0, k })
const soft = { i: { x: [0.4], y: [1] }, o: { x: [0.6], y: [0] } }
const keys = (...list) => ({ a: 1, k: list.map(([t, s, more], n) => ({ t, s: [s].flat(), ...(n < list.length - 1 ? soft : {}), ...more })) })
const place = (o = {}) => ({ o: v(100), r: v(0), p: v([0, 0]), a: v([0, 0]), s: v([100, 100]), ...o })
const tr = (o) => ({ ty: 'tr', ...place(o) })
const group = (it, o) => ({ ty: 'gr', it: [...it, tr(o)] })
const fill = (r, g, b, more) => ({ ty: 'fl', c: v([r, g, b, 1]), o: v(100), r: 1, ...more })
const stroke = (r, g, b, w, more) => ({ ty: 'st', c: v([r, g, b, 1]), o: v(100), w: v(w), lc: 1, lj: 1, ml: 4, ...more })
const rect = (x, y, w, h, r = 0, more) => ({ ty: 'rc', d: 1, p: v([x, y]), s: v([w, h]), r: v(r), ...more })
const oval = (x, y, w, h = w, more) => ({ ty: 'el', d: 1, p: v([x, y]), s: v([w, h]), ...more })
const outline = (points, c = true, i = points.map(() => [0, 0]), o = i.map(([x, y]) => [-x, -y])) => ({ v: points, i, o, c })
const path = (k) => ({ ty: 'sh', ks: Array.isArray(k) ? { a: 1, k } : v(k) })
const trim = (s, e, o = v(0), m = 1) => ({ ty: 'tm', s, e, o, m })
const layer = (ty, more) => ({ ty, ip: 0, op: 60, st: 0, sr: 1, ks: place(), ...more })
const shapes = (list, more) => layer(4, { shapes: list, ...more })
const file = (layers, more) => ({ v: '5.12.0', fr: 30, ip: 0, op: 60, w: 200, h: 200, assets: [], layers: layers.map((l, n) => ({ ind: n + 1, ...l })), ...more })
const mask = (mode, k, more) => ({ mode, inv: false, pt: v(k), o: v(100), x: v(0), ...more })
const box = (x, y, w, h) => outline([[x, y], [x + w, y], [x + w, y + h], [x, y + h]])
const wave = outline([[20, 100], [100, 40], [180, 100]], false, [[0, 0], [-40, 0], [-20, 30]], [[20, -30], [40, 0], [0, 0]])
const ramp = (x1, y1, x2, y2, k, p, more) => ({ s: v([x1, y1]), e: v([x2, y2]), g: { p, k: v(k) }, o: v(100), r: 1, t: 1, ...more })
const scene = [fill(0.2, 0.5, 0.9)]

export const cases = {
  primitives: file([shapes([
    group([rect(50, 50, 70, 50, 12), fill(0.9, 0.2, 0.2)]), group([oval(140, 50, 70, 40), stroke(0.1, 0.4, 0.8, 6)]),
    group([{ ty: 'sr', sy: 1, d: 1, pt: v(5), p: v([50, 140]), r: v(10), or: v(40), os: v(20), ir: v(18), is: v(0) }, fill(0.9, 0.7, 0.1)]),
    group([{ ty: 'sr', sy: 2, d: 1, pt: v(6), p: v([140, 140]), r: v(0), or: v(38), os: v(30) }, stroke(0, 0.6, 0.3, 5, { lj: 2 })]),
  ])]),
  easing: file([
    shapes([rect(0, 0, 30, 30), fill(1, 0, 0)], { ks: place({ p: keys([0, [20, 30]], [50, [180, 30]]), r: keys([0, 0], [59, 360]) }) }),
    shapes([rect(0, 0, 30, 30), fill(0, 0.6, 0)], { ks: place({ p: { a: 1, k: [{ t: 0, s: [20, 80], i: { x: [0.2, 0.8], y: [1, 1] }, o: { x: [0.8, 0.1], y: [0, 0] } }, { t: 50, s: [180, 120] }] } }) }),
    shapes([rect(0, 0, 30, 30), fill(0, 0, 1)], { ks: place({ p: keys([0, [20, 170], { h: 1 }], [20, [100, 170], { h: 1 }], [40, [180, 170]]) }) }),
  ]),
  splitAndSkew: file([shapes([rect(0, 0, 60, 40), fill(0.5, 0.2, 0.8)], {
    ks: place({ p: { s: true, x: keys([0, 40], [59, 160]), y: keys([0, 160], [30, 40], [59, 160]) }, a: v([10, 5]), sk: v(25), sa: v(30), s: keys([0, [100, 50]], [59, [50, 150]]) }),
  })]),
  motionPath: file([shapes([rect(0, 0, 40, 16), fill(0.9, 0.3, 0)], {
    ao: 1, ks: place({ p: { a: 1, k: [{ t: 5, s: [30, 150], to: [0, -160], ti: [0, -160], ...soft }, { t: 50, s: [170, 150] }] } }),
  })]),
  parents: file([
    shapes([oval(0, 0, 30), fill(0.1, 0.1, 0.1)], { parent: 2, ks: place({ p: v([50, 0]), s: v([100, 60]) }) }),
    layer(3, { parent: 3, ks: place({ p: v([40, 0]), r: keys([0, 0], [59, -200]), o: v(0) }) }),
    layer(3, { ks: place({ p: v([100, 100]), r: keys([0, 0], [59, 90]), s: v([80, 80]) }) }),
  ]),
  groups: file([shapes([
    group([group([rect(0, 0, 40, 40), oval(30, 0, 40)], { p: v([60, 60]), r: keys([0, 0], [59, 90]) }), fill(0.3, 0.6, 0.2)], { o: v(60), s: v([120, 90]) }),
    group([rect(0, 0, 60, 60)], { p: v([130, 140]), r: v(20), s: v([100, 50]) }), stroke(0, 0, 0, 5), fill(1, 0.8, 0.2),
  ])]),
  evenOdd: file([shapes([rect(100, 100, 140, 140), rect(100, 100, 70, 70), fill(0.8, 0.1, 0.4, { r: 2 })])]),
  morph: file([shapes([
    path([{ t: 0, s: [box(40, 40, 120, 120)], ...soft }, { t: 59, s: [outline([[100, 20], [180, 100], [100, 180], [20, 100]], true, [[-40, 0], [0, -40], [40, 0], [0, 40]])] }]), fill(0.1, 0.5, 0.5),
  ])]),
  strokes: file([shapes([
    group([path(wave), stroke(0.8, 0, 0.2, 14, { lc: 2, lj: 2 })], { p: v([0, -20]) }),
    group([path(outline([[20, 160], [70, 110], [110, 170], [180, 120]], false)), stroke(0, 0.2, 0.6, keys([0, 4], [59, 12]).k[1].s[0], { lc: 3, lj: 3 })]),
    group([path(outline([[20, 185], [180, 185]], false)), stroke(0, 0, 0, 5, { d: [{ n: 'd', nm: 'dash', v: v(14) }, { n: 'g', nm: 'gap', v: v(6) }, { n: 'o', nm: 'offset', v: keys([0, 0], [59, 60]) }] })]),
  ])]),
  linearGradient: file([shapes([rect(100, 100, 160, 160), { ty: 'gf', ...ramp(20, 20, 180, 180, [0, 1, 0, 0, 0.5, 1, 1, 0, 1, 0, 0, 1], 3) }])]),
  radialGradient: file([shapes([oval(100, 100, 160), { ty: 'gf', ...ramp(100, 100, 180, 100, [0, 1, 1, 1, 1, 0.9, 0.2, 0], 2, { t: 2, h: keys([0, 0], [59, 70]), a: v(45) }) }])]),
  fadingGradient: file([shapes([rect(100, 100, 160, 160), { ty: 'gf', ...ramp(20, 0, 180, 0, [0, 0, 0.4, 1, 1, 0, 0.4, 1, 0, 1, 0.5, 0.2, 1, 1], 2) }]), layer(1, { sw: 200, sh: 60, sc: '#ffcc00' })]),
  gradientStroke: file([shapes([oval(100, 100, 130), { ty: 'gs', w: v(20), lc: 1, lj: 1, ml: 4, ...ramp(30, 30, 170, 170, [0, 0, 0.6, 0.9, 1, 0.9, 0, 0.5], 2) }])]),
  trims: file([shapes([
    group([path(wave), trim(keys([0, 0], [59, 60]), keys([0, 10], [40, 100])), stroke(0, 0, 0, 8, { lc: 2 })], { p: v([0, -20]) }),
    group([oval(60, 145, 70), trim(v(0), v(40), keys([0, 0], [59, 360])), stroke(0.9, 0.3, 0.1, 10)]),
    group([rect(145, 145, 70, 60, 10, { d: 3 }), trim(v(10), keys([0, 20], [59, 90])), stroke(0.1, 0.5, 0.9, 8)]),
  ])]),
  trimInTurn: file([shapes([
    oval(50, 100, 70), oval(130, 100, 40), rect(165, 100, 20, 90), trim(keys([0, 0], [59, 40]), v(70), v(0), 2), stroke(0.4, 0.1, 0.7, 7),
  ])]),
  repeater: file([shapes([
    group([rect(30, 30, 24, 24), fill(0.9, 0.2, 0.3), { ty: 'rp', c: v(5), o: v(0), m: 1, tr: { ...tr({ p: v([32, 20]), r: v(12), s: v([88, 88]), a: v([30, 30]) }), so: v(100), eo: v(20) } }]),
    group([rect(30, 160, 24, 24), fill(0.2, 0.4, 0.9), { ty: 'rp', c: v(4), o: v(1), m: 2, tr: { ...tr({ p: v([22, 0]), s: v([110, 110]), a: v([30, 160]) }), so: v(80), eo: v(80) } }]),
  ])]),
  repeatedOutline: file([shapes([oval(100, 50, 24), { ty: 'rp', c: v(8), o: v(0), m: 1, tr: { ...tr({ r: v(45), a: v([100, 100]) }), so: v(100), eo: v(100) } }, stroke(0, 0.5, 0.4, 4), fill(0.8, 1, 0.9)])]),
  roundCorners: file([shapes([path(outline([[20, 30], [180, 30], [100, 100], [180, 180], [20, 180]])), { ty: 'rd', r: keys([0, 0], [59, 30]) }, fill(0.6, 0.3, 0.1)])]),
  pucker: file([shapes([rect(100, 100, 90, 90), { ty: 'pb', a: keys([0, -40], [59, 60]) }, fill(0.6, 0.3, 0.8)])]),
  zigZag: file([shapes([
    group([path(outline([[20, 50], [180, 50]], false)), { ty: 'zz', s: v(12), r: v(7), pt: v(1) }, stroke(0, 0, 0, 3)]),
    group([oval(100, 130, 90), { ty: 'zz', s: keys([0, 0], [59, 9]), r: v(3), pt: v(2) }, stroke(0.9, 0, 0.3, 3)]),
  ])]),
  maskAdd: file([shapes([rect(100, 100, 200, 200), ...scene], { hasMask: true, masksProperties: [mask('a', box(20, 20, 80, 80)), mask('a', box(60, 60, 120, 60))], ks: place({ p: v([100, 100]), a: v([100, 100]), r: keys([0, 0], [59, 30]) }) })]),
  maskSubtract: file([shapes([rect(100, 100, 180, 180), ...scene], { hasMask: true, masksProperties: [mask('a', box(20, 20, 160, 160)), mask('s', box(60, 60, 60, 60), { o: v(70) })] })]),
  maskIntersect: file([shapes([rect(100, 100, 180, 180), ...scene], { hasMask: true, masksProperties: [mask('a', box(20, 20, 100, 100)), mask('i', box(60, 60, 120, 120))] })]),
  maskGrown: file([shapes([rect(100, 100, 180, 180), ...scene], { hasMask: true, masksProperties: [mask('a', outline([[100, 40], [160, 100], [100, 160], [40, 100]], true, [[-33, 0], [0, -33], [33, 0], [0, 33]]), { x: keys([0, 0], [59, 20]) })] })]),
  matteAlpha: file([shapes([oval(100, 100, 120), fill(1, 0, 0, { o: v(80) })], { td: 1, ks: place({ p: keys([0, [-60, 0]], [59, [60, 0]]) }) }), shapes([rect(100, 100, 160, 100), ...scene], { tt: 1 })]),
  matteInverted: file([shapes([oval(100, 100, 120), fill(1, 0, 0, { o: v(80) })], { td: 1, ks: place({ p: keys([0, [-60, 0]], [59, [60, 0]]) }) }), shapes([rect(100, 100, 160, 100), ...scene], { tt: 2 })]),
  matteLuma: file([shapes([rect(100, 100, 200, 200), { ty: 'gf', ...ramp(0, 0, 200, 0, [0, 0, 0, 0, 1, 1, 1, 1], 2) }], { td: 1 }), shapes([rect(100, 100, 160, 100), ...scene], { tt: 3 })]),
  matteOutOfTime: file([shapes([oval(100, 100, 120), ...scene], { td: 1, ip: 30 }), shapes([rect(100, 100, 160, 100), ...scene], { tt: 1 })]),
  precomp: file([layer(0, { refId: 'a', w: 100, h: 100, st: 10, sr: 1.5, ks: place({ p: v([100, 100]), a: v([50, 50]), r: v(20), s: v([130, 130]), o: v(70) }) }), layer(0, { refId: 'a', w: 100, h: 100, ip: 20, ks: place() })], {
    assets: [{ id: 'a', w: 100, h: 100, layers: [{ ind: 1, ...shapes([oval(0, 0, 50), { ty: 'gf', ...ramp(-25, 0, 25, 0, [0, 1, 0, 0, 1, 0, 0, 1], 2) }], { ks: place({ p: keys([0, [0, 0]], [30, [100, 100]]) }) }) }, { ind: 2, ...layer(1, { sw: 100, sh: 100, sc: '#ddeeff' }) }] }],
  }),
  // The same composition four times: twice at one time, and once as a matte. It holds a mask and a gradient of its own.
  sharedComposition: file([
    layer(0, { refId: 'a', w: 100, h: 100 }), layer(0, { refId: 'a', w: 100, h: 100, ks: place({ p: v([100, 0]) }) }),
    layer(0, { refId: 'a', w: 100, h: 100, st: -20, ks: place({ p: v([0, 100]) }) }),
    layer(0, { refId: 'a', w: 100, h: 100, td: 1, ks: place({ p: v([100, 100]) }) }), shapes([rect(150, 150, 100, 100), ...scene], { tt: 1 }),
  ], { assets: [{ id: 'a', w: 100, h: 100, layers: [{ ind: 1, ...shapes([oval(0, 50, 60), { ty: 'gf', ...ramp(-30, 0, 30, 0, [0, 1, 0, 0, 1, 0, 0, 1], 2) }], {
    ks: place({ p: keys([0, [0, 0]], [59, [100, 0]]) }), hasMask: true, masksProperties: [mask('a', box(-30, 30, 60, 60), { o: v(60) })],
  }) }] }] }),
  timeRemap: file([layer(0, { refId: 'a', w: 200, h: 200, tm: keys([0, 1], [30, 0], [59, 1.5]) })], {
    assets: [{ id: 'a', layers: [{ ind: 1, ...shapes([rect(0, 100, 30, 150), fill(0, 0, 0)], { ks: place({ p: keys([0, [15, 0]], [59, [185, 0]]) }) }) }] }],
  }),
  blend: file([shapes([oval(120, 100, 110), fill(0.2, 0.9, 0.9)], { bm: 1 }), shapes([oval(80, 100, 110), fill(1, 0.7, 0.2)])]),
  layerTimes: file([shapes([rect(50, 100, 60, 60), fill(1, 0, 0)], { ip: 0, op: 30 }), shapes([rect(150, 100, 60, 60), fill(0, 0, 1)], { ip: 30, op: 60 })]),
  threeD: file([shapes([rect(0, 0, 120, 120), fill(0.2, 0.2, 0.2)], { ddd: 1, ks: { o: v(100), p: v([100, 100, 0]), a: v([0, 0, 0]), s: v([100, 100, 100]), or: v([0, 0, 20]), rx: keys([0, 0], [59, 60]), ry: v(30), rz: v(15) } })]),
  glyphs: file([layer(5, { t: { d: { k: [{ t: 0, s: { s: 60, f: 'F', t: 'ABA\rB', j: 2, tr: 50, lh: 70, ls: 0, fc: [0.1, 0.2, 0.7] } }] }, p: {}, m: { g: 1, a: v([0, 0]) }, a: [] }, ks: place({ p: v([100, 80]) }) })], {
    fonts: { list: [{ fName: 'F', fFamily: 'F', fStyle: 'Regular', ascent: 75, origin: 3 }] },
    chars: [['A', 60, [[5, 0], [30, -70], [55, 0]]], ['B', 50, [[5, 0], [5, -70], [45, -70], [45, 0]]]].map(([ch, w, k]) => ({
      ch, w, size: 60, style: 'Regular', fFamily: 'F', data: { shapes: [{ ty: 'gr', it: [{ ty: 'sh', ks: v(outline(k)) }] }] },
    })),
  }),
  // The form bodymovin 4 wrote: end values in `e`, no value on the last key, colours to 255, `closed` on the shape.
  oldFormat: { ...file([shapes([
    { ty: 'gr', it: [{ ty: 'sh', closed: true, ks: v({ v: [[-30, -30], [30, -30], [30, 30], [-30, 30]], i: [[0, 0], [0, 0], [0, 0], [0, 0]], o: [[0, 0], [0, 0], [0, 0], [0, 0]] }) }, { ty: 'fl', c: v([255, 120, 0, 255]), o: v(100) }, tr()] },
  ], { ks: place({ p: { a: 1, k: [{ t: 0, s: [40, 100], e: [160, 100], i: { x: 0.4, y: 1 }, o: { x: 0.6, y: 0 } }, { t: 50 }] } }) })]), v: '4.1.0' },
}
// lottie-web cannot draw these, or draws them differently from After Effects.
export const ownCases = {
  // lottie-web trims these twice, once for the copies.
  trimThenRepeat: file([shapes([path(outline([[0, -40], [0, -80]], false)), trim(v(50), v(100)), stroke(0.9, 0.6, 0, 8), { ty: 'rp', c: v(8), o: v(0), m: 1, tr: { ...tr({ r: v(45) }), so: v(100), eo: v(100) } }], { ks: place({ p: v([100, 100]) }) })]),
  matteLumaInverted: { ...cases.matteLuma, layers: cases.matteLuma.layers.map((l) => (l.tt ? { ...l, tt: 4 } : l)) },
  maskShrunk: file([shapes([rect(100, 100, 180, 180), ...scene], { hasMask: true, masksProperties: [mask('a', box(40, 40, 120, 120), { x: v(-20) })] })]),
  maskInverted: file([shapes([rect(100, 100, 180, 180), ...scene], { hasMask: true, masksProperties: [mask('a', box(60, 60, 80, 80), { inv: true })] })]),
  maskDifference: file([shapes([rect(100, 100, 180, 180), ...scene], { hasMask: true, masksProperties: [mask('a', box(20, 20, 100, 100)), mask('d', box(60, 60, 100, 100))] })]),
  imageMatte: file([{ ...layer(2, { refId: 'i', td: 1 }) }, shapes([rect(100, 100, 200, 200), ...scene], { tt: 2 })], {
    assets: [{ id: 'i', w: 100, h: 100, e: 1, u: '', p: `data:image/svg+xml,${encodeURIComponent('<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100"><rect width="100" height="100" fill="#0a0"/></svg>')}` }],
  }),
  plainText: file([layer(5, { t: { d: { k: [{ t: 0, s: { s: 40, f: 'Arial-Bold', t: 'One & <two>', j: 0, tr: 0, lh: 48, fc: [0, 0, 0] } }] } }, ks: place({ p: v([5, 100]) }) })], { fonts: { list: [{ fName: 'Arial-Bold', fFamily: 'Arial', fStyle: 'Bold', ascent: 75 }] } }),
}
