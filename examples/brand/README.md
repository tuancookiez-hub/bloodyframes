# The blood look

The scenes behind the pictures in the main README, and the parts they are made of.

| File | What it draws |
|---|---|
| `blood.js` | The look itself: wet shapes, drips, halftone, a runner, torn labels, hatching, rough lines |
| `banner.jsx`, `banner-mobile.jsx` | The banner, an 8 second loop |
| `explainer.jsx`, `explainer-mobile.jsx` | The 30 second film |
| `runner.jsx` | The small scene that the film edits |
| `features.jsx`, `heart.js` | The six samples of what works |
| `speed.jsx`, `how.jsx` | The chart and the diagram |
| `numbers.js` | Every measured number the pictures show |
| `ball.jsx` | The code sample |

The files that end in `-mobile` are the same pictures for narrow screens.

## Use it in a scene

```jsx
import { Label, Mono, drip, ink, letters, pool, wet } from '../brand/blood.js'

export default {
  fps: 30, width: 1280, height: 480, duration: 4, background: ink.ground,
  render: (frame) => {
    const blood = pool(20, 20, 1240, 320, 3)
    letters(blood, 'HELLO', 60, 240, 180)
    drip(blood, 90, 236, frame.seconds, { r: 8, long: 60, letsGo: 2, every: 4 })
    return (
      <>
        {wet(blood)}
        <Label words="WET" x={60} y={410} size={36} />
        <Mono words="and it moves." x={160} y={410} size={36} />
      </>
    )
  },
}
```

- A `pool` is a sheet of small cells. Put shapes in it: `letters`, `ball`, `box`, `vein`, `runner`, `drip`, and `cut` for holes. Shapes in one pool melt together.
- `wet(pool)` draws it. `ripple: (x, y) => height` makes the surface move, and `soft` is how round the edges are.
- Smaller cells are sharper and slower: 3 for letters, 5 for a full screen.
- For a loop without a jump, let everything repeat in the length of the film.
- `letters` has A to Z, 0 to 9 and `. ! ? - :`. `Headline` writes plain Anton with all of ASCII.
- `Mono` needs the OpenMono font: copy `media/OpenMono-SemiBold.ttf` and its licence into your scene's `media` folder.

## Draw the README pictures again

From the repository folder, with `bf.exe` built:

```sh
uv run --no-project --with pillow examples/brand/make_assets.py bf.exe          # all of them, half an hour or more
uv run --no-project --with pillow examples/brand/make_assets.py bf.exe speed    # one
```

It draws each frame with `bf.exe still`, brings the colours down to a fixed palette and saves lossless WebP and PNG files in `docs/assets`. `features` keeps all its colours and is
saved as ordinary WebP. To replace a measured number, change it in `numbers.js` and in the main README, then draw `speed speed-mobile explainer explainer-mobile`.

`anton.js` is made by `fonts/make_letters.py`; its first lines say how.

## Fonts

Anton (`fonts/Anton-OFL.txt`) and OpenMono (`media/OpenMono-OFL.txt`) are under the SIL Open Font License 1.1. `anton.js` holds Anton's shapes and
stays under that licence. `media/OpenMono-SemiBold.ttf` is cut down to Latin letters and a few signs.
