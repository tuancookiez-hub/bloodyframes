// Sound you can see, and film inside a film. Make the files first: python make_media.py
import { Clip, Easing } from 'bloodyframes'

const bars = new Clip('bars.mp4', 0, 6)
const inset = new Clip('bars.mp4', 1, 3).speed(0.5).at(1)

export default {
  fps: 30, width: 1280, height: 720, duration: 6, background: '#0b1020',
  audio: [
    { file: 'music.wav', at: 0, gainDb: -4, fadeIn: 0.5, fadeOut: 1.5, duck: true },
    { file: 'voice.wav', at: 2, voice: true, pan: -0.3 },
  ],
  render: (frame) => {
    const heights = frame.visualizeAudioFrame({ file: 'music.wav', sampleSize: 256, smoothLevel: 3, window: 'hann' }).slice(0, 48)
    return (
      <>
        <image href={bars.href(frame)} x="0" y="0" width="1280" height="720" opacity="0.35" />
        {heights.map((h, n) => <rect x={40 + n * 25} y={680 - Math.min(560, 12 + h * 24)} width="18" height={Math.min(560, 12 + h * 24)} rx="6" fill="#38bdf8" />)}
        {inset.href(frame) && <image href={inset.href(frame, { width: 320 })} x="920" y="40" width="320" height="180" opacity={frame.animate([{ at: 1, duration: 0.4, from: 0, to: 1, ease: Easing.EaseOut }])} />}
      </>
    )
  },
}
