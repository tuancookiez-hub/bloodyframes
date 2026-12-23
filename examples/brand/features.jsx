// What bloodyframes can draw today, one cell for each part. Every cell uses the real thing. Four seconds, without a jump.
// media/runner.mp4 is made from runner.jsx: make_assets.py does that first.
import { Clip } from 'bloodyframes'
import { CaptionMode, Captions } from 'bloodyframes/captions'
import { playLottie } from 'bloodyframes/lottie'
import { Headline, Mono, Rough, ink } from './blood.js'
import heart from './heart.js'

const LOOP = 4, TURN = 2 * Math.PI, WIDE = 384, HIGH = 216
const spoken = new Captions('words.json', { x: 16, y: 0, width: WIDE - 32, height: HIGH - 26 }).font('OpenMono SemiBold', 38).mode(CaptionMode.Karaoke)
  .activeFill(ink.light).spokenFill(ink.text).upcomingFill('#4a4745').underline(ink.blood, 5).outline(ink.panel, 0)
const film = new Clip('runner.mp4', 0, 4)

const Words = ({ frame }) => spoken.render(frame)

// A light that goes round behind letters, seen through a mask of dots.
const Masks = ({ turn }) => (
  <>
    <defs>
      <radialGradient id="light" gradientUnits="userSpaceOnUse" cx={192 + 130 * Math.cos(turn)} cy={108 + 70 * Math.sin(turn)} r="190">
        <stop offset="0" stop-color={ink.glint} /><stop offset="0.25" stop-color={ink.light} /><stop offset="0.55" stop-color={ink.blood} /><stop offset="1" stop-color={ink.dark} />
      </radialGradient>
      <pattern id="dots" width="8" height="8" patternUnits="userSpaceOnUse" patternTransform="rotate(45)"><circle cx="4" cy="4" r="3.7" fill="#fff" /></pattern>
      <mask id="holes" maskUnits="userSpaceOnUse" x="0" y="0" width={WIDE} height={HIGH}>
        <rect width={WIDE} height={HIGH} fill="url(#dots)" />
        <g stroke="#000" stroke-width="150" stroke-linejoin="round"><Headline words="MASK" x={WIDE / 2} y={168} size={120} anchor="middle" fill="#000" /></g>
        <Headline words="MASK" x={WIDE / 2} y={168} size={120} anchor="middle" fill="#fff" />
      </mask>
    </defs>
    <rect width={WIDE} height={HIGH} fill="url(#light)" mask="url(#holes)" />
  </>
)

// Plain circles. The filter blurs them, keeps what is dense enough, and lights what is left.
const Filters = ({ turn }) => (
  <>
    <defs>
      <filter id="wet" filterUnits="userSpaceOnUse" x="0" y="0" width={WIDE} height={HIGH} color-interpolation-filters="sRGB">
        <feGaussianBlur stdDeviation="9" result="soft" />
        <feColorMatrix in="soft" values="1 0 0 0 0 0 1 0 0 0 0 0 1 0 0 0 0 0 24 -10" result="drop" />
        <feSpecularLighting in="soft" surfaceScale="9" specularConstant="1.1" specularExponent="26" lighting-color={ink.glint} result="shine"><fePointLight x="70" y="-90" z="190" /></feSpecularLighting>
        <feComposite in="shine" in2="drop" operator="in" result="shine" />
        <feMerge><feMergeNode in="drop" /><feMergeNode in="shine" /></feMerge>
      </filter>
    </defs>
    <g filter="url(#wet)" fill={ink.blood}>
      <circle cx={192} cy={108} r={40 + 3 * Math.sin(2 * turn)} />
      {[0, 1, 2, 3, 4].map((n) => <circle cx={192 + (92 + 24 * Math.cos(turn + n)) * Math.cos(turn + n * TURN / 5)} cy={108 + 58 * Math.sin(turn + n * TURN / 5 + 0.4 * Math.sin(turn))} r={15 + 4 * Math.sin(n * 2 + turn)} />)}
    </g>
  </>
)

// Forwards, backwards and at double speed.
const Footage = ({ frame }) => [[film, 16, 47, 217], [film.reverse(), 241, 27, 127], [film.speed(2).looping(), 241, 116, 127]].map(([clip, x, y, wide]) => (
  <g>
    <svg x={x} y={y} width={wide} height={wide * 9 / 16} viewBox="187 164 266 150"><image href={clip.href(frame)} width="640" height="360" /></svg>
    <rect x={x} y={y} width={wide} height={wide * 9 / 16} fill="none" stroke={ink.line} stroke-width="2" />
  </g>
))

const Sound = ({ frame }) => {
  const loud = frame.visualizeAudioFrame({ file: 'heartbeat.wav', sampleSize: 256, smoothLevel: 2, window: 'hann' })
  return Array.from({ length: 31 }, (_, n) => {
    const tall = 6 + 170 * (1 - Math.exp(-(loud[Math.abs(n - 15)] ?? 0) * 0.35))
    return <rect x={22 + n * 11} y={108 - tall / 2} width="7" height={tall} rx="3.5" fill={Math.abs(n - 15) % 2 ? ink.light : ink.blood} />
  })
}
const Lottie = ({ frame }) => playLottie(frame, heart, { looping: true, x: 92, y: 8, width: 200 })

const cells = [['captions, word by word', Words], ['gradients and masks', Masks], ['filters', Filters], ['film inside a film', Footage], ['sound you can see', Sound], ['Lottie files', Lottie]]

export const features = ({ width, height, across, x, y, stepX, stepY, text, scale = 1 }) => ({
  fps: 20, width, height, duration: LOOP, background: ink.ground,
  render: (frame) => cells.map(([words, Cell], n) => (
    <g transform={`translate(${x + n % across * stepX} ${y + Math.floor(n / across) * stepY})`}>
      <g transform={`scale(${scale})`}>
        <rect width={WIDE} height={HIGH} fill={ink.panel} />
        <Cell frame={frame} turn={frame.seconds / LOOP * TURN} />
      </g>
      <Rough x={0} y={HIGH * scale + 8} width={WIDE * scale} thick={4} seed={n + 3} />
      <Mono words={words} x={0} y={HIGH * scale + 16 + text * 1.1} size={text} />
    </g>
  )),
})

export default features({ width: 1280, height: 592, across: 3, x: 40, y: 24, stepX: 408, stepY: 290, text: 23 })
