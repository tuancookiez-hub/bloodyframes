// The same banner for narrow screens.
import { banner } from './banner.jsx'

export default banner({
  width: 720, height: 818, lines: ['BLOODY', 'FRAMES'], size: 182, top: 34, leading: 212, text: 36,
  strip: { count: 3, x: 40, y: 512, wide: 204, high: 124, gap: 14 },
  tagline: [
    { y: 738, parts: ['videos from ', '*CODE', '.'] },
    { y: 792, parts: ['save the file, ', '*SEE IT', '.'] },
  ],
})
