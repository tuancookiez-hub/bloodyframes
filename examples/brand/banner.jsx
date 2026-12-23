// The README banner. Eight seconds that end where they begin: letters bleed into empty frames, and each frame becomes one picture of a run.
import { Hatched, Label, Mono, Rough, ball, box, carve, chance, clamp, copy, drip, edge, ink, labelWidth, letters, level, pool, ramp, runner, wet } from './blood.js'

const LOOP = 8, HOLD = 5.4, TURN = 2 * Math.PI
const wrap = (t) => ((t % LOOP) + LOOP) % LOOP

export const banner = ({ width, height, lines, size, top, leading, strip, tagline, text }) => {
  const { count, x: left, y: stripTop, wide, high, gap } = strip
  const bottom = top + (lines.length - 1) * leading + size
  // The letters never move, so each worker melts them into a pool once and copies it for every frame.
  const still = pool(0, 0, width, stripTop + high, 3)
  lines.forEach((words, n) => letters(still, words, left - 6, top + n * leading + size, size, { spacing: size * 0.022 }))
  // The nearest letter foot to the middle of each frame.
  const hang = (x) => {
    for (let away = 0; away < wide; away += 3) {
      for (const at of [x - away, x + away]) if (edge(still, at, bottom - size * 0.08, bottom + 4) && edge(still, at - 7, bottom - size * 0.08, bottom + 4) && edge(still, at + 7, bottom - size * 0.08, bottom + 4)) return at
    }
    return x
  }
  const drops = Array.from({ length: count }, (_, n) => {
    const x = hang(left + n * (wide + gap) + wide / 2), long = size * (0.24 + 0.14 * chance(n + 3))
    return { x, long, lands: (n + 0.5) * LOOP / count, r: size * (0.05 + 0.014 * chance(n + 40)) }
  })
  const beads = Array.from({ length: count * 2 }, (_, n) => ({ x: hang(left + (n + 0.12) * (wide + gap) / 2), n })).filter((b) => drops.every((d) => Math.abs(d.x - b.x) > 24))

  const Picture = ({ n, age }) => {
    const x = left + n * (wide + gap), y = stripTop
    const full = age < HOLD ? ramp(age, 0, 0.75) : 1 - ramp(age, HOLD, HOLD + 1.1)
    const p = pool(x - 8, y - 24, wide + 16, high + 36, 3)
    if (full > 0) {
      box(p, x, y, wide, high, 5)
      const swing = Math.sin(Math.PI * full) * 7 + 0.8
      level(p, x - 8, y - 24, x + wide + 8, y + high + 12, (at) => y + high * (1 - full) - 9 * full + swing * Math.sin(at * 0.07 + age * 9))
      // The film inside the frames: half a stride, which is enough to run for ever. It is pressed in once the frame is full.
      const open = ramp(age, 0.6, 1.05) * (age < HOLD ? 1 : 1 - ramp(age, HOLD, HOLD + 0.25))
      if (open > 0) {
        const shape = pool(x - 8, y - 24, wide + 16, high + 36, 3)
        runner(shape, x + wide * (0.36 + 0.28 * n / (count - 1)), y + high * 0.9, high * 0.8, n / count / 2)
        for (let i = 0; i < shape.depth.length; i++) shape.depth[i] -= 9 * (1 - open)
        carve(p, shape)
      }
    }
    for (let k = 0; k < 6 && age < 0.5; k++) {
      const side = (chance(n * 9 + k) - 0.5) * 190, up = 150 + 130 * chance(n * 7 + k + 5)
      ball(p, clamp(drops[n].x + side * age, x + 8, x + wide - 8), y + high - 6 - up * age + 700 * age * age, 4.5 * (1 - age * 1.6), 0, 4)
    }
    return <>{full > 0 ? <rect x={x + 1} y={y + high * (1 - full) + 12} width={wide - 2} height={Math.max(0, high * full - 13)} fill={ink.ground} /> : null}{wet(p, { soft: 11, ripple: (px, py) => 0.9 * Math.sin(px * 0.06 + py * 0.03 + age * TURN / 2) * ramp(age, 0, 1) })}</>
  }

  return {
    fps: 20, width, height, duration: LOOP, background: ink.ground,
    render: (frame) => {
      const t = frame.seconds, p = copy(still), turn = t / LOOP * TURN
      for (const { x, n } of beads) {
        const reach = 5 + 30 * chance(n + 9) ** 2 + 5 * Math.sin(turn + n * 1.7)
        ball(p, x, bottom + reach - 4, 4 + 2 * chance(n + 2), 2 + reach / 8, 9)
      }
      const ages = drops.map((d) => wrap(t - d.lands))
      for (const d of drops) {
        const fall = Math.sqrt(2 * (stripTop + high - 8 - bottom - d.long) / 1500), letsGo = 2.6
        drip(p, d.x, bottom - 5, wrap(t - d.lands + fall + letsGo), { r: d.r, long: d.long + 5, letsGo, floor: stripTop + high - 8 })
      }
      const newest = ages.indexOf(Math.min(...ages))
      return (
        <>
          {ages.map((_, n) => <Hatched x={left + n * (wide + gap)} y={stripTop} width={wide} height={high} />)}
          {ages.map((age, n) => <Picture n={n} age={age} />)}
          {wet(p, { soft: size * 0.1, ripple: (x, y) => 2.4 * Math.sin(x * 0.045 + y * 0.012 + Math.sin(turn)) * Math.sin(y * 0.03 + x * 0.01 - turn) + 1.5 * Math.sin(x * 0.09 - y * 0.02 + turn) })}
          {ages.map((_, n) => <Mono words={`frame ${n}`} x={left + n * (wide + gap) + 1} y={stripTop + high + text * 0.98} size={text * 0.68} fill={n === newest ? ink.light : ink.quiet} />)}
          <Rough x={left + newest * (wide + gap)} y={stripTop + high + text * 1.2} width={text * 0.68 * 4.2} thick={4} seed={newest + 1} />
          {tagline.map(({ words, y, parts }) => {
            let x = left
            return parts.map((part, n) => {
              const at = x, key = part[0] === '*', words = key ? part.slice(1) : part
              x += key ? labelWidth(words, text) - text * 0.14 : words.length * text * 0.6
              return key ? <Label words={words} x={at + text * 0.2} y={y} size={text} seed={n + y} /> : <Mono words={words} x={at} y={y} size={text} />
            })
          })}
        </>
      )
    },
  }
}

export default banner({
  width: 1280, height: 532, lines: ['BLOODYFRAMES'], size: 172, top: 34, leading: 0, text: 29,
  strip: { count: 6, x: 40, y: 300, wide: 188, high: 112, gap: 14.4 },
  tagline: [{ y: 502, parts: ['videos from ', '*CODE', '. save the file, ', '*SEE IT', '. no build step.'] }],
})
