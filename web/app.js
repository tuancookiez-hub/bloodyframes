// News from the program, the controls and the keys. The other scripts have the parts of the page.
'use strict'

let version = 0
let born = null
let problem = null

async function listen() {
  for (;;) {
    const reply = await call(`/events?since=${version}`)
    const news = reply?.ok ? await reply.json().catch(() => null) : null
    $('link').hidden = !!news
    if (news) await take(news)
    else {
      // The program was stopped. If it comes back at this address it has another key, and the page goes on.
      version = 0
      if (reply?.status === 403) await renewKey()
      await new Promise((done) => setTimeout(done, 1000))
    }
  }
}

async function take(news) {
  const first = born === null
  if (!first && born !== news.born) { film = 0; shelf.version = 0 }
  born = news.born
  version = news.version
  hands = news.hands
  if (first) {
    document.title = `${news.name}, bloodyframes`
    $('name').textContent = news.name
    clock.loop = news.loop
    sound.muted = news.mute || memory.get('muted', false)
    sound.level = clamp(memory.get('level', 0.8), 0, 1)
    sound.turn()
    showLoop()
  }
  problem = news.problem
  if (news.film !== film && news.scene) takeScene(news)
  document.body.classList.toggle('compiling', news.compiling)
  $('wait').hidden = !!scene || !!problem
  $('wait').textContent = news.compiling ? 'Compiling the scene' : 'Reading the scene'
  $('facts').textContent = news.compiling ? 'Compiling the scene' : scene ? `${scene.width} x ${scene.height}, ${+scene.fps.toFixed(3)} fps, ${time(length())}` : ''
  if (news.sound !== sound.version) sound.load(news.sound)
  takeMedia(news.media)
  if (scene) laySounds(news.tracks)
  if (JSON.stringify(news.texts) !== JSON.stringify(files.list)) { mediaChanged(); takeTexts(news.texts) }
  if (news.notes !== notes.count) loadNotes()
  showMistake()
  showMaking(news.render)
  pump()
}

function takeScene(news) {
  const fresh = !scene, was = fresh ? 0 : now(), last = place.get()
  newFilm(news.film, news.scene)
  document.body.classList.add('ready')
  if (fresh) {
    // After loading the page again one is where one was.
    const back = last.name === news.name
    if (back) { clock.piece = last.piece ?? null; Object.assign(lens, last.lens) }
    clock.at = (back ? clamp(last.frame ?? 0, 0, scene.frames - 1) : news.start) / scene.fps
    place.set({ name: news.name })
  } else if (!clock.playing) clock.at = clamp(was, 0, scene.frames - 1) / scene.fps
  if (lens.span >= length()) wholeLine()
  layScenes()
  listNotes()
  fillParts()
  dock.lay()
  if (!view.zoom) fit(); else placePicture()
  if (fresh && !news.paused && !last.still) start()
}

let told = null
function showMistake() {
  const here = scene && broken.get(now()), m = problem || here || null
  // The picture of another frame would be a wrong answer to what is wrong with this one.
  $('paper').classList.toggle('broken', !!here)
  if (m === told) return
  told = m
  showWrong(m)
  const box = $('mistake'), where = box.querySelector('.where')
  box.hidden = !m
  if (!m) return
  box.querySelector('.what').textContent = m.what
  where.textContent = m.line ? `${m.name || m.file}, line ${m.line}` : m.file
  where.disabled = !m.name || !m.line
  where.onclick = () => { dock.open('text'); showFile(m.name, m.line) }
  box.classList.toggle('placed', !where.disabled)
  box.querySelector('pre').replaceChildren(...m.source.map((l) => el(l.startsWith('>') ? 'b' : 'span', {}, `${l}\n`)))
}

// ---- controls

const use = (button, icon) => { const u = $(button).querySelector('use'); const to = `${'#'}i-${icon}`; if (u.getAttribute('href') !== to) u.setAttribute('href', to) }

let timed = ''
/// At every tick: `f` is the frame on screen.
function showTime(f) {
  const slow = !clock.playing ? '' : pace.stride > 1 ? `one frame in ${pace.stride}, to keep time` : pace.down ? 'smaller, to keep time' : ''
  const key = `${f} ${film} ${clock.playing} ${slow}`
  if (key === timed) return
  timed = key
  showMistake()
  $('clock').querySelector('b').textContent = time(f / scene.fps)
  $('clock').querySelector('span').textContent = `frame ${f} of ${scene.frames}`
  $('speed').textContent = slow
  use('play', clock.playing ? 'pause' : 'play')
}
addEventListener('pagehide', () => { if (scene) place.set({ frame: now(), still: !clock.playing }) })

const showLoop = () => $('loop').setAttribute('aria-pressed', clock.loop)
function loop() { sound.swap(() => { clock.loop = !clock.loop }); showLoop() }
const mute = () => sound.set(sound.level || 0.8, !sound.muted)
const louder = (by) => { sound.set(sound.level + by, false); toast(`Volume ${Math.round(sound.level * 100)}%`) }

async function still() {
  if (!scene) return
  const reply = await post(`/still?film=${film}&n=${now()}`)
  const said = await reply?.json().catch(() => null)
  toast(said?.saved ? `Saved ${said.saved}` : `The still was not saved${said?.what ? `: ${said.what}` : ''}`)
}

function fullScreen() {
  if (document.fullscreenElement) document.exitFullscreen()
  else document.documentElement.requestFullscreen?.().catch(() => toast('This browser does not allow full screen'))
}
let idling = 0
function awake() {
  document.body.classList.remove('idle')
  clearTimeout(idling)
  idling = setTimeout(() => document.body.classList.add('idle'), 2500)
}
document.addEventListener('fullscreenchange', () => { document.body.classList.toggle('full', !!document.fullscreenElement); awake() })
document.addEventListener('pointermove', awake)

const help = () => { const d = $('help'); if (d.open) d.close(); else d.showModal() }
const comment = () => { if (scene) writeNote(filmPoint({ clientX: stage.getBoundingClientRect().left + stage.clientWidth / 2, clientY: stage.getBoundingClientRect().top + stage.clientHeight / 2 })) }

for (const [id, act] of Object.entries({
  play, loop, mute, still, comment, back: () => step(-1), next: () => step(1), full: fullScreen, 'help-open': help, 'help-close': help,
  look: nextLook, zoom: () => zoomTo(view.zoom ? 0 : 1), piece: () => setPiece(0, 0), make, cancel: () => post('/cancel'),
  farther: () => zoomLine(1 / 1.6), closer: () => zoomLine(1.6), whole: wholeLine,
})) $(id).addEventListener('click', (e) => { act(); if (e.detail) e.currentTarget.blur() })

$('volume').addEventListener('input', (e) => sound.set(e.target.value / 100, false))
$('volume').addEventListener('pointerup', (e) => e.target.blur())
for (const kind of ['pointerdown', 'keydown']) document.addEventListener(kind, () => sound.wake(), true)

// ---- keys

/// Every key of the page: [group, how it is written, what it does, the act, the keys as the browser calls them]. Without an act the
/// key belongs to a part of the page, and is here to be read.
const KEYS = [
  ['playing', 'Space', 'play or pause', play, ' '],
  ['playing', 'Left, Right', 'one frame; with Shift one second', (e) => step((e.key === 'ArrowLeft' ? -1 : 1) * (e.shiftKey ? Math.round(scene?.fps ?? 1) : 1)), 'ArrowLeft', 'ArrowRight'],
  ['playing', ', .', 'one frame', (e) => step(e.key === ',' ? -1 : 1), ',', '.'],
  ['playing', 'Up, Down', 'scene before, scene after; with Shift louder, quieter', (e) => { const up = e.key === 'ArrowUp'; if (e.shiftKey) louder(up ? 0.1 : -0.1); else jumpScene(up ? -1 : 1) }, 'ArrowUp', 'ArrowDown'],
  ['playing', '[, ]', 'scene before, scene after', (e) => jumpScene(e.key === '[' ? -1 : 1), '[', ']'],
  ['playing', 'Home, End', 'the beginning, the end', (e) => { const [from, to] = bounds(); if (e.key === 'End' && clock.playing) halt(); goTo(e.key === 'Home' ? from : to - 1) }, 'Home', 'End'],
  ['playing', '0 to 9', 'that tenth of the film', (e) => { if (scene) goTo(Math.floor((scene.frames * e.key) / 10)) }, ...'0123456789'],
  ['playing', 'L', 'loop', loop, 'l'],
  ['playing', 'M', 'sound on or off', mute, 'm'],
  ['a part', 'I, O', 'play from here, play to here', (e) => (e.key.toLowerCase() === 'i' ? markFrom() : markTo()), 'i', 'o'],
  ['a part', 'Y', 'play only this scene', () => pieceOfScene(), 'y'],
  ['a part', 'X', 'play everything again', () => setPiece(0, 0), 'x'],
  ['picture', 'Ctrl+0, Ctrl+1', 'fit, actual size', null],
  ['picture', '+, -', 'larger, smaller', (e) => zoomTo(view.scale * (e.key === '-' ? 0.8 : 1.25)), '+', '=', '-'],
  ['picture', 'S', 'save a still', still, 's'],
  ['picture', 'F', 'full screen', fullScreen, 'f'],
  ['time line', 'Z', 'closer; with Shift farther away', (e) => zoomLine(e.shiftKey ? 1 / 1.6 : 1.6), 'z'],
  ['time line', 'A', 'the whole film', wholeLine, 'a'],
  ['the page', 'E', 'the text of the scene', () => editText(), 'e'],
  ['the page', 'B', 'the files in media/', () => dock.toggle('media'), 'b'],
  ['the page', 'N', 'all comments', () => dock.toggle('comments'), 'n'],
  ['the page', 'P', 'pick an element of the picture', () => dock.toggle('pick'), 'p'],
  ['the page', 'G', 'make the film', () => dock.toggle('render'), 'g'],
  ['the page', 'T', 'the time line', () => dock.toggle('time'), 't'],
  ['the page', 'D', 'light, dark, or as the system has it', nextLook, 'd'],
  ['the page', 'R', 'load the scene again', () => post('/reload'), 'r'],
  ['the page', 'H', 'this list', help, 'h', '?', 'F1'],
  ['comments', 'C', 'write one', comment, 'c'],
  ['comments', 'Enter', 'send it; with Shift a new line', null],
  ['comments', 'Ctrl+Z, Ctrl+Y', 'undo, redo words and marks', null],
  ['comments', 'Left, Right', 'the one before, the next one, while one is open', null],
  ['comments', 'Ctrl+Shift+C', 'copy all', null],
  ['comments', 'Esc', 'drop it, close it', null],
  ['text', 'Ctrl+S', 'save', null],
  ['text', 'Tab, Shift+Tab', 'further in, further out', null],
  ['text', 'Ctrl+/', 'make lines a comment, or not', null],
  ['text', 'Esc', 'leave the text, so that the other keys work', null],
]
const MOUSE = [
  'The wheel zooms the picture and dragging moves it.',
  'A right click on the picture writes a comment there. Dragging with the right button draws, with Shift a box.',
  'On the time line Ctrl and the wheel zoom, Shift and the wheel move. Shift and dragging mark a part to play, and a double click on a scene plays only that.',
  'Edges between parts can be pulled. A double click on one undoes it.',
]
const ACTS = Object.fromEntries(KEYS.flatMap(([, , , act, ...names]) => names.map((n) => [n, act])))

$('keys').append(...[...new Set(KEYS.map(([group]) => group))].map((group) => el('section', {}, el('h3', {}, group), el('dl', {}, ...KEYS.filter(([g]) => g === group).flatMap(([, name, does]) => [el('dt', {}, name), el('dd', {}, does)])))), el('section', { className: 'mouse' }, el('h3', {}, 'mouse'), ...MOUSE.map((m) => el('p', {}, m))))

function editText() { if (dock.isOpen('text') && document.activeElement !== code) { code.focus(); return } dock.toggle('text'); if (dock.isOpen('text')) code.focus() }

function escape() {
  if (notes.draft) dropNote()
  else if (notes.open >= 0) readNote(-1)
  else if (shelf.playing) hush()
  else if (dock.small && dock.alone) dock.close(dock.alone)
  else if (pick.on) dock.close('pick')
}

document.addEventListener('keydown', (e) => {
  const ctrl = e.ctrlKey || e.metaKey, on = e.target, letter = e.key.length === 1 ? e.key.toLowerCase() : e.key
  if (ctrl && !e.altKey && letter === 's') { e.preventDefault(); if (dock.isOpen('text')) save(); return }
  if (ctrl && e.shiftKey && letter === 'c') { e.preventDefault(); copyNotes(); return }
  if (e.altKey || on.matches('select, input, textarea')) return
  if (ctrl) { if (!e.shiftKey && (letter === '0' || letter === '1')) { e.preventDefault(); zoomTo(+letter) } return }
  if (e.key === ' ' && on.matches('button')) return
  if ($('help').open && ACTS[letter] !== help) return
  if (e.key === 'Escape') { escape(); return }
  // While a comment is open the arrows go from one to the next.
  if (notes.open >= 0 && (e.key === 'ArrowLeft' || e.key === 'ArrowRight') && !e.shiftKey) { e.preventDefault(); readNext(e.key === 'ArrowLeft' ? -1 : 1); return }
  const act = ACTS[letter]
  if (act) { e.preventDefault(); act(e) }
})

// ---- render

function fillParts() {
  const was = $('part').value
  const options = [['0-0', 'the whole film'], ['piece', 'the marked part'], ...scene.scenes.map((s) => [`${s.start}-${s.end}`, s.name])]
  $('part').replaceChildren(...options.map(([value, text]) => new Option(text, value)))
  if (options.some(([v]) => v === was)) $('part').value = was
  showPiece()
}

async function make() {
  const value = $('part').value, p = clock.piece
  const [from, to] = value === 'piece' ? (p ? [p.from, p.to] : [0, 0]) : value.split('-')
  const reply = await post(`/render?from=${from}&to=${to}&fps=${encodeURIComponent(scene.rate)}&draft=${$('size').value}`)
  if (!reply || !reply.ok) toast('The render did not start')
}

let making = 'idle'
function showMaking(r) {
  const running = r.state === 'running'
  $('make').hidden = running
  $('progress').hidden = !running
  $('progress').querySelector('i').style.width = `${r.percent}%`
  $('progress').querySelector('p').textContent = r.percent ? `${r.percent}% done` : 'starting'
  $('made').textContent = { done: `Saved ${r.text}`, failed: r.text, cancelled: 'Cancelled.' }[r.state] ?? ''
  if (making === 'running' && !running) toast(r.state === 'done' ? `Saved ${r.text}` : r.state === 'failed' ? 'The render failed' : 'Cancelled')
  document.querySelector('[data-part=render]').textContent = running ? `${r.percent}%` : 'render'
  making = r.state
}

dock.lay()
listen()
tick()
