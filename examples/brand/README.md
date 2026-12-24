# The blood look

The scenes behind the pictures in the main README, and the parts they are made of.

| File | What it draws |
|---|---|
| `blood.blood` | The look itself: wet shapes, drips, halftone, a runner, torn labels, hatching, rough lines |
| `anton.blood` | The letters it is written with |
| `banner.blood`, `banner-mobile.blood` | The banner, an 8 second loop |
| `explainer.blood`, `explainer-mobile.blood` | The 30 second film |
| `runner.blood` | The small scene that the film edits |
| `features.blood`, `media/heart.json` | The six samples of what works |
| `speed.blood`, `how.blood` | The chart and the diagram |
| `numbers.blood` | Every measured number the pictures show |
| `ball.blood` | The code sample |
| `tools.blood`, `check.blood` | What the checking tools show, and the small film they look at |
| `icon.blood` | The program's icon. `tools/icon.py` puts it where it belongs |

The files that end in `-mobile` are the same pictures for narrow screens.

## Use it in a scene

Copy `blood.blood` and `anton.blood` into the folder of your scene. All `.blood` files of a folder belong together, so nothing has to be
imported.

```blood
namespace scene

pub fn film() -> bf.Film {
    bf.Film { width: 1280, height: 480, fps: 30, seconds: 4.0, background: brand.GROUND }
}

pub fn draw(f: bf.Frame) -> bf.Svg {
    let blood = brand.pool(20.0, 20.0, 1240.0, 320.0, 3.0)
    blood.letters("HELLO", 60.0, 240.0, 180.0)
    blood.drip(90.0, 236.0, f.seconds, r: 8.0, long: 60.0)
    bf.svg"""
        ${blood.wet()}
        ${brand.label("WET", 60.0, 410.0, size: 36.0)}
        ${brand.mono("and it moves.", 160.0, 410.0, size: 36.0)}
        """
}
```

- A `pool` is a sheet of small cells. Put shapes in it: `letters`, `ball`, `box`, `vein`, `runner`, `drip`, and `cut` for holes. Shapes in one pool melt together.
- `pool.wet()` draws it, and `soft: 9.0` between the brackets makes the edges less round. `pool.wet_rippled(13.0, 5.0) { x, y => height }`
  makes the surface move.
- Smaller cells are sharper and slower: 3 for letters, 5 for a full screen.
- For a loop without a jump, let everything repeat in the length of the film.
- `letters` has A to Z, 0 to 9 and `. ! ? - :`. `headline` writes plain Anton with all of ASCII.
- `mono` and `label` need the OpenMono font: copy `media/OpenMono-SemiBold.ttf` and its licence into your scene's `media` folder.

## Draw the README pictures again

From the repository folder, with `bf.exe` built and the Blood compiler on PATH:

```sh
uv run --no-project --with pillow examples/brand/make_assets.py bf.exe          # all of them, half an hour or more
uv run --no-project --with pillow examples/brand/make_assets.py bf.exe speed    # one
```

It draws each frame with `bf.exe still`, brings the colours down to a fixed palette and saves lossless WebP and PNG files in `docs/assets`. `features` keeps all its colours and is
saved as ordinary WebP. To replace a measured number, change it in `numbers.blood` and in the main README, then draw `speed speed-mobile explainer explainer-mobile`.

`anton.blood` is made by `fonts/make_letters.py`; its first lines say how.

## Fonts

Anton (`fonts/Anton-OFL.txt`) and OpenMono (`media/OpenMono-OFL.txt`) are under the SIL Open Font License 1.1. `anton.blood` holds Anton's shapes and
stays under that licence. `media/OpenMono-SemiBold.ttf` is cut down to Latin letters and a few signs.
