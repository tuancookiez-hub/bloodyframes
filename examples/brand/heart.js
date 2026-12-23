// A small Lottie file made for features.jsx: a heart that beats while a line runs round it. Two seconds.
const still = (k) => ({ a: 0, k })
const ease = { i: { x: [0.4], y: [1] }, o: { x: [0.5], y: [0] } }
const moves = (...keys) => ({ a: 1, k: keys.map(([t, s]) => ({ t, s, ...ease })) })
const placed = (more) => ({ o: still(100), r: still(0), p: still([200, 200]), a: still([0, 0]), s: still([100, 100]), ...more })
const heart = { v: [[0, 88], [-92, -8], [-46, -78], [0, -40], [46, -78], [92, -8]], i: [[0, 0], [22, 40], [-26, 0], [-8, -24], [-20, 0], [0, -40]], o: [[-34, -26], [0, -40], [20, 0], [8, -24], [26, 0], [-22, 40]], c: true }

export default {
  v: '5.12.0', fr: 60, ip: 0, op: 120, w: 400, h: 400, nm: 'Heart', assets: [],
  layers: [
    { ind: 1, ty: 4, ip: 0, op: 120, st: 0, sr: 1, shapes: [
      { ty: 'sh', ks: still(heart) },
      { ty: 'gf', t: 2, s: still([-34, -34]), e: still([90, 70]), g: { p: 3, k: still([0, 1, 0.26, 0.35, 0.45, 0.86, 0.12, 0.23, 1, 0.48, 0.06, 0.13]) }, o: still(100), r: 1 },
    ], ks: placed({ s: moves([0, [100, 100]], [8, [118, 118]], [20, [100, 100]], [28, [110, 110]], [44, [100, 100]], [60, [100, 100]], [68, [118, 118]], [80, [100, 100]], [88, [110, 110]], [104, [100, 100]], [120, [100, 100]]) }) },
    { ind: 2, ty: 4, ip: 0, op: 120, st: 0, sr: 1, ks: placed({}), shapes: [
      { ty: 'el', d: 1, p: still([0, 0]), s: still([330, 330]) },
      { ty: 'tm', s: still(0), e: still(38), o: { a: 1, k: [{ t: 0, s: [0], i: { x: [1], y: [1] }, o: { x: [0], y: [0] } }, { t: 120, s: [360] }] }, m: 1 },
      { ty: 'st', c: still([0.89, 0.88, 0.87, 1]), o: still(100), w: still(10), lc: 2, lj: 2 },
    ] },
  ],
}
