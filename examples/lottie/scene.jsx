// Lottie animations are drawn as vectors, at the time of the frame. `width` sets the size, the height follows.
import { playLottie, lottieDuration } from 'bloodyframes/lottie'
import badge from './badge.js'
import loader from './loader.js'
import sunset from './sunset.js'

const Caption = ({ x, children }) => <text x={x} y="860" font-size="44" fill="#475569" text-anchor="middle">{children}</text>

export default {
  fps: 60, width: 1920, height: 1080, background: '#f8fafc', duration: 2 * lottieDuration(sunset),
  render: (frame) => (
    <>
      {playLottie(frame, loader, { looping: true, x: 100, y: 280, width: 480 })}
      <Caption x={340}>looping</Caption>
      {playLottie(frame, sunset, { looping: true, x: 720, y: 280, width: 480 })}
      <Caption x={960}>mask, matte and gradients</Caption>
      {playLottie(frame, badge, { start: 0.5, x: 1340, y: 280, width: 480 })}
      <Caption x={1580}>from 0.5 s, then stays</Caption>
    </>
  ),
}
