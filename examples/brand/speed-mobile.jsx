// The speed chart for narrow screens.
import { races } from './numbers.js'
import { speed } from './speed.jsx'

export default speed({
  width: 720, height: 740, left: 28, x: 244, scale: 17, bar: 56, gap: 10, text: 28, big: 44, title: 'SECONDS, SHORTER IS BETTER',
  groups: [
    { words: 'a real film,', more: 'encoded on the graphics card', y: 172, times: races.gpu },
    { words: 'the same film,', more: 'encoded with x264', y: 400, times: races.processor },
  ],
  notes: [['the film: 28 s, 1080x1920, 836 frames,', 580], ['with captions, footage and sound.', 614], ['middle of seven runs on a', 662], ['busy PC with an RTX 3070.', 696]],
})
