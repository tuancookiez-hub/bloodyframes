<h1 align="center">
<picture>
  <source media="(prefers-reduced-motion: reduce) and (max-width: 640px)" srcset="docs/assets/banner-mobile.png">
  <source media="(prefers-reduced-motion: reduce)" srcset="docs/assets/banner.png">
  <source media="(max-width: 640px)" srcset="docs/assets/banner-mobile.webp">
  <img src="docs/assets/banner.webp" width="100%" alt="bloodyframes. Videos from code: save the file, see it, checked before it is drawn. Blood drips from the big red letters of the name into a row of empty frames, and each frame it fills becomes one picture of someone running.">
</picture>
</h1>

**bloodyframes makes videos from code.** You write a function that returns the picture for a frame number. It draws every frame, adds the
sound and saves an MP4.

It is a rewrite of [fframes](https://github.com/dmtrKovalenko/fframes) in the [Blood](https://blood-lang.org) language: there the engine and
the scenes are Rust, here both are Blood. **On our test film it exports 2.5 times as fast with an NVIDIA card and 1.4 times without one.**
fframes still [does some things this cannot](#bloodyframes-or-fframes).

Early work, made and tested on Windows. An independent project, not affiliated with the Blood or fframes teams.

[The idea](#the-idea-in-30-seconds) · [Compared with fframes](#bloodyframes-or-fframes) · [Install](#install) · [First film](#your-first-film) · [A scene](#a-scene) · [What works](#what-works) · [Check a film](#check-a-film) · [For your agent](#for-your-coding-agent) · [How it works](#how-it-works) · [Limits](#limits) · [Credits](#credits)

## The idea in 30 seconds

<picture>
  <source media="(prefers-reduced-motion: reduce) and (max-width: 640px)" srcset="docs/assets/explainer-mobile.png">
  <source media="(prefers-reduced-motion: reduce)" srcset="docs/assets/explainer.png">
  <source media="(max-width: 640px)" srcset="docs/assets/explainer-mobile.webp">
  <img src="docs/assets/explainer.webp" width="100%" alt="Silent film in five steps. A video is a row of pictures: eight pictures of a runner, shown quickly, run. You write one function: a frame number goes in, a picture comes out. Save a change: it is checked, compiled and shown. Several workers draw frames at the same time, and one encoder puts them in order into one film. A race against fframes: bloodyframes exports the same film faster, on the graphics card and with x264. The numbers are in the table under Speed.">
</picture>

This film, the banner and the other pictures on this page are made with bloodyframes. Their code is in [`examples/brand`](examples/brand).

## bloodyframes or fframes?

<picture>
  <source media="(max-width: 640px)" srcset="docs/assets/speed-mobile.png">
  <img src="docs/assets/speed.png" width="100%" alt="Bar chart of export times, shorter is better. bloodyframes is faster than fframes at the same film, with graphics card encoding and with x264. The table below has the numbers.">
</picture>

<!-- The numbers are here, in the text at the top and in examples/brand/numbers.blood. Change all three, then draw speed and explainer again. -->

| The same film | bloodyframes, card | fframes, card | bloodyframes, x264 | fframes, x264 |
|---|---|---|---|---|
| Seconds to export | **2.9** | 7.2 | **8.4** | 11.3 |
| Seconds of processor time | **9.1** | 13.1 | **65.0** | 90.3 |
| Most memory | **0.9 GB** | 1.7 GB | **2.3 GB** | 3.1 GB |
| Most memory of the card | **0.7 GB** | 1.7 GB | - | - |
| Size of the file | 15.4 MB | **12.5 MB** | **5.2 MB** | 6.2 MB |
| Quality after encoding (PSNR, higher is better) | **58.2 dB** | 53.3 dB | **52.8 dB** | 51.4 dB |

"Card" draws and encodes on the graphics card, "x264" does both on the processor.

<details>
<summary><b>How this was measured</b></summary>

- **The film** is a real one: 1080x1920, 836 frames, with captions, footage and sound. fframes was handed its frames as finished SVG.
- **Each number is the middle of seven runs,** in turns, on a 6-core desktop PC in everyday use with an RTX 3070. A run counted only when the
  PC was fairly quiet before and after it. It is one film on one PC: others can turn out differently.
- **Quality** compares each file with the same program's own drawing, stored without loss.
- **This compares two designs, not two languages.** The code that draws on the graphics card is C.

</details>

| | bloodyframes | fframes |
|---|---|---|
| Engine and scenes | Blood, with C for the graphics card and the preview window | Rust |
| Drawing on the graphics card | NVIDIA | every brand, through Vulkan or Metal |
| 3D and shaders without a graphics card | no | yes |
| Windows | yes, the main system | yes |
| Linux | builds, little tested | yes |
| macOS | never built | yes |
| Editor in the browser, comments in the preview | no | yes |

**Take bloodyframes** when you are on Windows with an NVIDIA card, want quick exports or like Blood. **Take fframes** for macOS, other graphics
cards or something that has been in use for longer. [PARITY.md](PARITY.md) goes through every feature.

## Install

There is no ready-made download yet. You build it from source, and need the Blood compiler afterwards too: `bf` compiles your scenes with it.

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

## Your first film

These commands are for a Bash window such as Git Bash. In PowerShell, write `.\bf.exe`.

```sh
./bf.exe new ../my-film                  # a folder with a small scene to change
./bf.exe preview ../my-film              # a window that follows every save; --web for the browser
./bf.exe render ../my-film ../film.mp4  # the film
```

Change `../my-film/scene.blood` and save. The new picture is there after one to two seconds, and a mistake is shown with its line. Fonts, pictures,
footage and sound go in `../my-film/media`. Keep films outside the `bloodyframes` folder: building the program compiles every scene in it.

`render` uses the graphics card when it can and the processor otherwise. For a quick look, add `--draft --range 1s..2s`. The ending of the file
decides what it becomes: `.mp4`, `.mov`, `.webm`, `.gif` and more. `./bf.exe help render` has all options.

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

Open it with `./bf.exe preview examples/brand/ball.blood`, change `5.0 * light` to `9.0 * light` and save. The window follows.

| To copy from | It shows |
|---|---|
| [`hello`](examples/hello/scene.blood), [`dots`](examples/dots/scene.blood) | things that move, a spring, measured text |
| [`scenes`](examples/scenes/scene.blood) | several scenes with transitions |
| [`text`](examples/text/scene.blood), [`captions`](examples/captions/scene.blood) | text layout, words that light up as they are spoken |
| [`media`](examples/media/scene.blood) | sound and footage. Run `python examples/media/make_media.py` first, it makes the files |
| [`shaders`](examples/shaders/scene.blood), [`three`](examples/three/scene.blood), [`lottie`](examples/lottie/scene.blood) | shaders, 3D, Lottie files |
| [`brand`](examples/brand/README.md) | the blood of this page: wet letters, drips, the runner, halftone, torn labels |

[The reference](skills/bloodyframes/references/api.md) has everything a scene can use.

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
| Scenes | Easing, springs, timelines, several scenes with transitions |
| Drawing | SVG shapes, strokes, gradients, patterns, clips, masks, filters, blend modes, pictures |
| Text | Fonts by family and weight, from the scene's folder or the system, line breaking, right-to-left text, emoji in colour |
| Captions | WebVTT, SRT, Whisper files and timed words, with four ways to mark the spoken word |
| Footage | Clips inside a film: cut, slowed down, sped up, looped, backwards |
| Sound | Several tracks, fades, ducking, effects, loudness, and bars that follow the sound |
| Lottie | Most shape animations, without effects or expressions |
| Shaders | Shadertoy and Skia source as it is, with your own values, pictures and clips |
| 3D | Lights, soft shadows, reflections, extruded text, `.glb` models, depth of field, films on surfaces |
| Export | MP4, MOV, MKV, WebM, GIF, WebP and pictures. H.264, H.265, AV1, VP9 and ProRes, transparent films |
| **Planned** | macOS, shaders and 3D without a graphics card |

## Check a film

<picture>
  <source media="(max-width: 640px)" srcset="docs/assets/tools-mobile.png">
  <img src="docs/assets/tools.png" width="100%" alt="Three real outputs for a small film of a hopping drop. still --ids: outlines and names on every element. onion: nine moments of the hop in one picture, with its path. audio --waveform: the wave of a heartbeat with its loudness.">
</picture>

```sh
./bf.exe inspect my-film                                           # mistakes: wrong names, missing files and fonts, cut-off text
./bf.exe inspect my-film --pops                                    # also what appears or jumps suddenly
./bf.exe strip my-film --out sheet.png                             # many frames on one sheet
./bf.exe still my-film 2s near.png --ids                           # one frame, with the name of every element
./bf.exe still my-film 2s near.png --around title --zoom 4         # a close-up of one of them
./bf.exe onion my-film 1s..2s --out onion.png                      # a movement in one picture
./bf.exe audio my-film --waveform wave.png                         # how loud it is, with advice
```

## For your coding agent

Claude Code, Codex, Hermes and others can do all of it for you. Paste this, with your own words for the ones in capitals:

```text
Clone https://github.com/tuancookiez-hub/bloodyframes and read its AGENTS.md.
Install what it needs, and ask me before you do.
Then make a video with it: YOUR IDEA, SECONDS long.
```

[AGENTS.md](AGENTS.md) shows the agent the way. The [skill](skills/bloodyframes/SKILL.md) teaches it to write scenes and to check them. To install the
skill alone:

```sh
npx skills add tuancookiez-hub/bloodyframes
```

<details>
<summary><b>A longer message, when bf.exe is built already</b></summary>

```text
Make a video with bloodyframes in this repository.
What it should show: YOUR IDEA. Length: SECONDS.

Read skills/bloodyframes/SKILL.md and the
reference beside it first.
Write the scene in ../films/NAME/scene.blood. Its fonts,
pictures and sounds go in ../films/NAME/media.
Use only what the table "What works" lists.
Each frame may depend only on its frame number.

Check your work:
./bf.exe inspect ../films/NAME
./bf.exe strip ../films/NAME --out ../films/sheet.png
Look at the sheet and fix what looks wrong.
./bf.exe inspect ../films/NAME --pops
./bf.exe audio ../films/NAME
Then make the film and tell me where it is:
./bf.exe render ../films/NAME ../films/NAME.mp4
```

</details>

## How it works

<picture>
  <source media="(prefers-reduced-motion: reduce) and (max-width: 640px)" srcset="docs/assets/how-mobile.png">
  <source media="(prefers-reduced-motion: reduce)" srcset="docs/assets/how.png">
  <source media="(max-width: 640px)" srcset="docs/assets/how-mobile.webp">
  <img src="docs/assets/how.webp" width="100%" alt="Diagram. You write scene.blood. Blood compiles it into a library: a frame number goes in and SVG comes out. The engine reads the SVG and the fonts, pictures, footage and sound in the media folder. The processor or an NVIDIA GPU draws. FFmpeg makes film.mp4.">
</picture>

- **Your scene becomes a small library,** which `bf.exe` loads. After a change only the scene is compiled, not the renderer.
- **It runs on a thread of its own.** A scene that never ends is given up after 10 seconds or 2 GB, and the preview goes on with your next save.
- **SVG is what passes between a scene and the renderer,** so you can write what you already know.
- **With an NVIDIA card, finished frames never leave it.** The card draws them, filters included, and encodes them. FFmpeg reads clips and joins
  picture and sound. A frame the card cannot draw is drawn by the processor, and `--draw processor` keeps all drawing off the card. When its
  encoder is busy, or the driver is older than October 2022, FFmpeg encodes. `preview`, `still` and `strip` use the processor.
- **Workers draw frames at the same time, and one encoder takes them in order.** Clips are opened before the film reaches them, and frames of a
  clip that the film never shows are left out.

## Limits

- It is version 0.1.0, and Blood itself is an early pre-alpha. Expect both to change.
- A frame must depend only on its number. Frames are drawn at the same time and out of order.
- Width and height must be even.
- SVG it does not know is left out while drawing. `inspect` tells you.
- Only NVIDIA cards can draw SVG or encode. Shaders and 3D run on any card with OpenGL 3.3.
- The first export after an edit takes a few seconds longer: the scene is compiled again, this time for speed.
- When a clip starts in the middle of a long recording, the preview can stand still for a moment.

## Developing

| Folder | What is in it |
|---|---|
| `cli`, `preview`, `web` | The commands, the preview window, the preview in the browser |
| `scene`, `kit` | Compiling and running scenes, and what a scene can use |
| `paint`, `text` | From SVG to drawing, fonts and text |
| `gpu`, `opengl` | Drawing on the NVIDIA card, and OpenGL for shaders and 3D |
| `captions`, `lottie`, `shader`, `three` | One for each kind of content |
| `media`, `audio`, `export` | Pictures and clips, sound, encoding the film |

[AGENTS.md](AGENTS.md) has the rules and the way of a frame, for people and coding agents. Tests are beside what they test, in files that end in `tests.blood`. `blood test` runs them.

- After changing `kit/` or `web/`, run `python tools/embed.py`. After changing `gpu_kernel.c` or `gpu_filter_kernel.c`, run `python tools/kernel.py`.
- To draw the pictures on this page again, see [`examples/brand`](examples/brand/README.md). `tools/icon.py` makes the program's icon.
- fframes' speed test with 99,000 circles: `./bf.exe bench export FONT.ttf 300 out path/to/ffmpeg.exe nvenc gpu 4`

## Credits

- [fframes](https://github.com/dmtrKovalenko/fframes) by Dmitriy Kovalenko (MIT): the design, the colour conversion and a speed test.
- [lottie-web](https://github.com/airbnb/lottie-web) (MIT): the formulas of the Lottie player.
- [Blood](https://github.com/anomalyco/blood) by Anomaly: the language, and its `svg`, `image` and `xml` packages. The look of this page follows
  the art direction of [blood-lang.org](https://blood-lang.org); the pictures are our own.
- [Anton](https://github.com/googlefonts/AntonFont) and [OpenMono](https://github.com/anomalyco/openmono) (SIL Open Font License 1.1) are the
  letters in the pictures.

bloodyframes is MIT licensed. See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
