// What every part of the page uses: short names, requests, and what the browser remembers.
'use strict'
const $ = (id) => document.getElementById(id)
const clamp = (x, low, high) => Math.min(Math.max(x, low), high)

/// A new element: `el('button', { className: 'red', onclick: act }, 'text', another)`.
function el(tag, given = {}, ...inside) {
  const e = Object.assign(document.createElement(tag), given)
  e.append(...inside)
  return e
}

// ---- requests

/// Whatever is asked for has to bring the key that stands in the page. Other web sites cannot read it.
let key = document.querySelector('meta[name=key]').content
/// The answer, or null when nobody answers.
const call = (path, options = {}) => fetch(path, { ...options, headers: { 'X-Bloodyframes': key } }).catch(() => null)
const post = (path, body) => call(path, { method: 'POST', body })
/// The reason in an answer that is none.
const reason = async (reply) => (reply ? await reply.text().catch(() => '') : '') || 'The preview does not answer'

/// The program was started again and has another key. The page goes on with that, so text that was not saved yet is not lost.
async function renewKey() {
  const page = await fetch('/').then((reply) => reply.text()).catch(() => '')
  key = page.match(/name="key" content="(\w+)"/)?.[1] ?? key
}

/// Things to fetch that can wait, one after another: the pictures of the film go first.
const errands = {
  list: [], busy: false,

  add(job, soon) {
    if (soon) this.list.unshift(job); else this.list.push(job)
    this.next()
  },

  async next() {
    if (this.busy || !this.list.length || !atEase()) return
    this.busy = true
    await this.list.shift()().catch(() => {})
    this.busy = false
    this.next()
  },
}

// ---- memory

/// Sizes, open parts and the volume. They are in a cookie because the address has another port at every start, and all else that a
/// browser keeps belongs to one port.
const memory = {
  all: {},
  read() {
    try { this.all = JSON.parse(decodeURIComponent(document.cookie.match(/(?:^|; )bloodyframes=([^;]*)/)[1])) } catch { this.all = {} }
    return this
  },
  get(name, otherwise) { return this.all[name] ?? otherwise },
  set(name, value) {
    // Another tab may have written something meanwhile.
    this.read().all[name] = value
    document.cookie = `bloodyframes=${encodeURIComponent(JSON.stringify(this.all))}; path=/; max-age=31536000; samesite=strict`
  },
}.read()

/// Where one was in this film, for when the page is loaded again. It lasts as long as the tab.
const place = {
  get() { try { return JSON.parse(sessionStorage.getItem('place')) ?? {} } catch { return {} } },
  set(what) { try { sessionStorage.setItem('place', JSON.stringify({ ...this.get(), ...what })) } catch { /* It is only for comfort. */ } },
}

// ---- words

let toasting = 0
function toast(text) {
  $('toast').textContent = text
  $('toast').classList.add('on')
  clearTimeout(toasting)
  toasting = setTimeout(() => $('toast').classList.remove('on'), 3500)
}

const two = (n) => String(n).padStart(2, '0')
/// Seconds as 1:05.20.
function time(t) {
  const c = Math.round(t * 100)
  return `${Math.floor(c / 6000)}:${two(Math.floor(c / 100) % 60)}.${two(c % 100)}`
}

async function copyText(text) {
  try { await navigator.clipboard.writeText(text); return true } catch { /* Some browsers only copy what is selected. */ }
  const field = document.body.appendChild(el('textarea', { value: text }))
  const before = document.activeElement
  field.select()
  const done = document.execCommand('copy')
  field.remove()
  before?.focus?.()
  return done
}

/// Follows the pointer from `e` on until it is let go. `move` gets each event, `end` the last one.
function follow(e, move, end = () => {}) {
  const on = e.currentTarget
  try { on.setPointerCapture(e.pointerId) } catch { /* It is gone already. */ }
  const mine = (act) => (now) => { if (now.pointerId === e.pointerId) act(now) }
  const moves = mine(move)
  const ends = mine((now) => {
    on.removeEventListener('pointermove', moves)
    for (const kind of ['pointerup', 'pointercancel']) on.removeEventListener(kind, ends)
    end(now)
  })
  on.addEventListener('pointermove', moves)
  for (const kind of ['pointerup', 'pointercancel']) on.addEventListener(kind, ends)
}

/// Gives a canvas as many pixels as the screen has for it, and says how large it is in those of the page.
function fitCanvas(c, w = c.clientWidth, h = c.clientHeight) {
  const k = devicePixelRatio, wide = Math.max(Math.round(w * k), 1), high = Math.max(Math.round(h * k), 1)
  if (c.width !== wide || c.height !== high) { c.width = wide; c.height = high }
  const pen = c.getContext('2d')
  pen.setTransform(k, 0, 0, k, 0, 0)
  pen.clearRect(0, 0, w, h)
  return { pen, w, h }
}

// ---- light and dark

/// The colours of the style sheet as they are just now, for drawing.
const paint = {}
const system = matchMedia('(prefers-color-scheme: dark)')

/// `look` is light, dark or nothing: then it is the one of the system. Whoever draws with `paint` does it again after a `look` event.
function wear(look) {
  const { style } = document.documentElement
  style.colorScheme = look
  for (const n of ['raised', 'line', 'mark', 'quiet', 'red', 'sand', 'scene', 'scene-low']) { style.color = `var(--${n})`; paint[n] = getComputedStyle(document.documentElement).color }
  style.color = ''
  document.dispatchEvent(new Event('look'))
}
system.addEventListener('change', () => wear(memory.get('look', '')))
wear(memory.get('look', ''))

/// The other look first, then the one that the system has anyway, and back to whatever that is.
function nextLook() {
  const turns = system.matches ? ['', 'light', 'dark'] : ['', 'dark', 'light']
  const look = turns[(turns.indexOf(memory.get('look', '')) + 1) % 3]
  memory.set('look', look)
  wear(look)
  toast(look ? `Always ${look}` : 'Light or dark, as the system has it')
}
