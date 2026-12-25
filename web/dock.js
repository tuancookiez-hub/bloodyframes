// The parts around the picture: which are open, on which side, and how large. The browser remembers it.
'use strict'

const PARTS = ['text', 'media', 'comments', 'pick', 'render']
/// Sizes in pixels. 0 is what fits.
const SIZES_AT_FIRST = { left: 460, right: 340, time: 0, stage: 0 }

/// `parts` has { side, open, share } for each part, `share` being its height among those above and below it. A small window has room
/// for one part only, `alone`.
const dock = {
  shape: 'wide', alone: null, small: false,
  sizes: { ...SIZES_AT_FIRST, ...memory.get('sizes', {}) },
  time: memory.get('time', true),
  // Picking is something one is doing, so it does not start by itself.
  parts: Object.fromEntries(PARTS.map((name) => [name, { side: name === 'text' ? 'left' : 'right', share: 1, ...memory.get('parts', {})[name], open: name !== 'pick' && (memory.get('parts', {})[name]?.open ?? false) }])),

  isOpen(name) { return name === 'time' ? this.time : this.small ? this.alone === name : this.parts[name].open },

  open(name) { if (!this.isOpen(name)) this.toggle(name) },
  close(name) { if (this.isOpen(name)) this.toggle(name) },

  toggle(name) {
    if (name === 'time') this.time = !this.time
    else if (this.small) this.alone = this.alone === name ? null : name
    else this.parts[name].open = !this.parts[name].open
    this.keep()
    this.lay()
  },

  move(name) {
    this.parts[name].side = this.parts[name].side === 'left' ? 'right' : 'left'
    this.keep()
    this.lay()
  },

  keep() {
    memory.set('sizes', this.sizes)
    memory.set('time', this.time)
    memory.set('parts', this.parts)
  },

  /// Puts every open part where it belongs, with an edge to pull between two of them.
  lay() {
    this.small = innerWidth < 760 || innerHeight < 420
    const shown = PARTS.filter((n) => this.isOpen(n))
    // A film that is higher than wide stands beside everything else when that needs room anyway.
    const upright = scene && scene.height > scene.width && shown.length > 0 && innerWidth >= 900
    this.shape = this.small ? 'small' : upright ? 'upright' : 'wide'
    document.body.dataset.shape = this.shape
    for (const side of ['left', 'right']) {
      const box = $(side), parts = shown.filter((n) => (this.small ? 'right' : this.parts[n].side) === side)
      const inside = parts.flatMap((name, i) => (i ? [this.between(parts[i - 1], name), $(`part-${name}`)] : [$(`part-${name}`)]))
      // Only what is new is put in, because moving an element loses its place and its scroll.
      if (inside.length !== box.children.length || inside.some((e, i) => !e.dataset.between && box.children[i] !== e)) { for (const e of [...box.children]) if (e.dataset.between) e.remove(); else if (!inside.includes(e)) $('shelf').append(e); box.append(...inside.filter((e, i) => box.children[i] !== e)) }
      for (const name of parts) $(`part-${name}`).style.flexGrow = this.parts[name].share
      box.hidden = !parts.length
    }
    $('edge-left').hidden = $('left').hidden || this.small || (upright && $('right').hidden)
    $('edge-right').hidden = this.small || (!upright && $('right').hidden)
    $('timeline').hidden = !this.time
    $('edge-time').hidden = !this.time || this.small
    for (const b of $('parts').children) b.setAttribute('aria-pressed', this.isOpen(b.dataset.part))
    document.body.classList.toggle('writing', this.isOpen('text'))
    document.body.classList.toggle('divided', shown.some((n) => n !== 'time'))
    document.body.classList.toggle('tall', !!scene && scene.height > scene.width)
    this.measure()
    pick.set(this.isOpen('pick'))
    if (this.isOpen('text')) { if (files.now) colours.show(true); else if (files.list.length) openText() }
    if (this.isOpen('media')) showMedia()
    redraw()
  },

  /// Gives the style sheet the sizes, as far as the window has room for them.
  measure() {
    const s = document.body.style, w = innerWidth, h = innerHeight
    const [left, right] = [$('left').hidden ? 0 : this.sizes.left, $('right').hidden ? 0 : this.sizes.right]
    // The picture keeps at least a third of the window.
    const fits = Math.min(1, (w * 0.68) / Math.max(left + right, 1))
    if (this.shape === 'wide') s.setProperty('--columns', `${left * fits}px auto minmax(0, 1fr) auto ${right * fits}px`)
    else if (this.shape === 'upright') {
      const best = ((h - $('top').offsetHeight - 24) * scene.width) / scene.height + 24
      s.setProperty('--columns', `minmax(0, ${left}fr) auto minmax(0, ${right}fr) auto ${clamp(this.sizes.stage || best, 200, w * 0.62)}px`)
    }
    const time = this.sizes.time && !this.small ? `${clamp(this.sizes.time, 90, h * 0.6)}px` : 'auto'
    s.setProperty('--time', time)
    $('timeline').classList.toggle('sized', time !== 'auto')
  },

  /// The edge between two parts above each other.
  between(above, below) {
    const e = el('div', { className: 'edge', tabIndex: 0 })
    e.dataset.between = `${above} ${below}`
    e.setAttribute('role', 'separator')
    e.setAttribute('aria-orientation', 'horizontal')
    e.setAttribute('aria-label', `Height of ${above}`)
    const shift = (by) => {
      const [a, b] = [above, below].map((n) => $(`part-${n}`).offsetHeight), all = this.parts[above].share + this.parts[below].share
      this.parts[above].share = clamp((a + by) / (a + b), 0.12, 0.88) * all
      this.parts[below].share = all - this.parts[above].share
      for (const n of [above, below]) $(`part-${n}`).style.flexGrow = this.parts[n].share
    }
    pullable(e, 'y', shift, () => { this.parts[above].share = this.parts[below].share = 1; this.lay() })
    return e
  },
}

/// Lets an edge be pulled, or moved with the arrow keys. A double click undoes that.
function pullable(edge, axis, shift, undo) {
  edge.addEventListener('pointerdown', (e) => {
    if (e.button) return
    e.preventDefault()
    let last = axis === 'x' ? e.clientX : e.clientY
    document.body.classList.add('pulling')
    follow(e, (at) => { const p = axis === 'x' ? at.clientX : at.clientY; shift(p - last); last = p }, () => { document.body.classList.remove('pulling'); dock.keep() })
  })
  edge.addEventListener('dblclick', () => { undo(); dock.keep() })
  edge.addEventListener('keydown', (e) => {
    const by = { ArrowLeft: axis === 'x' && -16, ArrowRight: axis === 'x' && 16, ArrowUp: axis === 'y' && -16, ArrowDown: axis === 'y' && 16 }[e.key]
    if (!by) return
    e.preventDefault()
    e.stopPropagation()
    shift(by)
    dock.keep()
  })
}

/// Changes a size from what it is on the page now, whatever was remembered.
const resize = (name, now, by) => { dock.sizes[name] = Math.max(now + by, 160); dock.measure(); redraw() }
const forgetSize = (name) => () => { dock.sizes[name] = SIZES_AT_FIRST[name]; dock.measure(); redraw() }

pullable($('edge-left'), 'x', (by) => {
  // Beside an upright film the two sides share the room.
  if (dock.shape === 'upright') { const [a, b] = [$('left').offsetWidth, $('right').offsetWidth]; dock.sizes.left = Math.max(a + by, 160); dock.sizes.right = Math.max(b - by, 160); dock.measure() } else resize('left', $('left').offsetWidth, by)
}, forgetSize('left'))
pullable($('edge-right'), 'x', (by) => { if (dock.shape === 'upright') resize('stage', stage.offsetWidth, -by); else resize('right', $('right').offsetWidth, -by) }, () => forgetSize(dock.shape === 'upright' ? 'stage' : 'right')())
pullable($('edge-time'), 'y', (by) => { dock.sizes.time = Math.max($('timeline').offsetHeight - by, 90); dock.measure(); redraw() }, forgetSize('time'))

for (const b of $('parts').children) b.addEventListener('click', (e) => { dock.toggle(b.dataset.part); if (e.detail) b.blur() })
for (const name of PARTS) {
  $(`part-${name}`).querySelector('header').append(
    el('button', { className: 'side', title: 'To the other side', textContent: '<>', onclick: () => dock.move(name) }),
    el('button', { title: 'Close', textContent: 'close', onclick: () => dock.close(name) }),
  )
}
addEventListener('resize', () => dock.lay())
