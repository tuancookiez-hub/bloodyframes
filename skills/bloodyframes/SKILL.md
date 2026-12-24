---
name: bloodyframes
description: Use when making or changing a video with bloodyframes. Scenes in JSX.
---

# Making videos with bloodyframes

A video is one `scene.jsx`. Every frame is SVG, returned by a function of the frame. There is nothing to
compile: save the file and look at it again.

### A film in Blood

A scene can also be a Blood program: implement `bloodyframes.Draw` (static `fn frame(index: u64) -> str` giving SVG) on a
type, and call `bloodyframes.native_main<Type>(info, sound_json, media_dir)` from `main` inside `provide { std.sys.Host,
std.tasks.PoolTasks, bloodyframes.GpuSys, bloodyframes.ScriptSys, bloodyframes.MediaSys, bloodyframes.PreviewSys }`.
The package depends on `bloodyframes` and allows FFI: `Dep { name: "bloodyframes", source: .Path { path: "..." }, allow_ffi: true }`.
Build with `blood build --release -o hello.exe`; commands are `hello.exe render OUT` and `hello.exe still TIME OUT`, with
`--range --scale --draft --encoder --jobs --ffmpeg --silent --crf --preset`. See `examples/blood-hello`. No preview yet.

## Order of work

1. `bloodyframes new NAME` makes a folder with a scene to change. Fonts, sounds, clips and pictures go in
   its `media/` folder, and scenes name them without the folder: `href="logo.png"`.
2. Settle length, size and the times things happen before drawing. With a voice or music, those times come
   from the sound.
3. Write one scene, look at stills, fix, and go on to the next.
4. Tell the user to run `bloodyframes preview NAME`. It follows every save.
5. `bloodyframes inspect NAME`, then `bloodyframes render NAME out.mp4`.

**Look at pictures often.** They take well under a second:

```sh
bloodyframes still NAME Intro@1.5s shot.png     # one moment
bloodyframes strip NAME 2s..4s --count 12       # movement, on one sheet
bloodyframes inspect NAME                       # script errors, missing files, text cut by the edge
bloodyframes timeline NAME                      # scenes and their times
```

A strip shows what a still cannot: jumps, things that arrive late, two things moving at once. Check the first
and last frame of every scene, and the middle of every transition.

## A scene file

```jsx
import { Easing, Transform, Transition } from 'bloodyframes'

const Title = {
  duration: 3,
  render: (frame) => (
    <g transform={frame.animate([{ at: 0.2, duration: 0.7, from: Transform.translate(0, 60), to: Transform.translate(0, 0), ease: Easing.EaseOut }])}>
      <text x="960" y="560" text-anchor="middle" font-family="Inter" font-size="140" font-weight="700" fill="#fff">Hello</text>
    </g>
  ),
}
const End = { duration: 2, transition: Transition.fade(0.5), render: () => <circle cx="960" cy="540" r="200" fill="#dc1f3a" /> }

export default {
  fps: 30, width: 1920, height: 1080, background: '#0a0a0a',
  scenes: { Title, End },
  audio: [{ file: 'music.mp3', gainDb: -14, fadeOut: 2 }],
}
```

`frame.seconds` and `frame.index` count from the start of the scene, `frame.globalIndex` from the start of
the film. A film without `scenes` has `duration` and `render` itself.

**Read `references/api.md` before using** animation options, transitions, sound, clips, captions, Lottie,
shaders or 3D. Never guess a name: a field that does not exist stops the scene with an error.

## Rules

- **Only the frame number counts.** Several workers draw frames at once and out of order. Do not keep
  anything from one frame to the next, and use `random(seed)` for chance.
- **Heavy work once.** Parse data, lay out grids and build 3D models at the top of the file.
- **Pixels are for shaders.** JavaScript that computes thousands of points in every frame is by far the slowest part of a film.
  Draw shapes with SVG and textures, liquids and noise with a shader.
- **Text does not wrap.** Break it with `frame.textBreakLines`, measure with `frame.textWidth`, or keep it short.
- **Put the font in `media/`** and name its family. A system font may not exist on another computer.
- **Ids in `<defs>`** must be unique in the picture: use `uniqueId()` in anything drawn twice.
- **Time from the sound.** Get word times from the voice file and put them in one table that both the picture
  and the sound effects use.

## Making it look good

- **Prefer one continuous shot to a row of slides.** Let something survive every change: a cursor falls and becomes a
  drop, a word melts into the next, the camera flies into a letter and the next scene is inside it. Keep the camera
  drifting, let words rise through a line, and check neighbouring frames wherever one drawing takes over from another.
- One idea at a time. Give the eye a single thing to follow, and let it rest before the next.
- Start with `EaseOut` or a spring; linear is for things that never stop, such as a rotating disc.
- Stagger lists by 0.05 to 0.15 s. Most entrances take 0.3 to 0.8 s and exits half of that.
- Titles need about 0.3 s per word on screen after they arrive. Read them aloud.
- On a phone-shaped film keep text away from the top 12% and the bottom 20%, where apps put their buttons.
- Choose two or three colours and one or two fonts, and keep to them.
- Mix music 12 to 18 dB under a voice, and `duck: true` it.

## Mistakes

Errors name the file and line. Fix the first one and run it again. If a picture is empty, look at
`bloodyframes svg NAME TIME` to see what was really drawn.
