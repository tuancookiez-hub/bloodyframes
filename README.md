<h1 align="center">
<picture>
  <source media="(prefers-reduced-motion: reduce) and (max-width: 640px)" srcset="docs/assets/banner-mobile.png">
  <source media="(prefers-reduced-motion: reduce)" srcset="docs/assets/banner.png">
  <source media="(max-width: 640px)" srcset="docs/assets/banner-mobile.webp">
  <img src="docs/assets/banner.webp" width="100%" alt="bloodyframes. Videos from code: save the file, see it, checked before it is drawn. Blood drips from the big red letters of the name into a row of empty frames, and each frame it fills becomes one picture of someone running.">
</picture>
</h1>

**bloodyframes makes videos from code. You write a function that returns the picture for a frame number, and it draws every frame and
saves an MP4.** It is a rewrite of [fframes](https://github.com/dmtrKovalenko/fframes) in the [Blood](https://blood-lang.org) language:
there the engine and the scenes are Rust, here both are Blood.

Early work. Made and tested on Windows. Linux builds but gets little testing, macOS is untested. [What works](#what-works) has the list.
An independent project, not affiliated with the Blood or fframes teams.

[The idea](#the-idea-in-30-seconds) · [What works](#what-works) · [A scene](#a-scene) · [Speed](#speed) · [Install](#install) · [Use](#use) · [For your agent](#paste-this-into-your-coding-agent) · [How it works](#how-it-works) · [Limits](#limits) · [Credits](#credits)

## The idea in 30 seconds

<picture>
  <source media="(prefers-reduced-motion: reduce) and (max-width: 640px)" srcset="docs/assets/explainer-mobile.png">
  <source media="(prefers-reduced-motion: reduce)" srcset="docs/assets/explainer.png">
  <source media="(max-width: 640px)" srcset="docs/assets/explainer-mobile.webp">
  <img src="docs/assets/explainer.webp" width="100%" alt="Silent film in five steps. A video is a row of pictures: eight pictures of a runner, shown quickly, run. You write one function: a frame number goes in, a picture comes out. Save a change: it is checked, compiled and shown. Several workers draw frames at the same time, and one encoder puts them in order into one film. A race against fframes: bloodyframes exports the same film faster, on the graphics card and with x264. The numbers are in the table under Speed.">
</picture>

1. A video is a row of pictures.
2. You write one function. A frame number goes in, a picture comes out.
3. Save a change. A mistake is shown with its line, anything else as a new picture after one to two seconds.
4. Several frames are drawn at once, and one encoder puts them in order.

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
| Scenes | Blood files, easing, springs, timelines, several scenes with transitions |
| Drawing | SVG shapes, strokes, gradients, patterns, clips, masks, filters, blend modes, pictures |
| Text | Fonts by family and weight, from the scene's folder or from the system, line breaking, right-to-left text, emoji in colour |
| Captions | WebVTT, SRT, Whisper files and timed words, with four ways to mark the spoken word |
| Footage | Clips inside a film: cut, slowed down, sped up, looped, backwards |
| Sound | Several tracks, fades, ducking, effects, and bars that follow the sound |
| Lottie | Most shape animations, without effects or expressions |
| Shaders | Shadertoy and Skia source as it is, with your own values, pictures and clips |
| 3D | Lights, soft shadows, reflections, extruded text, `.glb` models, depth of field, films on surfaces |
| Export | MP4, MOV, MKV, WebM, GIF, WebP and pictures. H.264, H.265, AV1, VP9 and ProRes, transparent films |
| Tools | Live preview in a window or in the browser, single frames, contact sheets, a check for mistakes |
| **Planned** | macOS, shaders and 3D without a graphics card |

The goal is everything fframes does. [PARITY.md](PARITY.md) tracks each piece.

## A scene

A scene is a Blood file with two functions: `film` says how large and how long it is, `draw` returns the picture of a frame as SVG.

```blood
namespace scene

pub fn film() -> bf.Film { bf.Film { seconds: 3.0 } }

pub fn draw(f: bf.Frame) -> bf.Svg {
    let x = f.move_to(0.0, 1.0, -900.0, 160.0, .EaseOut)
    bf.svg"<text x='$x' y='600' font-size='170' fill='#e3e1dd'>Hello, video</text>"
}
```

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="docs/assets/ball.png">
  <img src="docs/assets/ball.webp" align="right" width="330" alt="The result: a ball made of red dots on black. The dots are large where the light falls and tiny in the shade, and the light goes round.">
</picture>

The rest is ordinary code. This is all of [`ball.blood`](examples/brand/ball.blood):

```blood
namespace ball

pub fn film() -> bf.Film {
    bf.Film { width: 800, height: 450, fps: 20, seconds: 3.0, background: "#0a0a0a" }
}

pub fn draw(f: bf.Frame) -> bf.Svg {
    let turn = f.seconds / 3.0 * 2.0 * std.f64.PI
    let dots: Vec<bf.Svg> = []
    for n in 0u64..45 * 45 {
        let x = (n % 45).to_f64() / 22.0 - 1.0
        let y = (n / 45).to_f64() / 22.0 - 1.0
        if x * x + y * y >= 1.0 { continue }
        let front = (1.0 - x * x - y * y).sqrt()
        let side = x * turn.cos() + y * turn.sin()
        let light = std.f64.max(0.0, 0.4 * front + 0.7 * side)
        dots.push(bf.svg"""
            <circle cx="${400.0 + x * 200.0}" cy="${225.0 + y * 200.0}"
                r="${1.0 + 5.0 * light}" fill="#dc1f3a"/>
            """)
    }
    bf.svg"$dots"
}
```

Open it in the preview, change `5.0 * light` to `9.0 * light` and save. The window follows.

```sh
./bf.exe preview examples/brand/ball.blood
```

`bf` compiles the scene by itself when it changes, so `blood` has to be on your PATH. A wrong name or type is found before anything is drawn,
and the message has its line. Several films can share a folder when each has its own namespace.

More to copy from: [`hello`](examples/hello/scene.blood) moves things, [`dots`](examples/dots/scene.blood) has a spring and measures text,
[`scenes`](examples/scenes/scene.blood) has transitions, [`captions`](examples/captions/scene.blood), [`text`](examples/text/scene.blood),
[`media`](examples/media/scene.blood) has sound and footage (run `python examples/media/make_media.py` first, it makes the files),
[`lottie`](examples/lottie/scene.blood), [`shaders`](examples/shaders/scene.blood) and [`three`](examples/three/scene.blood) has 3D.
[The reference](skills/bloodyframes/references/api.md) has everything.

## Speed

At a real film, 2.4 times as fast as fframes with an NVIDIA card, and 1.4 times without one.

<picture>
  <source media="(max-width: 640px)" srcset="docs/assets/speed-mobile.png">
  <img src="docs/assets/speed.png" width="100%" alt="Bar chart of export times, shorter is better. bloodyframes is faster than fframes at the same film, with graphics card encoding and with x264. The table below has the numbers.">
</picture>

<!-- The numbers are here and in examples/brand/numbers.blood, nowhere else. Change both, then draw speed and explainer again. -->

| The same film | bloodyframes, card | fframes, card | bloodyframes, x264 | fframes, x264 |
|---|---|---|---|---|
| Seconds to export | **3.3** | 8.0 | **9.8** | 13.3 |
| Seconds of processor time | 16.4 | **14.8** | **65.3** | 90.0 |
| Most memory | **1.4 GB** | 1.7 GB | **2.3 GB** | 3.1 GB |
| Most memory of the card | **0.9 GB** | 1.7 GB | - | - |
| Size of the file | 15.4 MB | **12.5 MB** | **5.2 MB** | 6.2 MB |
| Quality after encoding (PSNR, higher is better) | **58.2 dB** | 53.3 dB | **52.8 dB** | 51.4 dB |

"Card" draws and encodes on the graphics card, "x264" does both on the processor. From an edit to a new still takes about 2 seconds here;
that was not measured for fframes.

- **The film** is a real one: 1080x1920, 836 frames, with captions, footage and sound. fframes was handed its frames as finished SVG.
- **Each number is the middle of seven runs,** in turns, on a 6-core desktop PC in everyday use with an RTX 3070. A run counted only when the
  PC was fairly quiet before and after it. It is one film on one PC: others can turn out differently.
- **Quality** compares each file with the same program's own drawing, stored without loss.
- **This compares two designs, not two languages.** The code that draws on the graphics card is C.

## Install

There is no ready-made download yet. You build it from source.

**Windows 10 or 11, 64-bit**

1. Install Clang 16 or newer with `lld-link`, for example [LLVM](https://github.com/llvm/llvm-project/releases), and the
   [Visual Studio Build Tools](https://visualstudio.microsoft.com/downloads/) with the C++ workload and a Windows SDK.
2. Install Blood 0.0.22, in PowerShell:

```powershell
curl.exe -fsSLO https://raw.githubusercontent.com/anomalyco/blood/HEAD/tools/install/install.ps1
powershell -ExecutionPolicy Bypass -File install.ps1 -Version 0.0.22
```

3. Get [FFmpeg](https://ffmpeg.org/download.html). It does the encoding.
4. Build:

```sh
git clone https://github.com/tuancookiez-hub/bloodyframes.git
cd bloodyframes
blood test
blood build -o bf.exe
```

An NVIDIA card is optional. Without one, the processor does the work.

**Linux, x86-64:** get Blood 0.0.22 from its [releases](https://github.com/anomalyco/blood/releases), Clang and FFmpeg, then the same steps with `-o bf`.
`preview` opens in the browser there. Only tried in Ubuntu under WSL2.

**macOS:** the build settings are there, but nobody has tried them.

Linux and macOS are not a priority here. If something does not work there, a pull request is welcome.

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

`render` draws and encodes on the graphics card when it can, and on the processor otherwise. `./bf.exe help render` lists the options. FFmpeg has to be on
your PATH, or give it with `--ffmpeg PATH`.

Fonts, pictures, footage and sound go in a folder named `media` beside the scene.

**To draw in blood too,** copy [`blood.blood`](examples/brand/blood.blood) and `anton.blood` beside your scene. They have wet letters, drips, a runner, halftone, torn labels and
hatching. [Its page](examples/brand/README.md) shows how.

## Paste this into your coding agent

It needs a built `bf.exe`, so [install](#install) first. Replace the words in capitals.

```text
Make a video with bloodyframes in this repository.
What it should show: YOUR IDEA. Length: SECONDS.

Read skills/bloodyframes/SKILL.md and the
reference beside it first.
Write the scene in scenes/NAME/scene.blood. Its fonts,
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
  <img src="docs/assets/how.webp" width="100%" alt="Diagram. You write scene.blood. Blood compiles it into a library: a frame number goes in and SVG comes out. The engine reads the SVG and the fonts, pictures, footage and sound in the media folder. The processor or an NVIDIA GPU draws. FFmpeg makes film.mp4.">
</picture>

- **Your scene becomes a small library,** which `bf.exe` loads. Only the scene is compiled after a change, not the renderer.
- **It runs on a thread of its own.** A scene that never ends is given up after 10 seconds or 2 GB, and the preview goes on with your next save.
- **SVG is the only thing that passes between a scene and the renderer,** so you can write what you already know.
- **Shapes are written down first and drawn later.** Circles that others cover completely are skipped.
- **Workers draw frames at the same time, and one FFmpeg encodes them in order.** Clips are opened before the film reaches them.

## Limits

- It is version 0.1.0, and Blood itself is an early pre-alpha. Expect both to change.
- A frame must depend only on its number. Frames are drawn at the same time and out of order.
- SVG it does not know is left out without a warning.
- Width and height must be even.
- Only NVIDIA cards can draw SVG or encode. Shaders and 3D run on any card with OpenGL 3.3.
- Making a film needs the Blood compiler, not only `bf.exe`.
- When a clip starts in the middle of a long recording, the preview can stand still for a moment.
- Films encoded on an NVIDIA card are drawn there too, filters included. `--draw processor` turns that off. A frame the card cannot draw is
  drawn by the processor. `preview`, `still` and `strip` use the processor.

## Developing

- After changing `kit/` or `web/`, run `python tools/embed.py`. After changing `gpu_kernel.c` or `gpu_filter_kernel.c`, run `python tools/kernel.py`.
- To draw the pictures on this page again, see [`examples/brand`](examples/brand/README.md).
- fframes' speed test with 99,000 circles: `./bf.exe bench export FONT.ttf 300 out path/to/ffmpeg.exe nvenc gpu 4`

## Credits

- [fframes](https://github.com/dmtrKovalenko/fframes) by Dmitriy Kovalenko (MIT): the design, the colour conversion and a speed test.
- [lottie-web](https://github.com/airbnb/lottie-web) (MIT): the formulas of the Lottie player.
- [Blood](https://github.com/anomalyco/blood) by Anomaly: the language, and its `svg`, `image` and `xml` packages. The look of this page follows
  the art direction of [blood-lang.org](https://blood-lang.org); the pictures are our own.
- [Anton](https://github.com/googlefonts/AntonFont) and [OpenMono](https://github.com/anomalyco/openmono) (SIL Open Font License 1.1) are the
  letters in the pictures.

bloodyframes is MIT licensed. See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
