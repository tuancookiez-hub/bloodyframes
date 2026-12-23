// The speed chart for narrow screens.
import { races } from './numbers.js'
import { speed } from './speed.jsx'

export default speed({
  width: 720, height: 968, left: 28, x: 244, scale: 10.2, bar: 56, gap: 10, text: 28, big: 44, title: 'SECONDS, SHORTER IS BETTER',
  groups: [
    { words: 'an ordinary film,', more: 'encoded on the graphics card', y: 172, times: races.gpu },
    { words: 'the same film,', more: 'encoded with x264', y: 400, times: races.processor },
    { words: 'a stress test,', more: '99,000 circles at 4K, on the card', y: 628, times: races.circles },
  ],
  notes: [['the film: 28 s, 1080x1920, 836 frames,', 808], ['with captions, footage and sound.', 842], ['middle of five runs on a', 890], ['busy PC with an RTX 3070.', 924]],
})
