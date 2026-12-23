// The diagram in the README: what happens to a scene file on its way to a film. Three seconds, without a jump.
import { Hatched, Label, Mono, ball, box, ink, labelWidth, pool, vein, wet } from './blood.js'

const LOOP = 3
export const how = ({ width, height, text, stops, veins, notes }) => ({
  fps: 20, width, height, duration: LOOP, background: ink.ground,
  render: (frame) => {
    const beat = frame.seconds / LOOP, p = pool(0, 0, width, height, 3)
    // Lumps travel along the veins. `at` is how far along the whole way each vein begins and ends.
    for (const [x0, y0, x1, y1, from, to] of veins) {
      vein(p, x0, y0, x1, y1, (u) => {
        const way = ((from + (to - from) * u) * 4 - beat) % 1, near = Math.abs(((way + 2.5) % 1) - 0.5)
        return 4.5 + 6 * Math.exp(-near * near * 90)
      }, 6)
      ball(p, x0, y0, 8); ball(p, x1, y1, 8)
    }
    for (const s of stops) if (s.wet) box(p, s.x, s.y, s.width, s.height, 8)
    return (
      <>
        {wet(p, { soft: 12, ripple: (x, y) => 1.1 * Math.sin(x * 0.05 + y * 0.04 + beat * 2 * Math.PI) })}
        {stops.map((s) => (
          <g>
            {s.wet ? null : <Hatched x={s.x} y={s.y} width={s.width} height={s.height} />}
            {s.wet ? null : <rect x={s.x + s.width / 2 - s.name.length * text * 0.3 - 8} y={s.y + s.height / 2 - text * 0.72} width={s.name.length * text * 0.6 + 16} height={text * 1.4} fill={ink.ground} />}
            <Mono words={s.name} x={s.x + s.width / 2} y={s.y + s.height / 2 + text * 0.34} size={text} fill={s.wet ? ink.ground : ink.text} anchor="middle" />
          </g>
        ))}
        {notes.map(([words, x, y, anchor]) => <Mono words={words} x={x} y={y} size={text * 0.8} fill={ink.quiet} anchor={anchor} />)}
      </>
    )
  },
})

export default how({
  width: 1280, height: 400, text: 25,
  stops: [
    { name: 'scene.jsx', x: 40, y: 64, width: 190, height: 84 },
    { name: 'media', x: 40, y: 236, width: 190, height: 84 },
    { name: 'QuickJS', x: 306, y: 64, width: 170, height: 84 },
    { name: 'Blood', x: 552, y: 150, width: 160, height: 84 },
    { name: 'processor', x: 800, y: 64, width: 190, height: 84 },
    { name: 'NVIDIA GPU', x: 800, y: 236, width: 190, height: 84 },
    { name: 'film.mp4', x: 1068, y: 150, width: 180, height: 84, wet: true },
  ],
  veins: [
    [230, 106, 306, 106, 0, 0.1], [230, 278, 552, 210, 0.05, 0.42], [476, 106, 552, 174, 0.3, 0.42], [712, 180, 800, 106, 0.6, 0.72], [712, 204, 800, 278, 0.6, 0.72],
    [990, 106, 1068, 176, 0.88, 1], [990, 278, 1068, 208, 0.88, 1],
  ],
  notes: [
    ['you write this', 135, 48, 'middle'], ['fonts, pictures,', 135, 352, 'middle'], ['footage, sound', 135, 378, 'middle'], ['frame in, SVG out', 391, 48, 'middle'],
    ['reads the SVG', 632, 268, 'middle'], ['draws', 895, 48, 'middle'], ['or draws', 895, 352, 'middle'], ['by FFmpeg', 1158, 268, 'middle'],
  ],
})
