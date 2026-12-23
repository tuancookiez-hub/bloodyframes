// Change anything here while the preview is open: it redraws on save, with no build.
import { Color, Easing, Transform, timeline } from 'bloodyframes'

const background = timeline([
  { at: 0, from: Color.hex('#ffffff'), to: Color.hex('#fff7ed'), ease: Easing.Linear },
  { at: 3, until: 6, from: Color.hex('#fff7ed'), to: Color.hex('#ecfdf5'), ease: Easing.Linear },
])
const slide = timeline([
  { at: 0, from: Transform.translate(0, 0), to: Transform.translate(400, 300) },
  { at: 2, until: 6, from: Transform.translate(400, 300), to: Transform.translate(1310, 100) },
])
const Dot = ({ x, delay, frame }) => (
  <circle cx={x} cy={900} r={frame.animate([{ at: delay, duration: 0.4, from: 0.5, to: 28, ease: Easing.EaseOut }])} fill="#0ea5e9" />
)

export default {
  fps: 30, width: 1920, height: 1080, duration: 6,
  render: (frame) => (
    <>
      <rect width="1920" height="1080" fill={frame.animate(background)} />
      <rect x="200" y="420" width="200" height="200" rx="24" fill="#e11d48" transform={frame.animate(slide)} />
      {[0, 1, 2, 3, 4].map((n) => <Dot x={200 + n * 90} delay={0.2 * n} frame={frame} />)}
      <text x="99" y="300" font-family="DM Sans" font-size="150" fill="#000">Hello bloodyframes</text>
      <text x="100" y="400" font-family="DM Sans" font-size="60" fill="#3b5563">
        {`Frame ${frame.index}, second ${frame.seconds.toFixed(2)}`}
      </text>
    </>
  ),
}
