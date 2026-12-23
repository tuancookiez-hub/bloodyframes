// Three scenes one after another, with a transition between each two. Try `Intro@1s`.
import { Color, Easing, Transform, Transition, timeline } from 'bloodyframes'
import team from './media/team.json'

const bounce = Easing.Spring({ mass: 1, stiffness: 180, damping: 12 })
const breathe = timeline([
  { at: 0, until: 0.8, from: 1, to: 1.08 },
  { at: 0.8, until: 1.6, from: 1.08, to: 1 },
])

const Page = ({ fill, children }) => <g><rect width="1920" height="1080" fill={fill} />{children}</g>

const Intro = {
  duration: 2.5,
  render: (frame) => (
    <Page fill="#0f172a">
      <g transform={frame.animate([{ at: 0.2, from: Transform.translate(960, 1300), to: Transform.translate(960, 480), ease: bounce }])}>
        <g transform={Transform.scale(frame.animateLoop(breathe))}>
          <rect x="-150" y="-150" width="300" height="300" rx="48" fill={frame.animate([{ at: 0.5, until: 2, from: '#e11d48', to: '#f59e0b' }])} />
        </g>
      </g>
      <text x="960" y="880" text-anchor="middle" font-size="110" fill={Color.WHITE} opacity={frame.animate([{ at: 0.8, duration: 0.5, from: 0, to: 1 }])}>Springs and loops</text>
    </Page>
  ),
}

const Team = {
  duration: 2.5,
  transition: Transition.slide(0.5, 'left'),
  render: (frame) => (
    <Page fill="#ecfdf5">
      {team.map(({ name, score }, n) => {
        const width = frame.animate([{ at: 0.6 + n * 0.15, duration: 0.7, from: 1, to: score * 12, ease: Easing.EaseOut }])
        return (
          <g transform={Transform.translate(240, 240 + n * 200)}>
            <text y="-20" fontSize="56" fill="#064e3b">{name}</text>
            <rect width={width} height="80" rx="16" fill="#10b981" />
          </g>
        )
      })}
    </Page>
  ),
}

const Outro = {
  duration: 1.5,
  transition: Transition.fade(0.5),
  render: (frame) => (
    <Page fill="#7c3aed">
      <text x="960" y="580" text-anchor="middle" font-size="130" fill="#fff">{`Scene ends in ${(2 - frame.seconds).toFixed(1)} s`}</text>
    </Page>
  ),
}

export default { fps: 30, width: 1920, height: 1080, scenes: { Intro, Team, Outro } }
