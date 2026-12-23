// Captions: WebVTT, SRT and timed words in JSON, laid out once and drawn with the spoken word marked.
import { ask, h, loadText, only, uniqueId } from 'bloodyframes'

const wrong = (path, message) => { throw new TypeError(`Captions, ${path}: ${message}`) }
const cueFields = ['start', 'end', 'text', 'words', 'id', 'speaker', 'metadata']
const wordFields = ['text', 'start', 'end', 'id', 'space_before', 'spaceBefore', 'metadata']

const interval = ({ start, end }, path, instant) => {
  for (const [name, v] of [['start', start], ['end', end]]) if (!Number.isFinite(v) || v < 0) wrong(`${path}.${name}`, `${v} is not a number of seconds from 0 up`)
  if (end < start || (end === start && !instant)) wrong(`${path}.end`, 'the end must come after the start')
}
const text = (v, path) => { if (typeof v !== 'string') wrong(path, 'must be text') }
const label = (id, seen, path) => {
  if (id == null) return
  text(id, path)
  if (!id.trim()) wrong(path, 'must not be blank')
  if (seen?.has(id)) wrong(path, `"${id}" is used twice`)
  seen?.add(id)
}
const metadataOf = (m, path) => {
  if (m === undefined) return {}
  if (m === null || typeof m !== 'object' || Array.isArray(m)) wrong(path, 'must be an object')
  return m
}
const known = (o, allowed, path) => {
  if (o === null || typeof o !== 'object' || Array.isArray(o)) wrong(path, 'must be an object')
  only(o, allowed, `Captions, ${path}`)
}

const seconds = (stamp, where) => {
  const m = /^(?:(\d{2,}):)?([0-5]\d):([0-5]\d)[.,](\d{3})$/.exec(stamp)
  if (!m) wrong(where, `"${stamp}" is not a time like 00:01.200`)
  return ((+(m[1] ?? 0) * 60 + +m[2]) * 60 + +m[3]) + +m[4] / 1000
}
// "00:01.000 --> 00:02.000 align:end"
const timing = (line, where) => {
  const m = /^[ \t\f]*(\S+?)[ \t\f]*-->[ \t\f]*(\S+)(.*)$/.exec(line)
  if (!m) wrong(where, 'expected a time like 00:01.000 --> 00:02.000')
  return { start: seconds(m[1], where), end: seconds(m[2], where), rest: m[3] }
}
// Runs of lines without a blank one between them, with the line number each starts at.
const blocks = (lines, from) => {
  const out = []
  let now = null
  lines.forEach((line, n) => {
    if (n < from) return
    if (line === '') { now = null; return }
    if (!now) out.push(now = { at: n + 1, lines: [] })
    now.lines.push(line)
  })
  return out
}
const settingsOf = (rest) => {
  const pick = (pattern) => pattern.exec(rest)?.[1]
  const percent = (v) => v === undefined ? undefined : +v
  const line = /line:(\d+)(%?)/.exec(rest)
  const s = { vertical: pick(/vertical:(rl|lr)/), line: line && { value: +line[1], percent: line[2] === '%' }, position: percent(pick(/position:(\d+)%/)), size: percent(pick(/size:(\d+)%/)), align: pick(/align:(start|middle|center|end)/) }
  return Object.values(s).some((v) => v != null) ? s : null
}

const fromVtt = (source) => {
  const lines = source.split(/\r\n|\n|\r/)
  if (!/^WEBVTT([ \t]|$)/.test(lines[0])) wrong('line 1', 'a WebVTT file starts with WEBVTT')
  const slugs = {}, cues = [], styles = []
  let from = 1
  for (; from < lines.length && !lines[from].includes('-->'); from++) {
    if (lines[from] === '') { from++; break }
    const at = lines[from].indexOf(':')
    if (at > 0) slugs[lines[from].slice(0, at)] = lines[from].slice(at + 1).trimStart()
  }
  let note = null
  for (const block of blocks(lines, from)) {
    const timed = block.lines.findIndex((l) => l.includes('-->'))
    if (timed < 0 && /^NOTE([ \t]|$)/.test(block.lines[0])) { note = block.lines.join('\n').slice(4).trim(); continue }
    if (timed < 0 && /^(STYLE|REGION)[ \t]*$/.test(block.lines[0])) { styles.push(block.lines.slice(1).join('\n')); continue }
    const where = `line ${block.at + Math.max(0, timed)}`
    if (timed < 0 || timed > 1) wrong(where, 'expected a time like 00:01.000 --> 00:02.000')
    const { start, end, rest } = timing(block.lines[timed], where)
    if (end < start) wrong(where, 'the end must come after the start')
    const said = block.lines.slice(timed + 1).join('\n')
    if (said.trim()) cues.push({ start, end, text: said, name: timed ? block.lines[0] : null, note, settings: settingsOf(rest) })
    note = null
  }
  return Object.assign(new CaptionTrack(cues, true), { slugs, style: styles.join('\n') || null })
}

const fromSrt = (source) => {
  const cues = blocks(source.split(/\r\n|\n|\r/).map((l) => l.trim() === '' ? '' : l), 0).map((block) => {
    const timed = block.lines.findIndex((l) => l.includes('-->')), where = `line ${block.at + Math.max(0, timed)}`
    if (timed < 0 || timed > 1) wrong(where, 'expected a time like 00:00:01,000 --> 00:00:02,000')
    const { start, end } = timing(block.lines[timed], where)
    // SRT has no rules for markup; these tags are what players understand.
    const said = block.lines.slice(timed + 1).join('\n').replace(/<\/?(b|i|u|s|font)\b[^>]*>|\{\\[^}]*\}/gi, '')
    return { start, end, text: said, name: timed ? block.lines[0].trim() : null }
  }).filter((c) => c.text.trim() && c.end > c.start)
  return new CaptionTrack(cues.sort((a, b) => a.start - b.start))
}

/** One phrase on screen from `start` until just before `end`, with `text`, or with `words` that have times of their own. */
class Cue {
  constructor(given, path, vtt) {
    const { name = null, note = null, settings = null, ...cue } = given
    known(cue, cueFields, path)
    interval(cue, path, vtt)
    label(cue.speaker, null, `${path}.speaker`)
    if (cue.text !== undefined) text(cue.text, `${path}.text`)
    if (cue.words !== undefined && !Array.isArray(cue.words)) wrong(`${path}.words`, 'must be a list')
    const words = cue.words ?? []
    if (words.length ? cue.text : !cue.text?.trim()) wrong(path, words.length ? 'give either text or words, not both' : 'give some text, or a list of words')
    const seen = new Set()
    let before = cue.start
    this.words = words.map((w, n) => {
      const at = `${path}.words[${n}]`
      known(w, wordFields, at)
      text(w.text, `${at}.text`)
      if (!w.text.trim()) wrong(`${at}.text`, 'must not be blank')
      interval(w, at, false)
      if (w.start < cue.start || w.end > cue.end) wrong(at, 'the word must lie inside its cue')
      if (w.start < before) wrong(`${at}.start`, 'words must be in order and not overlap')
      label(w.id, seen, `${at}.id`)
      before = w.end
      return { text: w.text, start: w.start, end: w.end, id: w.id ?? null, spaceBefore: w.space_before ?? w.spaceBefore ?? true, metadata: metadataOf(w.metadata, `${at}.metadata`) }
    })
    Object.assign(this, { start: cue.start, end: cue.end, text: cue.text ?? '', id: cue.id ?? null, speaker: cue.speaker ?? null, metadata: metadataOf(cue.metadata, `${path}.metadata`), name, note, settings })
    /** The whole phrase. */
    this.phrase = this.words.length ? this.words.map((w, n) => (n && w.spaceBefore ? ' ' : '') + w.text).join('') : this.text
  }
}

/**
 * Timed words to phrases. A phrase ends after a sentence, before a pause of `maxGap` seconds, and when it would get longer than
 * `maxWords`, `maxChars` or `maxSeconds`. `hold` keeps it on screen for up to that long after its last word.
 */
export const groupWords = (words, options = {}) => {
  only(options, ['maxWords', 'maxChars', 'maxGap', 'maxSeconds', 'hold'], 'groupWords')
  const { maxWords = 7, maxChars = 42, maxGap = 0.6, maxSeconds = 5, hold = 0 } = options
  const cues = []
  let now = null, chars = 0
  for (const w of words) {
    const last = now?.words[now.words.length - 1], glued = w.spaceBefore === false || w.space_before === false
    const full = last && !glued && (now.words.length >= maxWords || chars + 1 + w.text.length > maxChars || w.end - now.start > maxSeconds || /[.!?…。！？]["'”’)]*$/.test(last.text))
    if (!last || full || w.start - last.end > maxGap) { cues.push(now = { start: w.start, end: w.end, words: [] }); chars = 0 }
    chars += w.text.length + (now.words.length && !glued ? 1 : 0)
    now.words.push(w)
    now.end = w.end
  }
  cues.forEach((c, n) => { c.end = Math.max(c.end, Math.min(c.end + hold, cues[n + 1]?.start ?? Infinity)) })
  return cues
}

// Word lists from transcribers write `word` for `text`, put the space inside the word and may give a word no length.
const heard = (list, path) => {
  if (!Array.isArray(list)) wrong(path, 'must be a list')
  const spaced = list.some((w) => /^\s/.test(w?.text ?? w?.word ?? ''))
  let before = 0
  return list.map((w, n) => {
    const said = w?.text ?? w?.word
    text(said, `${path}[${n}].text`)
    if (!Number.isFinite(w.start) || !Number.isFinite(w.end)) wrong(`${path}[${n}]`, 'needs a start and an end in seconds')
    const start = Math.max(before, w.start), end = Math.max(start + 0.001, w.end)
    before = end
    return { text: said.trim(), start, end, spaceBefore: w.space_before ?? w.spaceBefore ?? (n === 0 || !spaced || /^\s/.test(said)), metadata: w.metadata }
  }).filter((w) => w.text)
}

/** Cues in order of their start. They may overlap: two people talking. */
export class CaptionTrack {
  constructor(cues, vtt = false) {
    if (!Array.isArray(cues)) wrong('cues', 'must be a list')
    const ids = new Set()
    let before = 0
    this.cues = cues.map((given, n) => {
      const cue = new Cue(given, `cues[${n}]`, vtt)
      if (cue.start < before) wrong(`cues[${n}].start`, 'cues must be in the order they start')
      before = cue.start
      label(cue.id, ids, `cues[${n}].id`)
      return cue
    })
  }
  /** WebVTT, SRT or JSON, recognised by its content. `grouping` is for JSON that is only a list of words: see groupWords. */
  static parse(source, grouping) {
    const s = source.replace(/^\s*\ufeff?\s*/, '')
    if (s.startsWith('WEBVTT')) return fromVtt(s)
    if (s.startsWith('{') || s.startsWith('[')) {
      let data
      try { data = JSON.parse(s) } catch (e) { wrong('JSON', e.message) }
      if (data.cues) { known(data, ['cues'], 'the file'); return new CaptionTrack(data.cues) }
      if (Array.isArray(data)) return CaptionTrack.fromWords(data, grouping)
      if (data.words) return CaptionTrack.fromWords(data.words, grouping)
      if (data.segments) return CaptionTrack.fromWords(data.segments.flatMap((x) => x.words ?? wrong('segments', 'have no words: transcribe with word timestamps')), grouping)
      wrong('JSON', 'needs "cues", or a list of words')
    }
    if (/^(\d+[ \t]*(\r\n|\n|\r))?[ \t]*[\d:,.]+[ \t]*-->/.test(s)) return fromSrt(s)
    return wrong('the file', 'is not WebVTT, SRT or JSON captions')
  }
  static fromWords(words, grouping) { return new CaptionTrack(groupWords(heard(words, 'words'), grouping)) }
  /** The cues on screen at `seconds`, with their place in the track. */
  activeCues(seconds) { return this.cues.map((cue, index) => ({ cue, index })).filter(({ cue }) => cue.start <= seconds && seconds < cue.end) }
  cueAt(milliseconds) { return this.cues.findLast((c) => c.start <= milliseconds / 1000 && milliseconds / 1000 <= c.end) ?? null }
}

const loaded = new Map()
/** A caption file in `media/`. Read once. */
export const loadCaptions = (name, grouping) => {
  const key = `${name}\n${JSON.stringify(grouping)}`
  if (!loaded.has(key)) {
    try { loaded.set(key, CaptionTrack.parse(loadText(name), grouping)) } catch (e) { e.message = `media/${name}: ${e.message}`; throw e }
  }
  return loaded.get(key)
}

export class CaptionRect { constructor(x, y, width, height) { Object.assign(this, { x, y, width, height }) } }
/** Highlight: the whole phrase, each word in the colour of its state. Word: only the word being said. Reveal: words appear when said. Karaoke: the word fills from left to right. */
export const CaptionMode = { Highlight: 'highlight', Word: 'word', Reveal: 'reveal', Karaoke: 'karaoke' }
/** Seconds of the scene, or of the whole film. */
export const CaptionClock = { Scene: 'scene', Global: 'global' }

const oneOf = (v, choices, what) => { if (!Object.values(choices).includes(v)) throw new TypeError(`${v} is not a ${what}. Use ${Object.keys(choices).map((k) => `${what}.${k}`).join(', ')}`); return v }

/** What a drawing function gets for one word. 0,0 is the top left corner of the word. */
class WordScope {
  #captions
  #id = uniqueId('caption')
  constructor(captions, word, frame, time) {
    this.#captions = captions
    this.word = { ...word, rect: { ...word.rect, x: 0, y: 0 } }
    Object.assign(this, { cueMetadata: word.cueMetadata, compositionRect: word.rect, frame, time, width: word.rect.width, height: word.rect.height, isActive: word.state === 'active' })
  }
  /** Seconds since the word began, or null for a phrase without word times. */
  get elapsed() { return this.word.start === null ? null : Math.max(0, this.time - this.word.start) }
  /** An id for <defs> that no other word has. */
  id(key) { return `${this.#id}-${String(key).replace(/[^\w-]/g, '_')}` }
  /** `content` inside the box of the word only. */
  clip(content) {
    const id = uniqueId('caption-clip')
    return [h('clipPath', { id }, h('rect', { x: 0, y: 0, width: this.width, height: this.height })), h('g', { 'clip-path': `url(#${id})` }, content)]
  }
  /** `content` seen only through the letters of the word. */
  maskText(content) {
    const id = uniqueId('caption-mask'), room = this.#captions.look.size
    return [
      h('mask', { id, maskUnits: 'userSpaceOnUse', x: -room, y: -room, width: this.width + room * 2, height: this.height + room * 2 }, this.#captions.letters(this.word, '#fff', false)),
      h('g', { mask: `url(#${id})` }, content),
    ]
  }
}

/** Draws a caption track. Make it once, at the top of the file or of the scene, and call render(frame) in every frame. */
export class Captions {
  #layout = null
  /** `track` is a CaptionTrack, or the name of a file in `media/`. The text sits at the bottom of `rect`: { x, y, width, height }. */
  constructor(track, rect) {
    this.source = track
    Object.assign(this, {
      look: { family: 'DM Sans', size: 64, weight: 600, lineHeight: 1.25 }, shape: CaptionMode.Highlight, time: CaptionClock.Scene,
      fills: { upcoming: '#aeb4c0', active: '#ffd166', spoken: '#ffffff' }, edge: { fill: '#000000', width: 3 }, box: null, bar: null,
    })
    this.bounds(rect)
  }
  static fromMedia(name, rect) { return new Captions(name, rect) }
  get track() { return typeof this.source === 'string' ? loadCaptions(this.source) : this.source }
  #set(change) { Object.assign(this, change); this.#layout = null; return this }
  font(family, size = this.look.size) { return this.#set({ look: { ...this.look, family, size } }) }
  fontWeight(weight) { return this.#set({ look: { ...this.look, weight } }) }
  lineHeight(lineHeight) { return this.#set({ look: { ...this.look, lineHeight } }) }
  bounds(rect) {
    if (!['x', 'y', 'width', 'height'].every((k) => Number.isFinite(rect?.[k]))) throw new TypeError('Captions need a rectangle to sit in: { x, y, width, height }')
    return this.#set({ rect })
  }
  mode(mode) { return this.#set({ shape: oneOf(mode, CaptionMode, 'CaptionMode') }) }
  clock(clock) { return this.#set({ time: oneOf(clock, CaptionClock, 'CaptionClock') }) }
  activeFill(fill) { return this.#set({ fills: { ...this.fills, active: fill } }) }
  upcomingFill(fill) { return this.#set({ fills: { ...this.fills, upcoming: fill } }) }
  spokenFill(fill) { return this.#set({ fills: { ...this.fills, spoken: fill } }) }
  /** A line around the letters, behind them. */
  outline(fill, width) { return this.#set({ edge: { fill, width } }) }
  /** A rounded box behind the word being said. */
  activeBackground(fill, padding) { return this.#set({ box: { fill, width: padding } }) }
  /** A bar under the word being said. */
  underline(fill, width) { return this.#set({ bar: { fill, width } }) }

  #single(cue) { return this.shape === CaptionMode.Word && cue.words.length > 0 }
  // Places every word of the track once, so nothing moves when another word is being said.
  #prepare() {
    const { family, size, weight, lineHeight } = this.look
    if (!(size > 0) || !(lineHeight >= 1)) throw new RangeError('Captions: the font size must be above 0 and the line height at least 1')
    const inset = Math.max(0, ...[this.edge, this.box, this.bar].map((s) => s?.width ?? 0))
    const inner = { x: this.rect.x + inset, y: this.rect.y + inset, width: this.rect.width - inset * 2, height: this.rect.height - inset * 2 }
    if (!(inner.width > 0 && inner.height > 0)) throw new RangeError('Captions: the rectangle has no room for text')
    const widths = new Map()
    const measure = (s) => { if (!widths.has(s)) widths.set(s, ask('text', { ask: 'width', family, size, weight, italic: false, stretch: 100, spacing: 0, text: s })); return widths.get(s) }
    const space = measure(' '), high = size * lineHeight
    const cues = this.track.cues.map((cue, n) => {
      const tokens = cue.words.length ? cue.words.map((w, index) => ({ text: w.text, index, space: w.spaceBefore }))
        : cue.text.split(/\r\n|\n|\r/).flatMap((line, l) => line.split(/\s+/).filter(Boolean).map((said, at) => ({ text: said, index: null, space: true, starts: l > 0 && at === 0 })))
      const lines = [{ words: [], width: 0 }]
      for (const token of tokens) {
        const width = measure(token.text)
        if (width > inner.width) wrong(`cues[${n}]`, `"${token.text}" is ${Math.ceil(width)} wide and the captions have ${Math.floor(inner.width)}. Make the rectangle wider or the font smaller`)
        let line = lines[lines.length - 1]
        const gap = line.words.length && token.space ? space : 0
        if (line.words.length && (token.starts || line.width + gap + width > inner.width)) lines.push(line = { words: [], width: 0 })
        const x = line.words.length ? line.width + gap : 0
        line.words.push({ token, x, width })
        line.width = x + width
      }
      const height = lines.length * high
      if ((this.#single(cue) ? high : height) > inner.height) wrong(`cues[${n}]`, `needs ${lines.length} lines and they do not fit. Make the rectangle higher or the font smaller`)
      return { height, words: lines.flatMap((line, l) => line.words.map((w) => ({ ...w, x: w.x + (inner.width - line.width) / 2, y: l * high }))) }
    })
    return { track: this.track, inner, high, cues }
  }
  /** The words on screen at `seconds` of the track and where they are, for a drawing of your own. */
  wordsAt(seconds) {
    const active = this.track.activeCues(seconds)
    if (!active.length) return []
    if (this.#layout?.track !== this.track) this.#layout = this.#prepare()
    const { inner, high, cues } = this.#layout, gap = this.look.size * 0.3
    const heightOf = ({ cue, index }) => this.#single(cue) ? high : cues[index].height
    const total = active.reduce((sum, a) => sum + heightOf(a), 0) + (active.length - 1) * gap
    if (total > inner.height) wrong(`cues[${active.map((a) => a.index)}]`, 'are on screen together and do not fit. Make the rectangle higher, or use separate Captions')
    let top = inner.y + inner.height - total
    const views = []
    for (const now of active) {
      const { cue, index } = now
      cues[index].words.forEach(({ token, x, y, width }, tokenIndex) => {
        const word = token.index === null ? null : cue.words[token.index]
        const state = !word || seconds >= word.end ? 'spoken' : seconds < word.start ? 'upcoming' : 'active'
        if (this.#single(cue) && state !== 'active') return
        const rect = this.#single(cue) ? { x: inner.x + (inner.width - width) / 2, y: top, width, height: high } : { x: inner.x + x, y: top + y, width, height: high }
        views.push({
          text: token.text, metadata: word?.metadata ?? {}, cueMetadata: cue.metadata, rect, state,
          progress: word ? Math.min(1, Math.max(0, (seconds - word.start) / (word.end - word.start))) : 1,
          cueIndex: index, tokenIndex, wordIndex: token.index, start: word?.start ?? null, end: word?.end ?? null,
        })
      })
      top += heightOf(now) + gap
    }
    return views
  }

  letters(word, fill, outlined) {
    const { family, size, weight } = this.look, edge = outlined ? this.edge : null
    return h('text', {
      x: word.rect.x, y: word.rect.y + size, 'font-family': family, 'font-size': size, 'font-weight': weight, fill,
      ...(edge?.width > 0 ? { stroke: edge.fill, 'stroke-width': edge.width, 'stroke-linejoin': 'round', 'paint-order': 'stroke fill' } : {}),
    }, word.text)
  }
  #draw(word) {
    const { width, height } = word.rect, size = this.look.size
    if (word.state !== 'active' || width <= 0) return this.letters(word, this.fills[word.state], true)
    const parts = []
    if (this.box) parts.push(h('rect', { x: -this.box.width, y: -this.box.width, width: width + this.box.width * 2, height: height + this.box.width * 2, rx: this.box.width, fill: this.box.fill }))
    if (this.shape === CaptionMode.Karaoke) {
      parts.push(this.letters(word, this.fills.upcoming, true))
      if (word.progress > 0) {
        const id = uniqueId('caption-karaoke')
        parts.push(h('clipPath', { id }, h('rect', { x: 0, y: -4, width: width * word.progress, height: height + 8 })), h('g', { 'clip-path': `url(#${id})` }, this.letters(word, this.fills.active, false)))
      }
    } else parts.push(this.letters(word, this.fills.active, true))
    if (this.bar?.width > 0) parts.push(h('rect', { x: 0, y: size + 2, width, height: this.bar.width, fill: this.bar.fill }))
    return parts
  }

  #now(frame) { return (this.time === CaptionClock.Global ? frame.globalIndex : frame.index) / frame.fps }
  /** The captions of this frame, as SVG. */
  render(frame) { return this.renderAt(this.#now(frame), frame) }
  /** The same at `seconds` of the track, when the sound starts later or plays faster. */
  renderAt(seconds, frame) { return this.renderAtWith(seconds, frame, (_, drawn) => drawn) }
  /** `draw(scope, drawn)` gives the SVG for each word on screen; `drawn` is what it would look like. */
  renderWith(frame, draw) { return this.renderAtWith(this.#now(frame), frame, draw) }
  renderAtWith(seconds, frame, draw) {
    return h('', {}, this.wordsAt(seconds).filter((w) => this.shape !== CaptionMode.Reveal || w.state !== 'upcoming').map((word) => {
      const scope = new WordScope(this, word, frame, seconds)
      return h('g', { transform: `translate(${word.rect.x} ${word.rect.y})` }, draw(scope, h('', {}, this.#draw(scope.word))))
    }))
  }
  /** The same for the word being said only. The others stay as they are. */
  highlightWith(frame, draw) { return this.highlightAtWith(this.#now(frame), frame, draw) }
  highlightAtWith(seconds, frame, draw) { return this.renderAtWith(seconds, frame, (scope, drawn) => scope.isActive ? draw(scope, drawn) : drawn) }
}
