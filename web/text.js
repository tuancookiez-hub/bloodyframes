// The text of the scene: its files, with numbers, colours and the mistake at its line. The browser's own text field does the
// writing, with letters that cannot be seen, and the same text lies behind it in colours.
'use strict'

const code = $('code')
const LINE = 20

/// `list` is what there is, as { name, version }. An open file is { name, text, saved, base, seen, scroll, from, to }: what is in the
/// field, what is in the file, which version of the file that is, and the version that another program has made of it since.
const files = { list: [], open: new Map(), now: null, wanted: null }

const unsaved = (f) => f.text !== f.saved
const anyUnsaved = () => [...files.open.values()].some(unsaved)

async function loadText(name) {
  const reply = await call(`/text?name=${encodeURIComponent(name)}`)
  if (!reply || !reply.ok) { toast(`${name}: ${await reason(reply)}`); return null }
  const { text, version } = await reply.json()
  // The field only knows line ends of one kind. The file gets back the ones it had.
  return { text: text.replaceAll('\r\n', '\n'), windows: text.includes('\r\n'), base: version }
}

/// Shows a file, at `line` when there is one.
async function showFile(name, line = 0) {
  files.wanted = name
  if (!files.open.has(name)) {
    const got = await loadText(name)
    if (!got) return
    files.open.set(name, { name, ...got, saved: got.text, scroll: 0, from: 0, to: 0 })
  }
  if (files.wanted !== name) return
  leaveFile()
  const f = files.now = files.open.get(name)
  code.value = f.text
  code.setSelectionRange(f.from, f.to)
  code.scrollTop = f.scroll
  $('file').value = name
  place.set({ file: name })
  colours.read()
  showSaved()
  if (line) goToLine(line)
}

function leaveFile() {
  const f = files.now
  if (f) Object.assign(f, { scroll: code.scrollTop, from: code.selectionStart, to: code.selectionEnd })
}

function goToLine(n) {
  const at = files.now.text.split('\n').slice(0, n - 1).reduce((sum, l) => sum + l.length + 1, 0)
  code.focus()
  code.setSelectionRange(at, at)
  code.scrollTop = Math.max((n - 1) * LINE - code.clientHeight / 2, 0)
  code.scrollLeft = 0
  colours.show()
}

/// News: the texts there are now, and their versions.
function takeTexts(list) {
  const names = (l) => l.map((t) => t.name).join('\n')
  const other = names(list) !== names(files.list)
  files.list = list
  if (other) {
    const group = (label, some) => { const g = el('optgroup', { label }); g.append(...some.map((t) => new Option(t.name.replace('media/', ''), t.name))); return some.length ? [g] : [] }
    $('file').replaceChildren(...group('scene', list.filter((t) => !t.name.startsWith('media/'))), ...group('media', list.filter((t) => t.name.startsWith('media/'))))
    if (files.now) $('file').value = files.now.name
  }
  for (const f of files.open.values()) checkVersion(f)
  if (!files.now && dock.isOpen('text')) openText()
}

const openText = () => { const last = place.get().file; showFile(files.list.some((t) => t.name === last) ? last : files.list[0]?.name ?? 'scene.blood') }

/// Another program may have written the file. Nothing is lost by taking its text, unless something here was not saved yet.
async function checkVersion(f) {
  const version = files.list.find((t) => t.name === f.name)?.version
  if (!version || f.saving || version === f.base) { if (f.seen) { f.seen = null; showSaved() } return }
  if (unsaved(f)) { f.seen = version; showSaved(); return }
  const got = await loadText(f.name)
  if (!got || unsaved(f) || f.saving) return
  takeTheirs(f, got)
}

function takeTheirs(f, got) {
  Object.assign(f, got, { saved: got.text, seen: null })
  if (f === files.now) {
    const { scrollTop, selectionStart } = code
    code.value = f.text
    code.setSelectionRange(selectionStart, selectionStart)
    code.scrollTop = scrollTop
    colours.read()
  }
  showSaved()
}

async function save(over = false) {
  const f = files.now
  if (!f || f.saving) return
  const text = f.text
  f.saving = true
  const reply = await post(`/text?name=${encodeURIComponent(f.name)}&base=${over ? f.seen : f.base}`, f.windows ? text.replaceAll('\n', '\r\n') : text)
  f.saving = false
  if (reply && reply.ok) {
    f.base = (await reply.json()).version
    f.saved = text
    f.seen = null
  } else if (reply && reply.status === 409) f.seen = (await reply.json()).version
  else if (reply && reply.status === 403) { await renewKey(); toast('The preview was started again. Save once more') }
  else toast(`Not saved. ${await reason(reply)}`)
  showSaved()
}

function showSaved() {
  const f = files.now
  $('save').disabled = !f || !unsaved(f)
  $('clash').hidden = !f?.seen
  document.querySelector('[data-part=text]').classList.toggle('unsaved', anyUnsaved())
  for (const o of $('file').querySelectorAll('option')) {
    const open = files.open.get(o.value), name = o.value.replace('media/', '')
    o.textContent = open && unsaved(open) ? `${name} *` : name
  }
}

$('file').addEventListener('change', (e) => showFile(e.target.value))
$('save').addEventListener('click', () => save())
$('theirs').addEventListener('click', async () => { const f = files.now, got = await loadText(f.name); if (got) takeTheirs(f, got) })
$('mine').addEventListener('click', () => save(true))
addEventListener('beforeunload', (e) => { if (anyUnsaved()) e.preventDefault() })

// ---- colours

const WORDS = {
  blood: 'as assert break by catch const continue defer derive else enum extern fail fails false fn for from if impl in is let linear loop match move mut namespace needs priv provide pub return self service shareable static struct test trait true try type use view where while with',
  glsl: 'attribute bool break case const continue default discard do else false float for highp if in inout int ivec2 ivec3 ivec4 layout lowp mat2 mat3 mat4 mediump out precision return sampler2D struct switch true uint uniform varying vec2 vec3 vec4 void while',
}
const IS_WORD = Object.fromEntries(Object.entries(WORDS).map(([kind, words]) => [kind, new Set(words.split(' '))]))
const PLAIN = { blood: /\/\/.*|r#"|"""|"|@\w+|[A-Za-z_]\w*|\d[\w.]*|[{}]/g, glsl: /\/\/.*|\/\*|^\s*#.*|[A-Za-z_]\w*|\d[\w.]*|[{}]/g, json: /"(?:[^"\\]|\\.)*"?|-?\d[\w.+-]*|\b(?:true|false|null)\b/g, captions: /^\d+$|[\d:.,]+ --> .*|^(?:WEBVTT|NOTE|STYLE).*/g }

function kindOf(name) {
  const end = name.slice(name.lastIndexOf('.') + 1).toLowerCase()
  return { blood: 'blood', glsl: 'glsl', frag: 'glsl', vert: 'glsl', json: 'json', vtt: 'captions', srt: 'captions' }[end] ?? ''
}

/// Reads one line. `open` says what it begins inside of, the innermost last: `"` a text, `b` one between three quotes, `r` a raw one,
/// `{` an expression in a text, `*` a comment. `put` gets each piece with its colour, if there is one. Gives what is open afterwards.
function readLine(text, kind, open, put) {
  if (!kind) { put?.(text, ''); return open }
  let at = 0
  const take = (to, colour) => { if (to > at) put?.(text.slice(at, to), colour); at = to }
  while (at < text.length) {
    const inside = open.at(-1)
    if (inside === '*') {
      const end = text.indexOf('*/', at)
      take(end < 0 ? text.length : end + 2, 'c')
      if (end < 0) return open
      open = open.slice(0, -1)
    } else if (inside === '"' || inside === 'b' || inside === 'r') {
      const stop = inside === 'r' ? /"\x23/g : inside === 'b' ? /"""|\\.|\$\w+|\$\{|\$\$/g : /"|\\.|\$\w+|\$\{|\$\$/g
      stop.lastIndex = at
      const m = stop.exec(text)
      take(m ? m.index : text.length, 's')
      if (!m) break
      const end = m.index + m[0].length
      if (m[0] === '${') { take(end, 'h'); open += '{' }
      else if (m[0][0] === '$' && m[0] !== '$$') take(end, 'h')
      else { take(end, 's'); if (m[0][0] === '"') open = open.slice(0, -1) }
    } else {
      const next = PLAIN[kind]
      next.lastIndex = at
      const m = next.exec(text)
      take(m ? m.index : text.length, '')
      if (!m) break
      const word = m[0], end = m.index + word.length
      if (word.startsWith('//') || (kind === 'glsl' && word.trim().startsWith('#'))) take(end, 'c')
      else if (word === '/*') { take(end, 'c'); open += '*' }
      else if (kind === 'captions') take(end, 'n')
      else if (kind === 'json') take(end, word[0] === '"' ? (/^\s*:/.test(text.slice(end)) ? 't' : 's') : 'n')
      else if (word === '"' || word === '"""' || word === 'r#"') { take(end, 's'); open += { '"': '"', '"""': 'b', 'r#"': 'r' }[word] }
      else if (word === '{') { take(end, ''); if (open) open += '{' }
      else if (word === '}') { const hole = open.at(-1) === '{'; if (hole) open = open.slice(0, -1); take(end, hole && open.at(-1) !== '{' && open ? 'h' : '') }
      else if (/\d/.test(word[0])) take(end, 'n')
      else take(end, word[0] === '@' ? 't' : IS_WORD[kind].has(word) ? 'k' : /[A-Z]/.test(word[0]) ? 't' : '')
    }
  }
  // A text between single quotes ends with its line, whatever is still open in it.
  const cut = open.indexOf('"')
  return cut < 0 ? open : open.slice(0, cut)
}

/// The colours behind the field. Only the lines in view are there, so that long files stay quick.
const colours = {
  lines: [''], open: [''], kind: '', first: -1, wrong: 0,

  /// After every change: from the first line that is another one, what each line begins inside of.
  read() {
    const f = files.now, kind = kindOf(f.name), before = kind === this.kind && f === this.file ? this.lines : []
    const lines = f.text.split('\n')
    let same = 0
    while (same < lines.length && same < before.length && lines[same] === before[same]) same++
    // A mistake moves with its line.
    if (this.wrong && before.length) { let end = 0; while (end < lines.length - same && end < before.length - same && lines.at(-1 - end) === before.at(-1 - end)) end++; if (this.wrong > before.length - end) this.wrong += lines.length - before.length }
    Object.assign(this, { file: f, kind, lines })
    this.open.length = Math.min(same + 1, this.open.length)
    if (!before.length) this.open = ['']
    for (let i = this.open.length - 1; i < lines.length; i++) this.open[i + 1] = readLine(lines[i], kind, this.open[i], null)
    this.open.length = lines.length + 1
    this.show(true)
  },

  show(all = false) {
    if (!files.now) return
    const first = Math.max(Math.floor(code.scrollTop / LINE) - 2, 0), count = Math.ceil(code.clientHeight / LINE) + 5
    const layer = $('paint'), last = Math.min(first + count, this.lines.length)
    if (all || first !== this.first || count !== this.count) {
      Object.assign(this, { first, count })
      const rows = [], numbers = []
      for (let i = first; i < last; i++) {
        const row = el('div', i + 1 === this.wrong ? { className: 'bad' } : {})
        readLine(this.lines[i], this.kind, this.open[i], (text, colour) => row.append(colour ? el('span', { className: colour }, text) : text))
        if (i + 1 === this.wrong) row.append(el('em', {}, this.what))
        if (!this.lines[i] && i + 1 !== this.wrong) row.append('\n')
        rows.push(row)
        numbers.push(el('div', i + 1 === this.wrong ? { className: 'bad' } : {}, `${i + 1}`))
      }
      layer.replaceChildren(...rows)
      $('gutter').replaceChildren(...numbers)
      $('gutter').style.width = `${String(this.lines.length).length + 2.5}ch`
    }
    const y = first * LINE - code.scrollTop
    layer.style.transform = `translate(${-code.scrollLeft}px, ${y}px)`
    $('gutter').style.transform = `translateY(${y}px)`
  },

  /// Marks the line of a mistake, if it is in the file that is shown.
  mark(m) {
    const here = m && m.line && m.name === files.now?.name
    const line = here ? m.line : 0, what = here ? m.what : ''
    if (line === this.wrong && what === this.what) return
    Object.assign(this, { wrong: line, what })
    this.show(true)
  },
}
code.addEventListener('scroll', () => colours.show())
new ResizeObserver(() => colours.show()).observe(code)

// ---- writing

code.addEventListener('input', () => {
  const f = files.now
  if (!f) return
  f.text = code.value
  colours.read()
  showSaved()
})

/// Writes over what is selected, so that the browser can undo it.
function write(text) {
  if (!document.execCommand('insertText', false, text)) { code.setRangeText(text, code.selectionStart, code.selectionEnd, 'end'); code.dispatchEvent(new Event('input')) }
}

/// Changes every line that is touched by the selection.
function writeLines(change) {
  const { value, selectionStart: a, selectionEnd: b } = code
  const from = value.lastIndexOf('\n', a - 1) + 1, end = value.indexOf('\n', Math.max(b - (b > a && value[b - 1] === '\n' ? 1 : 0), a)), to = end < 0 ? value.length : end
  const old = value.slice(from, to).split('\n'), fresh = change(old)
  code.setSelectionRange(from, to)
  write(fresh.join('\n'))
  if (a === b) { const at = Math.max(a + fresh[0].length - old[0].length, from); code.setSelectionRange(at, at) } else code.setSelectionRange(from, from + fresh.join('\n').length)
}

const indented = (l) => (l ? `    ${l}` : l)
const outdented = (l) => l.replace(/^ {1,4}|^\t/, '')

code.addEventListener('keydown', (e) => {
  if (e.isComposing) return
  const { value, selectionStart: a, selectionEnd: b } = code
  const ctrl = e.ctrlKey || e.metaKey
  if (e.key === 'Escape') code.blur()
  else if (e.key === 'Tab' && !ctrl && !e.altKey) {
    e.preventDefault()
    if (e.shiftKey) writeLines((l) => l.map(outdented)); else if (a !== b && value.slice(a, b).includes('\n')) writeLines((l) => l.map(indented)); else write(' '.repeat(4 - ((a - value.lastIndexOf('\n', a - 1) - 1) % 4)))
  } else if (e.key === 'Enter' && !ctrl && !e.altKey) {
    e.preventDefault()
    // The next line begins below this one, and further in after an opening bracket.
    const space = value.slice(value.lastIndexOf('\n', a - 1) + 1, a).match(/^[ \t]*/)[0], opened = '{[('.includes(value[a - 1] || ' ')
    write(`\n${space}${opened ? '    ' : ''}`)
    if (opened && '}])'.includes(value[b] || ' ')) { const at = code.selectionStart; write(`\n${space}`); code.setSelectionRange(at, at) }
  } else if (ctrl && e.key === '/') {
    e.preventDefault()
    if (['blood', 'glsl'].includes(colours.kind)) writeLines((l) => { const off = l.every((x) => !x.trim() || /^\s*\/\//.test(x)); return l.map((x) => (!x.trim() ? x : off ? x.replace(/^(\s*)\/\/ ?/, '$1') : x.replace(/^(\s*)/, '$1// '))) })
  }
})

/// The mistake below the text, when it is in one of these files.
function showWrong(m) {
  const box = $('wrong'), here = m?.name && m.line
  box.hidden = !here
  if (here) {
    box.textContent = `${m.name}, line ${m.line}: ${m.what}`
    box.onclick = () => showFile(m.name, m.line)
  }
  colours.mark(here ? m : null)
}
