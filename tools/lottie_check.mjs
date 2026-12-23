// Checks runtime/lottie.js. Without arguments: the rules a picture cannot show, in Node 22.15 or later.
//   node tools/lottie_check.mjs
// With a copy of lottie-web's build/player/lottie.min.js: draws both players in Chrome and compares the pixels.
//   node tools/lottie_check.mjs --against lottie.min.js --chrome chrome.exe --out FOLDER [--only NAME] [FILE.json ...]
// FOLDER gets one PNG per animation: lottie-web on top, this player in the middle, what differs at the bottom.
import assert from 'node:assert/strict'
import { spawnSync } from 'node:child_process'
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs'
import { registerHooks } from 'node:module'
import { basename, join, resolve } from 'node:path'
import { pathToFileURL } from 'node:url'
import { cases, ownCases } from './lottie_cases.mjs'

const core = new URL('../runtime/core.js', import.meta.url).href
registerHooks({ resolve: (name, context, next) => (name === 'bloodyframes' ? { url: core, format: 'module', shortCircuit: true } : next(name, context)) })
const { playLottie, lottieDuration } = await import('../runtime/lottie.js')
const at = (seconds) => ({ seconds, index: 0, globalIndex: 0, fps: 30 })
const draw = (data, seconds, options) => String(playLottie(at(seconds), data, options))
const body = (markup) => markup.replace(/lottie-\d+/g, '')

const files = process.argv.slice(2)
const option = (name) => { const n = files.indexOf(`--${name}`); return n < 0 ? undefined : files.splice(n, 2)[1] }
const [against, chrome, out, only] = ['against', 'chrome', 'out', 'only'].map(option)

const tests = {
  'the length is in seconds': () => assert.equal(lottieDuration(cases.easing), 2),
  'JSON text works like the parsed object': () => assert.equal(body(draw(JSON.stringify(cases.trims), 1)), body(draw(cases.trims, 1))),
  'nothing is drawn before the start': () => {
    assert.equal(draw(cases.primitives, 0.99, { start: 1 }), '')
    assert.notEqual(draw(cases.primitives, 1, { start: 1 }), '')
  },
  'the last frame stays, or the animation starts again': () => {
    assert.equal(body(draw(cases.easing, 9)), body(draw(cases.easing, 2)))
    assert.equal(body(draw(cases.easing, 2.5, { looping: true })), body(draw(cases.easing, 0.5)))
    assert.equal(body(draw(cases.easing, 2, { looping: true })), body(draw(cases.easing, 0)))
  },
  'speed counts from the start': () => assert.equal(body(draw(cases.easing, 1.5, { start: 1, speed: 2 })), body(draw(cases.easing, 1))),
  'a frame number that is off by rounding still changes a layer in time': () =>
    assert.equal(body(draw(cases.layerTimes, 1 - 1e-12)), body(draw(cases.layerTimes, 1))),
  'width alone sets the size, both fit the box in its middle': () => {
    const place = (o) => draw(cases.primitives, 0, o).match(/^<g transform="([^"]+)"/)[1]
    assert.equal(place({ x: 5, y: 6 }), 'translate(5 6)')
    assert.equal(place({ x: 5, y: 6, width: 400 }), 'matrix(2 0 0 2 5 6)')
    assert.equal(place({ width: 400, height: 100 }), 'matrix(0.5 0 0 0.5 150 0)')
  },
  'frames do not depend on the order they are drawn in': () => {
    for (const [name, data] of Object.entries({ ...cases, ...ownCases })) {
      const fresh = (s) => body(draw(structuredClone(data), s))
      for (const s of [1.7, 0.2, 1, 0.2, 0]) assert.equal(body(draw(data, s)), fresh(s), name)
    }
  },
  'ids are unique and every reference has its target': () => {
    for (const [name, data] of Object.entries({ ...cases, ...ownCases })) {
      const text = draw(data, 0.9) + draw(data, 0.9), ids = [...text.matchAll(/ id="([^"]+)"/g)].map((m) => m[1])
      assert.equal(new Set(ids).size, ids.length, name)
      for (const [, id] of text.matchAll(/(?:url\(|href=")#([^)"]+)/g)) assert(ids.includes(id), `${name}: ${id}`)
      assert(!/NaN|undefined|Infinity|\x01|\x02/.test(text), name)
    }
  },
  'shapes without size, and layers that need each other, do not break a frame': () => {
    const flat = structuredClone(cases.primitives)
    for (const g of flat.layers[0].shapes) { const s = g.it[0]; if (s.s) s.s.k = [0, 0]; if (s.or) s.or.k = 0 }
    assert(!/NaN/.test(draw(flat, 0)))
    const loop = structuredClone(cases.parents)
    loop.layers[2].parent = 1
    draw(loop, 1)
    const matte = structuredClone(cases.matteAlpha)
    Object.assign(matte.layers[0], { tt: 1, tp: 2 })
    draw(matte, 1)
    const nested = structuredClone(cases.precomp)
    nested.assets[0].layers.push({ ty: 0, refId: 'a', ip: 0, op: 60, ks: {} })
    draw(nested, 1)
  },
  'an easing that is upright in its middle is solved exactly': () => {
    // cool.json from Noto Animated Emoji has one. lottie-web stops early there, and is a fraction of a degree off.
    const data = structuredClone(cases.easing)
    data.layers[1].ks.p = { a: 1, k: [{ t: 0, s: [0, 0], i: { x: 0, y: 1 }, o: { x: 1, y: 0 } }, { t: 35, s: [100, 0] }] }
    assert.match(draw(data, 17 / 30), /translate\(27\.786 0\)/)
  },
  'other data is refused in words': () => { for (const bad of [null, 3, {}, { layers: [] }]) assert.throws(() => draw(bad, 0), /not a Lottie animation/) },
}

const compare = () => {
  const list = [...Object.entries(cases), ...Object.entries(ownCases).map(([n, d]) => [`${n}*`, d]), ...files.map((f) => [basename(f, '.json'), JSON.parse(readFileSync(f, 'utf8'))])]
    .filter(([name]) => !only || name === only)
  const jobs = list.map(([name, data]) => {
    const size = 200, last = data.op - data.ip - 1
    const frames = [0, 0.17, 0.33, 0.5, 0.67, 0.83, 1].map((p) => Math.round(p * last))
    const mine = frames.map((f) => `<svg xmlns="http://www.w3.org/2000/svg" width="${size}" height="${size}">${draw(data, f / data.fr, { width: size, height: size })}</svg>`)
    return { name, data: JSON.stringify(data), size, frames, mine }
  })
  mkdirSync(out, { recursive: true })
  const page = join(resolve(out), 'compare.html')
  writeFileSync(page, `<!doctype html><meta charset="utf-8"><body><script src="${pathToFileURL(resolve(against))}"></script><script>
const jobs = ${JSON.stringify(jobs).replace(/</g, '\\u003c')}
const picture = async (svg, size) => {
  const image = new Image()
  image.src = 'data:image/svg+xml,' + encodeURIComponent(svg)
  await image.decode()
  const c = new OffscreenCanvas(size, size), g = c.getContext('2d', { willReadFrequently: true })
  g.fillStyle = '#fff'; g.fillRect(0, 0, size, size); g.drawImage(image, 0, 0, size, size)
  return g.getImageData(0, 0, size, size)
}
const go = async () => {
  const results = []
  for (const { name, data, size, frames, mine } of jobs) {
    const sheet = document.createElement('canvas'); sheet.width = size * frames.length; sheet.height = size * 3
    const g = sheet.getContext('2d'), wrong = []
    try {
      for (let n = 0; n < frames.length; n++) {
        const ours = await picture(mine[n], size)
        let theirs = new ImageData(new Uint8ClampedArray(size * size * 4).fill(255), size, size)
        const box = document.createElement('div'); document.body.append(box)
        try {
          const player = lottie.loadAnimation({ container: box, renderer: 'svg', autoplay: false, loop: false, animationData: JSON.parse(data) })
          player.goToAndStop(frames[n], true)
          const svg = box.querySelector('svg'); svg.setAttribute('width', size); svg.setAttribute('height', size); svg.removeAttribute('style')
          theirs = await picture(new XMLSerializer().serializeToString(svg), size)
          player.destroy()
        } catch (e) { if (!name.endsWith('*')) throw e } // what it cannot load stays white
        box.remove()
        const off = new ImageData(size, size)
        let count = 0
        for (let i = 0; i < off.data.length; i += 4) {
          const d = Math.max(...[0, 1, 2].map((k) => Math.abs(theirs.data[i + k] - ours.data[i + k])))
          if (d > 40) count++
          off.data.set([255, 255 - d, 255 - d, 255], i)
        }
        wrong.push(+(count / size / size * 100).toFixed(2))
        g.putImageData(theirs, n * size, 0); g.putImageData(ours, n * size, size); g.putImageData(off, n * size, size * 2)
      }
      results.push({ name, wrong, png: sheet.toDataURL() })
    } catch (e) { results.push({ name, wrong, error: String(e && e.stack || e) }) }
  }
  const pre = document.createElement('pre'); pre.id = 'results'; pre.textContent = btoa(JSON.stringify(results)); document.body.replaceChildren(pre)
}
go()
</script>`)
  const run = spawnSync(chrome, ['--headless=new', '--disable-gpu', '--allow-file-access-from-files', `--user-data-dir=${join(resolve(out), 'profile')}`, '--virtual-time-budget=600000', '--dump-dom', pathToFileURL(page).href], { encoding: 'utf8', maxBuffer: 1 << 30 })
  const found = run.stdout?.match(/<pre id="results">([^<]+)/)
  assert(found, `Chrome gave no results: ${run.error ?? run.stderr}`)
  let bad = 0
  for (const { name, wrong, png, error } of JSON.parse(Buffer.from(found[1], 'base64').toString('latin1'))) {
    if (png) writeFileSync(join(out, `${name.replace('*', '_own')}.png`), Buffer.from(png.split(',')[1], 'base64'))
    const worst = Math.max(...wrong), own = name.endsWith('*'), fine = !error && worst <= 0.5
    if (!fine && !own) bad++
    console.log(`${own ? 'look ' : fine ? 'ok   ' : 'DIFF '} ${name.padEnd(20)} ${wrong.map((v) => `${v}%`).join(' ')} ${error ?? ''}`)
  }
  console.log(`${bad} differ from lottie-web in more than 0.5% of the pixels. "look" marks what lottie-web does not draw like After Effects: judge the PNG.`)
  return bad
}

if (against) process.exitCode = compare() ? 1 : 0
else {
  let failed = 0
  for (const [name, test] of Object.entries(tests)) {
    try { test(); console.log(`ok    ${name}`) } catch (e) { failed++; console.log(`FAIL  ${name}\n${e.stack}`) }
  }
  process.exitCode = failed ? 1 : 0
}
