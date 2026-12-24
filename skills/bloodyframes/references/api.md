# The bloodyframes API

Everything is imported from `'bloodyframes'` unless another module is named. Times are seconds. Names of files are
relative to `media/`.

## The film

`export default { fps: 30, width: 1920, height: 1080, background: '#000', duration, render, scenes, audio }`

- `duration`: seconds, `Duration.frames(60)`, `Duration.fromAudio('voice.mp3').plus(0.5)`, or left out, which takes the
  length of the scenes, or else of the sound.
- `render(frame, ctx)` draws the film. With `scenes` it is optional; if you write it, `ctx.renderScenes(frame)` gives the
  scenes to put something over or under.
- `scenes`: `{ Intro, Outro }` or a list. A scene has `duration`, `render`, and optionally `audio`, `transition`, `overlap`.
- `ctx`: `width`, `height`, `fps`, `scenes`, `durationInFrames`, `getSceneInfo(scene)`, `scenesAt(index)`.

`Transition.fade(0.5)`, `Transition.slide(0.5, 'left')`, `Transition.wipe(0.5, 'up')` say how a scene comes in over the
one before. Your own: `overlap: 0.4` and `transition: (picture, progress, { width, height }) => ...`. The shared time is
added to the scene, so a scene of 2 s with `fade(0.5)` is on screen for 2.5 s.

## Drawing

JSX is SVG. A function is a component. `strokeWidth` and `stroke-width` both work. Use `<>...</>` for several things
and `raw('<path .../>')` for SVG text you already have.

It draws shapes, paths, strokes with dashes and markers, gradients, patterns, clips, masks, blend modes, filters, `<use>`,
nested `<svg>`, pictures, `<style>` rules, text with `<tspan>` and `<textPath>`.

## Movement

```jsx
frame.animate([
  { at: 0.2, duration: 0.6, from: 0, to: 1, ease: Easing.EaseOut },
  { at: 2, until: 2.4, from: 1, to: 0 },
])
```

- Before the first step the value is its `from`, between steps the last `to`.
- Values: numbers, lists of numbers, colours (`'#dc1f3a'`, `Color.rgb(..)`), `Transform`.
- Easings: `Linear`, `EaseIn`, `EaseOut`, `EaseInOut` (the default), `CubicBezier(a, b, c, d)`,
  `Spring({ mass: 1, stiffness: 180, damping: 12 })`, or your own `(t) => t * t`. A spring ends by itself.
- `timeline([...])` makes the same thing once, for use in many frames. `frame.animateLoop(...)` repeats it.
- `Transform.translate(x, y)`, `.scale(s)`, `.rotate(degrees, aroundX, aroundY)`, `.skew(x, y)`, or
  `new Transform({ translateX, translateY, rotate, origin, scale })`.

## Text

A font is `{ family, size, weight, italic, stretch, spacing }`.

- `frame.textWidth(font, 'words')`, `frame.textFit(font, 'words', width)` cuts with an ellipsis,
  `frame.textLines(font, 'words', width)` gives `[{ text, width }]`.
- `frame.textBreakLines('long text', { font, width, x, y, lineHeight: 1.2, align: 'center', fill })` gives a `<text>`.

## Files

- `import data from './media/data.json'`, `loadJson('data.json')`, `loadText('notes.txt')`.
- `<image href="logo.png" x="0" y="0" width="400" height="400" />`: png, jpeg, webp, gif and svg.
- `mediaInfo('clip.mp4')` gives `{ seconds, width, height, sampleRate, channels }`.

## Video clips

```jsx
const clip = new Clip('take.mov', 2, 6).at(1.5).speed(1.25)   // seconds 2 to 6 of the file, from 1.5 s into the scene
<image href={clip.href(frame)} width="1920" height="1080" preserveAspectRatio="xMidYMid slice" />
```

Also `.reverse()`, `.looping()`, `clip.duration()` for the scene, `Clip.still('take.mov', 3.2)` for one picture, and
`clip.href(frame, { width: 640 })` for a large film shown small. The sound of a clip is a track of its own: use the same file in `audio`.

## Sound

```jsx
audio: [
  { file: 'music.mp3', gainDb: -14, fadeOut: 2, loop: true, duck: true },
  { file: 'voice.wav', at: 1.5, voice: true, effects: [Effect.highpass(80), Effect.normalizeLufs(-16)] },
  { file: 'hit.wav', at: 4.2, pan: -0.4, rate: 1.06 },
]
```

On the film, or on a scene, where `at` counts from the start of the scene. Fields: `file`, `at`, `until` or `duration`,
`offset` (start inside the file), `gainDb` or `volume`, `pan`, `fadeIn`, `fadeOut`, `fadeCurve` (`linear`, `equalPower`,
`sCurve`, `exponential`), `rate`, `loop`, `voice`, `duck` (goes quiet under tracks with `voice`), `effects`.
Effects: `normalizeLufs`, `highpass`, `lowpass`, `lowShelf`, `highShelf`, `peak`, `compress`, `width`.

For a picture that follows the sound: `frame.visualizeAudioFrame({ file, sampleSize: 256, smoothLevel: 4, window: 'hann' })`
gives 128 numbers, low notes first; `frame.audioSamples(file, 512)` gives a waveform. Both count from the start of the scene, as
the scene's own sound does. For sound of the film, ask `frame.intoGlobal()` instead of `frame`.

## Captions

```jsx
import { Captions, CaptionMode } from 'bloodyframes/captions'
const captions = new Captions('voice.json', { x: 100, y: 1300, width: 880, height: 300 })
  .font('Inter', 72).fontWeight(800).mode(CaptionMode.Highlight).activeFill('#ffd166').outline('#000', 8)
// in render: {captions.render(frame)}
```

Files: `.vtt`, `.srt`, Whisper JSON, or `{ cues: [{ start, end, words: [{ text, start, end }] }] }`. Modes: `Highlight`, `Word`,
`Reveal`, `Karaoke`. `clock(CaptionClock.Global)` counts from the start of the film. `loadCaptions(name, { maxWords: 4 })`
regroups words into shorter phrases.

## Lottie

```jsx
import { playLottie, lottieDuration } from 'bloodyframes/lottie'
import tick from './media/tick.json'
{playLottie(frame, tick, { start: 0.5, x: 800, y: 300, width: 320, looping: true })}
```

## Shaders

```jsx
import { shader } from 'bloodyframes/shaders'
import silk from './silk.glsl'
const Silk = shader(silk)                                  // once, at the top of the file
const Drop = shader(source, { transparent: true })         // uses the alpha the shader writes
<Silk frame={frame} width={1920} height={1080} uniforms={{ warm: '#ff5b3a', speed: 2 }} />
```

The source is Shadertoy's `void mainImage(out vec4 color, in vec2 coord)` pasted as it is, or Skia's
`half4 main(float2 coord)`. `iTime`, `iResolution`, `iFrame` and `iMouse` are set. Declare your own `uniform`s and
give them in `uniforms`: numbers, colours, lists. `inputs={{ iChannel0: 'photo.jpg' }}` takes a file, a `Clip` or another
shader's `href`. `density={0.5}` draws fewer pixels. Everything else, such as `opacity` or `clip-path`, works as on
an `<image>`. It needs a graphics driver with OpenGL 3.3.

## 3D

```jsx
import { Camera, Environment, Geometry, Light, Material, Node, Scene } from 'bloodyframes/three'
const scene = new Scene({ environment: Environment.studio() })                // once, at the top of the file
scene.add(
  Node.mesh(Geometry.floor(20, 20), Material.shadowCatcher(0.5)).shadows(false, true),
  Light.sun('#fff', 2.5, [2, 6, 3]),
)
const lid = scene.add(Node.mesh(Geometry.roundedBox(1.2, 0.1, 0.8, 0.03), Material.standard('#dc1f3a', { clearcoat: 1 })).at(0, 0.5, 0))
// in render:
lid.rotation = [-frame.seconds, 0, 0]
const camera = Camera.perspective(30).orbit([0, 0.3, 0], 4.5, 25 + frame.seconds * 8, 18)
{scene.image({ camera, width: 1920, height: 1080 })}
```

- Metres, Y up, angles in radians (`deg(90)`). `orbit(target, distance, degrees around, degrees up)`.
- Set the pose of everything that moves in every frame; nothing may build on the frame before.
- Geometry: `cuboid`, `roundedBox`, `sphere`, `cylinder`, `cone`, `capsule`, `torus`, `plane`, `floor`, `ring`, `lathe`, `tube`, `extrude`,
  `text('Font.ttf', 'Hi', size, depth, bevel)`, `stl`, `obj`, `custom`. Models: `Model.load('thing.glb').instance()`, and `node.play(clip, seconds)`.
- Materials: `standard`, `metal(color, roughness)`, `unlit`, `glow`, `shadowCatcher`. Lights: `sun`, `directional`, `point`, `spot`, `ambient`.
- `camera.project(node, width, height)` gives `{ x, y }` for a label. `camera.focusOn(node, 5)` blurs what is nearer and farther.
- The background is transparent unless `new Scene({ background })` is set, so SVG can go behind and in front.
- `runtime/three.js` has a line about every option. It needs a graphics driver with OpenGL 3.3.

## Scenes in Blood

`scene.blood` has a namespace and two functions, `film` and `draw`. Every other `.blood` file in the folder belongs to it.

```blood
namespace scene

const TITLE: bf.Font = bf.Font { family: "Inter", size: 140.0, weight: 700 }

pub fn film() -> bf.Film {
    bf.Film {
        background: "#0a0a0a",
        audio: [bf.Track { file: "music.mp3", volume: 0.2, fade_out: 2.0 }],
        scenes: [bf.Scene { name: "Title", seconds: 3.0 }, bf.Scene { name: "End", seconds: 2.0, enter: .Fade(0.5) }],
    }
}

pub fn draw(f: bf.Frame) -> bf.Svg needs { bf.Renderer } {
    if f.scene == "Title" { title(f) } else { bf.svg"<circle cx='960' cy='540' r='200' fill='#dc1f3a'/>" }
}

/// The line grows until it is as long as the words.
fn title(f: bf.Frame) -> bf.Svg needs { bf.Renderer } {
    let line = f.move_to(0.5, 1.2, 0.0, TITLE.width("Hello"))
    bf.svg"""
    <text x="160" y="540" $TITLE fill="#fff">Hello</text>
    <rect x="160" y="580" width="$line" height="12" fill="#dc1f3a"/>
    """
}
```

- **Film:** `width`, `height`, `fps`, `seconds`, `background`, `audio`, `scenes`. With scenes it is as long as they are. `enter` can be
  `.Fade(0.5)`, `.Slide(0.5, .Left)`, `.Wipe(0.5, .Up)`, or `.Overlap(0.5)` for a way in of your own.
- **Frame:** `seconds`, `index` and `frames` count within the scene, `film_index` within the film; `scene` is its name. Also `fps`,
  `width`, `height`.
- **Pictures:** `bf.svg"..."` takes values with `$x` and `${x + 1.0}`. Text is escaped. Another picture goes in as it is, also as a
  `Vec<bf.Svg>` or `Option<bf.Svg>`; `bf.empty()` draws nothing. After `"""` comes a line break; in pieces of one line, put
  attributes in single quotes.
- **Movement:** `f.move_to(from_second, to_second, a, b, .EaseOut)`, or `f.animate` with a list of `bf.Step { at, until, from, to, ease }`.
  Easings: `.Linear`, `.EaseIn`, `.EaseOut`, `.EaseInOut` (used when left out), `.Smooth`, `.CubicBezier { x1, y1, x2, y2 }`, `.Spring { mass, stiffness, damping }`.
- **Text:** `font.width("words")`, `font.lines("long text", width)` gives lines with `text`, `width`, `dx` and `dy`,
  `font.fit("words", width)` cuts with an ellipsis, `font.metrics()`. `$font` in a tag writes its attributes. `\u{a0}` between two
  words keeps them on one line.
- **Files in `media/`:** `bf.read("notes.txt")`, `bf.read_json<Voice>("voice.json")` for a struct with `@derive(std.Json)`,
  `bf.seconds_of("voice.mp3")`. `film` can use them too, so that a voice sets the length of its film.
- **Footage:** `bf.Clip { file, at, from, to, speed, loops, width }` and `clip.href(f)` for `<image href>`; `bf.still(file, second)`.
- **Sound:** `bf.Track { file, at, until, offset, speed, volume, pan, fade_in, fade_out, loops, voice, duck, lufs }` in `audio`.
  `f.spectrum("music.mp3")` gives 128 numbers for what is heard of it now, low notes first.
- **Shaders:** `bf.Shader { file: "silk.glsl" }.number("speed", 2.0).color("warm", bf.hex("#ff5b3a"))`, then `${silk.image(f)}`.
  `source` in place of `file` takes the code itself. `.input("iChannel0", "photo.jpg")` takes a picture, a clip or another shader.
- **Colours:** `bf.hex("#dc1f3a")`, and `.mix(other, 0.5)` between two. `bf.random(seed)` is the same number for the same seed.
- **Mistakes:** `bf.say("words")` prints a line in the terminal, `bf.stop("why")` ends the picture with a message of your own.
  Where a value is expected: `text.find("x") ?? bf.stopped("There is no x")`.

What trips people up:

- Measuring text, reading files and shaders are questions for the renderer. A function that asks says `needs { bf.Renderer }` after
  what it returns, and so does every function that calls it. The compiler names the line where it is missing.
- Numbers of different kinds do not mix: `n.to_f64()`, `x.to_u64()`. One that is only used in a picture needs its kind written
  down: `let x: f64 = 1.0`, or `${110.0f64 / 450.0}`. A whole number below 0 is a crash.
- There are no globals. A `const` can hold what the compiler can work out; the rest is worked out in each frame, which is quick.
- In a condition, put a struct in brackets: `while (bf.Font { size }).width("words") < 300.0 { size += 1.0 }`.

## Rendering

`bloodyframes render NAME out.mp4`. The ending chooses the kind of file: `.mp4`, `.mov`, `.mkv`, `.webm`, `.gif`, `.webp`, or
`.png` pictures. `--codec h265`, `--alpha` for a transparent background, `--range Intro`, `--draft` for half size,
`--crf 18 --preset slow` for quality. `bloodyframes help render` lists the rest.
