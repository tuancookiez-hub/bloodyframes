// Turns JSX into calls to __h(), a name no scene will use for a height. Everything else passes through, and line numbers stay the same.
globalThis.__jsx = (src, file) => {
  let i = 0
  const fail = (msg) => { throw new SyntaxError(`${msg} (${file}:${src.slice(0, i).split('\n').length})`) }
  const word = /[\p{ID_Continue}$]/u
  const nameChar = /[\p{ID_Continue}$:.-]/u
  const lines = (s) => '\n'.repeat(s.split('\n').length - 1)
  const entities = { lt: '<', gt: '>', amp: '&', quot: '"', apos: "'", nbsp: '\u00a0' }
  const decode = (s) => s.replace(/&(#x[\da-f]+|#\d+|\w+);/gi, (all, e) =>
    e[0] !== '#' ? entities[e] ?? all : String.fromCodePoint(/^#x/i.test(e) ? parseInt(e.slice(2), 16) : +e.slice(1)))
  const space = () => {
    const from = i
    for (;;) {
      if (/\s/.test(src[i] ?? '')) i++
      else if (src.startsWith('//', i)) { while (i < src.length && src[i] !== '\n') i++ }
      else if (src.startsWith('/*', i)) { const end = src.indexOf('*/', i + 2); if (end < 0) fail('Comment is not closed'); i = end + 2 }
      else return src.slice(from, i)
    }
  }
  const quoted = () => {
    const from = i, q = src[i++]
    while (src[i] !== q) { if (i >= src.length || src[i] === '\n') fail('Text is not closed'); i += src[i] === '\\' ? 2 : 1 }
    i++
    return src.slice(from, i)
  }
  const template = () => {
    let out = src[i++]
    while (src[i] !== '`') {
      if (i >= src.length) fail('Template is not closed')
      if (src[i] === '\\') { out += src.slice(i, i + 2); i += 2 }
      else if (src.startsWith('${', i)) { i += 2; out += '${' + code(true) + '}'; i++ }
      else out += src[i++]
    }
    i++
    return out + '`'
  }
  const regex = () => {
    const from = i++
    for (let set = false; set || src[i] !== '/'; i++) {
      if (i >= src.length || src[i] === '\n') fail('Regular expression is not closed')
      if (src[i] === '\\') i++
      else if (src[i] === '[') set = true
      else if (src[i] === ']') set = false
    }
    i++
    while (word.test(src[i] ?? '')) i++
    return src.slice(from, i)
  }
  // Copies code up to the brace that closes it, or to the end of the file.
  const code = (nested) => {
    let out = '', depth = 0, value = false // value: the last token ended a value, so `/` divides and `<` compares
    while (i < src.length) {
      const ws = space()
      if (ws) { out += ws; continue }
      const c = src[i]
      if (c === undefined) break
      if (c === '"' || c === "'") { out += quoted(); value = true }
      else if (c === '`') { out += template(); value = true }
      else if (word.test(c)) {
        const from = i
        while (word.test(src[i] ?? '')) i++
        const w = src.slice(from, i)
        out += w
        value = !/^(return|typeof|case|do|else|in|of|void|delete|throw|new|await|yield|default|instanceof)$/.test(w)
      } else if (c === '/' && !value) { out += regex(); value = true }
      else if (c === '<' && !value && /[\p{ID_Start}>]/u.test(src[i + 1] ?? '')) { out += element(); value = true }
      else if ((c === '+' || c === '-') && src[i + 1] === c) { out += c + c; i += 2 }
      else {
        if (c === '{') depth++
        if (c === '}') { if (nested && depth === 0) return out; depth-- }
        out += c
        i++
        value = c === ')' || c === ']' || c === '}'
      }
    }
    if (nested) fail('A { is not closed')
    return out
  }
  const name = () => { const from = i; while (nameChar.test(src[i] ?? '')) i++; return src.slice(from, i) }
  const attributes = () => {
    const out = []
    for (;;) {
      const ws = lines(space())
      if (src[i] === '>' || src.startsWith('/>', i)) return `{${out.join(', ')}${ws}}`
      if (src[i] === '{') {
        i++
        space()
        if (!src.startsWith('...', i)) fail('Expected {...values}')
        out.push(ws + code(true))
        i++
        continue
      }
      const key = name()
      if (!key) fail(`Unexpected ${src[i] ?? 'end of file'} in a tag`)
      let value = 'true'
      space()
      if (src[i] === '=') {
        i++
        space()
        if (src[i] === '{') { i++; value = `(${code(true)})`; i++ }
        else if (src[i] === '"' || src[i] === "'") {
          const end = src.indexOf(src[i], i + 1)
          if (end < 0) fail('Text is not closed')
          const raw = src.slice(i + 1, end)
          value = JSON.stringify(decode(raw)) + lines(raw)
          i = end + 1
        } else fail(`Expected a value for ${key}`)
      }
      out.push(`${ws}${JSON.stringify(key)}: ${value}`)
    }
  }
  const text = (raw) => {
    const kept = raw.split('\n').map((l, n, all) => {
      if (n > 0) l = l.trimStart()
      if (n < all.length - 1) l = l.trimEnd()
      return l
    }).filter((l) => l !== '').join(' ')
    return kept ? JSON.stringify(decode(kept)) : ''
  }
  const element = () => {
    i++
    const tag = name()
    const attrs = tag ? attributes() : '{}'
    const callee = !tag ? '""' : /^[a-z]/.test(tag) && !tag.includes('.') ? JSON.stringify(tag) : tag
    if (src[i] === '/') { i += 2; return `__h(${callee}, ${attrs})` }
    if (src[i] !== '>') fail(`<${tag}> is not closed`)
    i++
    let out = `__h(${callee}, ${attrs}`
    for (;;) {
      const from = i
      while (i < src.length && src[i] !== '<' && src[i] !== '{') i++
      const raw = src.slice(from, i), t = text(raw)
      out += (t ? ', ' + t : '') + lines(raw)
      if (i >= src.length) fail(`<${tag}> has no closing tag`)
      if (src[i] === '{') {
        i++
        const inner = code(true)
        i++
        out += inner.replace(/\/\*[^]*?\*\/|\/\/.*/g, '').trim() ? `, (${inner}\n)`.replace(/\n\)$/, /\/\/.*$/.test(inner) ? '\n)' : ')') : lines(inner)
      } else if (src[i + 1] === '/') {
        i += 2
        const end = name()
        space()
        if (end !== tag) fail(`<${tag}> is closed by </${end}>`)
        if (src[i++] !== '>') fail(`</${end}> is not finished`)
        return out + ')'
      } else out += ', ' + element()
    }
  }
  return code(false)
}
