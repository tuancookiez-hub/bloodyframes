<h1 align="center">
<picture>
  <source media="(prefers-reduced-motion: reduce) and (max-width: 640px)" srcset="docs/assets/banner-mobile.png">
  <source media="(prefers-reduced-motion: reduce)" srcset="docs/assets/banner.png">
  <source media="(max-width: 640px)" srcset="docs/assets/banner-mobile.webp">
  <img src="docs/assets/banner.webp" width="100%" alt="bloodyframes. Videos from code: save the file, see it, no build step. Blood drips from the big red letters of the name into a row of empty frames, and each frame it fills becomes one picture of someone running.">
</picture>
</h1>

**bloodyframes makes videos from code. You write a function that returns the picture for a frame number, and it draws every frame and
saves an MP4.** It is a rewrite of [fframes](https://github.com/dmtrKovalenko/fframes) in the [Blood](https://blood-lang.org) language.

Early work. Windows comes first, Linux works, macOS is untested. [What works](#what-works) has the list.
An independent project, not affiliated with the Blood or fframes teams.

[The idea](#the-idea-in-30-seconds) · [What works](#what-works) · [A scene](#a-scene) · [Speed](#speed) · [Install](#install) · [Use](#use) · [For your agent](#paste-this-into-your-coding-agent) · [How it works](#how-it-works) · [Limits](#limits) · [Credits](#credits)

## The idea in 30 seconds

<picture>
  <source media="(prefers-reduced-motion: reduce) and (max-width: 640px)" srcset="docs/assets/explainer-mobile.png">
  <source media="(prefers-reduced-motion: reduce)" srcset="docs/assets/explainer.png">
  <source media="(max-width: 640px)" srcset="docs/assets/explainer-mobile.webp">
  <img src="docs/assets/explainer.webp" width="100%" alt="Silent film in five steps. A video is a row of pictures: eight pictures of a runner, shown quickly, run. You write one function: a frame number goes in, a picture comes out. Save a change and the preview shows it, with no build step. Four workers each draw and encode their own seconds, and the pieces are joined into one film. Two races against fframes: a tie at an ordinary film, and bloodyframes is faster at a stress test that suits it. The numbers are in the table under Speed.">
</picture>

1. A video is a row of pictures.
2. You write one function. A frame number goes in, a picture comes out.
3. Save a change and the preview shows it. There is nothing to compile.
4. The film is cut into pieces, and several are drawn and encoded at once.

This film, the banner and every other picture on this page are bloodyframes scenes. Their code is in [`examples/brand`](examples/brand).

## What works

<picture>
  <source media="(prefers-reduced-motion: reduce) and (max-width: 640px)" srcset="docs/assets/features-mobile.png">
  <source media="(prefers-reduced-motion: reduce)" srcset="docs/assets/features.png">
  <source media="(max-width: 640px)" srcset="docs/assets/features-mobile.webp">
  <img src="docs/assets/features.webp" width="100%" alt="Six moving samples. Captions that light up word by word. The word MASK cut out of a gradient. Drops melted together by a filter. A film playing inside the film, forwards, backwards and at double speed. Bars that follow a heartbeat sound. A beating heart from a Lottie file.">
</picture>

<!-- One row for each part. When something from "Planned" works, move it up into a row. -->

| Part | Today |
|---|---|
| Scenes | JSX files, easing, springs, timelines, several scenes with transitions |
| Drawing | SVG shapes, strokes, gradients, patterns, clips, masks, filters, blend modes, pictures |
| Text | Fonts by family and weight, from the scene's folder or from Windows, line breaking, right-to-left text, one-colour emoji |
| Captions | WebVTT, SRT and timed words, with four ways to mark the spoken word |
| Footage | Clips inside a film: cut, slowed down, sped up, looped, backwards |
| Sound | Several tracks, fades, ducking, effects, and bars that follow the sound |
| Lottie | Most shape animations, without effects or expressions |
| Shaders | Shadertoy and Skia source as it is, with your own values, pictures and clips |
| 3D | Lights, soft shadows, reflections, extruded text, `.glb` models, depth of field, films on surfaces |
| Export | MP4, MOV, MKV, WebM, GIF, WebP and pictures. H.264, H.265, AV1, VP9 and ProRes, transparent films |
| Tools | Live preview in a window or in the browser, single frames, contact sheets, a check for mistakes |
| **Planned** | macOS, gradients and filters on the graphics card, 3D without one |

The goal is everything fframes does. [PARITY.md](PARITY.md) tracks each piece.

## A scene

A scene is a JSX file that returns SVG. This is all of [`ball.jsx`](examples/brand/ball.jsx):

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="docs/assets/ball.png">
  <img src="docs/assets/ball.webp" align="right" width="330" alt="The result: a ball made of red dots on black. The dots are large where the light falls and tiny in the shade, and the light goes round.">
</picture>

```jsx
const dots = Array.from({ length: 45 * 45 }, (_, n) =>
  [(n % 45) / 22 - 1, Math.floor(n / 45) / 22 - 1])

export default {
  fps: 20, width: 800, height: 450, duration: 3,
  background: '#0a0a0a',
  render: (frame) => {
    const turn = frame.seconds / 3 * 2 * Math.PI
    const round = ([x, y]) => x * x + y * y < 1
    return dots.filter(round).map(([x, y]) => {
      const front = Math.sqrt(1 - x * x - y * y)
      const side = x * Math.cos(turn) + y * Math.sin(turn)
      const light = Math.max(0, 0.4 * front + 0.7 * side)
      return <circle cx={400 + x * 200} cy={225 + y * 200}
        r={1 + 5 * light} fill="#dc1f3a" />
    })
  },
}
```

Open it in the preview, change `5 * light` to `9 * light` and save. The window follows.

```sh
./bf.exe preview examples/brand/ball.jsx
```

More to copy from: [`hello`](examples/hello/scene.jsx) moves things, [`scenes`](examples/scenes/scene.jsx) has transitions,
[`captions`](examples/captions/scene.jsx), [`text`](examples/text/scene.jsx), [`media`](examples/media/scene.jsx) has sound and footage
(run `python examples/media/make_media.py` first, it makes the files),
[`lottie`](examples/lottie/scene.jsx), [`shaders`](examples/shaders/scene.jsx) and [`three`](examples/three/scene.jsx) has 3D.

## Speed

As fast as fframes at an ordinary film, and faster at one stress test.

<picture>
  <source media="(max-width: 640px)" srcset="docs/assets/speed-mobile.png">
  <img src="docs/assets/speed.png" width="100%" alt="Bar chart of export times, shorter is better. An ordinary film is close to a tie, with graphics card encoding and with x264. bloodyframes is faster at the stress test of 99,000 circles. The table below has the numbers.">
</picture>

<!-- The numbers are here and in examples/brand/numbers.js, nowhere else. Change both, then draw speed and explainer again. -->

| Seconds to export | bloodyframes | fframes |
|---|---|---|
| Ordinary film, encoded on the graphics card | 8.7 | 9.0 |
| Ordinary film, encoded with x264 | 16.5 | 15.3 |
| Stress test, drawn and encoded on the graphics card | **13.2** | 30.9 |
| From an edit to a new still of the ordinary film | about 0.2, no build | not measured |

- **The ordinary film** is 28 s long, 1080x1920, 836 frames, with captions, footage and sound. Each won some rounds: call it
  a tie. fframes was handed its frames as finished SVG, which gave it a small head start.
- **The stress test** is fframes' own: 99,000 circles at 4K, 300 frames. It suits bloodyframes, which skips hidden circles.
- **Each time is the middle of five runs,** on a busy 6-core desktop PC with an RTX 3070. In the film race the two took turns.
- **This compares two designs, not two languages.** The code that draws on the graphics card is C.

## Install

There is no ready-made download yet. You build it from source.

**Windows 10 or 11, 64-bit**

1. Get Blood 0.0.19. It has no Windows download, so follow Blood's
   [Windows guide](https://github.com/anomalyco/blood/blob/HEAD/docs/windows-bootstrap.md) to build it. This is the slow part: one step
   needs Linux, macOS or WSL2.
2. The same guide has you install Clang and the Visual Studio Build Tools. bloodyframes was built with Clang 21.1.8 and
   `BLOOD_WIN_DIRECT_LLD=1` set.
3. Get [FFmpeg](https://ffmpeg.org/download.html). It does the encoding.
4. Build:

```sh
git clone https://github.com/tuancookiez-hub/bloodyframes.git
cd bloodyframes
blood test
blood build -o bf.exe
```

An NVIDIA card is optional. Without one, the processor does the work.

**Linux, x86-64:** get Blood 0.0.19 from its [releases](https://github.com/anomalyco/blood/releases), Clang and FFmpeg, then the same steps with `-o bf`.
`preview` opens in the browser there. Only tried in Ubuntu under WSL2.

**macOS:** the build settings are there, but nobody has tried them.

## Use

These commands are for a Bash window such as Git Bash. In PowerShell, write `.\bf.exe`.

```sh
./bf.exe new my-film                                # a folder with a small scene to change
./bf.exe preview my-film                            # a window that follows every save
./bf.exe preview my-film --web                      # the same in the browser, on every system
./bf.exe inspect my-film                            # look for mistakes
./bf.exe still my-film 2s frame.png                 # one frame
./bf.exe strip my-film --out sheet.png              # many frames on one sheet
./bf.exe render my-film film.mp4                    # the film
./bf.exe render my-film quick.mp4 --draft --range 1s..2s
```

`render` uses the graphics card when it can, and the processor otherwise. `./bf.exe help render` lists the options. FFmpeg has to be on
your PATH, or give it with `--ffmpeg PATH`.

Fonts, pictures, footage and sound go in a folder named `media` beside the scene.

**To draw in blood too,** import [`blood.js`](examples/brand/blood.js). It has wet letters, drips, a runner, halftone, torn labels and
hatching. [Its page](examples/brand/README.md) shows how.

## Paste this into your coding agent

It needs a built `bf.exe`, so [install](#install) first. Replace the words in capitals.

```text
Make a video with bloodyframes in this repository.
What it should show: YOUR IDEA. Length: SECONDS.

Read skills/bloodyframes/SKILL.md and the
reference beside it first.
Write the scene in scenes/NAME/scene.jsx. Its fonts,
pictures and sounds go in scenes/NAME/media.
Use only what the table "What works" lists.
Each frame may depend only on its frame number.

Check your work:
./bf.exe inspect scenes/NAME
./bf.exe strip scenes/NAME --out sheet.png
Look at the sheet and fix what looks wrong.
Then make the film and tell me where it is:
./bf.exe render scenes/NAME film.mp4
```

## How it works

<picture>
  <source media="(prefers-reduced-motion: reduce) and (max-width: 640px)" srcset="docs/assets/how-mobile.png">
  <source media="(prefers-reduced-motion: reduce)" srcset="docs/assets/how.png">
  <source media="(max-width: 640px)" srcset="docs/assets/how-mobile.webp">
  <img src="docs/assets/how.webp" width="100%" alt="Diagram. You write scene.jsx. QuickJS runs it: a frame number goes in and SVG comes out. Blood reads the SVG and the fonts, pictures, footage and sound in the media folder. The processor or an NVIDIA GPU draws. FFmpeg makes film.mp4.">
</picture>

- **Your scene runs in QuickJS,** a small JavaScript engine inside `bf.exe`. That is why nothing has to be compiled.
- **SVG is the only thing that passes between a scene and the renderer,** so you can write what you already know.
- **Shapes are written down first and drawn later.** Circles that others cover completely are skipped.
- **The film is cut into pieces of 60 frames.** Each worker draws and encodes some of them, and FFmpeg joins them without encoding again.

## Limits

- It is version 0.1.0, and Blood itself is an early pre-alpha. Expect both to change.
- A frame must depend only on its number. Pieces are drawn at the same time and out of order.
- SVG it does not know is left out without a warning.
- Width and height must be even.
- Only NVIDIA cards can draw SVG or encode. Shaders and 3D run on any card with OpenGL 3.3.
- JavaScript that computes many points in each frame is slow. Use a shader for that.
- When a clip starts in the middle of a long recording, the preview can stand still for a moment.
- On the graphics card, plain shapes are drawn fastest. Gradients, masks and filters are still drawn by the processor.

## Developing

- After changing `runtime/*.js`, run `python tools/embed.py`. After changing `gpu_kernel.c`, run `python tools/kernel.py`.
- To draw the pictures on this page again, see [`examples/brand`](examples/brand/README.md).
- The stress test: `./bf.exe bench export FONT.ttf 300 out path/to/ffmpeg.exe nvenc gpu 4`

## Credits

- [fframes](https://github.com/dmtrKovalenko/fframes) by Dmitriy Kovalenko (MIT): the design, the colour conversion and the stress test.
- [QuickJS-ng](https://github.com/quickjs-ng/quickjs) (MIT) runs the scenes.
- [lottie-web](https://github.com/airbnb/lottie-web) (MIT): the formulas in `runtime/lottie.js`.
- [Blood](https://github.com/anomalyco/blood) by Anomaly: the language, and its `svg`, `image` and `xml` packages. The look of this page follows
  the art direction of [blood-lang.org](https://blood-lang.org); the pictures are our own.
- [Anton](https://github.com/googlefonts/AntonFont) and [OpenMono](https://github.com/anomalyco/openmono) (SIL Open Font License 1.1) are the
  letters in the pictures.

bloodyframes is MIT licensed. See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
