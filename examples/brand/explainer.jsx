// The silent explainer in the README: one idea at a time, each with one picture that proves it.
// `film(layout)` places the same parts on a wide or a tall picture; explainer-mobile.jsx is the tall one.
import { Hatched, Headline, Label, Mono, Rough, box, carve, chance, clamp, drip, edge, ink, labelWidth, letters, lettersWidth, pool, ramp, runner, torn, wet } from './blood.js'
import { clearly, races, redraw, seconds } from './numbers.js'

const STARTS = [0, 4.6, 9.8, 15.2, 20.2], END = 26.4, POURS = [4.6, 15.2, END]
const STRIDES = 4.9 // from one side of the small screen to the other

/** Text in several colours: [words, colour] pairs. */
const Code = ({ x, y, parts, size = 22 }) => {
  let at = x
  return parts.map(([words, fill]) => { const from = at; at += words.length * size * 0.6; return <Mono words={words} x={from} y={y} size={size} fill={fill} /> })
}
const Fade = ({ show, children }) => <g opacity={show}>{children}</g>

// The through line: a wet runner on a small screen. `at` is how far across it has come, 0 to 1.
const Screen = ({ x, y, width, at = 0.5, size, step, t, drips = 0 }) => {
  const high = width * 9 / 16, ground = y + high * 0.87, cx = x + width * (0.16 + 0.68 * at), p = pool(x, y - 40, width, high + 60, 2.5)
  runner(p, cx, ground, size, step)
  for (const [off, late] of drips > 0 ? [[-0.05, 0], [0.13, 1.1]] : []) {
    const from = edge(p, cx + off * size, y, y + high * 0.75)
    if (from) drip(p, cx + off * size, from - 3, (t + late) % 2.4, { r: 4.5 * drips, long: 16, letsGo: 1.5, floor: ground - 4 })
  }
  // Marks on the ground, so that running on the spot still goes somewhere.
  const marks = Array.from({ length: 7 }, (_, n) => ((n + 0.5) / 7 - step * 0.3 % 1 + 1) % 1).map((u) => x + width * (0.05 + 0.86 * u))
  return (
    <g>
      <rect x={x} y={y} width={width} height={high} fill={ink.panel} stroke={ink.line} stroke-width="2" />
      <path d={`M${x + width * 0.05} ${ground + 2}H${x + width * 0.95}`} stroke={ink.line} stroke-width="2" />
      {marks.map((m) => <rect x={m} y={ground + 9} width={width * 0.04} height="2" fill={ink.line} />)}
      {wet(p, { soft: Math.max(size * 0.07, 5), dots: 4 })}
    </g>
  )
}
const Editor = ({ x, y, width, size, value, caret, hot = 0 }) => {
  const key = ink.light, plain = ink.text, dim = ink.quiet, em = size * 0.6, left = x + size * 1.1, line = (n) => y + size * (2.1 + 1.6 * n), at = left + 9 * em
  return (
    <g>
      <rect x={x} y={y} width={width} height={size * 9.6} fill={ink.panel} />
      <Code x={left} y={line(0)} size={size} parts={[['render', plain], [': (', dim], ['frame', key], [') => (', dim]]} />
      <Code x={left} y={line(1)} size={size} parts={[['  <', dim], ['Runner', plain]]} />
      <Code x={left} y={line(2)} size={size} parts={[['    step={', dim], ['frame', key], ['.index / 24}', dim]]} />
      {hot > 0 ? <path d={torn(at - 6, line(3) - size * 0.95, em * 5 + 12, size * 1.3, 5, 2.4)} fill={ink.blood} opacity={hot} /> : null}
      <Code x={left} y={line(3)} size={size} parts={[['    size=', dim], [`"${value}"`, hot > 0.5 ? ink.ground : ink.sand], [' />', dim]]} />
      {caret ? <rect x={at + em * (1 + value.length)} y={line(3) - size * 0.86} width="3" height={size * 1.1} fill={ink.text} /> : null}
      <Code x={left} y={line(4)} size={size} parts={[[')', dim]]} />
    </g>
  )
}

export const film = ({ W, H, titles, size, text, caption, step, row, code, pieces, race, end }) => {
  const MID = W / 2
  const Title = ({ lines, t }) => <Fade show={ramp(t, 0, 0.3)}>{lines.map((words, n) => <Headline words={words} x={MID} y={size * (1.64 + 1.2 * n) + 10 * (1 - ramp(t, 0, 0.3))} size={size} anchor="middle" />)}</Fade>
  // A '|' in the words is a line break on tall pictures.
  const Caption = ({ words, t, from = 0.6, line = 0 }) => {
    const lines = step ? words.split('|') : [words.replace('|', ' ')]
    return <Fade show={ramp(t, from, from + 0.4)}>{lines.map((s, n) => <Mono words={s} x={MID} y={caption + (line * (step ? 2 : 1) + n) * text * 1.45} size={text} anchor="middle" />)}</Fade>
  }

  const Row = ({ t }) => {
    const play = clamp((t - 0.5) / 3.2), { screen, y, across, wide, gap } = row, high = wide * 9 / 16
    const left = (W - across * wide - (across - 1) * gap) / 2, rows = 8 / across, p = pool(left - 8, y - 8, W - 2 * left + 16, rows * (high + 34), 2.5), hole = pool(left - 8, y - 8, W - 2 * left + 16, rows * (high + 34), 2.5)
    const frames = Array.from({ length: 8 }, (_, n) => ({ u: (n + 0.5) / 8, x: left + n % across * (wide + gap), top: y + Math.floor(n / across) * (high + 34) }))
    for (const { u, x, top } of frames) {
      const on = ramp(play, u, u + 0.03)
      if (on <= 0) continue
      box(p, x, top, wide * on, high, 4, 1)
      if (on > 0.9) runner(hole, x + wide * (0.2 + 0.6 * u), top + high * 0.92, high * 0.84, u * STRIDES)
    }
    carve(p, hole)
    return (
      <>
        <Screen {...screen} at={play} size={screen.width * 0.4} step={play * STRIDES} t={t} />
        {frames.map(({ x, top }) => <Hatched x={x} y={top} width={wide} height={high} />)}
        {wet(p, { soft: 7, dots: 4 })}
        {Array.from({ length: rows }, (_, n) => <Rough x={left} y={y + n * (high + 34) + high + 12} width={across * (wide + gap) - gap} seed={n + 1} show={clamp(play * rows - n)} />)}
        <Caption t={t} words="show 30 of them each second,|and it moves." />
      </>
    )
  }

  const Call = ({ t }) => {
    const count = clamp(Math.floor((t - 0.9) / 0.5), 0, 7), number = count * 3, { arrow, big } = code
    return (
      <>
        <Editor {...code.editor} value="120" />
        <Screen {...code.screen} size={code.screen.width * 3 / 16} step={number / 24} t={t} />
        <Label words={`FRAME ${number}`} x={arrow.from} y={arrow.y} size={big} seed={count + 2} />
        <Rough x={arrow.from + big * 5.7} y={arrow.y - 12} width={arrow.to - arrow.from - big * 5.7 - 44} thick={6} seed={3} show={ramp(t, 0.5, 0.9)} />
        <path d={`M${arrow.to - 44} ${arrow.y - 26}l26 17l-26 17Z`} fill={ink.blood} opacity={ramp(t, 0.8, 0.95)} />
        <Mono words={`picture ${number}`} x={arrow.to} y={arrow.y} size={big} />
        <Caption t={t} words="a frame number goes in.|a picture comes out." />
      </>
    )
  }

  const Change = ({ t }) => {
    const value = t < 0.8 ? '120' : t < 0.95 ? '12' : t < 1.1 ? '1' : t < 1.3 ? '' : t < 1.45 ? '2' : t < 1.6 ? '24' : '240', SAVED = 2.2, { run } = code
    // The picture follows as late as it does in the program.
    const drawn = ramp(t, SAVED + redraw, SAVED + redraw + 0.25), over = drawn + 0.1 * Math.sin(Math.PI * clamp((t - SAVED - redraw) / 0.6)) * (1 - ramp(t, 2.8, 3.2))
    const words = 'bf.exe preview runner.jsx'
    return (
      <>
        <Editor {...code.editor} value={value} caret={t > 0.4 && t < 2} hot={ramp(t, SAVED - 0.1, SAVED)} />
        <Screen {...code.screen} size={code.screen.width * 3 / 16 * (1 + over)} step={(t + 5) * 1.25} t={t} drips={drawn} />
        <rect x={run.x} y={run.y} width={W - 2 * run.x} height={62} fill={ink.panel} />
        <Code x={run.x + 22} y={run.y + 40} size={run.size} parts={[['> ', ink.light], [words, ink.text]]} />
        <Label words="SAVED" x={run.done[0]} y={run.done[1]} size={26} seed={7} show={ramp(t, SAVED, SAVED + 0.12)} />
        <Caption t={t} from={2.9} words={`a new still takes about ${redraw} s.|no build step.`} />
      </>
    )
  }

  const Pieces = ({ t }) => {
    const { left, wide, top, down, high } = pieces, part = wide / 8, close = ramp(t, 3.3, 3.8), joined = top + down * 1.25
    const p = pool(0, top - 24, W, down * 4 + 24, 4)
    const parts = Array.from({ length: 8 }, (_, n) => {
      const lane = n % 4, turn = (n - lane) / 4
      return { n, y: top + lane * down, done: clamp((t - 0.7 - turn * 1.15 - lane * 0.09) / (0.95 + 0.15 * chance(n))) }
    })
    for (const { n, y, done } of parts) {
      if (done > 0) box(p, left + n * part + 3 * (1 - close) - (left + wide / 2 - MID) * close, y + (joined - y) * close, (part - 6 * (1 - close)) * done, high, 6, 3)
    }
    return (
      <>
        {parts.map(({ n, y }) => (
          <Fade show={1 - close}>
            {n < 4 ? <Mono words={`worker ${n + 1}`} x={pieces.x} y={y + high * 0.65} size={pieces.text} fill={ink.quiet} /> : null}
            <Hatched x={left + n * part + 3} y={y} width={part - 6} height={high} />
          </Fade>
        ))}
        {wet(p, { soft: 12, ripple: (x, y) => 1.2 * Math.sin(x * 0.05 + y * 0.04 + t * 3) })}
        <Fade show={close}><Label words="FILM.MP4" x={MID - 88} y={joined + high + 58} size={34} seed={4} show={close} /></Fade>
        <Caption t={t} words="several workers draw frames|at the same time." />
        <Caption t={t} from={3.3} line={1} words="one encoder puts them in order,|and that is the film." />
      </>
    )
  }

  const Race = ({ t }) => {
    const { small, x, names, second, high, gap, groups, notes } = race
    const p = pool(x - 12, groups[0].y - 12, Math.max(races.gpu.ours, races.processor.ours) * second + 40, groups[1].y - groups[0].y + high + 50, 3)
    const drawn = groups.map(({ words, y, times, from, long }) => {
      const clock = clamp((t - from) / long) * Math.max(times.ours, times.theirs), over = t > from + long
      const bar = (mine, top) => {
        const whole = mine ? times.ours : times.theirs, now = Math.min(clock, whole), end = x + now * second, first = clearly(whole, mine ? times.theirs : times.ours)
        if (mine && now > 0.2) box(p, x, top, now * second, high, 6)
        const shown = now === whole ? seconds(whole) : `${now.toFixed(1)} s`, size = high * 0.8
        return (
          <g>
            <Mono words={mine ? 'bloodyframes' : 'fframes'} x={names} y={top + high * 0.5 + small * 0.36} size={small} fill={mine ? ink.light : ink.quiet} />
            {!mine && now > 0.2 ? <Hatched x={x} y={top} width={now * second} height={high} line={ink.line} /> : null}
            <Headline words={shown} x={end + 14} y={top + (high + size) / 2} size={size} fill={first || !over ? ink.text : ink.quiet} />
            {first && over ? <Label words="FASTER" x={end + 34 + lettersWidth(shown, size)} y={top + high * 0.5 + 8} size={small} seed={top} show={ramp(t, from + long, from + long + 0.15)} fill={mine ? ink.blood : ink.text} /> : null}
          </g>
        )
      }
      return <g opacity={ramp(t, from - 0.4, from - 0.1)}><Mono words={words} x={names} y={y - 14} size={text * 0.92} />{bar(true, y)}{bar(false, y + high + gap)}</g>
    })
    return (
      <>
        {notes.map(([words, y]) => <Mono words={words} x={MID} y={y} size={text * 0.85} fill={ink.quiet} anchor="middle" />)}
        {drawn}
        {wet(p, { soft: 11, ripple: (a, b) => 1.5 * Math.sin(a * 0.05 + b * 0.05 + t * 3) })}
        <Caption t={t} from={4.1} words="the same film, the same PC.|seven rounds, seven wins." />
      </>
    )
  }

  const End = ({ t }) => {
    const { lines, high, top, leading } = end, p = pool(0, top - high - 40, W, H - top + high + 60, 3)
    // The last thing it does is let go: letter after letter, faster and faster.
    const dry = ramp(t, 2.7, 3.2), leave = 1 - ramp(t, 3.1, 3.4), gone = (n) => Math.max(0, t - 3.2 - 0.035 * n) ** 2 * 1900
    lines.forEach((words, n) => letters(p, words, (W - lettersWidth(words, high, 3)) / 2, top + n * leading, high, { spacing: 3, drop: gone }))
    const last = lines.length - 1, wide = lettersWidth(lines[last], high, 3), foot = top + last * leading
    for (let n = 0; n < 9 && dry < 1; n++) {
      drip(p, (W - wide) / 2 + 22 + n * wide / 9 + 8 * chance(n), foot - 5, (t + 0.6 + 3 * chance(n + 5)) % 3.6, { r: (6 + 2 * chance(n + 1)) * (1 - dry), long: (26 + 26 * chance(n + 2)) * (1 - dry) + 4, letsGo: 2, floor: foot + 130 })
    }
    return (
      <>
        <Fade show={leave}>{end.notes.map(([words, y, fill]) => <Mono words={words} x={MID} y={y} size={text * 1.05} fill={fill} anchor="middle" />)}</Fade>
        {wet(p, { soft: 13, ripple: (a, b) => 2 * Math.sin(a * 0.045 + b * 0.012 + t) * Math.sin(b * 0.03 + a * 0.01 - t * 1.6) })}
      </>
    )
  }

  // A sheet of blood that runs down over the picture. The scene behind it changes while it covers everything.
  const Pour = ({ t }) => {
    const p = pool(-10, -10, W + 20, H + 20, 5), far = H + 180
    const wave = (x, seed) => { const u = x / 62 + 50, n = Math.floor(u), k = ramp(u - n, 0, 1); return chance(n + seed) * (1 - k) + chance(n + 1 + seed) * k }
    const front = (t + 0.5) / 0.5 * far, back = (t - 0.01) / 0.55 * far
    for (let col = 0; col < p.across; col++) {
      const x = p.x + col * p.cell, low = front - 170 * wave(x, 3), high = back - 170 * wave(x, 90)
      for (let row = 0; row < p.down; row++) { const y = p.y + row * p.cell; p.depth[row * p.across + col] = Math.min(low - y, y - high) * 0.5 }
    }
    return wet(p, { soft: 16, dots: 7, ripple: (x, y) => 7 * Math.sin(x * 0.034 + 1.5 * Math.sin(y * 0.011 - t * 5)) + 4 * Math.sin(x * 0.071 + 2 * Math.sin(y * 0.016 - t * 6 + 1)) })
  }

  const parts = [Row, Call, Change, Pieces, Race]
  return {
    fps: 20, width: W, height: H, duration: 30, background: ink.ground,
    render: (frame) => {
      const t = frame.seconds, now = STARTS.filter((at) => t >= at).length - 1, since = t - STARTS[now], Part = parts[now]
      const pour = POURS.find((at) => t > at - 0.5 && t < at + 0.62)
      return (
        <>
          {t >= END ? <End t={t - END} /> : <><Title lines={titles[now]} t={now === 0 ? 1 : since} /><Part t={since} /></>}
          {pour ? <Pour t={t - pour} /> : null}
        </>
      )
    },
  }
}

export default film({
  W: 960, H: 540, size: 56, text: 26, caption: 474,
  titles: [['A VIDEO IS A ROW OF PICTURES'], ['YOU WRITE ONE FUNCTION'], ['SAVE IT. SEE IT.'], ['MANY FRAMES AT ONCE'], ['FASTER THAN FFRAMES']],
  row: { screen: { x: 300, y: 118, width: 360 }, y: 350, across: 8, wide: 106, gap: 6 },
  code: {
    editor: { x: 48, y: 132, width: 500, size: 23 }, screen: { x: 576, y: 132, width: 336 },
    arrow: { from: 70, to: 626, y: 410 }, big: 34, run: { x: 48, y: 366, size: 26, done: [800, 406] },
  },
  pieces: { text: 22, x: 48, left: 190, wide: 728, top: 130, down: 66, high: 52 },
  race: {
    small: 22, names: 48, x: 222, second: 34, high: 38, gap: 8, notes: [['seconds to export. middle of seven runs, busy PC, RTX 3070', 128]],
    groups: [{ words: 'a real film, encoded on the graphics card', y: 188, times: races.gpu, from: 0.7, long: 1.2 }, { words: 'the same film, encoded with x264', y: 332, times: races.processor, from: 2.3, long: 1.6 }],
  },
  end: { lines: ['BLOODYFRAMES'], high: 118, top: 250, leading: 0, notes: [['videos from code. a rewrite of fframes, in Blood.', 410, ink.text], ['early work. Windows first. MIT licence.', 456, ink.quiet]] },
})
