// The picture: zooming it, moving it, and finding out what an element in it is.
'use strict'

/// `scale` is page pixels for one pixel of the film. `zoom` 0 follows the size of the stage.
const view = { zoom: 0, scale: 1, x: 0, y: 0 }
const stage = $('stage')

function fit() {
  if (!scene) return
  const w = stage.clientWidth, h = stage.clientHeight, gap = document.body.classList.contains('full') ? 0 : 12
  view.scale = Math.max(Math.min((w - gap * 2) / scene.width, (h - gap * 2) / scene.height), 0.01)
  view.x = (w - scene.width * view.scale) / 2
  view.y = (h - scene.height * view.scale) / 2
  placePicture()
}

function placePicture() {
  const p = $('paper')
  p.style.width = `${scene.width * view.scale}px`
  p.style.height = `${scene.height * view.scale}px`
  p.style.transform = `translate(${view.x}px, ${view.y}px)`
  canvas.style.imageRendering = view.scale * devicePixelRatio >= 3 ? 'pixelated' : ''
  $('zoom').textContent = view.zoom ? `${Math.round(view.scale * 100)}%` : 'fit'
  pick.place()
  placeNotes()
  pump()
}

/// Sets the scale, keeping the point (x, y) of the stage where it is. 0 fits.
function zoomTo(k, x = stage.clientWidth / 2, y = stage.clientHeight / 2) {
  if (!scene) return
  if (!k) { view.zoom = 0; fit(); return }
  k = clamp(k, 0.05, 16)
  view.x = x - ((x - view.x) * k) / view.scale
  view.y = y - ((y - view.y) * k) / view.scale
  view.zoom = view.scale = k
  placePicture()
}

new ResizeObserver(() => { if (scene) { if (view.zoom) placePicture(); else fit() } }).observe(stage)

/// What lies on the picture and is not part of it.
const onTop = (e) => e.target.closest('#mistake, #note, .card')

stage.addEventListener('wheel', (e) => {
  if (onTop(e)) return
  e.preventDefault()
  const box = stage.getBoundingClientRect()
  zoomTo(view.scale * Math.exp(-clamp(e.deltaY, -100, 100) * 0.0022), e.clientX - box.left, e.clientY - box.top)
}, { passive: false })

const fingers = new Map()
let moved = 0
stage.addEventListener('pointerdown', (e) => {
  if (e.button || !scene || onTop(e)) return
  // A finger has no right button: while a comment is written, it draws.
  if (e.pointerType === 'touch' && notes.draft && !fingers.size) { startMark(e); return }
  fingers.set(e.pointerId, { x: e.clientX, y: e.clientY })
  moved = fingers.size > 1 ? 100 : 0
  stage.setPointerCapture(e.pointerId)
})
stage.addEventListener('pointermove', (e) => {
  const was = fingers.get(e.pointerId)
  if (!was) { if (pick.on && !fingers.size) pick.point(e.clientX, e.clientY); return }
  const dx = e.clientX - was.x, dy = e.clientY - was.y
  moved += Math.abs(dx) + Math.abs(dy)
  if (moved < 5) return
  stage.classList.add('dragging')
  if (fingers.size === 2) {
    const [other] = [...fingers].filter(([id]) => id !== e.pointerId).map(([, p]) => p)
    const box = stage.getBoundingClientRect()
    const k = Math.hypot(e.clientX - other.x, e.clientY - other.y) / Math.max(Math.hypot(was.x - other.x, was.y - other.y), 1)
    zoomTo(view.scale * k, (e.clientX + other.x) / 2 - box.left, (e.clientY + other.y) / 2 - box.top)
  } else { view.zoom = view.scale; view.x += dx; view.y += dy; placePicture() }
  fingers.set(e.pointerId, { x: e.clientX, y: e.clientY })
})
for (const kind of ['pointerup', 'pointercancel']) stage.addEventListener(kind, (e) => {
  if (!fingers.delete(e.pointerId)) return
  stage.classList.remove('dragging')
  if (kind !== 'pointerup' || moved >= 5) return
  if (pick.on) pick.click(e.clientX, e.clientY); else readNote(-1)
})

/// Finds elements by laying the frame's markup, unseen, over the picture and asking the browser what is at a point.
const pick = {
  on: false, frame: -1, film: 0, root: null, real: new Map(), chosen: null, path: null,

  set(on) {
    if (on === this.on) return
    this.on = on
    if (on) pause()
    stage.classList.toggle('picking', on)
    if (!on) { this.frame = -1; this.choose(null); this.host?.remove(); this.host = null }
  },

  async load(f) {
    this.frame = f
    this.film = film
    this.loading = true
    const reply = await call(`/svg?film=${film}&n=${f}`), text = reply?.ok ? await reply.text().catch(() => '') : ''
    if (this.frame !== f) return
    this.loading = false
    if (!text || !this.on) return
    const doc = new DOMParser().parseFromString(text, 'image/svg+xml')
    if (doc.querySelector('parsererror')) { toast('The markup of this frame cannot be read'); return }
    this.real = new Map()
    const copy = this.copied(doc.documentElement)
    copy.setAttribute('width', '100%')
    copy.setAttribute('height', '100%')
    copy.setAttribute('preserveAspectRatio', 'none')
    if (!copy.getAttribute('viewBox')) copy.setAttribute('viewBox', `0 0 ${scene.width} ${scene.height}`)
    this.host?.remove()
    this.host = document.createElement('div')
    this.host.style.cssText = 'position:absolute;inset:0;opacity:0'
    this.host.attachShadow({ mode: 'open' }).append(copy)
    $('paper').append(this.host)
    this.top = copy
    // After a save or a step, stay on the element that is in the same place.
    this.choose(this.path && this.follow(this.path))
    if (this.early) this.click(this.early.x, this.early.y)
  },

  /// A copy without anything that runs or loads. Pictures become plain boxes.
  copied(e) {
    const skip = new Set(['script', 'foreignObject', 'animate', 'animateTransform', 'animateMotion', 'set'])
    const picture = e.localName === 'image'
    const c = document.createElementNS('http://www.w3.org/2000/svg', picture ? 'rect' : e.localName)
    this.real.set(c, e)
    for (const a of e.attributes) {
      const link = a.localName === 'href'
      if (a.localName.startsWith('on') || (link && !a.value.startsWith('#'))) continue
      if (a.name !== 'xmlns' && !a.name.startsWith('xmlns:')) c.setAttribute(link ? 'href' : a.name, a.value)
    }
    for (const n of e.childNodes) {
      if (n.nodeType === 3 || n.nodeType === 4) c.append(n.data)
      else if (n.nodeType === 1 && !skip.has(n.localName)) c.append(this.copied(n))
    }
    return c
  },

  under(x, y) {
    if (!this.host) return null
    return this.host.shadowRoot.elementsFromPoint(x, y).find((e) => {
      if (!this.real.has(e) || e === this.top) return false
      for (let up = e; up && up !== this.top; up = up.parentNode) if (Number(getComputedStyle(up).opacity) < 0.02) return false
      return true
    }) ?? null
  },

  click(x, y) {
    // A click before the markup has come counts once it is there.
    this.early = this.loading ? { x, y } : null
    if (!this.loading) this.choose(this.under(x, y))
  },

  point(x, y) { this.frameIt(this.under(x, y) ?? this.chosen) },

  frameIt(e) {
    this.framed = e
    const o = $('outline')
    o.hidden = !e
    if (!e) return
    const b = e.getBoundingClientRect(), p = $('paper').getBoundingClientRect()
    Object.assign(o.style, { left: `${b.left - p.left}px`, top: `${b.top - p.top}px`, width: `${b.width}px`, height: `${b.height}px` })
    o.firstChild.textContent = `<${this.real.get(e).nodeName}>`
  },

  place() { if (this.framed) this.frameIt(this.framed) },

  way(e) { const w = []; for (let up = e; up !== this.top; up = up.parentNode) w.unshift([...up.parentNode.children].indexOf(up)); return w },
  follow(way) { let e = this.top; for (const n of way) { e = e.children[n]; if (!e) return null } return this.real.has(e) ? e : null },

  choose(e) {
    this.chosen = e
    if (e) this.path = this.way(e); else if (!this.on) this.path = null
    this.frameIt(e)
    $('hint').hidden = !!e
    const real = e && this.real.get(e)
    const line = []
    for (let up = e; up && this.real.has(up); up = up === this.top ? null : up.parentNode) line.unshift(up)
    $('crumbs').replaceChildren(...line.map((x) => {
      const id = this.real.get(x).id
      return el('button', { textContent: this.real.get(x).nodeName + (id ? `${'#'}${id}` : ''), onclick: () => this.choose(x) })
    }))
    $('words').textContent = real && !real.children.length ? real.textContent.trim() : ''
    $('attributes').replaceChildren(...(real ? [...real.attributes] : []).map((a) => {
      const row = document.createElement('tr'), name = row.insertCell(), value = row.insertCell()
      name.textContent = a.name
      if (/^(fill|stroke|color|stop-color)$/.test(a.name) && CSS.supports('color', a.value)) { const i = document.createElement('i'); i.style.background = a.value; value.append(i) }
      value.append(a.value.length > 400 ? `${a.value.slice(0, 400)}...` : a.value)
      return row
    }))
  },
}
