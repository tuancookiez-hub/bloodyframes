// The diagram for narrow screens, from top to bottom.
import { how } from './how.jsx'

export default how({
  width: 720, height: 960, text: 32,
  stops: [
    { name: 'scene.jsx', x: 36, y: 76, width: 280, height: 92 },
    { name: 'media', x: 404, y: 76, width: 280, height: 92 },
    { name: 'QuickJS', x: 36, y: 258, width: 280, height: 92 },
    { name: 'Blood', x: 220, y: 440, width: 280, height: 92 },
    { name: 'processor', x: 36, y: 640, width: 280, height: 92 },
    { name: 'NVIDIA GPU', x: 404, y: 640, width: 280, height: 92 },
    { name: 'film.mp4', x: 220, y: 838, width: 280, height: 92, wet: true },
  ],
  veins: [
    [176, 168, 176, 258, 0, 0.1], [600, 168, 450, 440, 0.05, 0.42], [176, 350, 290, 440, 0.3, 0.42], [290, 532, 176, 640, 0.6, 0.72], [430, 532, 544, 640, 0.6, 0.72],
    [176, 732, 290, 838, 0.88, 1], [544, 732, 430, 838, 0.88, 1],
  ],
  notes: [
    ['you write this', 176, 54, 'middle'], ['pictures, sound', 544, 54, 'middle'], ['SVG out', 346, 316], ['reads SVG', 520, 494],
    ['one of these draws', 360, 616, 'middle'], ['by FFmpeg', 524, 894],
  ],
})
