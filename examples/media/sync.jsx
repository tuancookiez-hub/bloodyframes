// Proof of timing: the clip shows its own frame numbers in bits, and a click sounds on every whole second.
// Make the files first: python make_media.py
import { Clip } from 'bloodyframes'

const count = new Clip('count.mp4', 1, 5)
const pictures = [count, count.reverse(), count.speed(2).looping(), new Clip('count.mp4', 9).looping().at(1)]

export default {
  fps: 30, width: 256, height: 256, duration: 4, background: '#000',
  audio: [{ file: 'clicks.wav', at: 0 }],
  render: (frame) => <>{pictures.map((clip, n) => clip.href(frame) && <image href={clip.href(frame)} x="0" y={n * 64} width="256" height="64" />)}</>,
}
