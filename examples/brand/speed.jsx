// The speed chart in the README, from the numbers in numbers.js.
import { Hatched, Headline, Label, Mono, box, ink, lettersWidth, pool, wet } from './blood.js'
import { clearly, races, seconds } from './numbers.js'

export const speed = ({ width, height, left, x, scale, bar, gap, text, big, groups, notes, title }) => ({
  fps: 20, width, height, duration: 1, background: ink.ground,
  render: () => {
    const p = pool(0, 0, width, height, 3)
    for (const { y, times } of groups) box(p, x, y, times.ours * scale, bar, 6)
    const Bar = ({ y, mine, times }) => {
      const time = mine ? times.ours : times.theirs, first = clearly(time, mine ? times.theirs : times.ours), end = x + time * scale, words = seconds(time)
      return (
        <g>
          <Mono words={mine ? 'bloodyframes' : 'fframes'} x={left} y={y + bar / 2 + text * 0.34} size={text} fill={mine ? ink.light : ink.quiet} />
          {mine ? null : <Hatched x={x} y={y} width={time * scale} height={bar} line={ink.line} />}
          <Headline words={words} x={end + 16} y={y + (bar + big) / 2} size={big} fill={first ? ink.text : ink.quiet} />
          {first ? <Label words="FASTER" x={end + 40 + lettersWidth(words, big)} y={y + bar / 2 + text * 0.34} size={text * 0.92} seed={y} fill={mine ? ink.blood : ink.text} /> : null}
        </g>
      )
    }
    return (
      <>
        <Label words={title} x={left + 6} y={text * 2} size={text * 1.15} seed={3} />
        {groups.map(({ words, more, y, times }) => (
          <g>
            <Mono words={words} x={left} y={y - (more ? text * 1.8 : text * 0.7)} size={text} />
            {more ? <Mono words={more} x={left} y={y - text * 0.6} size={text * 0.86} fill={ink.quiet} /> : null}
            <Bar y={y + bar + gap} times={times} />
          </g>
        ))}
        {wet(p, { soft: 13, ripple: (x, y) => 1.8 * Math.sin(x * 0.045 + y * 0.05) * Math.sin(x * 0.013 + 1) })}
        {groups.map(({ y, times }) => <Bar mine y={y} times={times} />)}
        {notes.map(([words, y]) => <Mono words={words} x={left} y={y} size={text * 0.86} fill={ink.quiet} />)}
      </>
    )
  },
})

export default speed({
  width: 1280, height: 716, left: 48, x: 260, scale: 25, bar: 46, gap: 10, text: 25, big: 38, title: 'SECONDS TO EXPORT, SHORTER IS BETTER',
  groups: [
    { words: 'an ordinary film, encoded on the graphics card', y: 132, times: races.gpu },
    { words: 'the same film, encoded with x264', y: 306, times: races.processor },
    { words: 'a stress test: 99,000 circles at 4K, on the graphics card', y: 480, times: races.circles },
  ],
  notes: [['the film: 28 s, 1080x1920, 836 frames, with captions, footage and sound.', 636], ['middle of five runs on a busy PC with an RTX 3070.', 670]],
})
