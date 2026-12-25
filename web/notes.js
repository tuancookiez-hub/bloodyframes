// Comments on the picture: a field to type in, marks drawn on it, and cards for those already sent. The program tells each one to
// whoever started the preview. Places are kept in pixels of the film, so they stay right at any size.
'use strict'

/// `sent` is in the order of sending, each { note, line, marks, at, seen: [from, to] }. `at` is the frame that shows it: its own, or the
/// last one when the film has become shorter since. `draft` is what is being written, `open` the number of the one being read, or -1.
const notes = { sent: [], count: 0, draft: null, open: -1, frame: -1, stale: true }
const field = $('note-text')
const MOST_POINTS = 1000

// ---- places

function filmPoint(e) {
  const b = $('paper').getBoundingClientRect()
  return [clamp((e.clientX - b.left) / view.scale, 0, scene.width), clamp((e.clientY - b.top) / view.scale, 0, scene.height)]
}
const stagePoint = ([x, y]) => [view.x + x * view.scale, view.y + y * view.scale]

/// Marks as the program reads them: `box X Y X Y` and `line X Y X Y ...`.
const marksText = (marks) => marks.map((m) => `${m.boxed ? 'box' : 'line'} ${m.points.flat().map((n) => Math.round(n)).join(' ')}`).join('\n')
const marksOf = (text) => text.split('\n').filter(Boolean).map((l) => {
  const [kind, ...n] = l.split(' ')
  return { boxed: kind === 'box', points: Array.from({ length: n.length >> 1 }, (_, i) => [+n[i * 2], +n[i * 2 + 1]]) }
})

/// The same red with a dark edge as in the picture that is saved.
function drawMarks(marks, seen = 1) {
  const wide = Math.max(Math.max(scene.width, scene.height) / 320, 2)
  const g = document.createElementNS('http://www.w3.org/2000/svg', 'g')
  g.setAttribute('opacity', seen)
  for (const { boxed, points } of marks) {
    const [[x, y], [a, b]] = [points[0], points.at(-1)]
    const way = boxed ? `M${x} ${y}H${a}V${b}H${x}z` : `M${points.map((p) => p.join(' ')).join('L')}`
    for (const [colour, width] of [['#1a0004', wide * 2], ['#ff2a3c', wide]]) {
      const p = document.createElementNS('http://www.w3.org/2000/svg', 'path')
      for (const [name, value] of Object.entries({ d: way, fill: 'none', stroke: colour, 'stroke-width': width, 'stroke-linecap': 'round', 'stroke-linejoin': 'round' })) p.setAttribute(name, value)
      g.append(p)
    }
  }
  return g
}

// ---- writing one

/// Opens the field at a place of the film. One that is still empty moves there.
function writeNote([x, y]) {
  if (!scene) return
  pause()
  readNote(-1)
  if (!notes.draft) {
    notes.draft = { frame: now(), x, y, marks: [], steps: [], at: -1 }
    field.value = ''
    remember()
  } else if (!field.value.trim() && !notes.draft.marks.length) Object.assign(notes.draft, { x, y })
  $('note').hidden = false
  sizeField()
  redrawNotes()
  field.focus({ preventScroll: true })
}

function dropNote() {
  notes.draft = null
  $('note').hidden = true
  field.blur()
  redrawNotes()
}

/// Keeps text and marks as they are now, to come back to. Letters typed one after another are one step.
function remember(typed = false) {
  const d = notes.draft, when = performance.now()
  const step = { text: field.value, from: field.selectionStart, to: field.selectionEnd, marks: [...d.marks] }
  const joins = typed && d.typed && when - d.when < 900 && Math.abs(step.text.length - d.steps[d.at].text.length) === 1
  if (!joins) d.at++
  d.steps.length = d.at
  d.steps.push(step)
  Object.assign(d, { typed, when })
}

function replay(way) {
  const d = notes.draft, step = d.steps[d.at + way]
  if (!step) return
  d.at += way
  d.typed = false
  d.marks = [...step.marks]
  field.value = step.text
  field.setSelectionRange(step.from, step.to)
  sizeField()
  redrawNotes()
}

async function sendNote() {
  const d = notes.draft
  if (!d || d.sending) return
  if (!field.value.trim() && !d.marks.length) { hint('Write something or draw a mark'); return }
  d.sending = true
  const reply = await post('/note', JSON.stringify({ frame: d.frame, x: d.x, y: d.y, marks: marksText(d.marks), text: field.value }))
  d.sending = false
  if (reply && reply.ok) {
    const { missed, heard } = await reply.json()
    if (!heard) toast('Nobody has read this comment yet. Copy all has it too')
    else if (missed) toast('The picture of this comment could not be saved, the comment itself is sent')
    if (notes.draft === d) dropNote()
    await loadNotes()
  } else if (reply && reply.status === 403) { await renewKey(); hint('The preview was started again. Send it once more') }
  else if (reply && reply.headers.get('Content-Type')?.includes('json')) hint(`Not sent. ${(await reply.json()).what}`)
  else hint(`Not sent. ${await reason(reply)}`)
}

function hint(words = 'Enter sends, drag to draw') { $('note-hint').textContent = words }

function sizeField() {
  field.style.height = 'auto'
  field.style.height = `${Math.min(field.scrollHeight, 220)}px`
  hint()
  placeNotes()
}

field.addEventListener('input', () => { if (notes.draft) { remember(true); sizeField() } })
field.addEventListener('keydown', (e) => {
  if (e.isComposing) return
  const ctrl = e.ctrlKey || e.metaKey, letter = e.key.toLowerCase()
  if (e.key === 'Enter' && !e.shiftKey) { e.preventDefault(); sendNote() }
  else if (e.key === 'Escape') { e.preventDefault(); e.stopPropagation(); dropNote() }
  else if (ctrl && letter === 'z') { e.preventDefault(); replay(e.shiftKey ? 1 : -1) }
  else if (ctrl && letter === 'y') { e.preventDefault(); replay(1) }
})
$('note').addEventListener('submit', (e) => { e.preventDefault(); sendNote() })

/// Draws with the right button, or with a finger while a comment is written. Without moving it only says where the comment belongs.
function startMark(e) {
  pause()
  const points = [filmPoint(e)], from = [e.clientX, e.clientY]
  let last = from, real = false, boxed = e.shiftKey
  const mark = () => ({ boxed, points: boxed ? [points[0], points.at(-1)] : points })
  follow({ currentTarget: stage, pointerId: e.pointerId }, (at) => {
    const by = Math.hypot(at.clientX - last[0], at.clientY - last[1])
    real ||= Math.hypot(at.clientX - from[0], at.clientY - from[1]) > 4
    if (!real || by < 1.5) return
    last = [at.clientX, at.clientY]
    boxed = at.shiftKey
    points.push(filmPoint(at))
    // A very long line loses every second point of the way so far.
    if (points.length > MOST_POINTS) points.splice(0, points.length, ...points.filter((_, i) => i % 2 === 0))
    notes.drawing = mark()
    redrawNotes()
  }, (at) => {
    notes.drawing = null
    if (at.type === 'pointercancel') { redrawNotes(); return }
    if (!real) { writeNote(points[0]); return }
    // The field opens beside what was drawn, and the comment belongs to where that began.
    writeNote(points[0])
    notes.draft.marks.push(mark())
    remember()
    redrawNotes()
  })
}
stage.addEventListener('pointerdown', (e) => { if (e.button === 2 && scene && !onTop(e)) { e.preventDefault(); startMark(e) } })
stage.addEventListener('contextmenu', (e) => { if (!e.target.closest('#mistake, #note')) e.preventDefault() })

// ---- those already sent

/// The frames around a comment in which it is seen: five seconds each way, but not past the edge of its scene. Where scenes overlap,
/// only while all of them are there.
function seenIn(frame) {
  const reach = scene.fps * 5
  let from = Math.max(frame - reach, 0), to = Math.min(frame + reach + 1, scene.frames), inScene = false
  for (const s of scene.scenes) if (frame >= s.start && frame < s.end) { inScene = true; from = Math.max(from, s.start); to = Math.min(to, s.end) }
  if (!inScene) for (const s of scene.scenes) { if (s.end <= frame) from = Math.max(from, s.end); else if (s.start > frame) to = Math.min(to, s.start) }
  return [from, to]
}

/// How clearly a comment is seen at frame `f`: wholly at its own, fading over the last 1.2 seconds.
function clarity({ at, seen: [from, to] }, f) {
  if (f < from || f >= to) return 0
  if (f === at) return 1
  const edge = f < at ? from : to - 1
  const t = Math.min(Math.abs(f - edge) / Math.min(Math.abs(at - edge), scene.fps * 1.2), 1)
  return t * t * (3 - 2 * t)
}

async function loadNotes() {
  const reply = await call('/notes'), list = reply?.ok ? await reply.json().catch(() => null) : null
  if (!list) return
  notes.sent = list.map(({ note, marks }) => ({ note, line: JSON.stringify(note), marks: marksOf(marks) }))
  notes.count = list.length
  // The program was started again and knows none of them.
  if (notes.open >= list.length) notes.open = -1
  listNotes()
}

/// Numbers of the comments in the order of the film.
const inOrder = () => notes.sent.map((_, i) => i).sort((a, b) => notes.sent[a].note.frame - notes.sent[b].note.frame || a - b)
const wordsOf = ({ note }) => note.text || 'Drawing'

function listNotes() {
  if (!scene) return
  for (const n of notes.sent) { n.at = Math.min(n.note.frame, scene.frames - 1); n.seen = seenIn(n.at) }
  const order = inOrder()
  $('no-notes').hidden = order.length > 0
  $('copy').disabled = !order.length
  $('copy').textContent = order.length ? `Copy all (${order.length})` : 'Copy all'
  $('notes').replaceChildren(...order.map((i) => {
    const { note } = notes.sent[i]
    return el('li', { value: note.id }, el('button', { onclick: () => readNote(i) }, el('b', {}, wordsOf(notes.sent[i])), el('span', {}, `${time(note.seconds)}, frame ${note.frame}${note.scenes.length ? `, ${note.scenes.map((s) => s.name).join(', ')}` : ''}`)))
  }))
  $('flags').replaceChildren(...order.map((i) => {
    const { note } = notes.sent[i]
    return el('button', { className: 'flag', title: `${wordsOf(notes.sent[i])} (frame ${note.frame})`, onclick: () => readNote(i), frame: notes.sent[i].at }, `${note.id}`)
  }))
  redraw()
  redrawNotes()
}

function placeFlags() {
  for (const e of $('flags').children) {
    const x = xOf(e.frame / scene.fps)
    e.hidden = x < -1 || x > across()
    e.style.left = `${x}px`
  }
}

/// Opens a comment that was sent, at its frame, or none for -1.
function readNote(i) {
  if (i === notes.open) return
  notes.open = i
  if (i >= 0) {
    if (notes.draft && !field.value.trim() && !notes.draft.marks.length) dropNote()
    if (clock.playing) halt()
    goTo(notes.sent[i].at)
    reach(notes.sent[i])
  }
  for (const li of $('notes').children) li.classList.toggle('open', i >= 0 && li.value === notes.sent[i].note.id)
  redrawNotes()
}

/// Moves a picture that is larger than the stage until the comment can be seen.
function reach({ note }) {
  if (!view.zoom) return
  const [x, y] = stagePoint(note.anchor), w = stage.clientWidth, h = stage.clientHeight
  if (x > 20 && x < w - 20 && y > 20 && y < h - 20) return
  view.x += w / 2 - x
  view.y += h / 2 - y
  placePicture()
}

function readNext(way) {
  const order = inOrder(), at = order.indexOf(notes.open)
  const to = order[at + way]
  if (to !== undefined) readNote(to)
}

const copyNotes = async () => {
  if (!notes.sent.length) { toast('There are no comments yet'); return }
  // One line of JSON for each, in the order of sending, as an agent reads them.
  const done = await copyText(notes.sent.map((n) => n.line).join('\n'))
  toast(done ? (notes.sent.length === 1 ? 'Copied the comment' : `Copied ${notes.sent.length} comments`) : 'The browser did not allow copying')
}
$('copy').addEventListener('click', copyNotes)

// ---- on the picture

const redrawNotes = () => { notes.stale = true }

/// At every tick: `f` is the frame on screen.
function showNotes(f) {
  if (f === notes.frame && !notes.stale) return
  // An open comment closes when its frame is left.
  if (notes.open >= 0 && f !== notes.sent[notes.open].at) notes.open = -1
  if (notes.draft && f !== notes.draft.frame) { if (field.value.trim() || notes.draft.marks.length) { if (clock.playing) pause(); goTo(notes.draft.frame); toast('Enter sends the comment, Esc drops it'); return } dropNote() }
  notes.frame = f
  notes.stale = false
  const near = notes.sent.map((n, i) => ({ n, i, seen: notes.draft ? 0 : notes.open < 0 ? clarity(n, f) : notes.open === i ? 1 : 0 })).filter((x) => x.seen > 0.01)
  const drawn = near.map(({ n, seen }) => drawMarks(n.marks, seen))
  if (notes.draft) drawn.push(drawMarks(notes.draft.marks))
  if (notes.drawing) drawn.push(drawMarks([notes.drawing]))
  $('marks').setAttribute('viewBox', `0 0 ${scene.width} ${scene.height}`)
  $('marks').replaceChildren(...drawn)
  const dots = [...near.map(({ n, seen }) => dotAt(n.note.anchor, seen)), ...(notes.draft ? [dotAt([notes.draft.x, notes.draft.y])] : [])]
  $('cards').replaceChildren(...dots, ...near.map(({ n, i, seen }) => {
    const open = i === notes.open
    const card = el('div', { className: `card${open ? ' open' : ''}`, of: n }, el('button', { onclick: () => (open ? readNote(-1) : readNote(i)) }, el('i', {}, `${n.note.id}`), el('b', {}, wordsOf(n))))
    card.style.opacity = seen
    if (open) {
      const order = inOrder(), at = order.indexOf(i)
      card.append(el('p', {}, el('button', { title: 'The one before (Left)', disabled: at === 0, onclick: () => readNext(-1) }, '<'), `Comment ${at + 1} of ${order.length}, frame ${n.note.frame}`, el('button', { title: 'The next one (Right)', disabled: at === order.length - 1, onclick: () => readNext(1) }, '>')))
    }
    return card
  }))
  placeNotes()
}

/// The exact place that a comment is about.
function dotAt(place, seen = 1) {
  const dot = el('i', { className: 'dot', place })
  dot.style.opacity = seen
  return dot
}

/// How much two boxes, each [left, top, width, height], lie over each other.
const overlap = (a, b) => Math.max(Math.min(a[0] + a[2], b[0] + b[2]) - Math.max(a[0], b[0]), 0) * Math.max(Math.min(a[1] + a[3], b[1] + b[3]) - Math.max(a[1], b[1]), 0)

/// Puts the field and the cards beside their places: inside the stage, not over each other, and off what is marked where there is
/// room for that.
function placeNotes() {
  const w = stage.clientWidth, h = stage.clientHeight, taken = []
  const put = (e, of, place, marks) => {
    const wide = e.offsetWidth, high = e.offsetHeight, [x, y] = stagePoint(place)
    const points = [[x, y], ...marks.flatMap((m) => m.points.map(stagePoint))], [xs, ys] = [0, 1].map((n) => points.map((p) => p[n]))
    const [left, top, right, bottom] = [Math.min(...xs) - 6, Math.min(...ys) - 6, Math.max(...xs) + 6, Math.max(...ys) + 6]
    const beside = [[x + 14, y + 14], [right + 10, y - 14], [left - wide - 10, y - 14], [x - 14, bottom + 10], [x - 14, top - high - 10]]
    const stacked = taken.flatMap((t) => [[t[0], t[1] + t[3] + 6], [t[0], t[1] - high - 6]])
    // On a small stage the field stays at the bottom, so that there is room to draw.
    const choices = e === $('note') && w < 540 ? [[8, h]] : [...beside, ...stacked]
    let best = null, least = Infinity, side = 0
    choices.forEach(([l, t], i) => {
      const box = [clamp(l, 8, Math.max(w - wide - 8, 8)), clamp(t, 8, Math.max(h - high - 8, 8)), wide, high]
      const far = Math.hypot(Math.max(box[0] - x, x - box[0] - wide, 0), Math.max(box[1] - y, y - box[1] - high, 0))
      // The side from last time is a little better than others, so that nothing jumps about.
      const cost = taken.reduce((sum, t) => sum + overlap(box, t), 0) * 10 + overlap(box, [left, top, right - left, bottom - top]) + far + (of.side === i ? 0 : 60)
      if (cost < least) { least = cost; best = box; side = i }
    })
    of.side = side
    taken.push(best)
    e.style.transform = `translate(${Math.round(best[0])}px, ${Math.round(best[1])}px)`
  }
  if (notes.draft) put($('note'), notes.draft, [notes.draft.x, notes.draft.y], notes.draft.marks)
  for (const c of $('cards').children) {
    if (c.of) put(c, c.of, c.of.note.anchor, c.of.marks)
    else { const [x, y] = stagePoint(c.place); c.style.transform = `translate(${x}px, ${y}px)` }
  }
}
