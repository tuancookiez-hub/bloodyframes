// The explainer for narrow screens: the same film on a tall picture.
import { ink } from './blood.js'
import { film } from './explainer.jsx'
import { races } from './numbers.js'

export default film({
  W: 720, H: 960, size: 68, text: 33, step: true, caption: 792,
  titles: [['A VIDEO IS A ROW', 'OF PICTURES'], ['YOU WRITE', 'ONE FUNCTION'], ['SAVE IT.', 'SEE IT.'], ['MANY PIECES', 'AT ONCE'], ['ONE RACE TIED,', 'ONE WON']],
  row: { screen: { x: 160, y: 230, width: 400 }, y: 484, across: 4, wide: 156, gap: 9 },
  code: {
    editor: { x: 36, y: 222, width: 648, size: 23 }, screen: { x: 200, y: 454, width: 320 },
    arrow: { from: 44, to: 420, y: 700 }, big: 34, run: { x: 36, y: 664, size: 29, done: [566, 560] },
  },
  pieces: { text: 24, x: 28, left: 148, wide: 540, top: 236, down: 88, high: 68 },
  race: {
    small: 26, names: 28, x: 226, second: 10.6, high: 52, gap: 10, notes: [['middle of five runs, busy PC, RTX 3070', 232]],
    groups: [{ words: 'an ordinary film, 28 s long', y: 318, times: races.gpu, from: 0.7, long: 1.2 }, { words: '99,000 circles at 4K', y: 530, times: races.circles, from: 2.3, long: 1.6 }],
  },
  end: { lines: ['BLOODY', 'FRAMES'], high: 172, top: 300, leading: 196, notes: [['videos from code.', 700, ink.text], ['a rewrite of fframes, in Blood.', 748, ink.text], ['early work. Windows first.', 814, ink.quiet]] },
})
