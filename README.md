<h1 align="center">
<picture>
  <source media="(prefers-reduced-motion: reduce) and (max-width: 640px)" srcset="docs/assets/banner-mobile.png">
  <source media="(prefers-reduced-motion: reduce)" srcset="docs/assets/banner.png">
  <source media="(max-width: 640px)" srcset="docs/assets/banner-mobile.webp">
  <img src="docs/assets/banner.webp" width="100%" alt="bloodyframes. Videos from code: save the file, see it, checked before it is drawn. Blood drips from the big red letters of the name into a row of empty frames, and each frame it fills becomes one picture of someone running.">
</picture>
</h1>

<p align="center">
  <a href="https://github.com/tuancookiez-hub/bloodyframes/blob/main/LICENSE"><img src="https://img.shields.io/github/license/tuancookiez-hub/bloodyframes?style=flat-square&color=dc1f3a" alt="MIT License"></a>
  <a href="https://blood-lang.org"><img src="https://img.shields.io/badge/written%20in-Blood-dc1f3a?style=flat-square" alt="Written in Blood"></a>
  <a href="https://github.com/tuancookiez-hub/bloodyframes/releases/latest"><img src="https://img.shields.io/github/v/release/tuancookiez-hub/bloodyframes?style=flat-square&color=dc1f3a" alt="Release"></a>
  <a href="#install"><img src="https://img.shields.io/badge/platform-Windows%20%7C%20macOS%20%7C%20Linux-2d2d2d?style=flat-square" alt="Platforms"></a>
  <a href="https://github.com/tuancookiez-hub/bloodyframes/actions/workflows/check.yml"><img src="https://img.shields.io/github/actions/workflow/status/tuancookiez-hub/bloodyframes/check.yml?branch=main&style=flat-square&label=check" alt="CI check"></a>
  <a href="https://github.com/tuancookiez-hub/bloodyframes/commits/main"><img src="https://img.shields.io/github/last-commit/tuancookiez-hub/bloodyframes/main?style=flat-square&color=dc1f3a" alt="Last commit"></a>
</p>

**bloodyframes makes videos from code.** You write a function that returns the picture for a frame number. It draws every frame, adds the
sound and saves an MP4.

**It is light: you can go on working while it makes a film.** Your other programs come first, and there is little to do: for our test film it needed
4.3 seconds of processor time and 1.1 GB of memory, with a graphics card. [fframes](https://github.com/dmtrKovalenko/fframes) needed 7.4 seconds and
2.8 GB, and [HyperFrames](https://github.com/heygen-com/hyperframes), which draws in a web browser, 143 seconds and 3.7 GB.

The engine and the scenes are written in [Blood](https://blood-lang.org). A preview follows every save within a second or two, there is an editor in the
browser, and with its commands a coding agent can see and check a film. [The comparison](#how-light-it-is) also says where the others are ahead.

**Version 0.1.0** is the first release: [download it, or read what is in it](https://github.com/tuancookiez-hub/bloodyframes/releases/latest). Made and tested on Windows. An independent project, not affiliated with the Blood, fframes or HyperFrames teams.

[The idea](#the-idea-in-30-seconds) · [How light it is](#how-light-it-is) · [Install](#install) · [First film](#your-first-film) · [A scene](#a-scene) · [What works](#what-works) · [Check a film](#check-a-film) · [For your agent](#for-your-coding-agent) · [How it works](#how-it-works) · [Limits](#limits) · [Credits](#credits)

## The idea in 30 seconds

<picture>
  <source media="(prefers-reduced-motion: reduce) and (max-width: 640px)" srcset="docs/assets/explainer-mobile.png">
  <source media="(prefers-reduced-motion: reduce)" srcset="docs/assets/explainer.png">
  <source media="(max-width: 640px)" srcset="docs/assets/explainer-mobile.webp">
  <img src="docs/assets/explainer.webp" width="100%" alt="Silent film in five steps. A video is a row of pictures: eight pictures of a runner, shown quickly, run. You write one function: a frame number goes in, a picture comes out. Save a change: it is checked, compiled and shown. Several workers draw frames at the same time, and one encoder puts them in order into one film. The same film needs less processor time than with fframes and far less than with HyperFrames. The numbers are in the table below.">
</picture>

This film, the banner and the other pictures on this page are made with bloodyframes. Their code is in [`examples/brand`](examples/brand).

## How light it is

<picture>
  <source media="(max-width: 640px)" srcset="docs/assets/speed-mobile.png">
  <img src="docs/assets/speed.png" width="100%" alt="Bar chart for the same film, less is better. Processor time: bloodyframes 4.3 seconds, fframes 7.4, HyperFrames 143. Most memory: bloodyframes 1.1 GB, fframes 2.8, HyperFrames 3.7.">
</picture>

<!-- The numbers are here, in the text at the top and in examples/brand/numbers.blood. Change all three, then draw speed and explainer again. -->

Each program was held to a quarter of the processor, on a PC that was in use:

| The same film | Processor time | Most memory | Seconds to export | File |
|---|---|---|---|---|
| **bloodyframes, with a graphics card** | **4.3 s** | **1.1 GB** | **3.3** | 12.5 MB |
| fframes, with a graphics card | 7.4 s | 2.8 GB | 5.2 | 19.8 MB |
| HyperFrames, with a graphics card | 143 s | 3.7 GB | 70 | 11.6 MB |
| **bloodyframes, without** | **61 s** | **1.7 GB** | **22** | 5.2 MB |
| fframes, without | 89 s | 3.6 GB | 33 | 6.2 MB |
| HyperFrames, without | 160 s | 3.8 GB | 74 | 5.1 MB |

Processor time is the time of all cores added up. It says best how much a program takes from everything else you do.

**In films made of shaders it is a tie with fframes:** its own example `neon-triangle` takes both 1.5 to 1.6 seconds of processor time and 2 seconds in all. bloodyframes
needs half the memory for it, 0.8 GB instead of 1.6.

<details>
<summary><b>How this was measured</b></summary>

- **The film** is a real one: 28 seconds, 1080x1920, 836 frames, with captions, footage and sound.
- **Each number is the middle of three to five runs,** in turns, after one that did not count, on a 6-core desktop PC with an RTX 3070. Windows held each program
  and all it started to a quarter of the processor. The PC was in use, so the seconds vary: HyperFrames took 67 to 123 with the card. Processor time and memory vary less.
- **fframes 1.5.0** ran in its fastest way, with Vulkan, which needed a change of one line on Windows. Its usual way there, with NVENC, took 16.4 s of
  processor time and 4.5 GB. It was handed its frames as finished SVG, which spares it work.
- **HyperFrames 0.10.72** draws web pages, so we rebuilt the film for it. Somebody who knows it better may make it quicker. In two of five runs it did not find the
  card's encoder and used the processor instead; those are not counted. Its experimental fast capture took longer.
- **The files were not matched for quality.** Each program used settings that look good, so compare the sizes with care.
- **This compares designs, not languages.** The code that draws on the graphics card is C.
- It is one film on one PC. Others can turn out differently.

</details>

### What is different

| | bloodyframes | fframes | HyperFrames |
|---|---|---|---|
| You write | Blood that returns SVG | Rust that returns SVG | HTML, CSS and JavaScript |
| What draws | its own renderer, in Blood, with C for the graphics card | Skia | a web browser |
| On the graphics card | through CUDA or Vulkan, so far only tried on NVIDIA cards | every brand, through Vulkan or Metal | what the browser can do |
| Preview | a window on Windows, an editor in the browser on every system | a window on every system | an editor in the browser, or its app |
| Windows | yes, the main system | yes | yes |
| macOS | builds and passes its tests on GitHub's Mac, draws on the processor | yes | yes |
| Linux | builds, little tested | yes | yes |
| Films inside a web page | no | yes, as WebAssembly | yes |

**Where the others are ahead:** fframes on macOS and Linux, inside web pages, as a library for programs of your own, and by its time in use. HyperFrames by all that
a web page can show, HDR, rendering in the cloud, an app for people who do not write code, and a very large community. [PARITY.md](PARITY.md) goes through every
feature of fframes, with what is still open here.

## Install

**Windows 10 or 11, 64-bit.** In PowerShell:

```powershell
irm https://raw.githubusercontent.com/tuancookiez-hub/bloodyframes/main/tools/install.ps1 | iex
```

[It](tools/install.ps1) shows what is missing and asks before it changes anything. Then it gets Blood, Clang, Microsoft's C++ tools and FFmpeg where they are
missing, builds the program in `bloodyframes` in your user folder, and puts it on the search path as `bf`. Started again, it brings all of that up to date.

You need the compilers afterwards too: your scenes are programs, and `bf` compiles them.

Have you got Blood 0.0.28, Clang, the C++ tools and FFmpeg already? Then take
[bloodyframes-windows-x64.zip](https://github.com/tuancookiez-hub/bloodyframes/releases/latest/download/bloodyframes-windows-x64.zip): the program is in it, built.

<details>
<summary><b>Step by step instead</b></summary>

1. Install Clang 16 or newer with `lld-link`, for example [LLVM](https://github.com/llvm/llvm-project/releases), and the
   [Visual Studio Build Tools](https://visualstudio.microsoft.com/downloads/) with the C++ workload and a Windows SDK.
2. Install Blood 0.0.28, in PowerShell. It has to be this version, because Blood changes quickly:

```powershell
curl.exe -fsSLO https://raw.githubusercontent.com/anomalyco/blood/HEAD/tools/install/install.ps1
powershell -ExecutionPolicy Bypass -File install.ps1 -Version 0.0.28
```

3. Get [FFmpeg](https://ffmpeg.org/download.html). It does the encoding.
4. Build:

```sh
git clone https://github.com/tuancookiez-hub/bloodyframes.git
cd bloodyframes
blood pkg fetch
blood build -o bf.exe
```

`blood test` runs its tests, which takes a few minutes.

</details>

A graphics card is optional. Without one, the processor does the work.

**Linux, x86-64:** get Blood 0.0.28 from its [releases](https://github.com/anomalyco/blood/releases), Clang and FFmpeg, then step 4 with `-o bf`.
`preview` opens in the browser there. Only tried in Ubuntu under WSL2.

**macOS, with Apple's processor:** the same, with FFmpeg from Homebrew. GitHub's Mac builds it, runs all tests and makes films
once a week. `preview` opens in the browser there.

Linux and macOS are not a priority here. If something does not work there, a pull request is welcome.

## Your first film

```sh
bf new my-film                  # a folder with a small scene to change
bf preview my-film              # a window that follows every save; --web for the editor in the browser
bf render my-film film.mp4      # the film
```

Without the installer, write the way to the program instead of `bf`: `../bloodyframes/bf.exe`.

Change `my-film/scene.blood` and save. The new picture is there after one to two seconds, and a mistake is shown with its line. Fonts, pictures,
footage and sound go in `my-film/media`. `new` can also start with three scenes, captions and music: `--template story --size 1080x1920`.
Keep films outside the `bloodyframes` folder: building the program compiles every scene in it.

**Write on the film:** a right click on the picture in the preview opens a field for a comment, and dragging with the right button draws first. An agent that
reads along gets each comment at once.

`render` uses the graphics card when it can and the processor otherwise, in a quality that is hard to tell from the original. For a quick look, add
`--draft --range 1s..2s`. The ending of the file decides what it becomes: `.mp4`, `.mov`, `.webm`, `.gif`, or any other kind that FFmpeg writes.
`bf help render` has all options.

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

Open it with `bf preview examples/brand/ball.blood`, change `5.0 * light` to `9.0 * light` and save. The window follows.

| To copy from | It shows |
|---|---|
| [`hello`](examples/hello/scene.blood), [`dots`](examples/dots/scene.blood) | things that move, a spring, measured text |
| [`scenes`](examples/scenes/scene.blood) | several scenes with transitions |
| [`text`](examples/text/scene.blood), [`captions`](examples/captions/scene.blood) | text layout, words that light up as they are spoken |
| [`media`](examples/media/scene.blood) | sound and footage. Run `python examples/media/make_media.py` first, it makes the files |
| [`shaders`](examples/shaders/scene.blood), [`glass`](examples/shaders/glass.blood) | shaders, and glass and water that change the picture below them |
| [`three`](examples/three/scene.blood), [`lottie`](examples/lottie/scene.blood) | 3D, Lottie files |
| [`brand`](examples/brand/README.md) | the blood of this page: wet letters, drips, the runner, halftone, torn labels |

[The reference](skills/bloodyframes/references/api.md) has everything a scene can use.

## What works

<picture>
  <source media="(prefers-reduced-motion: reduce) and (max-width: 640px)" srcset="docs/assets/features-mobile.png">
  <source media="(prefers-reduced-motion: reduce)" srcset="docs/assets/features.png">
  <source media="(max-width: 640px)" srcset="docs/assets/features-mobile.webp">
  <img src="docs/assets/features.webp" width="100%" alt="Six moving samples. Captions that light up word by word. The word MASK cut out of a gradient. Drops melted together by a filter. A film playing inside the film, forwards, backwards and at double speed. Bars that follow a heartbeat sound. A beating heart from a Lottie file.">
</picture>

| Part | Today |
|---|---|
| Scenes | Easing, springs, timelines, several scenes with transitions |
| Drawing | SVG shapes, strokes, gradients, patterns, clips, masks, filters, blend modes, pictures, and pictures made pixel by pixel |
| Text | Fonts by family, weight and width, from the scene's folder or the system, every axis and feature of a font, line breaking, right-to-left text, text from top to bottom, emoji in colour |
| Captions | WebVTT, SRT, Whisper files and timed words, with four ways to mark the spoken word |
| Footage | Clips inside a film: cut, slowed down, sped up, looped, backwards. Colour grading, also with `.cube` files. Films at 23.976, 29.97 and 59.94 frames a second |
| Sound | Several tracks, fades, ducking, effects, loudness, a limiter, and bars that follow the sound. The tempo, beats and bars of music, so that cuts land on them |
| Lottie | Most shape animations, without effects or expressions |
| Shaders | Shadertoy and Skia source as it is, with your own values, pictures and clips. They can bend and blur the picture below them: frosted glass, lenses, water |
| 3D | Lights, soft shadows, reflections, extruded text whose letters move one by one, `.glb` models, own shapes with bones and morphs, keyframe clips, depth of field, films on surfaces |
| Preview | A window on Windows, or an editor in the browser: time line, the scene's text, the files in `media`, and comments that reach your agent |
| Export | MP4, MOV, MKV, WebM, GIF, WebP, pictures, and every other kind that FFmpeg writes. H.264, H.265, AV1, VP9, ProRes, or any encoder of FFmpeg with its settings; 4:4:4 and 10 bit; transparent films |
| Versions | `bf.option("title", "Take one")` in the scene, and `--with title="Take two"` makes another film of it |

## Check a film

<picture>
  <source media="(max-width: 640px)" srcset="docs/assets/tools-mobile.png">
  <img src="docs/assets/tools.png" width="100%" alt="Three real outputs for a small film of a hopping drop. still --ids: outlines and names on every element. onion: nine moments of the hop in one picture, with its path. audio --waveform: the wave of a heartbeat with its loudness.">
</picture>

```sh
bf inspect my-film                                           # mistakes, each with its line and what to write instead
bf inspect my-film --pops                                    # also what appears or jumps suddenly
bf strip my-film --out sheet.png                             # many frames on one sheet
bf strip my-film 1s,2s,Intro@0.5s --crop 0%,60%,100%,40%     # chosen moments, and only a part of them
bf still my-film 2s near.png --ids                           # one frame, with the name of every element
bf still my-film 2s near.png --around title --zoom 4         # a close-up of one of them
bf onion my-film 1s..2s --out onion.png                      # a movement in one picture
bf timeline my-film                                          # scenes and sounds: when, how loud
bf beats music.mp3                                           # the tempo, and when each bar begins
bf audio my-film --waveform wave.png                         # how loud it is, with advice
```

## For your coding agent

Claude Code, Codex, Hermes and others can do all of it for you. Paste this, with your own words for the ones in capitals:

```text
Clone https://github.com/tuancookiez-hub/bloodyframes and read its AGENTS.md.
Install what it needs, and ask me before you do.
Then make a video with it: YOUR IDEA, SECONDS long.
```

[AGENTS.md](AGENTS.md) shows the agent the way. The [skill](skills/bloodyframes/SKILL.md) teaches it to write scenes and to check them. Agents use the same
commands as you, no server is needed: with `--json` each answers with a line of JSON, and a mistake comes as `{"error", "file", "line"}`. To install the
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
bf inspect ../films/NAME
bf strip ../films/NAME --out ../films/sheet.png
Look at the sheet and fix what looks wrong.
bf inspect ../films/NAME --pops
bf audio ../films/NAME
Then make the film and tell me where it is:
bf render ../films/NAME ../films/NAME.mp4
```

</details>

## How it works

<picture>
  <source media="(prefers-reduced-motion: reduce) and (max-width: 640px)" srcset="docs/assets/how-mobile.png">
  <source media="(prefers-reduced-motion: reduce)" srcset="docs/assets/how.png">
  <source media="(max-width: 640px)" srcset="docs/assets/how-mobile.webp">
  <img src="docs/assets/how.webp" width="100%" alt="Diagram. You write scene.blood. Blood compiles it into a library: a frame number goes in and SVG comes out. The engine reads the SVG and the fonts, pictures, footage and sound in the media folder. The processor or a graphics card draws. FFmpeg makes film.mp4.">
</picture>

- **Your scene becomes a small library,** which `bf.exe` loads. After a change only the scene is compiled, not the renderer.
- **It runs on a thread of its own.** A scene that never ends is given up after 10 seconds or 2 GB, and the preview goes on with your next save.
- **SVG is what passes between a scene and the renderer,** so you can write what you already know.
- **With an NVIDIA card, finished frames never leave it.** The card decodes the clips, draws the frames, with their filters, shaders and 3D, and encodes them. A
  film without sound is finished then. Otherwise FFmpeg reads the sound and joins it with the picture. It also reads clips that the card cannot, such as 10-bit
  ones. A frame the card cannot draw is drawn by the processor, and so is what lies below a shader that changes it. `--draw processor` keeps all drawing off the card.
- **Other cards** draw through Vulkan 1.2, which comes with their driver, and FFmpeg encodes on them where it can. Nobody has tried an AMD or Intel card
  yet: tell us how it went.
- `still` and `strip` use the processor. `preview` does too, until a film gets too heavy for it.
- **An export steps back** when another program wants the processor. It takes what is left over, and `--jobs 2` makes it take less.
- **Workers draw frames at the same time, and one encoder takes them in order.** Clips are opened before the film reaches them, and frames of a
  clip that the film never shows are left out.

**Three quarters of it is Blood:** the renderer for SVG and text, 3D models, Lottie, captions, the sound mixer, the film file, the commands, and all that a scene
can use. C is where a driver or the system is called, 18% of the lines: the graphics card, OpenGL, the preview window, starting FFmpeg, loading a scene. The page of the
editor is HTML, CSS and JavaScript, 5%, and the kernels for graphics cards are GLSL.

## Limits

- It is version 0.1.0, and Blood itself is an early pre-alpha. Expect both to change.
- A frame must depend only on its number. Frames are drawn at the same time and out of order.
- Width and height must be even.
- SVG it does not know is left out while drawing. `preview`, `render` and `inspect` tell you.
- Cards need Vulkan 1.2 to draw. AMD and Intel cards are untested. Shaders and 3D use any card with OpenGL 3.3, and the processor where there is none.
- The editor in the browser was only tried in Chrome on Windows. Comments last as long as the preview: `Copy all` takes them along.
- Long lines of Chinese or Japanese are not broken by themselves yet, because they have no spaces.
- The first export after an edit takes a few seconds longer: the scene is compiled again, this time for speed.
- When a clip starts in the middle of a long recording, the preview can stand still for a moment.

## Developing

| Folder | What is in it |
|---|---|
| `cli`, `preview`, `web` | The commands, the preview window, the preview in the browser |
| `scene`, `kit` | Compiling and running scenes, and what a scene can use |
| `paint`, `text` | From SVG to drawing, fonts and text |
| `gpu`, `opengl` | Drawing, decoding and encoding on the graphics card, and OpenGL for shaders and 3D |
| `captions`, `lottie`, `shader`, `three` | One for each kind of content |
| `media`, `audio`, `export` | Pictures and clips, sound, encoding the film |

[AGENTS.md](AGENTS.md) has the rules and the way of a frame, for people and coding agents. Tests are beside what they test, in files that end in `tests.blood`. `blood test` runs them.

- After changing `kit/` or `web/`, run `python tools/embed.py`. After changing a kernel in `gpu/`, run `python tools/kernel.py`.
- To draw the pictures on this page again, see [`examples/brand`](examples/brand/README.md). `tools/icon.py` makes the program's icon.
- fframes' speed test with 99,000 circles: `bf bench export FONT.ttf 300 out path/to/ffmpeg.exe nvenc gpu 4`

## Credits

- [fframes](https://github.com/dmtrKovalenko/fframes) by Dmitriy Kovalenko (MIT): the design, the colour conversion and a speed test.
- [lottie-web](https://github.com/airbnb/lottie-web) (MIT): the formulas of the Lottie player.
- [Blood](https://github.com/anomalyco/blood) by Anomaly: the language, and its `svg`, `image` and `xml` packages. The look of this page follows
  the art direction of [blood-lang.org](https://blood-lang.org); the pictures are our own.
- [Anton](https://github.com/googlefonts/AntonFont) and [OpenMono](https://github.com/anomalyco/openmono) (SIL Open Font License 1.1) are the
  letters in the pictures.

## Contributing

Bug reports, ideas and pull requests are welcome: [CONTRIBUTING.md](CONTRIBUTING.md) says how to build it and what to look out for. Found a security hole? Please tell it
[in private](SECURITY.md).

## Licence

Copyright (c) 2026 [tuancookiez-hub](https://github.com/tuancookiez-hub). bloodyframes is open source under the [MIT License](LICENSE): use it, change it and sell it, also in closed programs. Your films are yours. What comes from others keeps its own licence: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

**Say where it comes from.** The licence asks you to keep the copyright notice in every copy, also when you take only a larger part of the code. A link to
[bloodyframes](https://github.com/tuancookiez-hub/bloodyframes) where your users can see it is not required, but very welcome.

## Support

<a href="https://ko-fi.com/tuandev"><img src="https://raw.githubusercontent.com/tuancookiez-hub/.github/main/assets/kofi.png" width="640" alt="Buy me a coffee: scan the code or click to open ko-fi.com/tuandev"></a>
