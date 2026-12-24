// Compares the Lottie player with lottie-web, in Node 20 or later. Its other rules are in lottie/tests.blood.
//   node tools/lottie_check.mjs --bf bf.exe --out FOLDER
//       draws every animation of lottie_cases.mjs and looks for broken ids and numbers.
//   node tools/lottie_check.mjs --bf bf.exe --out FOLDER --against lottie.min.js --chrome chrome.exe [--only NAME] [FILE.json ...]
//       also draws them with lottie-web, from a copy of its build/player/lottie.min.js, in Chrome, and compares the pixels.
// FOLDER gets the film that draws the animations, and one PNG for each: lottie-web on top, this player in the middle, what
// differs at the bottom.
import assert from 'node:assert/strict'
import { spawnSync } from 'node:child_process'
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs'
import { basename, join, resolve } from 'node:path'
import { pathToFileURL } from 'node:url'
import { cases, ownCases } from './lottie_cases.mjs'

const files = process.argv.slice(2)
const option = (name) => { const n = files.indexOf(`--${name}`); return n < 0 ? undefined : files.splice(n, 2)[1] }
const [bf, against, chrome, out, only] = ['bf', 'against', 'chrome', 'out', 'only'].map(option)
if (!bf || !out || (against && !chrome)) {
  console.error('usage: node tools/lottie_check.mjs --bf bf.exe --out FOLDER [--against lottie.min.js --chrome chrome.exe] [--only NAME] [FILE.json ...]')
  process.exit(2)
}

const size = 200
const jobs = [...Object.entries(cases), ...Object.entries(ownCases).map(([n, d]) => [`${n}*`, d]), ...files.map((f) => [basename(f, '.json'), JSON.parse(readFileSync(f, 'utf8'))])]
  .filter(([name]) => !only || name.replace('*', '') === only)
  .map(([name, data]) => ({ name, data: JSON.stringify(data), size, rate: data.fr, frames: [0, 0.17, 0.33, 0.5, 0.67, 0.83, 1].map((p) => Math.round(p * (data.op - data.ip - 1))) }))
assert(jobs.length, `There is no animation called ${only}`)

// A film with one frame for each animation, which holds all of its moments between <desc>s.
const film = join(resolve(out), 'film')
const real = (v) => (Number.isInteger(v) ? `${v}.0` : `${v}`)
const draw = () => {
  mkdirSync(join(film, 'media'), { recursive: true })
  jobs.forEach(({ data }, n) => writeFileSync(join(film, 'media', `${n}.json`), data))
  writeFileSync(join(film, 'scene.blood'), `namespace scene

pub fn film() -> bf.Film { bf.Film { fps: 30, seconds: ${real(jobs.length)} / 30.0 } }

pub fn draw(f: bf.Frame) -> bf.Svg needs { bf.Renderer } {
    let moments: Vec<Vec<f64>> = [${jobs.map(({ frames, rate }) => `[${frames.map((n) => real(n / rate)).join(', ')}]`).join(', ')}]
    let animation = bf.Lottie { file: "\${f.index}.json", width: ${size}.0, height: ${size}.0 }
    let all: Vec<bf.Svg> = [bf.svg"<desc>moment</desc>\${animation.at(t)}" for t in moments[f.index]]
    bf.svg"$all<desc>moment</desc>"
}
`)
  jobs.forEach((job, n) => {
    const run = spawnSync(resolve(bf), ['svg', film, String(n)], { encoding: 'utf8', maxBuffer: 1 << 30 })
    assert.equal(run.status, 0, `${job.name}: ${run.error ?? run.stderr}`)
    job.mine = run.stdout.split('<desc>moment</desc>').slice(1, -1).map((text) => `<svg xmlns="http://www.w3.org/2000/svg" width="${size}" height="${size}">${text}</svg>`)
    assert.equal(job.mine.length, job.frames.length, job.name)
    for (const text of job.mine) {
      const ids = [...text.matchAll(/ id="([^"]+)"/g)].map((m) => m[1])
      assert.equal(new Set(ids).size, ids.length, `${job.name}: an id is there twice`)
      for (const [, id] of text.matchAll(/(?:url\(|href=")#([^)"]+)/g)) assert(ids.includes(id), `${job.name}: nothing has the id ${id}`)
      assert(!/NaN|inf|[\x01\x02]/.test(text.replace(/<text.*?<\/text>/g, '')), `${job.name}: a broken number or id`)
    }
  })
  console.log(`${jobs.length} animations drawn, ids and numbers are whole`)
}

const compare = () => {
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

draw()
if (against) process.exitCode = compare() ? 1 : 0
