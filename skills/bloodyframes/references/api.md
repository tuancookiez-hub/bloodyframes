# The bloodyframes API

Everything a scene can use. All of it starts with `bf.`, and 3D with `bf3.`; there is nothing to import. Times are seconds. Files are
named as they are in the `media` folder beside the scene: `"logo.png"`.

[A film](#a-film) · [The language](#the-language-in-two-minutes) · [Film and scenes](#film-and-scenes) · [The picture](#the-picture) ·
[Movement](#movement) · [Text](#text-and-fonts) · [Colours and transforms](#colours-transforms-chance) · [Pictures and clips](#pictures-and-clips) ·
[Sound](#sound) · [Shaders](#shaders) · [Captions](#captions) · [Lottie](#lottie) · [3D](#3d) · [Files and messages](#files-and-messages) · [Options](#options-of-a-film) ·
[Traps](#traps) · [Commands](#commands) · [Comments](#comments) · [Looking closer](#looking-closer-and-listening)

## A film

A film is a folder with a `scene.blood` and a `media` folder. `film` says what it is, and `draw` gives the picture of one frame.

```blood
namespace scene

const TITLE: bf.Font = bf.Font { size: 140.0, weight: 700 }

pub fn film() -> bf.Film {
    bf.Film {
        background: "#0a0a0a",
        audio: [bf.Track { file: "music.mp3", gain_db: -14.0, fade_out: 2.0 }],
        scenes: [bf.Scene { name: "Title", seconds: 3.0 }, bf.Scene { name: "End", seconds: 2.0, enter: .Fade(0.5) }],
    }
}

pub fn draw(f: bf.Frame) -> bf.Svg needs { bf.Renderer } {
    match f.scene {
        "Title" => title(f),
        _ => bf.svg"<circle cx='960' cy='540' r='200' fill='#dc1f3a'/>",
    }
}

/// The line grows until it is as long as the words.
fn title(f: bf.Frame) -> bf.Svg needs { bf.Renderer } {
    let line = f.move_to(0.5, 1.2, 0.0, TITLE.width("Hello"), .EaseOut)
    bf.svg"""
    <text x="160" y="540" $TITLE fill="#fff">Hello</text>
    <rect x="160" y="580" width="$line" height="12" fill="#dc1f3a"/>
    """
}
```

A short film needs only `bf.Film { seconds: 5.0 }` and a `draw`. The other `.blood` files in the folder belong to the film too. A function
in one with `namespace parts` is called as `parts.name()`.

## The language in two minutes

- **Numbers have a kind.** `5.0` has a point and `5` is a count. They do not mix: write `n.to_f64()`, or `x.round().to_u64()`. Sizes, times and
  places are `f64` and need the point. `width`, `height`, `fps`, `f.index` and font weights are counts.
- **A count cannot go below 0.** `f.index - 5` ends the film at frame 0. Write `f.index.to_f64() - 5.0`.
- **`let` makes a value,** and it can be changed later. Write down the kind of a number that is only used in a picture, and of every list:

```blood
let size: f64 = 40.0
let names: Vec<str> = ["Ada", "Grace", "Lin"]
let rows: Vec<bf.Svg> = [bf.svg"<text x='80' y='${120 + n * 80}' font-size='$size' fill='#fff'>${names[n]}</text>" for n in 0..names.len()]
if f.seconds > 1.0 { size += 8.0 }
bf.svg"$rows<rect y='400' width='${size * 4.0}' height='8' fill='#fff'/>"
```

- **A struct** is written with its fields, and those with a default can be left out: `bf.Track { file: "a.mp3", at: 1.0 }`. `..other` takes the
  rest from another one.
- **A choice** begins with a point: `.EaseOut`, `.Fade(0.5)`, `.Spring { stiffness: 180.0, damping: 12.0 }`.
- **Values go into a function in order, without names.** Only settings at the end have names, where this page shows them:
  `font.lines(words, 900.0, line_height: 1.3)`.
- **Asking the renderer.** Measured text, files, clip lengths, shaders, captions, Lottie and 3D are questions to the renderer. A function that
  asks says `needs { bf.Renderer }` after what it returns, and so does every function that calls it, `draw` and `film` too.
- **Text and structs move.** After `let b = [a]` or `bf.Clip { file: a }`, `a` is gone. Use `a.clone()` to keep it. Calling a function with `a` is fine.
- **`if` and `match` give values:** `let x = if on { 1.0 } else { 2.0 }`. The last line of a function is its result.
- **A value that may be missing** is `.Some(v)` or `.None`: `if w.start is .Some(s) { ... }`, or `text.find("x") ?? 0`.
- **Maths:** `x.abs()`, `.sqrt()`, `.pow(2.0)`, `.exp()`, `.ln()`, `.sin()`, `.cos()`, `.tan()`, `.asin()`, `.acos()`, `.atan()`, `y.atan2(x)`, `.hypot(y)`,
  `.floor()`, `.ceil()`, `.round()`, `.fract()`, `.min(b)`, `.max(b)`, `.clamp(0.0, 1.0)`; `a % b`, `-x` and `std.f64.PI`. Angles are in radians.
  A bare number has no methods: write `let a: f64 = 0.86`, then `a.asin()`.
- **Nothing is kept from one frame to the next.** A `const` holds fixed values; everything else is worked out again in each frame.
- `blood guide language` prints the rest.

## Film and scenes

| `bf.Film` | Default | |
|---|---|---|
| `width`, `height` | `1920`, `1080` | even counts |
| `fps` | `30` | a count |
| `ntsc` | `false` | `true` makes it a thousandth slower, as many cameras record: 29.97 for `fps: 30`, 23.976 for 24, 59.94 for 60 |
| `seconds` | `bf.AUTO` | as long as the scenes, else the sound, else 5 seconds |
| `background` | `"black"` | a colour; `"transparent"` with `render --alpha` makes a see-through film. `"none"` is black |
| `audio` | `[]` | a list of `bf.Track` |
| `scenes` | `[]` | a list of `bf.Scene`, one after another |
| `export` | `bf.Export {}` | how `render` makes the file, see [Commands](#commands) |
| `master` | `bf.Master {}` | the finished sound as a whole, see [Sound](#sound) |

| `bf.Scene` | Default | |
|---|---|---|
| `name` | | what `f.scene` says, and what commands call it: `Intro@1.5s` |
| `seconds` | `bf.AUTO` | as long as its sound |
| `enter` | `.None` | how it comes in over the scene before it |
| `linger` | `0.0` | stays this much longer, and the next scene starts this much earlier: together they share twice this time |
| `audio` | `[]` | sound that moves with the scene; its times count from the scene's start |

**Transitions:** `.Fade(0.5)`, `.Slide(0.5, .Left)`, `.Wipe(0.5, .Up)` (also `.Right`, `.Down`), and `.Overlap(0.5)`. The scene starts that much
earlier and the film stays as long as all `seconds` together. While two scenes are on screen, `draw` runs once for each and both are one
picture, so an `id` in one must not be in the other.

For a transition of your own use `.Overlap` and `f.arrived`, which goes from 0 to 1 while the scene comes in. `around`, if there is one, puts
something under or over all scenes:

```blood
pub fn film() -> bf.Film {
    bf.Film { scenes: [bf.Scene { name: "One", seconds: 2.0 }, bf.Scene { name: "Two", seconds: 2.0, enter: .Overlap(0.6) }] }
}

pub fn draw(f: bf.Frame) -> bf.Svg {
    let fill = if f.scene == "One" { "#1d4ed8" } else { "#dc1f3a" }
    bf.svg"<circle cx='960' cy='540' r='${1200.0 * f.arrived}' fill='$fill'/>"
}

pub fn around(f: bf.Frame, scenes: bf.Svg) -> bf.Svg {
    let done = f.film_index.to_f64() / f.film_frames.to_f64()
    bf.svg"$scenes<rect y='1070' width='${1920.0 * done}' height='10' fill='#fff'/>"
}
```

| `bf.Frame` | |
|---|---|
| `f.seconds`, `f.index` | time and frame, from the start of the scene |
| `f.frames` | how many frames the scene has |
| `f.scene`, `f.number` | the scene's name, and which one it is, from 0 |
| `f.arrived` | 0 to 1 while the scene comes in, then 1 |
| `f.film_index`, `f.film_frames` | the same frame, and the length, counted in the film |
| `f.fps`, `f.width`, `f.height` | of the film, as counts |
| `f.rate` | the exact frames in a second, 29.97 in an `ntsc` film. Prefer `f.seconds` to working with it |
| `f.place_of("End").start` | the first frame of a scene; `.end` is the one after its last |
| `f.preview` | true while somebody watches in `bf preview`; false in a film, a still or a strip |

`film` can ask too, so that a voice sets the length:

```blood
pub fn film() -> bf.Film needs { bf.Renderer } {
    bf.Film { seconds: bf.seconds_of("voice.wav") + 0.5, audio: [bf.Track { file: "voice.wav" }] }
}
```

## The picture

`bf.svg"..."` is SVG with values in it: `$x`, or `${x + 1.0}` for anything longer than a name. `$$` is a dollar sign.

```blood
let dot = bf.svg"<circle cx='300' cy='300' r='60' fill='#dc1f3a'/>"
let words = "Fish & chips"
bf.svg"""
<g opacity="0.8">$dot</g>
<text x="400" y="320" font-size="60" fill="#fff">$words</text>
${if f.seconds > 0.5 { dot } else { bf.empty() }}
"""
```

- A value can be text (made safe), a number, a colour, a transform, a font, a picture, a `Vec<bf.Svg>` or an `Option<bf.Svg>`, but not `true` or `false`.
- After `"""` comes a line break. In a picture of one line put attributes in single quotes.
- **Drawn:** shapes, paths, dashes, markers, gradients, patterns, clips, masks, opacity, blend modes, `<use>`, nested `<svg>`, `<image>`, `<style>`
  rules, text with `<tspan>` and `<textPath>`, and filters such as `feGaussianBlur`, `feTurbulence` and `feColorMatrix`. Other tags are left out
  without a word, and SVG's own `<animate>` does not move.
- `bf.raw(text)` puts in SVG that is text already, `bf.fixed(f.seconds, 2)` writes 1.50, and `bf.empty()` draws nothing.
- An `id` has to be the only one in the picture. For a part that is drawn more than once, ask for one:

```blood
let id = bf.unique_id("round")
bf.svg"<clipPath id='$id'><circle cx='300' cy='300' r='200'/></clipPath><image href='photo.jpg' width='600' height='600' clip-path='url(#$id)'/>"
```

## Movement

`f.move_to(at, until, from, to, ease)` is a number that waits at `from`, moves between two moments, and stays at `to`.

```blood
let x = f.move_to(0.2, 0.9, -400.0, 160.0, .EaseOut)
let y = f.animate([
    bf.Step { at: 0.0, from: 900.0, to: 500.0, ease: .Spring { stiffness: 180.0, damping: 12.0 } },
    bf.Step { at: 3.0, until: 3.4, from: 500.0, to: 1300.0, ease: .EaseIn },
])
let breath = f.animate_loop([bf.Step { at: 0.0, from: 1.0, to: 1.1 }, bf.Step { at: 0.8, until: 1.6, from: 1.1, to: 1.0 }])
let fill = f.mix(0.5, 2.0, bf.hex("#e11d48"), bf.hex("#f59e0b"))
bf.svg"<g transform='translate($x $y) scale($breath)'><rect width='300' height='300' rx='40' fill='$fill'/></g>"
```

| Call | For |
|---|---|
| `f.move_to(at, until, from, to, ease)` | one move of a number |
| `f.mix(at, until, from, to, ease)` | the same for colours and transforms |
| `f.animate([...])` | several steps of a number, in order of time |
| `f.animate_as<bf.Color>([...])` | several steps of colours, `bf.Transform` or `Vec<f64>` |
| `f.animate_loop([...])`, `f.animate_loop_as<bf.Color>([...])` | the same, over and over; a last step without an end only marks when |
| `bf.mix(a, b, 0.5)` | between two values, without time |
| `bf.value_at<f64>([...], seconds)` | steps at a time of your own |

- **A step** is `bf.Step { at, until, duration, from, to, ease }`. Give `until` or `duration`. With neither it ends where the next one starts, when a
  spring rests, or after one second.
- **Easings:** `.Linear`, `.EaseIn`, `.EaseOut`, `.EaseInOut` (when left out), `.Smooth`, `.CubicBezier { x1, y1, x2, y2 }`,
  `.Spring { mass: 1.0, stiffness: 100.0, damping: 10.0 }`. A spring ends by itself, and at `until` if that comes first.
- **A list of steps with a name** needs its kind: `let steps: Vec<bf.Step<f64>> = [...]`.
- **Your own struct can move** when it says what is between two of them:

```blood
struct Shape { width: f64, round: f64 }
impl bf.Blend for Shape {
    fn blend(a: Shape, b: Shape, t: f64) -> Shape { Shape { width: bf.mix(a.width, b.width, t), round: bf.mix(a.round, b.round, t) } }
}

pub fn draw(f: bf.Frame) -> bf.Svg {
    let s = f.mix(0.0, 1.0, Shape { width: 100.0, round: 50.0 }, Shape { width: 900.0, round: 8.0 })
    bf.svg"<rect x='80' y='80' width='${s.width}' height='100' rx='${s.round}' fill='#fff'/>"
}
```

## Text and fonts

`$font` inside a tag writes the font's attributes, so that text is drawn just as it was measured. SVG text does not wrap by itself.

```blood
let font = bf.Font { family: "Anton", size: 64.0 }
let story = "A long text is broken into lines that fit, and never in the middle of a word."
let title = font.fit("A title that is much too long for its place", 700.0)
bf.svg"""
<text x="160" y="160" $font fill="#fff">$title</text>
<rect x="160" y="180" width="${font.width(title)}" height="6" fill="#dc1f3a"/>
<text $font fill="#fff">${font.paragraph(story, 900.0, x: 160.0, y: 320.0, line_height: 1.3, align: .Center)}</text>
"""
```

| `bf.Font` | Default | |
|---|---|---|
| `family` | `""` | the first font in `media`, or a system font; several names can follow each other: `"Inter, sans-serif"` |
| `size` | | in units of the picture |
| `weight` | `400` | a count |
| `italic` | `false` | |
| `spacing` | `0.0` | added after each letter |
| `stretch` | `100.0` | percent, for fonts with narrow or wide letters |
| `axes` | `[]` | any axis of a variable font by its name: `[("GRAD", 80.0), ("wdth", 75.0)]`; wins over `weight` and `stretch` |
| `features` | `[]` | features of the font by their names: `[("tnum", 1)]` figures of one width, `[("smcp", 1)]` small capitals, `[("kern", 0)]` no kerning |

| Call | Gives |
|---|---|
| `font.width("words")` | how wide it is |
| `font.fit("words", 700.0)` | the text, or as much as fits with `…` at the end; a third value replaces the `…` |
| `font.paragraph(text, 900.0, x: 160.0, y: 400.0)` | lines for the inside of a `<text>`; also `line_height` (1.1) and `align` (`.Left`, `.Center`, `.Right`) |
| `font.lines(text, 900.0)` | the lines, with `text`, `width`, `dx` and `dy`; the same settings, but not `x` and `y` |
| `font.metrics()` | `ascent`, `descent`, `x_height`, `cap_height` |

Fonts in `media` are found by their family name, not by the name of the file. System fonts work too, but may be missing on another
computer. `text-anchor='middle'` centres a line on its `x`. `\u{a0}` between two words keeps them on one line.

Emoji are drawn in colour, with the first such font of the style, then of `media`, then of the system: with one in `media`, such as
`NotoColorEmoji.ttf`, a film looks the same on every computer and has flags on Windows too. `font-size` and `fill-opacity` count for emoji,
`fill` and `stroke` do not.

Text from top to bottom: `<text x='900' y='80' writing-mode='vertical-rl' $font>縦書き ABC</text>`. `x` is the middle of the line. Chinese and
Japanese stand, Latin lies on its side, and `text-orientation='upright'` lets all stand. `font.width` is how long the line is.

## Colours, transforms, chance

```blood
let red = bf.hex("#dc1f3a")
let soft = red.mix(bf.WHITE, 0.4).with_alpha(0.8)
let tilt = bf.Transform { x: 700.0, y: 300.0, rotate: 12.0, around_x: 100.0, around_y: 100.0, scale: 1.5 }
let r = bf.Random.of("stars")
let stars: Vec<bf.Svg> = [bf.svg"<circle cx='${r.next() * 1920.0}' cy='${r.next() * 1080.0}' r='3' fill='#fff'/>" for _ in 0..80]
bf.svg"$stars<rect width='200' height='200' transform='$tilt' fill='$soft'/>"
```

- **Colours:** `bf.hex("#dc1f3a")`, `bf.rgb(220.0, 31.0, 58.0)`, `bf.rgba(220.0, 31.0, 58.0, 0.5)`, `bf.BLACK`, `bf.WHITE`, `bf.TRANSPARENT`, `bf.CHROMA_KEY`. Red, green and blue go to
  255, alpha to 1. A colour that never changes can stay text.
- **`bf.Transform`:** `x`, `y`, `rotate` in degrees around `around_x`, `around_y`, `scale`, `scale_x`, `scale_y`, `skew_x`, `skew_y`. What is drawn is skewed first and moved last.
- **Chance** is the same in every run: `bf.random(7)` and `bf.random_of("star $n")` give a number from 0 to 1. `bf.Random.of("stars")` gives a row of
  them, one for each `r.next()`.

## Pictures and clips

```blood
let clip = bf.Clip { file: "take.mp4", at: 0.5, from: 1.0, to: 3.0, speed: 0.5 }
let small = bf.Clip { file: "take.mp4", loops: true, width: 320 }
bf.svg"""
<image href="${clip.href(f)}" width="1920" height="1080" preserveAspectRatio="xMidYMid slice"/>
<image href="${small.href(f)}" x="1500" y="60" width="320" height="180"/>
<image href="${bf.still("take.mp4", 3.2)}" x="1500" y="260" width="320" height="180"/>
<image href="logo.png" x="80" y="80" width="200" height="200"/>
"""
```

Pictures can be png, jpeg, webp, gif or svg. Give an `<image>` its `width` and `height`.

| `bf.Clip` | Default | |
|---|---|---|
| `file` | | a film in `media` |
| `at` | `0.0` | when it starts in the scene; nothing is there before |
| `from`, `to` | `0.0`, the end | the part of the file |
| `speed` | `1.0` | `2.0` is twice as fast |
| `loops` | `false` | |
| `backwards` | `false` | from `to` back to `from`; needs `to` |
| `width` | `0` | reads it this many pixels wide, a count. For a large film shown small this is quicker in the preview and on the processor; an NVIDIA card exports quicker without it |

`clip.seconds()` is how long it plays, for the `seconds` of a scene. The sound of a clip is a track of its own: put the same file in `audio`, with
the clip's `from` as `offset`.

`bf.pixels` is a picture that the scene works out pixel by pixel. It stands wherever the name of a picture can, also in `bf3.Texture.file` and as the input
of a shader. It can have 8 million pixels, but every one is written into the text of the frame: keep it small and let the picture enlarge it.
`image-rendering='pixelated'` keeps the pixels square.

```blood
let clouds = bf.pixels(240, 135) { x, y => bf.BLACK.mix(bf.hex("#4a78b0"), 0.5 + 0.5 * (x.to_f64() * 0.1 + f.seconds).sin()) }
bf.svg"<image href='$clouds' width='1920' height='1080'/>"
```

**Colour grading** goes around a clip, a photo or the whole picture:

```blood
let look = bf.Grade { exposure: 0.3, contrast: 1.1, temperature: 0.2, lut: "film.cube", strength: 0.8 }
bf.svg"<g filter='$look'><image href='${clip.href(f)}' width='1920' height='1080'/></g>"
```

| `bf.Grade` | Default | |
|---|---|---|
| `exposure` | `0.0` | in stops: `1.0` is twice the light, `-1.0` half |
| `contrast`, `saturation` | `1.0`, `1.0` | saturation `0.0` is black and white |
| `temperature`, `tint` | `0.0`, `0.0` | -1 cold to 1 warm, -1 green to 1 magenta |
| `shadows`, `highlights` | `0.0`, `0.0` | -1 to 1: darker or lighter in the dark or the light parts |
| `shadow_color`, `highlight_color` | `bf.TRANSPARENT` | what these parts lean to; the alpha says how much |
| `lut`, `strength` | `""`, `1.0` | a `.cube` file in `media`, applied last, and how much of it |

`bf.mix(day, night, t)` goes from one look to another. A look that stays the same costs almost nothing; one that changes in every frame is worked
out again each time.

## Sound

```blood
pub fn film() -> bf.Film {
    bf.Film {
        seconds: 6.0,
        audio: [
            bf.Track { file: "music.mp3", gain_db: -14.0, fade_out: 2.0, loops: true, duck: true },
            bf.Track { file: "voice.wav", at: 1.5, voice: true, effects: [.Highpass { hz: 80.0 }], lufs: -16.0 },
            bf.Track { file: "hit.wav", at: 4.2, pan: -0.4, speed: 1.06 },
        ],
    }
}
```

| `bf.Track` | Default | |
|---|---|---|
| `file` | | a sound, or a film with sound |
| `at`, `until` | `0.0`, the end of the file | when it plays, counted in the film, or in the scene for the `audio` of a scene |
| `offset`, `trim` | `0.0`, `0.0` | skips so many seconds at the beginning and at the end of the file; `trim` only without `until` |
| `speed` | `1.0` | the pitch changes with it |
| `gain_db`, `volume` | `0.0`, `1.0` | loudness in decibels, or as a factor; both count |
| `lufs` | `0.0` | brings it to a loudness such as `-16.0`; 0 leaves it |
| `pan` | `0.0` | `-1.0` is left, `1.0` is right |
| `fade_in`, `fade_out` | `0.0`, `0.0` | |
| `fade_curve` | `"equalPower"` | or `"linear"`, `"sCurve"`, `"exponential"` |
| `loops` | `false` | |
| `voice` | `false` | this is speech |
| `duck` | `false` | gets quieter while a track with `voice` is heard |
| `ducking` | `bf.Ducking {}` | `depth_db` -12, `attack` 0.2, `hold` 0.3, `release` 0.8, `merge_gap` 0.8 |
| `effects` | `[]` | in this order, before loudness and fades |

**Effects:** `.Highpass { hz }`, `.Lowpass { hz }`, `.LowShelf { hz, db }`, `.HighShelf { hz, db }`, `.Peak { hz, db, q }`,
`.Compress { threshold_db, ratio, attack, release, knee_db, makeup_db }` (all can be left out), `.Width(0.5)`, `.Normalize(-16.0)`.

The finished sound, in `bf.Film { master: bf.Master { ... } }`:

| `bf.Master` | Default | |
|---|---|---|
| `gain_db` | `0.0` | everything louder or quieter |
| `ceiling_db` | `-1.0` | nothing gets louder than this |
| `lookahead`, `release` | `0.005`, `0.08` | seconds: how long before a peak it gets quieter, and how long it takes to come back |
| `limit` | `true` | `false` cuts off what is too loud |
| `declick` | `true` | very short fades wherever a track is cut |

Pictures that follow the sound:

```blood
let loud = f.spectrum("music.mp3", smooth: 3)
let wave = f.samples("music.mp3", 200)
let bars: Vec<bf.Svg> = [bf.svg"<rect x='${40 + n * 28}' y='${600.0 - loud[n] * 24.0}' width='20' height='${4.0 + loud[n] * 24.0}' fill='#38bdf8'/>" for n in 0..64]
let line: Vec<str> = ["${n * 9},${800.0 + wave[n] * 200.0}" for n in 0..wave.len()]
bf.svg"$bars<polyline points='${std.text.join(line, " ")}' fill='none' stroke='#fff' stroke-width='3'/>"
```

`f.spectrum(file)` gives 128 numbers, low notes first. Its settings are `size` (256, a power of two; half as many numbers come out), `smooth` (4 frames to each side) and
`window` (`.Hann`, `.Hamming`, `.Plain`). `f.samples(file, count)` gives the wave from now on, -1 to 1. Both follow the file's track in `audio`, and are
silent when it is. A file without a track runs from the start of the film. `f.samples(file, count, .Left)` and `.Right` give one side. With the
low notes in the middle:

```blood
let bars = f.spectrum("music.mp3", size: 128)
let mid = bars.len() / 2 - 1
let middle = [bars[if n <= mid { (mid - n) * 2 } else { (n - mid) * 2 - 1 }] for n in 0..bars.len()]
```

**Beats:** `bf.beats(file)` finds the tempo of a piece of music, its beats and its bars, in seconds of the file. `f.beat(file)` is the beat heard now.

```blood
pub fn film() -> bf.Film needs { bf.Renderer } {
    let b = bf.beats("music.mp3")
    bf.Film {
        audio: [bf.Track { file: "music.mp3", offset: b.bars[0], until: b.bars[8] - b.bars[0] }],
        scenes: [bf.Scene { name: "Part ${n + 1}", seconds: b.between(n * 2, n * 2 + 2) } for n in 0u64..4],
    }
}

pub fn draw(f: bf.Frame) -> bf.Svg needs { bf.Renderer } {
    let beat = f.beat("music.mp3")
    bf.svg"<circle cx='960' cy='540' r='${200.0 * (1.0 + 0.3 * beat.pulse())}' fill='#e11d38'/>"
}
```

| `bf.Beats` | |
|---|---|
| `bpm`, `steady` | the tempo, 0 when there is none, and whether it stays the same |
| `sure` | 0 to 1; below 0.3 it may be speech, or music without a clear beat |
| `beats`, `bars` | when they come |
| `hits` | everything that strikes, each with `second` and `strength` |
| `b.between(2, 4)` | the seconds from one bar to another, in whole frames of 30 a second. Say any other rate of the film: `b.between(2, 4, 60.0)`, or `29.97` when it is `ntsc` |

| `bf.Beat` | |
|---|---|
| `count`, `bar`, `step` | which beat, from 1 (0: none now), which bar, and which beat of that bar, both from 0 |
| `pulse()` | 1 on the beat, gone after 0.3 s, or after `pulse(0.5)` |
| `progress()`, `since`, `length` | 0 to 1 until the next beat; seconds since the last; seconds between the two |

Look at `bf beats music.mp3` first. If it found twice or half the tempo, or the wrong beat for the first of a bar, say it, in both functions alike:
`bf.beats("music.mp3", bpm: 92.0, bar: 3, first: 0.45)`.

## Shaders

```blood
let silk = bf.Shader { file: "silk.glsl" }
    .color("warm", bf.hex("#ff5b3a"))
    .color("cool", bf.hex("#16a5a0"))
let zoom = bf.Shader { source: ZOOM, x: 1200.0, y: 200.0, width: 600.0, height: 600.0, transparent: true }
    .number("amount", 1.0 + 0.2 * f.seconds)
    .input("iChannel0", "photo.jpg", filter: .Linear)
bf.svg"${silk.image(f)}<g opacity='0.8'>${zoom.image(f)}</g>"
```

```blood
const ZOOM: str = """
    uniform float amount;
    void mainImage(out vec4 color, in vec2 coord) {
        vec2 p = coord / iResolution.xy;
        color = vec4(texture(iChannel0, (p - 0.5) / amount + 0.5).rgb, smoothstep(0.5, 0.48, distance(p, vec2(0.5))));
    }
    """
```

| `bf.Shader` | Default | |
|---|---|---|
| `file`, `source` | `""`, `""` | one of them: a file in `media`, or the code |
| `x`, `y` | `0.0`, `0.0` | |
| `width`, `height` | as large as the film | |
| `density` | `1.0` | pixels for each unit; `0.5` is quicker, `2.0` is finer |
| `transparent` | `false` | uses the alpha that `mainImage` writes |
| `reach` | the whole film | for a shader that reads what is below it: how far outside of its own rectangle it looks. A small number is quicker |

- The code is Shadertoy's `void mainImage(out vec4 color, in vec2 coord)` as it is, or Skia's `half4 main(float2 coord)`. `iTime`, `iResolution`, `iFrame` and the
  others are set.
- Values for your own `uniform`s: `.number(name, 2.0)`, `.numbers(name, [1.0, 2.0])`, `.color(name, color)`, `.colors(name, [...])`.
- `.input(name, picture)` takes a file, `clip.href(f)`, another shader's `href(f)`, or `bf.BACKDROP`. Settings: `filter` (`.Linear`, `.Nearest`, `.Mipmap`),
  `wrap` (`.Clamp`, `.Repeat`) and `blur`.
- **What is drawn before the shader** is there as `uBackdrop`, to bend, blur or colour it: `uniform shader uBackdrop;` and `uBackdrop.eval(p)` in Skia's
  form, `texture(uBackdrop, coord / iResolution.xy)` in Shadertoy's. For pasted code that reads iChannel0: `.input("iChannel0", bf.BACKDROP)`. It sees through
  the `<g>` it is in, so it can be faded, turned and cut. The film should have a background there.
- To fade, turn or cut the picture, put it in a `<g>`. `silk.href(f)` is the address for an `<image>` of your own.
- In Skia's code `unpremul(color)` works too.
- Shaders and 3D are drawn by any graphics card with OpenGL 3.3, and by the processor where there is none: the same picture, but slower.

### Glass

```blood
let pane = bf.Glass { x: 200.0, y: 150.0, width: 640.0, height: 360.0 }
let lens = bf.Glass { x: f.move_to(0.0, 3.0, 200.0, 900.0), y: 300.0, width: 300.0, height: 300.0, radius: 150.0, blur: 0.0, zoom: 1.7, bevel: 60.0, tint: bf.TRANSPARENT }
bf.svg"<text x='240' y='400' font-size='200'>Behind</text>${pane.draw(f)}${lens.draw(f)}<text x='240' y='230'>On the glass</text>"
```

| `bf.Glass` | Default | |
|---|---|---|
| `x`, `y`, `width`, `height` | as large as the film | |
| `radius` | `32.0` | of the corners |
| `blur` | `12.0` | how frosted it is; `0.0` is clear |
| `bevel` | `28.0` | how far from the edge it gets round and bends the picture; `0.0` is flat |
| `zoom` | `1.0` | above 1 it is a magnifying glass |
| `tint` | white, alpha 0.1 | lies over the picture |
| `shine`, `shadow` | `1.0`, `0.35` | light on the edge, shadow around it |

## Captions

The files are WebVTT, SRT, the JSON of Whisper, a list of timed words, or `{ "cues": [{ "start", "end", "words": [{ "text", "start", "end" }] }] }`.

```blood
let captions = bf.Captions {
    file: "speech.json",
    x: 100.0, y: 700.0, width: 1720.0, height: 280.0,
    font: bf.Font { size: 90.0, weight: 700 },
    mode: .Karaoke,
    outline: bf.Band { fill: "#000", width: 8.0 },
}
bf.svg"${captions.draw(f)}"
```

| `bf.Captions` | Default | |
|---|---|---|
| `file`, `source`, `cues` | `""`, `""`, `[]` | one of them: a file, the text of such a file, or phrases made in the scene |
| `x`, `y`, `width`, `height` | the whole picture | the text stands at the bottom, in the middle, and does not move while a phrase is on |
| `font` | `bf.Font { size: 64.0, weight: 600 }` | |
| `line_height` | `1.25` | |
| `mode` | `.Highlight` | the whole phrase; or `.Word`, only the word being said; `.Reveal`, words appear when said; `.Karaoke`, the word fills |
| `clock` | `.Scene` | or `.Film`, or `.At(f.seconds - 2.0)` when the sound starts 2 seconds in |
| `upcoming`, `active`, `spoken` | `"#aeb4c0"`, `"#ffd166"`, `"#ffffff"` | colours of the words |
| `outline` | `bf.Band { fill: "#000000", width: 3.0 }` | around the letters; width 0 takes it away |
| `background`, `underline` | none | a box behind the word being said, or a bar under it: `bf.Band { fill, width }` |
| `grouping` | `bf.Grouping {}` | how a list of words becomes phrases: `max_words` 7, `max_chars` 42, `max_gap` 0.6, `max_seconds` 5, `hold` 0 |

Your own drawing for the word being said. Its top left corner is 0, 0, and `drawn` is what it would look like:

```blood
let captions = bf.Captions { file: "speech.json", x: 100.0, y: 700.0, width: 1720.0, height: 280.0 }
let hopping = captions.highlight_with(f) { w, drawn => bf.svg"<g transform='translate(0 ${-20.0 * (w.progress * std.f64.PI).sin()})'>$drawn</g>" }
bf.svg"$hopping"
```

- `draw_with` does that for every word, and `captions.words(f)` only says which words are where.
- **A word** has `text`, `x`, `y`, `width`, `height`, `state` (`.Upcoming`, `.Active`, `.Spoken`), `progress` (0 to 1), `start`, `end`, and `is_active()`, `elapsed()`,
  `metadata.text("effect")` for a note in the file, `id("name")` for `<defs>`, and `clip(picture)` and `mask(picture)` to its box or its letters.
- **The file itself:** `let track = bf.load_captions("talk.vtt")`, then `f.phrase(track)`, `f.cue(track)`, `track.active_cues(2.5)`. A list of words can be grouped
  otherwise: `bf.load_captions("talk.json", max_words: 4)`. Draw a changed one with `bf.Captions { cues: track.cues.clone() }`.

## Lottie

```blood
let badge = bf.Lottie { file: "badge.json", x: 100.0, y: 280.0, width: 480.0, start: 0.5 }
bf.svg"${badge.draw(f)}"
```

| `bf.Lottie` | Default | |
|---|---|---|
| `file`, `json` | `""`, `""` | one of them: a file in `media`, or its text |
| `x`, `y` | `0.0`, `0.0` | |
| `width`, `height` | `0.0`, `0.0` | one sets the size and the other follows; both make a box it fits into |
| `start` | `0.0` | nothing is there before |
| `speed` | `1.0` | |
| `loops` | `false` | without it the last frame stays |

`badge.seconds()` is its length, `badge.size()` its own width and height, `badge.at(1.25)` the picture 1.25 seconds from its beginning. Expressions,
layer effects and layer styles are not drawn.

## 3D

Build a `bf3.Scene` in `draw`, move its parts, and show it with `scene.image(f, camera)`. Y is up, a unit is a metre, and angles are radians
unless a name says degrees (`bf3.deg(90.0)`). Shapes are built once and remembered, so making the scene again in each frame costs little.

```blood
let scene = bf3.Scene { environment: bf3.Environment.studio() }
scene.add(bf3.Node.mesh(bf3.Geometry.floor(20.0, 20.0), bf3.Material.shadow_catcher(0.5)))
scene.add(bf3.Node.light(bf3.Light.sun("#fff", 2.5, bf3.vec3(2.0, 6.0, 3.0), softness: 4.0)))
let box = scene.add(bf3.Node.mesh(bf3.Geometry.rounded_box(1.2, 0.6, 0.8, 0.05), bf3.Material.standard("#dc1f3a").clearcoat(1.0)).at(0.0, 0.3, 0.0))
let ball = scene.add_to(box, bf3.Node.mesh(bf3.Geometry.sphere(0.2), bf3.Material.metal("#e0a458", 0.25)).at(0.0, 0.5, 0.0))
scene.nodes[box].rotation = bf3.euler(0.0, f.seconds, 0.0)

let camera = bf3.Camera.perspective(30.0).orbit(bf3.vec3(0.0, 0.4, 0.0), 4.5, 25.0, 18.0)
let label = if camera.project(scene.world_position(ball), 1920.0, 1080.0) is .Some(p) {
    bf.svg"<text x='${p.x + 60.0}' y='${p.y}' font-size='40' fill='#fff'>brass</text>"
} else { bf.empty() }
bf.svg"${scene.image(f, camera, samples: 8, bloom: .Some(bf3.Bloom { strength: 0.25 }))}$label"
```

`add` gives the number of a node, and `add_to(number, node)` puts one inside another. Any field can be changed through that number:
`scene.nodes[box].material.opacity = 0.5`, or `position`, `rotation`, `scale`, `visible`.

| Part | What there is |
|---|---|
| `bf3.Node` | `mesh(geometry, material)`, `group()`, `light(light)`, `model("robot.glb")`, `instanced(geometry, material, places)`, `particles(list)`, `scene(other)`; then `.at(x, y, z)`, `.euler(x, y, z)`, `.with_position`, `.with_rotation`, `.scaled(2.0)`, `.scaled3(x, y, z)`, `.look_at(point)`, `.shadows(cast, receive)`, `.named("lid")`, `.hidden()` |
| `bf3.Geometry` | `cuboid`, `rounded_box`, `sphere`, `dome`, `cylinder`, `cone`, `capsule`, `torus`, `plane` (upright), `floor` (flat), `circle`, `ring`, `icosahedron`, `lathe`, `tube`, `extrude`, `extrude_path`, `text`, `letters`, `stl`, `obj`, `custom`, `merge`; then `.translate`, `.rotate`, `.rotate_x`, `.rotate_y`, `.rotate_z`, `.scale`, `.smooth()`, `.flat()`, `.with_color`, `.bounds()` |
| `bf3.Material` | `standard(color)`, `metal(color, roughness)`, `unlit(color)`, `glow(color, intensity)`, `shadow_catcher(opacity)`, `normals()`; then `.roughness`, `.metalness`, `.opacity`, `.emissive(color, intensity)`, `.clearcoat`, `.reflection`, `.env_intensity`, `.double_sided()`, `.flat()`, `.no_fog()`, `.map(texture)`, `.normal_map`, `.metal_rough_map`, `.emissive_map`, `.ao_map` |
| `bf3.Texture` | `file("wood.jpg")`, `file(clip.href(f))` for a film, `draw(picture, 512, 512)` for SVG; then `.repeat(2.0, 2.0)`, `.offset` |
| `bf3.Light` | `sun(color, intensity, from)` with soft shadows, `directional`, `point(color, intensity)`, `spot(color, intensity, angle)`, `ambient`, `hemisphere(sky, ground)`. At most 16 lamps, 2 of them suns. Aim a spot with `node.aim(point)` |
| `bf3.Camera` | `perspective(degrees)`, `orthographic(metres)`; then `.orbit(target, distance, degrees_around, degrees_up)`, `.at(x, y, z)`, `.look_at(point)`, `.focus_on(point, blur)`, `.focus(distance, blur)`, `.rolled`, `.shifted`, `.clip(near, far)`. `.project(point, width, height)` and `.pixel_size(point, metres, height)` are for labels |
| `bf3.Scene` | `environment` (`bf3.Environment.studio()` or `.map("sky.hdr")`), `background` (`.Color(bf3.rgb("#123"))`, `.Environment { blur: 0.3 }`, or nothing, and the SVG below shows through), `fog` (`.Linear { color, near, far }`, `.Exp2 { color, density }`), `reflector` |
| Settings of `image` | `x`, `y`, `width` and `height` (counts), `samples` 4, `exposure` 1, `tone_mapping` (`.Aces`, `.Neutral`, `.Linear`), `bloom` |

Rotations are `bf3.euler(x, y, z)`, `bf3.around(axis, angle)`, `bf3.from_to(a, b)` or `bf3.quat(x, y, z, w)`. Points are `bf3.vec3(x, y, z)`, with `.add`, `.sub`, `.times`, `.mix`, `.length()` and
`.unit()`. `bf3.rgb("#22e8ff", 6.0)` is a colour brighter than white, which blooms.

Words, curves, copies and a model:

```blood
let scene = bf3.Scene { environment: bf3.Environment.studio(intensity: 0.9), background: .Color(bf3.rgb("#1b1e24")) }
scene.add(bf3.Node.mesh(bf3.Geometry.text("Anton-Regular.ttf", "BLOOD", 0.6, 0.15, 0.01, align: .Center), bf3.Material.metal("#c8321f", 0.3)).at(0.0, 1.0, 0.0))
let path: Vec<bf3.Vec3> = [bf3.vec3(-1.5, 0.2, 0.0), bf3.vec3(0.0, 0.7, 0.5), bf3.vec3(1.5, 0.2, 0.0)]
scene.add(bf3.Node.mesh(bf3.Geometry.tube(bf3.curve(path), 0.03), bf3.Material.standard("#fff")))
let places: Vec<bf3.Place> = [bf3.Place { position: bf3.vec3(n.to_f64() * 0.3 - 1.5, 0.0, 0.8) } for n in 0..11]
scene.add(bf3.Node.instanced(bf3.Geometry.sphere(0.08), bf3.Material.standard("#8ab"), places))
let turned = bf3.Part { name: "Head", rotation: .Some(bf3.euler(0.0, 0.4, 0.0)) }
scene.add(bf3.Node.model("robot.glb").at(0.0, 0.0, -1.0).scaled(0.6).play("Nod", f.seconds).part(turned))
bf.svg"${scene.image(f, bf3.Camera.perspective(35.0).orbit(bf3.vec3(0.0, 0.6, 0.0), 5.0, 15.0, 12.0))}"
```

`bf3.model_info("robot.glb")` has the `clips` of a model, the names of its `parts`, and `bounds()`. A clip can also be named by its number: `"#0"`.

A line break in the words of `text` and `letters` starts a new line, `line_height: 1.1` sizes below.

Letters one after another. Each turns and grows around its own middle, and `l.index`, `l.word` and `l.line` count from 0:

```blood
for l in bf3.Geometry.letters("Anton-Regular.ttf", "FLY IN", 0.6, 0.15, 0.01, align: .Center) {
    let late = l.index.to_f64() * 0.1
    let n = scene.add(l.node(bf3.Material.metal("#e0a458")))
    scene.nodes[n].position.y += f.move_to(late, late + 0.5, 3.0, 0.0, .EaseOut)
}
```

A scene inside another, a clip of keyframes that moves nodes by their names, and the box around a node with all that is in it:

```blood
let toy = scene.add(bf3.Node.scene(robot()).at(-1.4, 0.0, 0.0).scaled(0.8))
let nod = bf3.Clip {}
    .rotation("head", [(0.0, bf3.euler(0.0, 0.0, 0.0)), (0.4, bf3.euler(0.5, 0.0, 0.0)), (1.0, bf3.euler(0.0, 0.0, 0.0))])
    .position("hat", [(0.0, bf3.vec3(0.0, 0.85, 0.0)), (0.5, bf3.vec3(0.0, 1.2, 0.0)), (1.0, bf3.vec3(0.0, 0.85, 0.0))], .EaseInOut)
scene.play(nod, f.seconds)
let box = scene.bounds(toy)
```

- Node `n` of `robot()` is `toy + 1 + n` here. Its lamps come along; environment, background, fog and reflector do not.
- A clip starts again when it is over, `bf3.Clip { loops: false }` stays at its end. `scene.play(clip, seconds, 0.5)` goes half of the way from where the nodes are.
  Two keys at the same time make a jump. Turns go the short way round, so a full one needs keys in between.
- `f.mix<bf3.Vec3>(...)` and `f.animate_as<bf3.Rotation>(...)` move places and turns.

A shape of your own that bends and changes its form:

```blood
let leaf = bf3.Triangles {
    positions: [bf3.vec3(-0.2, 0.0, 0.0), bf3.vec3(0.2, 0.0, 0.0), bf3.vec3(0.0, 1.0, 0.0)],
    bones: [[0, 0, 0, 0], [0, 0, 0, 0], [1, 0, 0, 0]],
    weights: [[1.0, 0.0, 0.0, 0.0], [1.0, 0.0, 0.0, 0.0], [1.0, 0.0, 0.0, 0.0]],
    morphs: [[bf3.vec3(-0.2, 0.0, 0.0), bf3.vec3(0.2, 0.0, 0.0), bf3.ZERO]],
}
let root = scene.add(bf3.Node.group())
let tip = scene.add_to(root, bf3.Node.group().at(0.0, 1.0, 0.0))
let plant = scene.add(bf3.Node.mesh(bf3.Geometry.custom(leaf), bf3.Material.standard("#5bd06a").double_sided()))
scene.bind(plant, [root, tip])
scene.nodes[tip].position.x += f.seconds.sin() * 0.3
scene.nodes[plant].morph = [0.5]
```

`bones` are places in the list for `bind`, up to four for each position. Bind while everything stands at rest; what moves the bones later bends the mesh, and
moving the mesh itself does nothing any more.

Motion blur draws several moments around the frame into one picture:

```blood
pub fn draw(f: bf.Frame) -> bf.Svg needs { bf.Renderer } {
    let moments = [pose(f.seconds + o * 0.5 / 30.0) for o in bf3.shutter(8)]
    bf.svg"${bf3.motion_image(f, moments)}"
}

fn pose(t: f64) -> (bf3.Scene, bf3.Camera) {
    let scene = bf3.Scene { environment: bf3.Environment.studio() }
    scene.add(bf3.Node.mesh(bf3.Geometry.cuboid(1.6, 0.2, 0.2), bf3.Material.standard("#dc1f3a")).euler(0.0, 0.0, t * 12.0))
    (scene, bf3.Camera.perspective(30.0).orbit(bf3.ZERO, 5.0))
}
```

## Files and messages

```blood
@derive(std.Json)
struct Member { name: str, score: f64 }

pub fn draw(f: bf.Frame) -> bf.Svg needs { bf.Renderer } {
    let team = bf.read_json<Vec<Member>>("team.json")
    let info = bf.media_info("take.mp4")
    if team.len() == 0 { bf.stop("team.json is empty") }
    bf.say("frame ${f.index}, the clip is ${info.width} wide")
    bf.svg"<text x='80' y='120' font-size='60' fill='#fff'>${team[0].name}: ${bf.read("notes.txt")}</text>"
}
```

- `bf.read(file)` is a file's text, and `bf.read_json<T>(file)` what a JSON file holds, for a struct with `@derive(std.Json)`. Other fields in the file do no harm.
- `bf.media_info(file)` has `seconds`, `width`, `height`, `fps`, `sample_rate` and `channels`; `bf.seconds_of(file)` is the length alone. It works for
  pictures too. A photo taken with the camera on its side is shown upright, and this is the size of the upright picture.
- `bf.say(words)` prints a line in the terminal. `bf.stop(why)` ends the picture with a mistake in your own words, and `bf.stopped(why)` does it where a
  value is expected: `text.find("x") ?? bf.stopped("There is no x")`.

A mistake in a scene is told with its file, line and what to write instead. A frame may take 10 seconds and 2 GB; then its scene is stopped.

## Options of a film

```blood
let title = bf.option("title", "Take one")
let size: f64 = bf.option("size", 90.0)
let names: Vec<str> = bf.option("names", ["Ann", "Ben"])
```

`bf render NAME --with title="Take two" --with names=Cleo,Dan` makes another version. Every command that opens a film takes `--with`, `film()` can ask as well,
and the scene is not compiled again. The second value is the usual one, and says what the option is: text, a number, `true` or `false`, or a list. Numbers
and lists need their type written down, as above. A name that the film never asks for is refused.

## Traps

| You see | Do |
|---|---|
| `This number needs a point` | `5.0`, not `5`; `.to_f64()` after a count |
| `It is open what kind of number this is` | `let x: f64 = 1.0`, also in place of `(1.0).asin()` |
| `It is open of what kind this is` | `let dots: Vec<bf.Svg> = [...]` |
| `This asks the renderer` | `needs { bf.Renderer }` after what the function returns |
| `was handed over in line 4, and is gone after that` | `name.clone()` in that line |
| ``A `bf.Frame` cannot stand in a picture`` | `${f.index}` with braces, not `$f.index` |
| `a top-level value is a const` | there are no globals; pass values to functions |
| a syntax error at `while bf.Font { ... }` | put the struct in brackets: `while (bf.Font { size }).width(words) < 300.0 { ... }` |
| `is not closed before </svg>` | end the tag with `/>`, or write its closing tag |
| the wrong font | `bf inspect` names it: the family is neither in `media` nor on this computer, or is spelled in another way |
| a function cannot be put into a `let` or a struct | functions are only written where they are used, as in `draw_with(f) { w, drawn => ... }` |

## Commands

```sh
bf new NAME                             # a small film to change; --template story, --size 1080x1920, --fps 60, --title "..."
bf still NAME Intro@1.5s shot.png       # one frame, and what is wrong in it; 1s,2s,Intro@0.5s for several; --scale 2
bf strip NAME 2s..4s sheet.png          # many frames on one sheet, or chosen ones: 1s,2s,Intro@0.5s; --count 12, --columns 4, --width 480, --crop
bf svg NAME 1.5s                        # the SVG of a frame, as text
bf timeline NAME                        # size, length, scenes, and each sound: when, how loud, of which scene
bf beats MUSIC                          # the tempo of a sound file or a film, and when its bars begin; --json has every beat
bf captions NAME                        # the words and their times; captions talk.srt talk.json makes a file that is easy to change
bf inspect NAME                         # look for mistakes; --every 250ms, --every-frame, --fail-on warning
bf preview NAME                         # watch it, and write on it; --web, --json, --fps 12
bf render NAME out.mp4                  # the film
```

With `--json` every command but `preview` and `bench` answers with a line of JSON on standard output, and everything else goes to standard error. A
mistake is `{"error":"...","file":"NAME/scene.blood","line":12}`, with `null` when the place is not known. The exit status is 1 after a mistake, and 2
when `inspect` found what `--fail-on` names (`error`, or `warning`, `never`).

What `inspect` finds is in `findings`, what `still` and `strip` find in `problems`: `severity`, `kind`, `message`, `frame`, `seconds`, `scene`, `last`,
`count`, `file`, `line`. `kind` is one of `crash`, `file`, `sound`, `shader`, `number`, `tag`, `attribute`, `color`, `font`, `character`, `cut`,
`outside`, `empty`, `unchecked`, and with `--pops` `appears`, `vanishes`, `shows`, `hides`, `jumps`, `resizes`, `changes`.

`NAME` is a folder with a `scene.blood`, or any `.blood` file with a film in it. A second film in the same folder needs a namespace of its own.
An option that a command does not have is refused. `bf help COMMAND` lists them all.

**Times:** `120` is a frame; also `3.2s`, `500ms`, `1:05`, `50%`, `start`, `end`, `Intro`, `Intro@2s`. **Ranges:** `1s..2s`, `30..`, `..50%`, `Intro`, `all`.

**`render`:** the ending chooses the file: `.mp4`, `.mov`, `.mkv`, `.webm`, `.gif`, `.webp`, numbered `.png` or `.jpg` pictures, or any other kind that FFmpeg
writes.

| Option | |
|---|---|
| `--range Intro` | only this part |
| `--fps 60` | another frame rate, also `29.97`, `23.976` or `59.94`; the film stays as long as it is |
| `--draft`, `--scale 0.5` | half size, quick and coarse; or any other size |
| `--codec auto` | or `h264`, `h265`, `av1`, `vp9`, `prores`, `ffv1` |
| `--encoder auto` | the graphics card when it can; or `processor`, `nvenc` (NVIDIA), `amf` (AMD), `qsv` (Intel), `mf` (Windows), `vaapi` (Linux), `videotoolbox` (Mac), or any encoder of FFmpeg by its name |
| `--crf 18` | the quality on the scale of the encoder, smaller is better. Without it, one that is hard to tell from the original |
| `--bitrate 8M` | a size instead |
| `--preset slow`, `--set tune=grain` | settings of the encoder. `--set` takes any that FFmpeg has for it, as often as needed |
| `--format yuv444p` | or `yuv422p10le`, `yuv420p10le` and so on |
| `--gop 30` | frames from one keyframe to the next, otherwise 60 |
| `--colors auto` | `bt709` for 720 lines and more, `bt601` below |
| `--audio-codec`, `--audio-bitrate`, `--audio-rate` | `aac`, `192k`, `44100`; also `opus`, `mp3`, `flac`, `pcm` |
| `--alpha` | keeps a see-through background, not in `.mp4` |
| `--silent` | without sound |
| `--draw auto` | draws on the graphics card when it encodes there; or `card`, `processor` |
| `--jobs N`, `--temp DIR`, `--ffmpeg PATH` | frames at once; where unfinished files lie; which FFmpeg to use |
| `--json` | progress on standard error, `{"event":"progress","frame":84,"frames":836,"left":3.2}`, and at the end one line on standard output: `event` (`done`), `file`, `width`, `height`, `fps`, `frames`, `seconds`, and `took`, the seconds it took |
| `-v` | what FFmpeg is told, and what it says |

A film can say the same itself, and the command line wins:

```blood
bf.Film {
    seconds: 6.0,
    export: bf.Export { file: "final.mov", codec: "h265", crf: 20.0, set: ["tune=grain"], audio_rate: 48000 },
}
```

`bf.Export` has `file`, `codec`, `encoder`, `crf`, `bitrate`, `preset`, `set`, `format`, `gop`, `colors`, `alpha`, `audio_codec`, `audio_bitrate` and
`audio_rate`. When the command line names another kind of file, such as `x.gif`, the settings of the encoders are left out.

To look into trouble with a graphics card: `BF_CARD=vulkan` or `BF_CARD=cuda` in the environment takes only that way to it, and
`BF_NO_OPENGL=1` draws shaders and 3D on the processor.

## Comments

`bf preview NAME` opens a window that follows every save (Windows). `--web` opens an editor in the browser, on every system: the time line, the
text of the scene, the files in `media` and comments. It answers this computer only. `--no-focus` opens no browser, and `--port N` keeps the address
the same.

Under the picture is a time line with small pictures, the scenes and the sounds. Pointing at it shows a frame, dragging goes through the film, and `T`
hides it. `0` to `9` go to that tenth of the film. `--fps 12` previews at another frame rate; frame numbers in comments are then of that rate, and
`seconds` stays right.

A right click on the picture writes a comment, dragging with the right button draws first, with Shift a box. Each one is printed at once: in
words in a terminal, and as one line of JSON with `--json` or when a program reads the output.

```json
{"event":"bloodyframes.review","text":"Lighter, and a boat here","frame":126,"image_path":"C:/Temp/bloodyframes-review/my-film-1798162179643328700.png","id":1,"video":"my-film","scenes":[{"name":"Harbour","index":0,"local_frame":126}],"timecode":"00:00:04:06","fps":30,"seconds":4.200,"width":1920,"height":1080,"coordinates":"video_pixels_top_left","anchor":[1240,180],"annotations":[{"type":"rect","x":1240,"y":180,"width":420,"height":300},{"type":"stroke","bounds":{"x":300,"y":700,"width":260,"height":60}}]}
```

`anchor` is where the comment was started. `annotations` are the places of what was drawn, and `image_path` is the frame with the drawing on it; it is
missing when nothing was drawn. All places are pixels of the film.

## Looking closer and listening

```sh
bf still NAME 2s --crop 100,200,640,360 # a part, drawn anew; also 25%,25%,50%,50%, --around ID, --zoom 4
bf still NAME 2s --ids                  # outlines and names of all elements, and a list with places; --json
bf onion NAME 1s..2s --out onion.png    # a movement in one picture; --count 6, --scale 1, --json
bf inspect NAME --pops                  # also what appears, vanishes, jumps or changes size in one frame
bf audio NAME                           # how loud it is, in whole and per scene, and what to do about it; --json
bf audio NAME Intro --waveform w.png    # wave, loudness, scenes, where tracks start; --width 1600
bf audio NAME 3.2s --out moment.wav     # the second before and after a moment, and which tracks play there
bf audio NAME sound.wav --float         # numbers of 32 bits, for editing it further
bf audio NAME --out sound.mp3           # the sound alone: .wav, .mp3, .m4a, .flac; --bitrate 192k
```

An element is called by its `id`, or by its tag and number, as in `text 2`. `--around` takes both.
